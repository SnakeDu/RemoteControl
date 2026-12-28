#include "H264StreamServer.h"
#include "H264Encoder.h"
#include "EncoderDetector.h"

#include <QAbstractSocket>
#include <QGuiApplication>
#include <QImage>
#include <QPixmap>
#include <QScreen>
#include <QtEndian>

// ---------------------------------------------------------------------------
// 封包格式：4 bytes big-endian 长度 + payload
// （跟 JPEG 路径完全一致，控制端解析器可共用）
// ---------------------------------------------------------------------------
static QByteArray makePacket(const QByteArray& payload)
{
    const quint32 lenBE = qToBigEndian<quint32>(quint32(payload.size()));

    QByteArray packet;
    packet.reserve(4 + payload.size());
    packet.append(reinterpret_cast<const char*>(&lenBE), 4);
    packet.append(payload);
    return packet;
}

// ---------------------------------------------------------------------------
// 目标解析度：原生解析度，长边上限 2560，且必须是偶数（yuv420p 要求）
// ---------------------------------------------------------------------------
static QSize computeTargetSize(const QSize& native)
{
    static constexpr int kMaxSide = 2560;

    QSize s = native;
    if (s.width() > kMaxSide || s.height() > kMaxSide) {
        s.scale(kMaxSide, kMaxSide, Qt::KeepAspectRatio);
    }

    int w = s.width()  & ~1;
    int h = s.height() & ~1;
    if (w < 2) w = 2;
    if (h < 2) h = 2;
    return QSize(w, h);
}

// ---------------------------------------------------------------------------
H264StreamServer::H264StreamServer(QObject* parent)
    : QObject(parent)
{
    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection,
            this, &H264StreamServer::onNewConnection);

    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout,
            this, &H264StreamServer::captureAndEncode);
}

H264StreamServer::~H264StreamServer()
{
    stop();
}

// ---------------------------------------------------------------------------
void H264StreamServer::start()
{
    if (m_listening) return;

    if (H264Encoder::bestEncoderName().isEmpty()) {
        emit errorOccurred(QStringLiteral("no usable H.264 encoder on this machine"));
        return;
    }

    if (!m_server->listen(QHostAddress::AnyIPv4, PORT)) {
        emit errorOccurred(QStringLiteral("listen failed on port %1: %2")
                               .arg(PORT)
                               .arg(m_server->errorString()));
        return;
    }
    m_listening = true;
    m_errorReported = false;

    m_encoder = new H264Encoder();

    // 先预设解析度，让启动日志立刻看得到用哪个编码器
    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        const QSize t = computeTargetSize(screen->size());
        m_encoder->configure(t.width(), t.height(), m_fps, m_quality);
    }

    if (!m_timer->isActive()) {
        m_timer->setInterval(1000 / m_fps);
        m_timer->start();
    }
}

void H264StreamServer::stop()
{
    if (m_timer) m_timer->stop();

    const QList<QTcpSocket*> snapshot = m_clients;
    for (QTcpSocket* c : snapshot) {
        if (c) {
            c->disconnectFromHost();
            c->deleteLater();
        }
    }
    m_clients.clear();

    if (m_server && m_server->isListening()) {
        m_server->close();
    }
    m_listening = false;

    if (m_encoder) {
        m_encoder->reset();
        delete m_encoder;
        m_encoder = nullptr;
    }

    m_lastKeyframe.clear();
    m_expectKeyframe = false;
    m_errorReported  = false;
}

// ---------------------------------------------------------------------------
void H264StreamServer::setFps(int fps)
{
    if (fps <= 0)   fps = 30;
    if (fps > 240)  fps = 240;
    m_fps = fps;

    if (m_timer) {
        m_timer->setInterval(1000 / m_fps);
        if (!m_timer->isActive()) m_timer->start();
    }
}

void H264StreamServer::setQuality(int quality)
{
    if (quality < 1)   quality = 1;
    if (quality > 100) quality = 100;
    m_quality = quality;
}

int  H264StreamServer::clientCount() const { return m_clients.size(); }
bool H264StreamServer::isListening() const { return m_listening; }

QString H264StreamServer::encoderName() const
{
    return m_encoder ? m_encoder->encoderName() : QString();
}

QString H264StreamServer::encoderLabel() const
{
    return m_encoder ? m_encoder->encoderLabel() : QString();
}

// ---------------------------------------------------------------------------
void H264StreamServer::onNewConnection()
{
    while (m_server->hasPendingConnections()) {
        QTcpSocket* client = m_server->nextPendingConnection();
        if (!client) continue;

        client->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        client->setSocketOption(QAbstractSocket::KeepAliveOption, 1);

        m_clients.append(client);
        connect(client, &QTcpSocket::disconnected,
                this, &H264StreamServer::onClientDisconnected);

        // 要求下一帧出 IDR
        if (m_encoder) m_encoder->requestKeyframe();
        m_expectKeyframe = true;

        // 马上把缓存的 IDR 丢给他，免得他黑画面等最多 1 秒
        sendCachedKeyframeTo(client);

        emit clientConnected();
    }
}

void H264StreamServer::onClientDisconnected()
{
    auto* client = qobject_cast<QTcpSocket*>(sender());
    if (client) {
        m_clients.removeAll(client);
        client->deleteLater();
    }
    emit clientDisconnected();
}

// ---------------------------------------------------------------------------
void H264StreamServer::sendCachedKeyframeTo(QTcpSocket* client)
{
    if (!client) return;
    if (m_lastKeyframe.isEmpty()) return;
    client->write(makePacket(m_lastKeyframe));
}

void H264StreamServer::sendToClients(const QByteArray& payload)
{
    if (payload.isEmpty()) return;

    const QByteArray packet = makePacket(payload);

    // 客户端跟不上就丢帧，避免 write buffer 无限成长
    static constexpr qint64 kMaxBacklog = 4 * 1024 * 1024;

    const QList<QTcpSocket*> snapshot = m_clients;
    for (QTcpSocket* c : snapshot) {
        if (!c || c->state() != QAbstractSocket::ConnectedState) continue;
        if (c->bytesToWrite() > kMaxBacklog) continue;
        c->write(packet);
    }
}

// ---------------------------------------------------------------------------
void H264StreamServer::captureAndEncode()
{
    if (m_clients.isEmpty()) return;

    QScreen* screen = QGuiApplication::primaryScreen();
    if (!screen) return;

    const QSize target = computeTargetSize(screen->size());
    if (target.isEmpty()) return;

    QPixmap pix = screen->grabWindow(0);
    if (pix.isNull()) return;

    QImage img = pix.toImage();
    if (img.isNull()) return;

    if (img.size() != target) {
        img = img.scaled(target, Qt::KeepAspectRatio, Qt::FastTransformation);
    }

    if (!m_encoder) return;

    // 解析度 / FPS / 画质有变 -> configure() 会自动重建，没变就秒回
    if (!m_encoder->configure(target.width(), target.height(), m_fps, m_quality)) {
        if (!m_errorReported) {
            m_errorReported = true;
            emit errorOccurred(QStringLiteral("encoder configure failed: %1")
                                   .arg(m_encoder->lastError()));
        }
        return;
    }

    QByteArray payload;
    payload.reserve(256 * 1024);

    if (!m_encoder->encodeFrame(img, &payload)) {
        if (!m_errorReported) {
            m_errorReported = true;
            emit errorOccurred(QStringLiteral("encode failed: %1")
                                   .arg(m_encoder->lastError()));
        }
        return;
    }

    // 空 payload = 编码器还在缓冲，正常现象
    if (payload.isEmpty()) return;

    if (m_expectKeyframe) {
        m_lastKeyframe   = payload;
        m_expectKeyframe = false;
    }

    m_errorReported = false;
    sendToClients(payload);
}
