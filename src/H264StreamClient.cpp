#include "H264StreamClient.h"

#include <QAbstractSocket>
#include <QDebug>
#include <cstring>
#include <QtEndian>

#if RC_WITH_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/error.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}
#endif

// 单一封包上限，超过视为同步跑掉
static constexpr qint64 kMaxPacket = 8 * 1024 * 1024;

// ---------------------------------------------------------------------------
H264StreamClient::H264StreamClient(QObject* parent)
    : QObject(parent)
{
    m_socket = new QTcpSocket(this);
    connect(m_socket, &QTcpSocket::connected,
            this, &H264StreamClient::onSocketConnected);
    connect(m_socket, &QTcpSocket::disconnected,
            this, &H264StreamClient::onSocketDisconnected);
    connect(m_socket, &QTcpSocket::readyRead,
            this, &H264StreamClient::onReadyRead);
    connect(m_socket, &QAbstractSocket::errorOccurred,
            this, [this](QAbstractSocket::SocketError) {
                handleError(m_socket->errorString());
            });

    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    m_reconnectTimer->setInterval(2000);
    connect(m_reconnectTimer, &QTimer::timeout,
            this, &H264StreamClient::onReconnectTimeout);
}

H264StreamClient::~H264StreamClient()
{
    m_wantConnection = false;
    if (m_reconnectTimer) m_reconnectTimer->stop();
    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->abort();
    }
    resetDecoder();
}

// ---------------------------------------------------------------------------
void H264StreamClient::connectToHost(const QString& host, quint16 port)
{
    m_host = host;
    m_port = port;
    m_wantConnection = true;

    if (m_reconnectTimer) m_reconnectTimer->stop();

    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->abort();
    }

    m_buffer.clear();
    resetDecoder();

    m_socket->connectToHost(host, port);
}

void H264StreamClient::disconnectFromHost()
{
    m_wantConnection = false;
    if (m_reconnectTimer) m_reconnectTimer->stop();

    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->disconnectFromHost();
    }

    m_buffer.clear();
    resetDecoder();
}

bool H264StreamClient::isConnected() const
{
    return m_socket && m_socket->state() == QAbstractSocket::ConnectedState;
}

// ---------------------------------------------------------------------------
void H264StreamClient::scheduleReconnect()
{
    if (!m_wantConnection) return;
    if (!m_reconnectTimer) return;
    if (!m_reconnectTimer->isActive()) {
        m_reconnectTimer->start();
    }
}

void H264StreamClient::handleError(const QString& message)
{
    emit connectionFailed(message);
    scheduleReconnect();
}

// ---------------------------------------------------------------------------
void H264StreamClient::onSocketConnected()
{
    m_socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    m_buffer.clear();
    resetDecoder();
    emit connected();
}

void H264StreamClient::onSocketDisconnected()
{
    m_buffer.clear();
    resetDecoder();
    emit disconnected();
    scheduleReconnect();
}

void H264StreamClient::onReconnectTimeout()
{
    if (!m_wantConnection) return;
    if (m_socket->state() != QAbstractSocket::UnconnectedState) return;

    m_buffer.clear();
    resetDecoder();
    m_socket->connectToHost(m_host, m_port);
}

// ---------------------------------------------------------------------------
// 网络：4 bytes big-endian 长度 + H.264 payload
// ---------------------------------------------------------------------------
void H264StreamClient::onReadyRead()
{
    m_buffer.append(m_socket->readAll());

    while (m_buffer.size() >= 4) {
        quint32 len = 0;
        std::memcpy(&len, m_buffer.constData(), 4);
        len = qFromBigEndian(len);

        if (len == 0 || qint64(len) > kMaxPacket) {
            // 同步跑掉，丢弃这条连线等重连
            handleError(QStringLiteral("bad packet length %1").arg(len));
            m_buffer.clear();
            m_socket->abort();
            return;
        }

        if (m_buffer.size() < qint64(4) + qint64(len)) {
            break;   // 还没收完，等下一次 readyRead
        }

        const QByteArray payload = m_buffer.mid(4, int(len));
        m_buffer.remove(0, 4 + int(len));

        emit bytesReceived(qint64(payload.size()));

        feedPacket(payload);
    }
}

// ---------------------------------------------------------------------------
void H264StreamClient::feedPacket(const QByteArray& data)
{
    if (data.isEmpty()) return;
    if (!ensureDecoder()) return;

#if RC_WITH_FFMPEG
    AVPacket* pkt = av_packet_alloc();
    if (!pkt) return;

    if (av_new_packet(pkt, int(data.size())) < 0) {
        av_packet_free(&pkt);
        handleError(QStringLiteral("av_new_packet() failed"));
        return;
    }
    std::memcpy(pkt->data, data.constData(), size_t(data.size()));

    const int ret = avcodec_send_packet(m_decCtx, pkt);
    av_packet_free(&pkt);

    if (ret < 0 && ret != AVERROR(EAGAIN)) {
        char errbuf[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_make_error_string(errbuf, sizeof(errbuf), ret);
        handleError(QString::fromLatin1(errbuf));
        return;
    }

    drainDecoder();
#endif
}

// ---------------------------------------------------------------------------
void H264StreamClient::drainDecoder()
{
#if RC_WITH_FFMPEG
    if (!m_decCtx || !m_decFrame) return;

    while (avcodec_receive_frame(m_decCtx, m_decFrame) == 0) {
        const int w = m_decFrame->width;
        const int h = m_decFrame->height;

        if (w <= 0 || h <= 0) {
            av_frame_unref(m_decFrame);
            continue;
        }

        const int srcFmt = static_cast<int>(m_decFrame->format);
        if (!ensureSwscale(w, h, srcFmt)) {
            av_frame_unref(m_decFrame);
            return;
        }

        // QImage::Format_ARGB32 在小 endian 内存里是 B,G,R,A
        // 对应 FFmpeg 的 AV_PIX_FMT_BGRA
        QImage img(m_width, m_height, QImage::Format_ARGB32);

        uint8_t* dstData[4]     = { img.bits(), nullptr, nullptr, nullptr };
        int      dstLinesize[4] = { int(img.bytesPerLine()), 0, 0, 0 };

        sws_scale(m_sws,
                  m_decFrame->data, m_decFrame->linesize,
                  0, h,
                  dstData, dstLinesize);

        av_frame_unref(m_decFrame);

        emit frameReady(img);
    }
#endif
}

// ---------------------------------------------------------------------------
bool H264StreamClient::ensureDecoder()
{
    if (m_decCtx) return true;

#if RC_WITH_FFMPEG
    const AVCodec* dec = avcodec_find_decoder(AV_CODEC_ID_H264);
    if (!dec) {
        handleError(QStringLiteral("H.264 decoder not available in this FFmpeg"));
        return false;
    }

    m_decCtx = avcodec_alloc_context3(dec);
    if (!m_decCtx) {
        handleError(QStringLiteral("avcodec_alloc_context3() failed"));
        return false;
    }

    if (avcodec_open2(m_decCtx, dec, nullptr) < 0) {
        handleError(QStringLiteral("avcodec_open2(decoder) failed"));
        avcodec_free_context(&m_decCtx);
        return false;
    }

    m_decFrame = av_frame_alloc();
    if (!m_decFrame) {
        handleError(QStringLiteral("av_frame_alloc() failed"));
        avcodec_free_context(&m_decCtx);
        return false;
    }

    return true;
#else
    handleError(QStringLiteral("FFmpeg not linked (RC_WITH_FFMPEG=0)"));
    return false;
#endif
}

bool H264StreamClient::ensureSwscale(int w, int h, int srcFmt)
{
    if (m_sws && m_width == w && m_height == h && m_srcFmt == srcFmt) {
        return true;
    }

    if (m_sws) {
        sws_freeContext(m_sws);
        m_sws = nullptr;
    }

    m_sws = sws_getContext(w, h, static_cast<AVPixelFormat>(srcFmt),
                           w, h, AV_PIX_FMT_BGRA,
                           SWS_BILINEAR, nullptr, nullptr, nullptr);

    if (!m_sws) {
        handleError(QStringLiteral("sws_getContext() failed (%1x%2)").arg(w).arg(h));
        return false;
    }

    m_width  = w;
    m_height = h;
    m_srcFmt = srcFmt;
    return true;
}

void H264StreamClient::resetDecoder()
{
#if RC_WITH_FFMPEG
    if (m_sws) {
        sws_freeContext(m_sws);
        m_sws = nullptr;
    }
    if (m_decFrame) {
        av_frame_free(&m_decFrame);
    }
    if (m_decCtx) {
        avcodec_free_context(&m_decCtx);
    }
#endif
    m_width  = 0;
    m_height = 0;
    m_srcFmt = -1;
}
