#pragma once

#include <QObject>
#include <QMap>
#include <QTimer>
#include <QUdpSocket>
#include <QVector>
#include "HostInfo.h"

class DiscoveryManager : public QObject {
    Q_OBJECT
public:
    static constexpr const char* MULTICAST_IP = "239.255.42.42";
    static constexpr quint16 PORT = 45454;

    explicit DiscoveryManager(QObject* parent = nullptr);
    ~DiscoveryManager();

    void start();
    void stop();

    void sendHeartbeat();
    void requestRefresh();
    void addManualHost(const QString& ip);

    QVector<HostInfo> hosts() const;
    HostInfo localHost() const;
    void setLocalHost(const HostInfo& host);

signals:
    void hostsUpdated(const QVector<HostInfo>& hosts);
    void hostDiscovered(const HostInfo& host);
    void hostRemoved(const QString& hostId);

private slots:
    void readPendingDatagrams();
    void cleanupOfflineHosts();

private:
    void sendPacket(const QString& payload, const QString& targetIp);

    QUdpSocket* m_socket = nullptr;
    QTimer* m_heartbeatTimer = nullptr;
    QTimer* m_cleanupTimer = nullptr;

    QMap<QString, HostInfo> m_hosts;
    HostInfo m_local;
};
