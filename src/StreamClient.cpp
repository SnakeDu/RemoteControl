#include "StreamClient.h"

#include <QDebug>
#include <QImage>
#include <QtEndian>
#include <cstring>

StreamClient::StreamClient(QObject* parent)
    : QObject(parent) {
    m_socket = new QTcpSocket(this);
    connect(m_socket, &QTcpSocket::connected,
            this, &StreamClient::onConnected);
    connect(m_socket, &QTcpSocket::disconnected,
            this, &StreamClient::onDisconnected);
    connect(m_socket, &QTcpSocket::readyRead,
            this, &StreamClient::onReadyRead);
    connect(m_socket, QOverload<QTcpSocket::SocketError>::of(&QTcpSocket::errorOccurred),
            this, &StreamClient::onError);

    m_timer = new QTimer(this);
}

StreamClient::~StreamClient() {
    disconnectFromHost();
}

void StreamClient::connectToHost(const QString& ip) {
    if (ip.isEmpty()) return;
    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->disconnectFromHost();
    }
    m_buffer.clear();
    m_socket->connectToHost(ip, PORT);
}

void StreamClient::disconnectFromHost() {
    if (m_socket && m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->disconnectFromHost();
    }
}

int StreamClient::fps() const {
    return m_fps;
}

void StreamClient::setFps(int fps) {
    m_fps = fps <= 0 ? 30 : fps;
}

int StreamClient::quality() const {
    return m_quality;
}

void StreamClient::setQuality(int quality) {
    if (quality < 1) quality = 1;
    if (quality > 100) quality = 100;
    m_quality = quality;
}

void StreamClient::onConnected() {
    emit connected();
}

void StreamClient::onDisconnected() {
    emit disconnected();
}

void StreamClient::onReadyRead() {
    m_buffer.append(m_socket->readAll());

    while (m_buffer.size() >= 4) {
        quint32 len = 0;
        std::memcpy(&len, m_buffer.constData(), sizeof(len));
        len = qFromBigEndian(len);

        if (m_buffer.size() < static_cast<int>(4 + len)) {
            break;
        }

        m_buffer.remove(0, 4);
        const QByteArray jpeg = m_buffer.left(static_cast<int>(len));
        m_buffer.remove(0, static_cast<int>(len));

        emit frameBytesReceived(qint64(jpeg.size()));

        QImage image;
        if (image.loadFromData(jpeg, "JPEG")) {
            emit frameReceived(image);
        }
    }
}

void StreamClient::onError(QTcpSocket::SocketError error) {
    Q_UNUSED(error)
    emit errorOccurred(m_socket->errorString());
}
