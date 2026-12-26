#include "StreamServer.h"

#include <QGuiApplication>
#include <QScreen>
#include <QPixmap>
#include <QImage>
#include <QBuffer>
#include <QAbstractSocket>
#include <QDebug>
#include <QtEndian>
#include <cstring>

StreamServer::StreamServer(QObject* parent)
    : QObject(parent) {
    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection,
            this, &StreamServer::onNewConnection);

    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout,
            this, &StreamServer::captureAndSend);
}

StreamServer::~StreamServer() {
    stop();
}

void StreamServer::start() {
    if (m_server->isListening()) return;

    if (!m_server->listen(QHostAddress::AnyIPv4, PORT)) {
        qWarning() << "StreamServer listen failed" << PORT;
        return;
    }

    if (!m_timer->isActive()) {
        m_timer->setInterval(1000 / m_fps);
        m_timer->start();
    }
}

void StreamServer::stop() {
    if (m_timer) m_timer->stop();
    for (QTcpSocket* client : m_clients) {
        if (client) {
            client->disconnectFromHost();
            client->deleteLater();
        }
    }
    m_clients.clear();
    if (m_server && m_server->isListening()) {
        m_server->close();
    }
}

void StreamServer::setFps(int fps) {
    m_fps = fps <= 0 ? 30 : fps;
    if (m_timer) {
        m_timer->setInterval(1000 / m_fps);
        if (!m_timer->isActive()) m_timer->start();
    }
}

void StreamServer::setQuality(int quality) {
    if (quality < 1) quality = 1;
    if (quality > 100) quality = 100;
    m_quality = quality;
}

int StreamServer::clientCount() const {
    return m_clients.size();
}

void StreamServer::onNewConnection() {
    while (m_server->hasPendingConnections()) {
        QTcpSocket* client = m_server->nextPendingConnection();
        if (!client) continue;
        m_clients.append(client);
        connect(client, &QTcpSocket::disconnected,
                this, &StreamServer::onClientDisconnected);
        emit clientConnected();
    }
}

void StreamServer::onClientDisconnected() {
    auto* client = qobject_cast<QTcpSocket*>(sender());
    if (client) {
        m_clients.removeAll(client);
        client->deleteLater();
    }
    emit clientDisconnected();
}

void StreamServer::captureAndSend() {
    if (m_clients.isEmpty()) return;

    QScreen* screen = QGuiApplication::primaryScreen();
    if (!screen) return;

    QPixmap pix = screen->grabWindow(0);
    if (pix.isNull()) return;

    QImage image = pix.toImage();
    if (image.width() > 1280 || image.height() > 720) {
        image = image.scaled(1280, 720, Qt::KeepAspectRatio,
                             Qt::SmoothTransformation);
    }

    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "JPEG", m_quality)) {
        buffer.close();
        return;
    }
    const QByteArray jpeg = buffer.data();
    buffer.close();

    if (jpeg.isEmpty()) return;

    const quint32 len = static_cast<quint32>(jpeg.size());
    const quint32 lenBE = qToBigEndian(len);

    QByteArray packet;
    packet.resize(4);
    std::memcpy(packet.data(), &lenBE, sizeof(lenBE));
    packet.append(jpeg);

    for (QTcpSocket* client : m_clients) {
        if (client && client->state() == QAbstractSocket::ConnectedState) {
            client->write(packet);
        }
    }
}
