#include "InputServer.h"

#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonValue>
#include <QJsonObject>
#include <QHostAddress>
#include <QStandardPaths>
#include <QDir>
#include <QFileInfo>
#include <QDateTime>
#include <QFile>
#include <QSet>
#include <QDebug>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

inline double clamp01(double v)
{
    if (v < 0.0) return 0.0;
    if (v > 1.0) return 1.0;
    return v;
}

inline double readX(const QJsonObject& obj)
{
    if (obj.contains(QLatin1String("nx"))) return clamp01(obj.value(QLatin1String("nx")).toDouble());
    return clamp01(obj.value(QLatin1String("x")).toDouble());
}

inline double readY(const QJsonObject& obj)
{
    if (obj.contains(QLatin1String("ny"))) return clamp01(obj.value(QLatin1String("ny")).toDouble());
    return clamp01(obj.value(QLatin1String("y")).toDouble());
}

#ifdef Q_OS_WIN

QSet<quint32> g_pressedKeys;

inline QString debugLogPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::TemporaryLocation)
           + QStringLiteral("/RemoteControl-input.log");
}

inline void appendLog(const QString& line)
{
    static QFile* s_file = nullptr;
    if (!s_file) {
        s_file = new QFile(debugLogPath());
        if (!s_file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            s_file->deleteLater();
            s_file = nullptr;
            return;
        }
    }
    if (s_file->isOpen()) {
        s_file->write(QDateTime::currentDateTime().toString(
                          QStringLiteral("HH:mm:ss.zzz")).toUtf8());
        s_file->write("  ");
        s_file->write(line.toUtf8());
        s_file->write("\n");
        s_file->flush();
    }
}

inline long toAbs(double norm)
{
    const double v = clamp01(norm) * 65535.0;
    long out = static_cast<long>(v + 0.5);
    if (out < 0) out = 0;
    if (out > 65535) out = 65535;
    return out;
}

void injectMouseMove(double nx, double ny)
{
    INPUT in = {};
    in.type = INPUT_MOUSE;
    in.mi.dx = toAbs(nx);
    in.mi.dy = toAbs(ny);
    in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
    SendInput(1, &in, sizeof(INPUT));
}

void injectMouseButton(double nx, double ny, int button, bool down)
{
    INPUT in = {};
    in.type = INPUT_MOUSE;
    in.mi.dx = toAbs(nx);
    in.mi.dy = toAbs(ny);
    in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;

    if (button == 1) {
        in.mi.dwFlags |= down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP;
    } else if (button == 2) {
        in.mi.dwFlags |= down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP;
    } else {
        in.mi.dwFlags |= down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
    }
    SendInput(1, &in, sizeof(INPUT));
}

void injectMouseWheel(double nx, double ny, int delta)
{
    INPUT in = {};
    in.type = INPUT_MOUSE;
    in.mi.dx = toAbs(nx);
    in.mi.dy = toAbs(ny);
    in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE
                    | MOUSEEVENTF_VIRTUALDESK | MOUSEEVENTF_WHEEL;
    in.mi.mouseData = static_cast<DWORD>(delta);
    SendInput(1, &in, sizeof(INPUT));
}

void injectKey(quint32 vk, bool up)
{
    INPUT in = {};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = static_cast<WORD>(vk);
    in.ki.wScan = 0;
    in.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
    SendInput(1, &in, sizeof(INPUT));
}

void releaseAllKeys(const QString& reason)
{
    if (g_pressedKeys.isEmpty()) {
        appendLog(QStringLiteral("allup (%1) nothing pressed").arg(reason));
        return;
    }
    appendLog(QStringLiteral("allup (%1) releasing %2 key(s): %3")
                  .arg(reason)
                  .arg(g_pressedKeys.size())
                  .arg(QString::number(g_pressedKeys.size())));

    const QSet<quint32> copy = g_pressedKeys;
    g_pressedKeys.clear();

    for (quint32 vk : copy) {
        injectKey(vk, true);
    }
    appendLog(QStringLiteral("allup done"));
}

#endif // Q_OS_WIN

QString sanitizeFileName(const QString& raw)
{
    QString name = QFileInfo(raw).fileName();
    name.replace(QStringLiteral(".."), QStringLiteral("_"));

    const QString bad = QStringLiteral("\\/:*?\"<>|");
    for (const QChar& ch : bad) {
        name.replace(ch, QLatin1Char('_'));
    }

    name = name.trimmed();
    if (name.isEmpty()) {
        name = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    }
    if (name.length() > 180) {
        name = name.right(180);
    }
    return name;
}

QString uniquePath(const QString& dir, const QString& name)
{
    QString candidate = dir + QStringLiteral("/") + name;
    const QFileInfo info(candidate);
    if (!info.exists()) return candidate;

    const QString base = info.completeBaseName();
    const QString suffix = info.suffix();

    for (int i = 1; i < 10000; ++i) {
        const QString n = suffix.isEmpty()
                            ? QStringLiteral("%1 (%2)").arg(base).arg(i)
                            : QStringLiteral("%1 (%2).%3").arg(base).arg(i).arg(suffix);
        candidate = dir + QStringLiteral("/") + n;
        if (!QFileInfo(candidate).exists()) return candidate;
    }
    return candidate;
}

} // namespace

InputServer::InputServer(QObject* parent)
    : QObject(parent)
{
}

InputServer::~InputServer()
{
    stop();
}

bool InputServer::start()
{
    if (m_running && m_server && m_server->isListening()) {
        return true;
    }

    if (!m_server) {
        m_server = new QTcpServer(this);
    }

    if (!m_server->listen(QHostAddress::Any, PORT)) {
        emit logMessage(QStringLiteral("[Input] listen failed on port %1: %2")
                            .arg(PORT)
                            .arg(m_server->errorString()));
        m_running = false;
        return false;
    }

    connect(m_server, &QTcpServer::newConnection,
            this, &InputServer::onNewConnection, Qt::QueuedConnection);

    m_running = true;

#ifdef Q_OS_WIN
    g_pressedKeys.clear();
    appendLog(QStringLiteral("=== InputServer started, port %1 ===").arg(PORT));
    appendLog(QStringLiteral("log path: %1").arg(debugLogPath()));
#endif

    emit logMessage(QStringLiteral("[Input] listening on port %1").arg(PORT));
    return true;
}

void InputServer::stop()
{
    if (m_server) {
        m_server->close();
    }

    const QList<QTcpSocket*> sockets = m_clients.keys();
    for (QTcpSocket* s : sockets) {
        if (!s) continue;
        s->disconnect(this);
        s->abort();
        s->deleteLater();
    }
    m_clients.clear();
    m_running = false;

#ifdef Q_OS_WIN
    releaseAllKeys(QStringLiteral("stop"));
#endif
}

void InputServer::disconnectClients()
{
    const QList<QTcpSocket*> sockets = m_clients.keys();
    for (QTcpSocket* s : sockets) {
        if (!s) continue;
        s->disconnect(this);
        s->disconnectFromHost();
    }
    m_clients.clear();

#ifdef Q_OS_WIN
    releaseAllKeys(QStringLiteral("disconnectClients"));
#endif
}

bool InputServer::isRunning() const
{
    return m_running && m_server && m_server->isListening();
}

int InputServer::clientCount() const
{
    return m_clients.size();
}

QByteArray InputServer::frameEncode(const QJsonObject& obj)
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

void InputServer::resetState(QTcpSocket* socket)
{
    m_clients.remove(socket);
}

void InputServer::onNewConnection()
{
    if (!m_server) return;

    while (m_server->hasPendingConnections()) {
        QTcpSocket* socket = m_server->nextPendingConnection();
        if (!socket) continue;

        if (m_clients.size() >= MAX_CLIENTS) {
            emit logMessage(QStringLiteral("[Input] limit reached, refused %1")
                                .arg(socket->peerAddress().toString()));
            socket->disconnect(this);
            socket->abort();
            socket->deleteLater();
            continue;
        }

        ClientState st;
        st.buffer.clear();
        st.name = socket->peerAddress().toString();
        st.connectedAt = QDateTime::currentDateTime();
        st.lastKeyCode = 0;
        m_clients.insert(socket, st);

        socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        socket->setSocketOption(QAbstractSocket::KeepAliveOption, 1);

        connect(socket, &QTcpSocket::readyRead,
                this, &InputServer::onReadyRead, Qt::DirectConnection);
        connect(socket, &QTcpSocket::disconnected,
                this, &InputServer::onSocketDisconnected, Qt::QueuedConnection);

#ifdef Q_OS_WIN
        g_pressedKeys.clear();
        appendLog(QStringLiteral("new connection: %1 (state cleared)").arg(st.name));
#endif

        emit clientConnected(st.name);
        emit logMessage(QStringLiteral("[Input] client connected: %1").arg(st.name));
    }
}

void InputServer::onSocketDisconnected()
{
    QTcpSocket* socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) return;

    auto it = m_clients.constFind(socket);
    const QString name = (it != m_clients.constEnd())
                            ? it->name
                            : socket->peerAddress().toString();

    m_clients.remove(socket);
    socket->deleteLater();

#ifdef Q_OS_WIN
    appendLog(QStringLiteral("client disconnected: %1").arg(name));
    releaseAllKeys(QStringLiteral("disconnect"));
#endif

    emit clientDisconnected(name);
    emit logMessage(QStringLiteral("[Input] client disconnected: %1").arg(name));
}

void InputServer::onReadyRead()
{
    QTcpSocket* socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) return;
    if (!m_clients.contains(socket)) return;

    const QByteArray incoming = socket->readAll();
    if (incoming.isEmpty()) return;

    m_clients[socket].buffer.append(incoming);
    drainBuffer(socket);
}

void InputServer::drainBuffer(QTcpSocket* socket)
{
    if (!socket || !m_clients.contains(socket)) return;

    for (;;) {
        if (!m_clients.contains(socket)) return;

        QByteArray& buffer = m_clients[socket].buffer;

        if (buffer.size() >= 4) {
            const quint32 len =
                (static_cast<quint32>(static_cast<quint8>(buffer.at(0))) << 24) |
                (static_cast<quint32>(static_cast<quint8>(buffer.at(1))) << 16) |
                (static_cast<quint32>(static_cast<quint8>(buffer.at(2))) << 8) |
                (static_cast<quint32>(static_cast<quint8>(buffer.at(3))));

            if (len > 0 && len <= static_cast<quint32>(MAX_PACKET)) {
                const int need = 4 + static_cast<int>(len);
                if (buffer.size() < need) {
                    return;
                }

                const QByteArray payload = buffer.mid(4, static_cast<int>(len));
                buffer.remove(0, need);

                QJsonParseError err{};
                const QJsonDocument doc = QJsonDocument::fromJson(payload, &err);
                if (err.error == QJsonParseError::NoError && doc.isObject()) {
                    dispatch(socket, doc.object());
                } else {
                    emit logMessage(QStringLiteral("[Input] bad json: %1")
                                        .arg(err.errorString()));
                }

                if (buffer.isEmpty()) return;
                continue;
            }
        }

        const int nl = buffer.indexOf('\n');
        if (nl < 0) {
            if (buffer.size() > MAX_PACKET) {
                buffer.clear();
                emit logMessage(QStringLiteral("[Input] buffer overflow, cleared"));
            }
            return;
        }

        const QByteArray line = buffer.left(nl);
        buffer.remove(0, nl + 1);

        const QByteArray trimmed = line.trimmed();
        if (!trimmed.isEmpty()) {
            QJsonParseError err{};
            const QJsonDocument doc = QJsonDocument::fromJson(trimmed, &err);
            if (err.error == QJsonParseError::NoError && doc.isObject()) {
                dispatch(socket, doc.object());
            }
        }

        if (buffer.isEmpty()) return;
    }
}

void InputServer::sendJson(QTcpSocket* socket, const QJsonObject& obj)
{
    if (!socket || socket->state() != QAbstractSocket::ConnectedState) return;
    socket->write(frameEncode(obj));
}

void InputServer::dispatch(QTcpSocket* socket, const QJsonObject& obj)
{
    static int s_eventCount = 0;

    const QString type = obj.value(QLatin1String("type")).toString();
    if (type.isEmpty()) return;

    if (type != QLatin1String("hello")) {
        ++s_eventCount;
        if ((s_eventCount % 100) == 0) {
            emit logMessage(QStringLiteral("[Input] events processed: %1")
                                .arg(s_eventCount));
        }
    }

    if (type == QLatin1String("hello")) {
        handleHello(socket, obj);
    } else if (type == QLatin1String("mouse_move")) {
        handleMouseMove(obj);
    } else if (type == QLatin1String("mouse_down")) {
        handleMouseDown(obj);
    } else if (type == QLatin1String("mouse_up")) {
        handleMouseUp(obj);
    } else if (type == QLatin1String("mouse_wheel")) {
        handleMouseWheel(obj);
    } else if (type == QLatin1String("key_down")) {
        handleKeyDown(obj);
    } else if (type == QLatin1String("key_up")) {
        handleKeyUp(obj);
    } else if (type == QLatin1String("file_drop")) {
        handleFileDrop(obj);
    } else if (type == QLatin1String("allup")) {
#ifdef Q_OS_WIN
        releaseAllKeys(QStringLiteral("client request"));
#endif
    } else {
#ifdef Q_OS_WIN
        appendLog(QStringLiteral("unknown type: %1").arg(type));
#endif
    }
}

void InputServer::handleHello(QTcpSocket* socket, const QJsonObject& obj)
{
    auto it = m_clients.find(socket);
    if (it != m_clients.end()) {
        const QString name = obj.value(QLatin1String("name")).toString();
        if (!name.isEmpty()) {
            it->name = name;
        }
    }

#ifdef Q_OS_WIN
    g_pressedKeys.clear();
    appendLog(QStringLiteral("hello from %1 / %2")
                  .arg(it != m_clients.end() ? it->name : QStringLiteral("?"),
                       obj.value(QLatin1String("name")).toString()));
#endif

    QJsonObject reply;
    reply.insert(QLatin1String("type"), QStringLiteral("hello_ok"));
    reply.insert(QLatin1String("server"), QStringLiteral("RemoteControl"));
    reply.insert(QLatin1String("version"), QStringLiteral("0.8"));
    reply.insert(QLatin1String("max_clients"), MAX_CLIENTS);
    sendJson(socket, reply);
}

void InputServer::handleMouseMove(const QJsonObject& obj)
{
#ifdef Q_OS_WIN
    injectMouseMove(readX(obj), readY(obj));
#else
    Q_UNUSED(obj);
#endif
}

void InputServer::handleMouseDown(const QJsonObject& obj)
{
#ifdef Q_OS_WIN
    const int button = obj.value(QLatin1String("button")).toInt(0);
    injectMouseButton(readX(obj), readY(obj), button, true);
#else
    Q_UNUSED(obj);
#endif
}

void InputServer::handleMouseUp(const QJsonObject& obj)
{
#ifdef Q_OS_WIN
    const int button = obj.value(QLatin1String("button")).toInt(0);
    injectMouseButton(readX(obj), readY(obj), button, false);
#else
    Q_UNUSED(obj);
#endif
}

void InputServer::handleMouseWheel(const QJsonObject& obj)
{
#ifdef Q_OS_WIN
    const int delta = obj.value(QLatin1String("delta")).toInt(0);
    if (delta != 0) {
        injectMouseWheel(readX(obj), readY(obj), delta);
    }
#else
    Q_UNUSED(obj);
#endif
}

void InputServer::handleKeyDown(const QJsonObject& obj)
{
#ifdef Q_OS_WIN
    const int vkRaw = obj.value(QLatin1String("vk")).toInt(-1);

    if (vkRaw < 0) {
        appendLog(QStringLiteral("key_down INVALID: missing/invalid 'vk', obj=%1")
                      .arg(QString::fromUtf8(
                          QJsonDocument(obj).toJson(QJsonDocument::Compact))));
        return;
    }

    if (vkRaw <= 0 || vkRaw > 0xFF) {
        appendLog(QStringLiteral("key_down OUT OF RANGE: vk=%1 (0x%2) -> ignored")
                      .arg(vkRaw)
                      .arg(vkRaw, 0, 16));
        return;
    }

    const quint32 vk = static_cast<quint32>(vkRaw);

    if (g_pressedKeys.contains(vk)) {
        appendLog(QStringLiteral("key_down DUP ignored: vk=%1 (0x%2)")
                      .arg(vk)
                      .arg(vk, 0, 16));
        return;
    }

    g_pressedKeys.insert(vk);
    appendLog(QStringLiteral("key_down  vk=%1 (0x%2)  pressed_now=%3")
                  .arg(vk)
                  .arg(vk, 0, 16)
                  .arg(g_pressedKeys.size()));

    injectKey(vk, false);
#else
    Q_UNUSED(obj);
#endif
}

void InputServer::handleKeyUp(const QJsonObject& obj)
{
#ifdef Q_OS_WIN
    const int vkRaw = obj.value(QLatin1String("vk")).toInt(-1);

    if (vkRaw < 0) {
        appendLog(QStringLiteral("key_up INVALID: missing/invalid 'vk', obj=%1")
                      .arg(QString::fromUtf8(
                          QJsonDocument(obj).toJson(QJsonDocument::Compact))));
        return;
    }

    if (vkRaw <= 0 || vkRaw > 0xFF) {
        appendLog(QStringLiteral("key_up OUT OF RANGE: vk=%1 (0x%2) -> ignored")
                      .arg(vkRaw)
                      .arg(vkRaw, 0, 16));
        return;
    }

    const quint32 vk = static_cast<quint32>(vkRaw);

    g_pressedKeys.remove(vk);
    appendLog(QStringLiteral("key_up    vk=%1 (0x%2)  pressed_now=%3")
                  .arg(vk)
                  .arg(vk, 0, 16)
                  .arg(g_pressedKeys.size()));

    injectKey(vk, true);
#else
    Q_UNUSED(obj);
#endif
}

void InputServer::handleFileDrop(const QJsonObject& obj)
{
    const QString name = sanitizeFileName(obj.value(QLatin1String("name")).toString());
    const QString b64 = obj.value(QLatin1String("data")).toString();

    if (name.isEmpty() || b64.isEmpty()) {
        emit logMessage(QStringLiteral("[Input] file_drop ignored (empty)"));
        return;
    }

    const QByteArray data = QByteArray::fromBase64(b64.toLatin1());
    if (data.isEmpty()) {
        emit logMessage(QStringLiteral("[Input] file_drop ignored (decode failed)"));
        return;
    }

    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)
        + QStringLiteral("/RemoteControl");

    QDir().mkpath(dir);

    const QString path = uniquePath(dir, name);
    QFile out(path);
    if (!out.open(QIODevice::WriteOnly)) {
        emit logMessage(QStringLiteral("[Input] file_drop write failed: %1").arg(path));
        return;
    }
    out.write(data);
    out.close();

    emit logMessage(QStringLiteral("[Input] file saved: %1 (%2 bytes)")
                        .arg(path)
                        .arg(data.size()));
}
