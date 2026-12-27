#include "InputClient.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <QDateTime>

InputClient::InputClient(QObject* parent)
    : QObject(parent)
{
}

InputClient::~InputClient()
{
    m_wantConnect = false;
    m_reconnectPending = false;

    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
}

QByteArray InputClient::frameEncode(const QJsonObject& obj)
{
    const QByteArray payload = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    const quint32 len = static_cast<quint32>(payload.size());

    QByteArray out;
    out.reserve(static_cast<int>(len) + 4);
    out.append(static_cast<char>((len >> 24) & 0xFF));
    out.append(static_cast<char>((len >> 16) & 0xFF));
    out.append(static_cast<char>((len >> 8) & 0xFF));
    out.append(static_cast<char>(len & 0xFF));
    out.append(payload);
    return out;
}

void InputClient::connectToHost(const QString& ip, quint16 port, const QString& name)
{
    if (ip.isEmpty()) {
        m_lastError = QStringLiteral("invalid host ip");
        emit errorOccurred(m_lastError);
        return;
    }

    m_wantConnect = true;
    m_ip = ip;
    m_port = port;
    if (!name.isEmpty()) {
        m_name = name;
    }

    if (!m_socket) {
        m_socket = new QTcpSocket(this);
        connect(m_socket, &QTcpSocket::connected,
                this, &InputClient::onConnected, Qt::QueuedConnection);
        connect(m_socket, &QTcpSocket::disconnected,
                this, &InputClient::onDisconnected, Qt::QueuedConnection);
        connect(m_socket, &QAbstractSocket::errorOccurred,
                this, &InputClient::onSocketError, Qt::QueuedConnection);
    }

    if (m_socket->state() == QAbstractSocket::ConnectedState
        || m_socket->state() == QAbstractSocket::ConnectingState) {
        return;
    }

    m_lastError.clear();
    emit logMessage(QStringLiteral("[Input] connecting to %1:%2")
                        .arg(m_ip)
                        .arg(m_port));
    m_socket->abort();
    m_socket->connectToHost(m_ip, m_port);
}

void InputClient::disconnectFromHost()
{
    m_wantConnect = false;
    m_reconnectPending = false;

    if (m_socket) {
        m_socket->disconnect(this);
        if (m_socket->state() != QAbstractSocket::UnconnectedState) {
            m_socket->disconnectFromHost();
        }
        m_socket->abort();
    }
}

bool InputClient::isConnected() const
{
    return m_socket && m_socket->state() == QAbstractSocket::ConnectedState;
}

QString InputClient::peerName() const
{
    return m_name;
}

bool InputClient::sendJson(const QJsonObject& obj)
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState) {
        return false;
    }

    const QByteArray frame = frameEncode(obj);
    const qint64 written = m_socket->write(frame);
    if (written != frame.size()) {
        m_lastError = QStringLiteral("write failed");
        emit errorOccurred(m_lastError);
        return false;
    }
    return true;
}

void InputClient::onConnected()
{
    emit logMessage(QStringLiteral("[Input] connected to %1:%2")
                        .arg(m_ip)
                        .arg(m_port));

    QJsonObject hello;
    hello.insert(QStringLiteral("type"), QStringLiteral("hello"));
    hello.insert(QStringLiteral("name"), m_name);
    sendJson(hello);

    emit connected();
}

void InputClient::onDisconnected()
{
    emit logMessage(QStringLiteral("[Input] disconnected from %1:%2")
                        .arg(m_ip)
                        .arg(m_port));
    emit disconnected();
    scheduleReconnect();
}

void InputClient::onSocketError()
{
    if (!m_socket) return;

    m_lastError = m_socket->errorString();
    emit errorOccurred(m_lastError);
    emit logMessage(QStringLiteral("[Input] error: %1").arg(m_lastError));

    if (m_socket->state() == QAbstractSocket::UnconnectedState) {
        scheduleReconnect();
    }
}

void InputClient::scheduleReconnect()
{
    if (!m_wantConnect) return;
    if (m_reconnectPending) return;

    m_reconnectPending = true;

    QTimer::singleShot(RECONNECT_MS, this, [this]() {
        m_reconnectPending = false;
        if (!m_wantConnect) return;
        if (isConnected()) return;

        emit logMessage(QStringLiteral("[Input] reconnecting to %1:%2")
                            .arg(m_ip)
                            .arg(m_port));

        if (m_socket) {
            m_socket->abort();
            m_socket->connectToHost(m_ip, m_port);
        }
    });
}

void InputClient::sendMouseMove(double nx, double ny)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), QStringLiteral("mouse_move"));
    obj.insert(QStringLiteral("nx"), nx);
    obj.insert(QStringLiteral("ny"), ny);
    sendJson(obj);
}

void InputClient::sendMouseDown(double nx, double ny, int button)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), QStringLiteral("mouse_down"));
    obj.insert(QStringLiteral("nx"), nx);
    obj.insert(QStringLiteral("ny"), ny);
    obj.insert(QStringLiteral("button"), button);
    sendJson(obj);
}

void InputClient::sendMouseUp(double nx, double ny, int button)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), QStringLiteral("mouse_up"));
    obj.insert(QStringLiteral("nx"), ny >= 0.0 ? nx : nx);
    obj.insert(QStringLiteral("ny"), ny);
    obj.insert(QStringLiteral("button"), button);
    sendJson(obj);
}

void InputClient::sendMouseWheel(double nx, double ny, int delta)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), QStringLiteral("mouse_wheel"));
    obj.insert(QStringLiteral("nx"), nx);
    obj.insert(QStringLiteral("ny"), ny);
    obj.insert(QStringLiteral("delta"), delta);
    sendJson(obj);
}

void InputClient::sendKeyDown(int vk)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), QStringLiteral("key_down"));
    obj.insert(QStringLiteral("vk"), vk);
    sendJson(obj);
}

void InputClient::sendKeyUp(int vk)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), QStringLiteral("key_up"));
    obj.insert(QStringLiteral("vk"), vk);
    sendJson(obj);
}

void InputClient::sendFileDrop(const QString& name, const QByteArray& data)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("type"), QStringLiteral("file_drop"));
    obj.insert(QStringLiteral("name"), name);
    obj.insert(QStringLiteral("data"),
               QString::fromLatin1(data.toBase64()));
    sendJson(obj);
}
