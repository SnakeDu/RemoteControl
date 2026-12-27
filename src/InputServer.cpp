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

inline double readNorm(const QJsonObject& obj, const char* nxKey, const char* xKey)
{
    if (obj.contains(nxKey)) return clamp01(obj.value(nxKey).toDouble());
    return clamp01(obj.value(xKey).toDouble());
}

inline double readNormY(const QJsonObject& obj, const char* nyKey, const char* yKey)
{
    if (obj.contains(nyKey)) return clamp01(obj.value(nyKey).toDouble());
    return clamp01(obj.value(yKey).toDouble());
}

#ifdef Q_OS_WIN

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
    in.mi.mouseData = static_cast<DWORD>(static_cast<long>(delta));
    SendInput(1, &in, sizeof(INPUT));
}

void injectKey(int vk, bool up)
{
    INPUT in = {};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = static_cast<WORD>(vk & 0xFFFF);
    in.ki.wScan = 0;
    in.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
    SendInput(1, &in, sizeof(INPUT));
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
    QFileInfo info(candidate);
    if (!info.exists()) return candidate;

    const QString base = info.completeBaseName();
    const QString suffix = info.suffix();
    for (int i = 1; i < 10000; ++i) {
        QString n = suffix.isEmpty()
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
    if (m_running) return true;

    if (!m_server) {
        m_server = new QTcpServer(this);
    }

    if (!m_server->listen(QHostAddress::Any, PORT)) {
        emit logMessage(QStringLiteral("[Input] listen fail: %1").arg(m_server->errorString()));
        return false;
    }

    if (!m_server->isListening()) {
        return false;
    }

    connect(m_server, &QTcpServer::newConnection,
            this, &InputServer::onNewConnection, Qt::QueuedConnection);

    m_running = true;
    emit logMessage(QStringLiteral("[Input] listening on port %1").arg(PORT));
    return true;
}

void InputServer::stop()
{
    if (m_server) {
        m_server->close();
    }

    const auto sockets = m_clients.keys();
    for (QTcpSocket* s : sockets) {
        if (s) {
            s->disconnect(this);
            s->abort();
            s->deleteLater();
        }
    }
    m_clients.clear();
    m_running = false;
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
            emit logMessage(QStringLiteral("[Input] client limit reached, refused %1")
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

        emit clientConnected(st.name);
        emit logMessage(QStringLiteral("[Input] client connected: %1").arg(st.name));
    }
}

void InputServer::onSocketDisconnected()
{
    QTcpSocket* socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) return;

    auto it = m_clients.find(socket);
    const QString name = (it != m_clients.end()) ? it->name : socket->peerAddress().toString();

    m_clients.remove(socket);
    socket->deleteLater();

    emit clientDisconnected(name);
    emit logMessage(QStringLiteral("[Input] client disconnected: %1").arg(name));
}

void InputServer::onReadyRead()
{
    QTcpSocket* socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) return;

    auto it = m_clients.find(socket);
    if (it == m_clients.end()) return;

    const QByteArray incoming = socket->readAll();
    if (incoming.isEmpty()) return;

    it->buffer.append(incoming);
    drainBuffer(socket);
}

void InputServer::drainBuffer(QTcpSocket* socket)
{
    auto it = m_clients.find(socket);
    if (it == m_clients.end()) return;

    ClientState& st = it.value();

    for (;;) {
        bool handled = false;

        if (st.buffer.size() >= 4) {
            const quint32 len =
                (static_cast<quint32>(static_cast<quint8>(st.buffer.at(0))) << 24) |
                (static_cast<quint32>(static_cast<quint8>(st.buffer.at(1))) << 16) |
                (static_cast<quint32>(static_cast<quint8>(st.buffer.at(2))) << 8) |
                (static_cast<quint32>(static_cast<quint8>(st.buffer.at(3))));

            if (len > 0 && len <= static_cast<quint32>(MAX_PACKET)) {
                const int need = 4 + static_cast<int>(len);
                if (st.buffer.size() < need) {
                    break;
                }

                const QByteArray payload = st.buffer.mid(4, static_cast<int>(len));
                st.buffer.remove(0, need);

                QJsonParseError err{};
                const QJsonDocument doc = QJsonDocument::fromJson(payload, &err);
                if (err.error == QJsonParseError::NoError && doc.isObject()) {
                    dispatch(socket, doc.object());
                } else {
                    emit logMessage(QStringLiteral("[Input] bad json: %1")
                                        .arg(err.errorString()));
                }
                handled = true;
                if (st.buffer.isEmpty()) break;
                continue;
            }
        }

        const int nl = st.buffer.indexOf('\n');
        if (nl < 0) {
            if (st.buffer.size() > MAX_PACKET) {
                st.buffer.clear();
                emit logMessage(QStringLiteral("[Input] buffer overflow, cleared"));
            }
            break;
        }

        const QByteArray line = st.buffer.left(nl);
        st.buffer.remove(0, nl + 1);

        if (!line.trimmed().isEmpty()) {
            QJsonParseError err{};
            const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
            if (err.error == QJsonParseError::NoError && doc.isObject()) {
                dispatch(socket, doc.object());
            }
        }
        handled = true;
        if (st.buffer.isEmpty()) break;
    }

    (void)handled;
}

void InputServer::sendJson(QTcpSocket* socket, const QJsonObject& obj)
{
    if (!socket || socket->state() != QAbstractSocket::ConnectedState) return;
    socket->write(frameEncode(obj));
}

void InputServer::dispatch(QTcpSocket* socket, const QJsonObject& obj)
{
    static int s_eventCount = 0;

    const QString type = obj.value(QStringLiteral("type")).toString();
    if (type.isEmpty()) return;

    if (type != QLatin1String("hello")) {
        ++s_eventCount;
        if ((s_eventCount % 100) == 0) {
            emit logMessage(QStringLiteral("[Input] events processed: %1").arg(s_eventCount));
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
    }
}

void InputServer::handleHello(QTcpSocket* socket, const QJsonObject& obj)
{
    auto it = m_clients.find(socket);
    if (it != m_clients.end()) {
        const QString name = obj.value(QStringLiteral("name")).toString();
        if (!name.isEmpty()) {
            it->name = name;
        }
    }

    QJsonObject reply;
    reply.insert(QStringLiteral("type"), QStringLiteral("hello_ok"));
    reply.insert(QStringLiteral("server"), QStringLiteral("RemoteControl"));
    reply.insert(QStringLiteral("version"), QStringLiteral("0.8"));
    reply.insert(QStringLiteral("max_clients"), MAX_CLIENTS);
    sendJson(socket, reply);
}

void InputServer::handleMouseMove(const QJsonObject& obj)
{
#ifdef Q_OS_WIN
    const double nx = readNorm(obj, "nx", "x");
    const double ny = readNormY(obj, "ny", "y");
    injectMouseMove(nx, ny);
#else
    Q_UNUSED(obj);
#endif
}

void InputServer::handleMouseDown(const QJsonObject& obj)
{
#ifdef Q_OS_WIN
    const double nx = readNorm(obj, "nx", "x");
    const double ny = readNormY(obj, "ny", "y");
    const int button = obj.value(QStringLiteral("button")).toInt(0);
    injectMouseButton(nx, ny, button, true);
#else
    Q_UNUSED(obj);
#endif
}

void InputServer::handleMouseUp(const QJsonObject& obj)
{
#ifdef Q_OS_WIN
    const double nx = readNorm(obj, "nx", "x");
    const double ny = readNormY(obj, "ny", "y");
    const int button = obj.value(QStringLiteral("button")).toInt(0);
    injectMouseButton(nx, ny, button, false);
#else
    Q_UNUSED(obj);
#endif
}

void InputServer::handleMouseWheel(const QJsonObject& obj)
{
#ifdef Q_OS_WIN
    const double nx = readNorm(obj, "nx", "x");
    const double ny = readNormY(obj, "ny", "y");
    const int delta = obj.value(QStringLiteral("delta")).toInt(0);
    if (delta != 0) {
        injectMouseWheel(nx, ny, delta);
    }
#else
    Q_UNUSED(obj);
#endif
}

void InputServer::handleKeyDown(const QJsonObject& obj)
{
#ifdef Q_OS_WIN
    const int vk = obj.value(QStringLiteral("vk")).toInt(0);
    if (vk <= 0) return;

    auto it = m_clients.find(obj.value(QStringLiteral("_sock")).toString().isEmpty()
                                 ? QTcpSocket*{}
                                 : QTcpSocket*{});
    (void)it;

    injectKey(vk, false);
#else
    Q_UNUSED(obj);
#endif
}

void InputServer::handleKeyUp(const QJsonObject& obj)
{
#ifdef Q_OS_WIN
    const int vk = obj.value(QStringLiteral("vk")).toInt(0);
    if (vk <= 0) return;
    injectKey(vk, true);
#else
    Q_UNUSED(obj);
#endif
}

void InputServer::handleFileDrop(const QJsonObject& obj)
{
    const QString name = sanitizeFileName(obj.value(QStringLiteral("name")).toString());
    const QString b64 = obj.value(QStringLiteral("data")).toString();

    if (name.isEmpty() || b64.isEmpty()) {
        emit logMessage(QStringLiteral("[Input] file_drop ignored (empty)"));
        return;
    }

    const QByteArray data = QByteArray::fromBase64(b64.toLatin1());
    if (data.isEmpty()) {
        emit logMessage(QStringLiteral("[Input] file_drop ignored (decode fail)"));
        return;
    }

    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)
        + QStringLiteral("/RemoteControl");

    QDir().mkpath(dir);

    const QString path = uniquePath(dir, name);
    QFile out(path);
    if (!out.open(QIODevice::WriteOnly)) {
        emit logMessage(QStringLiteral("[Input] file_drop write fail: %1").arg(path));
        return;
    }
    out.write(data);
    out.close();

    emit logMessage(QStringLiteral("[Input] file saved: %1 (%2 bytes)")
                        .arg(path)
                        .arg(data.size()));
}
