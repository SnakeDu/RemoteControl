#include "DiscoveryManager.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QNetworkInterface>
#include <QSysInfo>
#include <QDateTime>
#include <QDebug>
#include <algorithm>

namespace {

QString localIpv4() {
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : interfaces) {
        if (!iface.isValid()) continue;
        if (!iface.flags().testFlag(QNetworkInterface::IsUp)
            || iface.flags().testFlag(QNetworkInterface::IsLoopBack)) continue;

        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            const QHostAddress& addr = entry.ip();
            if (addr.protocol() == QAbstractSocket::IPv4Protocol
                && !addr.isLoopback()
                && !addr.isBroadcast()) {
                return addr.toString();
            }
        }
    }
    return QString();
}

} // namespace

DiscoveryManager::DiscoveryManager(QObject* parent)
    : QObject(parent) {
    m_socket = new QUdpSocket(this);
    connect(m_socket, &QUdpSocket::readyRead,
            this, &DiscoveryManager::readPendingDatagrams);

    m_heartbeatTimer = new QTimer(this);
    m_heartbeatTimer->setInterval(1000);
    connect(m_heartbeatTimer, &QTimer::timeout,
            this, &DiscoveryManager::sendHeartbeat);

    m_cleanupTimer = new QTimer(this);
    m_cleanupTimer->setInterval(1000);
    connect(m_cleanupTimer, &QTimer::timeout,
            this, &DiscoveryManager::cleanupOfflineHosts);
}

DiscoveryManager::~DiscoveryManager() {
    stop();
}

void DiscoveryManager::start() {
    if (m_socket->isOpen()) {
        m_heartbeatTimer->start();
        m_cleanupTimer->start();
        sendHeartbeat();
        requestRefresh();
        return;
    }

    const bool ok = m_socket->bind(
        QHostAddress::AnyIPv4, PORT,
        QUdpSocket::ReuseAddressHint | QUdpSocket::ShareAddress);
    if (!ok) {
        qWarning() << "DiscoveryManager bind failed" << PORT;
        return;
    }

    // Join multicast on first usable IPv4 interface
    for (const QNetworkInterface& iface : QNetworkInterface::allInterfaces()) {
        if (!iface.isValid()) continue;
        if (!iface.flags().testFlag(QNetworkInterface::IsUp)
            || iface.flags().testFlag(QNetworkInterface::IsLoopBack)) continue;
        if (m_socket->joinMulticastGroup(QHostAddress(MULTICAST_IP), iface)) {
            break;
        }
    }

    m_heartbeatTimer->start();
    m_cleanupTimer->start();
    sendHeartbeat();
    requestRefresh();
}

void DiscoveryManager::stop() {
    if (m_heartbeatTimer) m_heartbeatTimer->stop();
    if (m_cleanupTimer) m_cleanupTimer->stop();
    if (m_socket && m_socket->isOpen()) {
        m_socket->close();
    }
}

void DiscoveryManager::sendHeartbeat() {
    if (m_local.id.isEmpty()) return;
    if (m_local.ip.isEmpty()) m_local.ip = localIpv4();
    if (m_local.name.isEmpty()) m_local.name = QSysInfo::machineHostName();
    if (m_local.os.isEmpty()) m_local.os = QStringLiteral("Windows");
    if (m_local.encoder.isEmpty()) m_local.encoder = QStringLiteral("auto");
    if (m_local.port == 0) m_local.port = PORT;

    QJsonObject obj;
    obj["type"] = QStringLiteral("heartbeat");
    obj["id"] = m_local.id;
    obj["name"] = m_local.name;
    obj["ip"] = m_local.ip;
    obj["port"] = m_local.port;
    obj["os"] = m_local.os;
    obj["encoder"] = m_local.encoder;
    obj["ts"] = QDateTime::currentMSecsSinceEpoch();

    const QString payload = QString::fromUtf8(
        QJsonDocument(obj).toJson(QJsonDocument::Compact));
    sendPacket(payload, MULTICAST_IP);
    sendPacket(payload, QStringLiteral("255.255.255.255"));
}

void DiscoveryManager::requestRefresh() {
    QJsonObject obj;
    obj["type"] = QStringLiteral("refresh");
    obj["id"] = m_local.id;
    obj["ip"] = m_local.ip;

    const QString payload = QString::fromUtf8(
        QJsonDocument(obj).toJson(QJsonDocument::Compact));
    sendPacket(payload, MULTICAST_IP);
    sendPacket(payload, QStringLiteral("255.255.255.255"));
}

void DiscoveryManager::addManualHost(const QString& ip) {
    if (ip.isEmpty()) return;

    QJsonObject obj;
    obj["type"] = QStringLiteral("refresh");
    obj["id"] = m_local.id;
    obj["ip"] = m_local.ip;

    const QString payload = QString::fromUtf8(
        QJsonDocument(obj).toJson(QJsonDocument::Compact));
    sendPacket(payload, ip);

    const QString manualId = QStringLiteral("manual-") + ip;
    if (!m_hosts.contains(manualId)) {
        HostInfo host;
        host.id = manualId;
        host.name = ip;
        host.ip = ip;
        host.port = PORT;
        host.os = QStringLiteral("Windows");
        host.encoder = QStringLiteral("auto");
        host.lastSeenMs = QDateTime::currentMSecsSinceEpoch();
        m_hosts[manualId] = host;
        emit hostDiscovered(host);
        emit hostsUpdated(hosts());
    }
}

QVector<HostInfo> DiscoveryManager::hosts() const {
    QVector<HostInfo> result;
    result.reserve(m_hosts.size());
    for (const HostInfo& host : m_hosts.values()) {
        result.append(host);
    }
    std::sort(result.begin(), result.end(),
              [](const HostInfo& a, const HostInfo& b) {
                  if (a.name != b.name) return a.name < b.name;
                  return a.ip < b.ip;
              });
    return result;
}

HostInfo DiscoveryManager::localHost() const {
    return m_local;
}

void DiscoveryManager::setLocalHost(const HostInfo& host) {
    m_local = host;
    if (m_local.ip.isEmpty()) m_local.ip = localIpv4();
    if (m_local.name.isEmpty()) m_local.name = QSysInfo::machineHostName();
    if (m_local.os.isEmpty()) m_local.os = QStringLiteral("Windows");
    if (m_local.encoder.isEmpty()) m_local.encoder = QStringLiteral("auto");
    if (m_local.port == 0) m_local.port = PORT;
    m_local.lastSeenMs = QDateTime::currentMSecsSinceEpoch();
}

void DiscoveryManager::sendPacket(const QString& payload, const QString& targetIp) {
    if (!m_socket) return;
    m_socket->writeDatagram(payload.toUtf8(),
                            QHostAddress(targetIp), PORT);
}

void DiscoveryManager::readPendingDatagrams() {
    while (m_socket->hasPendingDatagrams()) {
        QByteArray data;
        data.resize(m_socket->pendingDatagramSize());
        QHostAddress sender;
        quint16 senderPort = 0;
        if (m_socket->readDatagram(data.data(), data.size(), &sender, &senderPort) < 0) {
            continue;
        }

        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(data, &err);
        if (err.error != QJsonParseError::NoError) continue;
        const QJsonObject obj = doc.object();
        const QString type = obj["type"].toString();

        if (type == QStringLiteral("refresh")) {
            sendHeartbeat();
            continue;
        }
        if (type != QStringLiteral("heartbeat")) continue;

        const QString id = obj["id"].toString();
        if (id.isEmpty() || id == m_local.id) continue;

        HostInfo host;
        host.id = id;
        host.name = obj["name"].toString();
        host.ip = obj["ip"].toString();
        if (host.ip.isEmpty()) host.ip = sender.toString();
        host.port = obj["port"].toInt(PORT);
        host.os = obj["os"].toString();
        host.encoder = obj["encoder"].toString();
        host.lastSeenMs = QDateTime::currentMSecsSinceEpoch();

        const bool isNew = !m_hosts.contains(id);
        m_hosts[id] = host;

        if (isNew) emit hostDiscovered(host);
        emit hostsUpdated(hosts());
    }
}

void DiscoveryManager::cleanupOfflineHosts() {
    bool changed = false;
    for (auto it = m_hosts.begin(); it != m_hosts.end(); ) {
        if (!it.value().isOnline()) {
            const QString id = it.key();
            it = m_hosts.erase(it);
            emit hostRemoved(id);
            changed = true;
        } else {
            ++it;
        }
    }
    if (changed) emit hostsUpdated(hosts());
}
