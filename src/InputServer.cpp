#include "InputServer.h"

#include <windows.h>
#include <QAbstractSocket>
#include <QDebug>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QStandardPaths>
#include <QtEndian>
#include <cstring>

InputServer::InputServer(QObject* parent)
    : QObject(parent) {
    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection,
            this, &InputServer::onNewConnection);
}

InputServer::~InputServer() {
    stop();
}

void InputServer::start() {
    if (m_server->isListening()) return;
    if (!m_server->listen(QHostAddress::AnyIPv4, PORT)) {
        qWarning() << "InputServer listen failed" << PORT;
    }
}

void InputServer::stop() {
    disconnectClients();
    if (m_server && m_server->isListening()) {
        m_server->close();
    }
}

void InputServer::disconnectClients() {
    for (QTcpSocket* client : m_clients) {
        if (client) {
            client->disconnectFromHost();
            client->deleteLater();
        }
    }
    m_clients.clear();
    m_buffers.clear();
    m_controllerName.clear();
}

int InputServer::clientCount() const {
    return m_clients.size();
}

QString InputServer::controllerName() const {
    return m_controllerName;
}

void InputServer::onNewConnection() {
    while (m_server->hasPendingConnections()) {
        QTcpSocket* client = m_server->nextPendingConnection();
        if (!client) continue;
        m_clients.append(client);
        connect(client, &QTcpSocket::disconnected,
                this, &InputServer::onClientDisconnected);
        connect(client, &QTcpSocket::readyRead,
                this, &InputServer::onReadyRead);
    }
}

void InputServer::onClientDisconnected() {
    auto* client = qobject_cast<QTcpSocket*>(sender());
    if (client) {
        m_clients.removeAll(client);
        m_buffers.remove(client);
        client->deleteLater();
    }
    if (m_clients.isEmpty()) {
        m_controllerName.clear();
    }
    emit clientDisconnected();
}

void InputServer::onReadyRead() {
    auto* client = qobject_cast<QTcpSocket*>(sender());
    if (!client) return;

    QByteArray& buffer = m_buffers[client];
    buffer.append(client->readAll());

    while (buffer.size() >= 4) {
        quint32 len = 0;
        std::memcpy(&len, buffer.constData(), sizeof(len));
        len = qFromBigEndian(len);
        if (buffer.size() < static_cast<int>(4 + len)) break;

        buffer.remove(0, 4);
        const QByteArray payload = buffer.left(static_cast<int>(len));
        buffer.remove(0, static_cast<int>(len));

        handlePacket(payload);
    }
}

void InputServer::handlePacket(const QByteArray& payload) {
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &err);
    if (err.error != QJsonParseError::NoError) return;

    const QJsonObject obj = doc.object();
    const QString type = obj["type"].toString();

    if (type == "hello") {
        m_controllerName = obj["name"].toString();
        emit clientConnected(m_controllerName);
        return;
    }
    if (type == "mouse_move") {
        injectMouse("move", obj["nx"].toDouble(), obj["ny"].toDouble(), 0, 0);
    } else if (type == "mouse_down") {
        injectMouse("down", obj["nx"].toDouble(), obj["ny"].toDouble(),
                    obj["button"].toInt(0), 0);
    } else if (type == "mouse_up") {
        injectMouse("up", obj["nx"].toDouble(), obj["ny"].toDouble(),
                    obj["button"].toInt(0), 0);
    } else if (type == "mouse_wheel") {
        injectMouse("wheel", obj["nx"].toDouble(), obj["ny"].toDouble(),
                    0, obj["delta"].toInt(0));
    } else if (type == "key_down") {
        injectKey(static_cast<quint32>(obj["vk"].toInt()), true);
    } else if (type == "key_up") {
        injectKey(static_cast<quint32>(obj["vk"].toInt()), false);
    } else if (type == "file_drop") {
        const QString name = obj["name"].toString();
        const QByteArray data = QByteArray::fromBase64(
            obj["data"].toString().toUtf8());
        handleFileDrop(name, data);
    }
}

void InputServer::injectMouse(const QString& type, double nx, double ny,
                              int button, int wheelDelta) {
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = MOUSEEVENTF_ABSOLUTE;

    input.mi.dx = static_cast<DWORD>(nx * 65535.0);
    input.mi.dy = static_cast<DWORD>(ny * 65535.0);

    if (type == "move") {
        input.mi.dwFlags |= MOUSEEVENTF_MOVE;
    } else if (type == "down") {
        if (button == 0) input.mi.dwFlags |= MOUSEEVENTF_LEFTDOWN;
        else if (button == 1) input.mi.dwFlags |= MOUSEEVENTF_RIGHTDOWN;
        else if (button == 2) input.mi.dwFlags |= MOUSEEVENTF_MIDDLEDOWN;
    } else if (type == "up") {
        if (button == 0) input.mi.dwFlags |= MOUSEEVENTF_LEFTUP;
        else if (button == 1) input.mi.dwFlags |= MOUSEEVENTF_RIGHTUP;
        else if (button == 2) input.mi.dwFlags |= MOUSEEVENTF_MIDDLEUP;
    } else if (type == "wheel") {
        input.mi.dwFlags |= MOUSEEVENTF_WHEEL;
        input.mi.mouseData = static_cast<DWORD>(wheelDelta);
    }

    SendInput(1, &input, sizeof(INPUT));
}

void InputServer::injectKey(quint32 vk, bool down) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = static_cast<WORD>(vk);
    input.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &input, sizeof(INPUT));
}

void InputServer::handleFileDrop(const QString& fileName, const QByteArray& data) {
    if (fileName.isEmpty() || data.isEmpty()) return;

    QString baseName = QFileInfo(fileName).fileName();
    if (baseName.isEmpty()) baseName = "drop.bin";

    QString dir = QStandardPaths::writableLocation(
        QStandardPaths::DownloadLocation);
    if (dir.isEmpty()) dir = QDir::homePath();

    QFile file(QDir(dir).filePath(baseName));
    if (file.open(QIODevice::WriteOnly)) {
        file.write(data);
        file.close();
    }
}
