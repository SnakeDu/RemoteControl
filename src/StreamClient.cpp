#include "StreamClient.h"
#include "H264StreamClient.h"

#include <QDebug>
#include <QImage>
#include <QtEndian>
#include <cstring>

StreamClient::StreamClient(QObject* parent)
    : QObject(parent)
{
    // ---- JPEG socket（原本）----
    m_socket = new QTcpSocket(this);
    connect(m_socket, &QTcpSocket::connected,
            this, &StreamClient::onConnected);
    connect(m_socket, &QTcpSocket::disconnected,
            this, &StreamClient::onDisconnected);
    connect(m_socket, &QTcpSocket::readyRead,
            this, &StreamClient::onReadyRead);
    connect(m_socket, QOverload<QTcpSocket::SocketError>::of(&QTcpSocket::errorOccurred),
            this, &StreamClient::onError);

    // ---- H.264 探测计时器 ----
    m_h264ProbeTimer = new QTimer(this);
    m_h264ProbeTimer->setSingleShot(true);
    m_h264ProbeTimer->setInterval(1500);
    connect(m_h264ProbeTimer, &QTimer::timeout, this, [this]() {
        if (m_h264Probing && !m_h264Active) {
            giveUpOnH264();
        }
    });
}

StreamClient::~StreamClient()
{
    disconnectFromHost();
}

// ---------------------------------------------------------------------------
void StreamClient::connectToHost(const QString& ip)
{
    if (ip.isEmpty()) return;
    m_host = ip;

    // 清掉旧状态
    stopH264();
    if (m_h264ProbeTimer) m_h264ProbeTimer->stop();

    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->abort();
    }
    m_buffer.clear();
    m_jpegEnabled = false;

    // 这台已知没有 H.264 -> 直接走 JPEG，不用再等 1.5 秒
    if (m_h264Unavailable) {
        startJpeg();
        return;
    }

    // ---- 先试 H.264 ----
    m_h264Probing = true;

    if (!m_h264) {
        m_h264 = new H264StreamClient(this);
        connect(m_h264, &H264StreamClient::connected,
                this, &StreamClient::onH264Connected);
        connect(m_h264, &H264StreamClient::disconnected,
                this, &StreamClient::onH264Disconnected);
        connect(m_h264, &H264StreamClient::frameReady,
                this, &StreamClient::onH264Frame);
        connect(m_h264, &H264StreamClient::bytesReceived,
                this, &StreamClient::onH264Bytes);
        connect(m_h264, &H264StreamClient::connectionFailed,
                this, &StreamClient::onH264Failed);
    }

    m_h264->connectToHost(ip, H264_PORT);

    m_h264ProbeTimer->start();
}

void StreamClient::startJpeg()
{
    m_jpegEnabled = true;
    m_buffer.clear();
    m_socket->connectToHost(m_host, PORT);
}

void StreamClient::stopH264()
{
    if (m_h264) {
        // disconnectFromHost() 会一并停掉它自己的自动重连
        m_h264->disconnectFromHost();
    }
    m_h264Active  = false;
    m_h264Probing = false;
}

void StreamClient::giveUpOnH264()
{
    if (!m_h264Probing) return;

    m_h264Probing     = false;
    m_h264Unavailable = true;

    if (m_h264ProbeTimer) m_h264ProbeTimer->stop();
    stopH264();

    startJpeg();
}

void StreamClient::disconnectFromHost()
{
    if (m_h264ProbeTimer) m_h264ProbeTimer->stop();
    stopH264();

    m_jpegEnabled = false;
    m_buffer.clear();

    if (m_socket && m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->disconnectFromHost();
    }
}

// ---------------------------------------------------------------------------
int StreamClient::fps() const
{
    return m_fps;
}

void StreamClient::setFps(int fps)
{
    m_fps = fps <= 0 ? 30 : fps;
}

int StreamClient::quality() const
{
    return m_quality;
}

void StreamClient::setQuality(int quality)
{
    if (quality < 1) quality = 1;
    if (quality > 100) quality = 100;
    m_quality = quality;
}

// ---------------------------------------------------------------------------
// H.264 路径
// ---------------------------------------------------------------------------
void StreamClient::onH264Connected()
{
    m_h264Active  = true;
    m_h264Probing = false;

    if (m_h264ProbeTimer) m_h264ProbeTimer->stop();

    emit connected();
}

void StreamClient::onH264Disconnected()
{
    // 探测阶段的断线交给 onH264Failed / probe timer 处理
    if (!m_h264Active) return;
    emit disconnected();
}

void StreamClient::onH264Frame(const QImage& image)
{
    emit frameReceived(image);
}

void StreamClient::onH264Bytes(qint64 bytes)
{
    emit frameBytesReceived(bytes);
}

void StreamClient::onH264Failed(const QString& message)
{
    // 还在探测 -> 代表对方没有 H.264，改用 JPEG
    if (m_h264Probing && !m_h264Active) {
        giveUpOnH264();
        return;
    }

    // 已经在 H.264 模式 -> 交给 H264StreamClient 自动重连
    emit errorOccurred(message);
}

// ---------------------------------------------------------------------------
// JPEG 路径（原本逻辑，只多一个 m_jpegEnabled 闸门）
// ---------------------------------------------------------------------------
void StreamClient::onConnected()
{
    if (!m_jpegEnabled) return;
    emit connected();
}

void StreamClient::onDisconnected()
{
    if (!m_jpegEnabled) return;
    m_jpegEnabled = false;
    emit disconnected();
}

void StreamClient::onReadyRead()
{
    if (!m_jpegEnabled) return;

    m_buffer.append(m_socket->readAll());

    while (m_buffer.size() >= 4) {
        quint32 len = 0;
        std::memcpy(&len, m_buffer.constData(), sizeof(len));
        len = qFromBigEndian(len);

        // 防呆：封包长度不合理就放弃这条连线
        // （原本没有这个检查，len 极大时会整数溢位）
        if (len == 0 || len > 8u * 1024u * 1024u) {
            m_buffer.clear();
            m_socket->abort();
            return;
        }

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

void StreamClient::onError(QTcpSocket::SocketError error)
{
    Q_UNUSED(error)
    if (!m_jpegEnabled) return;
    emit errorOccurred(m_socket->errorString());
}
