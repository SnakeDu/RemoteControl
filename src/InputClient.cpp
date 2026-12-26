#include "InputClient.h"

#include <QJsonDocument>
#include <QDebug>
#include <QtEndian>
#include <cstring>

InputClient::InputClient(QObject* parent)
    : QObject(parent) {
    m_socket = new QTcpSocket(this);
    connect(m_socket, &QTcpSocket::connected,
            this, &InputClient::onConnected);
    connect(m_socket, &QTcpSocket::disconnected,
            this, &InputClient::onDisconnected);
    connect(m_socket, QOverload<QTcpSocket::SocketError>::of(&QTcpSocket::errorOccurred),
            this, &InputClient::onError);
}

InputClient::~InputClient() {
    disconnectFromHost();
}

void InputClient::connectToHost(const QString& ip, const QString& controllerName) {
    m_ip = ip;
    m_controllerName = controllerName;
    if (ip.isEmpty()) return;
    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->disconnectFromHost();
    }
    m_socket->connectToHost(ip, PORT);
}

void InputClient::disconnectFromHost() {
    if (m_socket && m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->disconnectFromHost();
    }
}

void InputClient::sendMouseMove(double nx, double ny) {
    QJsonObject obj;
    obj["type"] = "mouse_move";
    obj["nx"] = nx;
    obj["ny"] = ny;
    sendPacket(obj);
}

void InputClient::sendMouseDown(double nx, double ny, int button) {
    QJsonObject obj;
    obj["type"] = "mouse_down";
    obj["nx"] = nx;
    obj["ny"] = ny;
    obj["button"] = button;
    sendPacket(obj);
}

void InputClient::sendMouseUp(double nx, double ny, int button) {
    QJsonObject obj;
    obj["type"] = "mouse_up";
    obj["nx"] = nx;
    obj["ny"] = ny;
    obj["button"] = button;
    sendPacket(obj);
}

void InputClient::sendMouseWheel(double nx, double ny, int delta) {
    QJsonObject obj;
    obj["type"] = "mouse_wheel";
    obj["nx"] = nx;
    obj["ny"] = ny;
    obj["delta"] = delta;
    sendPacket(obj);
}

void InputClient::sendKeyDown(quint32 vk) {
    QJsonObject obj;
    obj["type"] = "key_down";
    obj["vk"] = static_cast<int>(vk);
    sendPacket(obj);
}

void InputClient::sendKeyUp(quint32 vk) {
    QJsonObject obj;
    obj["type"] = "key_up";
    obj["vk"] = static_cast<int>(vk);
    sendPacket(obj);
}

void InputClient::sendFileDrop(const QString& fileName, const QByteArray& data) {
    QJsonObject obj;
    obj["type"] = "file_drop";
    obj["name"] = fileName;
    obj["data"] = QString::fromUtf8(data.toBase64());
    sendPacket(obj);
}

bool InputClient::isConnected() const {
    return m_socket->state() == QAbstractSocket::ConnectedState;
}

void InputClient::onConnected() {
    sendHello();
    emit connected();
}

void InputClient::onDisconnected() {
    emit disconnected();
}

void InputClient::onError(QTcpSocket::SocketError error) {
    Q_UNUSED(error)
    emit errorOccurred(m_socket->errorString());
}

void InputClient::sendHello() {
    QJsonObject obj;
    obj["type"] = "hello";
    obj["name"] = m_controllerName;
    sendPacket(obj);
}

void InputClient::sendPacket(const QJsonObject& obj) {
    if (!isConnected()) return;
    const QByteArray data = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    const quint32 lenBE = qToBigEndian(static_cast<quint32>(data.size()));
    QByteArray packet;
    packet.resize(4);
    std::memcpy(packet.data(), &lenBE, sizeof(lenBE));
    packet.append(data);
    m_socket->write(packet);
}
