#include "H264Encoder.h"
#include "EncoderDetector.h"

#include <QImage>
#include <QByteArray>
#include <QVector>

#if RC_WITH_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/error.h>
#include <libavutil/imgutils.h>
#include <libavutil/rational.h>
#include <libswscale/swscale.h>
}
#endif

// ---------------------------------------------------------------------------
// 选择编码器：NVENC > QSV > AMF > 软编
// ---------------------------------------------------------------------------
QString H264Encoder::bestEncoderName()
{
    EncoderDetector::initialize();

    const QVector<EncoderProbe> ps = EncoderDetector::probes();

    static const EncoderType order[] = {
        EncoderType::NVENC,
        EncoderType::QSV,
        EncoderType::AMF,
        EncoderType::Software
    };

    for (EncoderType t : order) {
        for (const EncoderProbe& p : ps) {
            if (p.type == t && p.usable) {
                return p.name;
            }
        }
    }
    return QString();
}

// ---------------------------------------------------------------------------
H264Encoder::H264Encoder() = default;

H264Encoder::~H264Encoder()
{
    reset();
}

void H264Encoder::reset()
{
#if RC_WITH_FFMPEG
    if (m_sws) {
        sws_freeContext(m_sws);
        m_sws = nullptr;
    }
    if (m_frame) {
        av_frame_free(&m_frame);
    }
    if (m_pkt) {
        av_packet_free(&m_pkt);
    }
    if (m_ctx) {
        avcodec_free_context(&m_ctx);
    }
#endif
    m_width   = 0;
    m_height  = 0;
    m_gopSize = 0;
    m_bitrate = 0;
    m_forceKeyframe = false;
}

bool H264Encoder::isConfigured() const
{
#if RC_WITH_FFMPEG
    return m_ctx != nullptr;
#else
    return false;
#endif
}

// ---------------------------------------------------------------------------
// 画质 1..100 -> 码率（依解析度自动缩放）
// ---------------------------------------------------------------------------
static qint64 computeBitrate(int w, int h, int fps, int quality)
{
    double bpp = 0.08;
    if (quality <= 33)      bpp = 0.04;
    else if (quality <= 66) bpp = 0.08;
    else                    bpp = 0.12;

    return qint64(w) * h * fps * bpp;
}

bool H264Encoder::configure(int width, int height, int fps, int quality)
{
    if (width <= 0 || height <= 0) {
        m_lastError = QStringLiteral("invalid size");
        return false;
    }

    // yuv420p 要求偶数尺寸
    width  &= ~1;
    height &= ~1;
    if (width <= 0 || height <= 0) {
        m_lastError = QStringLiteral("size too small");
        return false;
    }

    if (fps <= 0)     fps = 30;
    if (fps > 240)    fps = 240;
    if (quality < 1)  quality = 1;
    if (quality > 100) quality = 100;

    // 参数没变 -> 不用重建
    if (isConfigured()
        && m_width   == width
        && m_height  == height
        && m_fps     == fps
        && m_quality == quality) {
        return true;
    }

    reset();

    m_width   = width;
    m_height  = height;
    m_fps     = fps;
    m_quality = quality;
    m_gopSize = fps;                 // 1 秒一个 IDR
    m_bitrate = computeBitrate(width, height, fps, quality);

    if (!openContext()) {
        reset();
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
bool H264Encoder::openContext()
{
#if RC_WITH_FFMPEG
    const QString encName = bestEncoderName();
    if (encName.isEmpty()) {
        m_lastError = QStringLiteral("no usable H.264 encoder on this machine");
        return false;
    }

    const QByteArray nameUtf8 = encName.toUtf8();
    const AVCodec* codec = avcodec_find_encoder_by_name(nameUtf8.constData());
    if (!codec) {
        m_lastError = encName + QStringLiteral(" not found in this FFmpeg build");
        return false;
    }

    m_ctx = avcodec_alloc_context3(codec);
    if (!m_ctx) {
        m_lastError = QStringLiteral("avcodec_alloc_context3() failed");
        return false;
    }

    m_ctx->codec_type   = AVMEDIA_TYPE_VIDEO;
    m_ctx->width        = m_width;
    m_ctx->height       = m_height;
    m_ctx->pix_fmt      = AV_PIX_FMT_YUV420P;
    m_ctx->time_base    = AVRational{1, m_fps};
    m_ctx->framerate    = AVRational{m_fps, 1};
    m_ctx->gop_size     = m_gopSize;
    m_ctx->max_b_frames = 0;
    m_ctx->bit_rate     = m_bitrate;
    m_ctx->flags       |= AV_CODEC_FLAG_LOW_DELAY;

    int ret = avcodec_open2(m_ctx, codec, nullptr);
    if (ret != 0) {
        char errbuf[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_make_error_string(errbuf, sizeof(errbuf), ret);
        m_lastError = QString::fromLatin1(errbuf);
        return false;
    }

    m_encoderName  = encName;
    m_encoderLabel = encName;
    {
        const QVector<EncoderProbe> ps = EncoderDetector::probes();
        for (const EncoderProbe& p : ps) {
            if (p.usable && p.name == encName) {
                m_encoderLabel = EncoderDetector::encoderDisplayName(p.type);
                break;
            }
        }
    }

    // ---- 输出 frame 缓冲 ----
    m_frame = av_frame_alloc();
    if (!m_frame) {
        m_lastError = QStringLiteral("av_frame_alloc() failed");
        return false;
    }
    m_frame->format = AV_PIX_FMT_YUV420P;
    m_frame->width  = m_width;
    m_frame->height = m_height;
    ret = av_frame_get_buffer(m_frame, 32);
    if (ret < 0) {
        char errbuf[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_make_error_string(errbuf, sizeof(errbuf), ret);
        m_lastError = QString::fromLatin1(errbuf);
        return false;
    }

    // ---- packet 缓冲（复用，避免每帧配置）----
    m_pkt = av_packet_alloc();
    if (!m_pkt) {
        m_lastError = QStringLiteral("av_packet_alloc() failed");
        return false;
    }

    // ---- BGRA -> YUV420P ----
    m_sws = sws_getContext(m_width, m_height, AV_PIX_FMT_BGRA,
                           m_width, m_height, AV_PIX_FMT_YUV420P,
                           SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!m_sws) {
        m_lastError = QStringLiteral("sws_getContext() failed");
        return false;
    }

    m_forceKeyframe = true;
    return true;
#else
    m_lastError = QStringLiteral("FFmpeg not linked (RC_WITH_FFMPEG=0)");
    return false;
#endif
}

// ---------------------------------------------------------------------------
bool H264Encoder::encodeFrame(const QImage& image, QByteArray* outPacket)
{
    if (!outPacket) return false;

#if RC_WITH_FFMPEG
    if (!m_ctx || !m_sws || !m_frame || !m_pkt) return false;

    if (image.width() != m_width || image.height() != m_height) {
        m_lastError = QString("size mismatch: got %1x%2, encoder is %3x%4")
                          .arg(image.width()).arg(image.height())
                          .arg(m_width).arg(m_height);
        return false;
    }

    // QImage::Format_ARGB32 在小 endian 内存里就是 B,G,R,A
    // 正好对应 FFmpeg 的 AV_PIX_FMT_BGRA
    QImage src = image.convertToFormat(QImage::Format_ARGB32);
    if (src.isNull()) {
        m_lastError = QStringLiteral("image conversion failed");
        return false;
    }

    uint8_t* srcData[4]     = { src.bits(), nullptr, nullptr, nullptr };
    int      srcLinesize[4] = { src.bytesPerLine(), 0, 0, 0 };

    sws_scale(m_sws, srcData, srcLinesize, 0, m_height,
              m_frame->data, m_frame->linesize);

    if (m_forceKeyframe) {
        m_frame->pict_type = AV_PICTURE_TYPE_I;
        m_forceKeyframe = false;
    }

    int ret = avcodec_send_frame(m_ctx, m_frame);
    if (ret == AVERROR(EAGAIN)) {
        // 编码器暂时忙，这一帧丢弃，下帧再来（不算错误）
        return true;
    }
    if (ret < 0) {
        char errbuf[AV_ERROR_MAX_STRING_SIZE] = {0};
        av_make_error_string(errbuf, sizeof(errbuf), ret);
        m_lastError = QString::fromLatin1(errbuf);
        return false;
    }

    while (avcodec_receive_packet(m_ctx, m_pkt) == 0) {
        if (m_pkt->size > 0) {
            outPacket->append(reinterpret_cast<const char*>(m_pkt->data),
                              size_t(m_pkt->size));
        }
        av_packet_unref(m_pkt);
    }

    return true;
#else
    Q_UNUSED(image);
    m_lastError = QStringLiteral("FFmpeg not linked (RC_WITH_FFMPEG=0)");
    return false;
#endif
}

void H264Encoder::requestKeyframe()
{
    m_forceKeyframe = true;
}

QString H264Encoder::encoderName()  const { return m_encoderName; }
QString H264Encoder::encoderLabel() const { return m_encoderLabel; }
QString H264Encoder::lastError()    const { return m_lastError; }
