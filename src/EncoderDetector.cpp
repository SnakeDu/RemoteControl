#include "EncoderDetector.h"

#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QDateTime>
#include <QTextStream>

// ---------------------------------------------------------------------------
// FFmpeg headers
// ---------------------------------------------------------------------------
#if RC_WITH_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/avutil.h>
#include <libavutil/opt.h>
#include <libavutil/error.h>
#include <libavutil/version.h>
}
#endif

// ---------------------------------------------------------------------------
// static members
// ---------------------------------------------------------------------------
bool                  EncoderDetector::g_inited   = false;
bool                  EncoderDetector::g_ffmpegOk = false;
QString               EncoderDetector::g_version;
QString               EncoderDetector::g_lastError;
QVector<EncoderProbe> EncoderDetector::g_probes;
QString               EncoderDetector::g_decoderInfo;

// ---------------------------------------------------------------------------
// 实际探测：建立 encoder context 并 avcodec_open2()
// ---------------------------------------------------------------------------
bool EncoderDetector::probeWithOpen(const QString& encoderName, QString* detailOut)
{
    QString detail;

#if RC_WITH_FFMPEG
    const QByteArray nameUtf8 = encoderName.toUtf8();
    const AVCodec* codec = avcodec_find_encoder_by_name(nameUtf8.constData());

    if (!codec) {
        detail = QStringLiteral("not compiled into this FFmpeg build");
    } else {
        AVCodecContext* ctx = avcodec_alloc_context3(codec);
        if (!ctx) {
            detail = QStringLiteral("avcodec_alloc_context3() failed");
        } else {
            ctx->codec_type   = AVMEDIA_TYPE_VIDEO;
            ctx->width        = 1920;
            ctx->height       = 1080;
            ctx->pix_fmt      = AV_PIX_FMT_YUV420P;
            ctx->gop_size     = 60;
            ctx->max_b_frames = 0;
            ctx->time_base    = AVRational{1, 30};
            ctx->framerate    = AVRational{30, 1};

            // 给一个明确的码率目标：某些硬件编码器在 bit_rate=0 时会拒绝初始化
            ctx->bit_rate = 8000000;

            // 硬件编码器需要明确指定低延迟参数，
            // 否则会走内建默认路径，在部分驱动上会初始化失败
            if (encoderName.startsWith(QStringLiteral("h264_nvenc"))) {
                av_opt_set(ctx->priv_data, "preset", "p4",  0);   // p4 = 速度/画质平衡
                av_opt_set(ctx->priv_data, "tune",   "ll",  0);   // ll = low latency
                av_opt_set(ctx->priv_data, "rc",     "vbr", 0);   // 可变码率
            }

            const int ret = avcodec_open2(ctx, codec, nullptr);
            if (ret == 0) {
                // 注意：用 codec->name 而不是 avcodec_get_name(codec->id)
                // 新版 FFmpeg 已把 AVCodec::codec_id 改名，->name 最稳定
                detail = QString::fromLatin1(codec->name);
                avcodec_free_context(&ctx);
                if (detailOut) *detailOut = detail;
                return true;
            }

            char errbuf[AV_ERROR_MAX_STRING_SIZE] = {0};
            av_make_error_string(errbuf, sizeof(errbuf), ret);
            detail = QString::fromLatin1(errbuf);
            avcodec_free_context(&ctx);
        }
    }
#else
    detail = QStringLiteral("FFmpeg not linked (RC_WITH_FFMPEG=0)");
#endif

    if (detailOut) *detailOut = detail;
    return false;
}

EncoderProbe EncoderDetector::probeEncoder(const QString& encoderName, EncoderType type)
{
    EncoderProbe p;
    p.type   = type;
    p.name   = encoderName;
    p.usable = probeWithOpen(encoderName, &p.detail);
    return p;
}

// ---------------------------------------------------------------------------
// 初始化（幂等）
// ---------------------------------------------------------------------------
void EncoderDetector::initialize()
{
    if (g_inited) return;
    g_inited = true;

#if RC_WITH_FFMPEG
    g_ffmpegOk  = true;
    g_version   = QString::fromLatin1(av_version_info());
#else
    g_ffmpegOk  = false;
    g_version   = QStringLiteral("not linked");
    g_lastError = QStringLiteral("FFmpeg not linked at build time");
#endif

    // ---- 硬件编码器候选（依优先级）----
    g_probes.clear();
    g_probes.append(probeEncoder(QStringLiteral("h264_nvenc"),   EncoderType::NVENC));
    g_probes.append(probeEncoder(QStringLiteral("h264_qsv"),     EncoderType::QSV));
    g_probes.append(probeEncoder(QStringLiteral("h264_amf"),     EncoderType::AMF));

    // ---- 软件编码器候选 ----
    g_probes.append(probeEncoder(QStringLiteral("libx264"),      EncoderType::Software));
    g_probes.append(probeEncoder(QStringLiteral("libopenh264"), EncoderType::Software));

    // ---- 解码器（控制端用）----
#if RC_WITH_FFMPEG
    {
        const AVCodec* dec = avcodec_find_decoder(AV_CODEC_ID_H264);
        // 同样改用 dec->name，避免 codec_id 在新版被改名
        g_decoderInfo = dec
            ? (QString::fromUtf8("OK (")
               + QString::fromLatin1(dec->name)
               + QStringLiteral(")"))
            : QStringLiteral("MISSING");
    }
#else
    g_decoderInfo = QStringLiteral("N/A (FFmpeg not linked)");
#endif

    dumpLog();
}

void EncoderDetector::ensureInit()
{
    initialize();
}

// ---------------------------------------------------------------------------
// 状态查询
// ---------------------------------------------------------------------------
bool EncoderDetector::isReady()
{
    ensureInit();
    return g_inited;
}

bool EncoderDetector::ffmpegAvailable()
{
    ensureInit();
    return g_ffmpegOk;
}

QString EncoderDetector::versionString()
{
    ensureInit();
    return g_version;
}

QVector<EncoderProbe> EncoderDetector::probes()
{
    ensureInit();
    return g_probes;
}

QStringList EncoderDetector::availableNames()
{
    ensureInit();
    QStringList out;
    for (const EncoderProbe& p : g_probes) {
        if (p.usable) out << p.name;
    }
    return out;
}

QString EncoderDetector::lastError()
{
    ensureInit();
    return g_lastError;
}

QString EncoderDetector::decoderInfo()
{
    ensureInit();
    return g_decoderInfo;
}

// ---------------------------------------------------------------------------
// 能力查询
// ---------------------------------------------------------------------------
bool EncoderDetector::hasNvenc()
{
    ensureInit();
    for (const EncoderProbe& p : g_probes) {
        if (p.type == EncoderType::NVENC && p.usable) return true;
    }
    return false;
}

bool EncoderDetector::hasQsv()
{
    ensureInit();
    for (const EncoderProbe& p : g_probes) {
        if (p.type == EncoderType::QSV && p.usable) return true;
    }
    return false;
}

bool EncoderDetector::hasAmf()
{
    ensureInit();
    for (const EncoderProbe& p : g_probes) {
        if (p.type == EncoderType::AMF && p.usable) return true;
    }
    return false;
}

bool EncoderDetector::hasSoftware()
{
    ensureInit();
    for (const EncoderProbe& p : g_probes) {
        if (p.type == EncoderType::Software && p.usable) return true;
    }
    return false;
}

bool EncoderDetector::canUseH264()
{
    ensureInit();
    return hasNvenc() || hasQsv() || hasAmf() || hasSoftware();
}

EncoderType EncoderDetector::detect()
{
    ensureInit();
    if (hasNvenc()) return EncoderType::NVENC;
    if (hasQsv())   return EncoderType::QSV;
    if (hasAmf())   return EncoderType::AMF;
    return EncoderType::Software;
}

QString EncoderDetector::detectName()
{
    switch (detect()) {
        case EncoderType::NVENC:    return QStringLiteral("NVENC");
        case EncoderType::QSV:      return QStringLiteral("QSV");
        case EncoderType::AMF:      return QStringLiteral("AMF");
        case EncoderType::Software:
        case EncoderType::Auto:
        default:                    return QStringLiteral("Software");
    }
}

QString EncoderDetector::bestEncoderName()
{
    return detectName();
}

QString EncoderDetector::encoderDisplayName(EncoderType t)
{
    switch (t) {
        case EncoderType::NVENC:    return QString::fromUtf8("NVIDIA NVENC");
        case EncoderType::QSV:      return QString::fromUtf8("Intel Quick Sync");
        case EncoderType::AMF:      return QString::fromUtf8("AMD AMF");
        case EncoderType::Software: return QString::fromUtf8("Software");
        case EncoderType::Auto:     return QString::fromUtf8("Auto");
        default:                    return QString();
    }
}

// ---------------------------------------------------------------------------
// 日志
// ---------------------------------------------------------------------------
QString EncoderDetector::logFilePath()
{
    return QDir::tempPath() + QStringLiteral("/RemoteControl-encoder.log");
}

void EncoderDetector::dumpLog()
{
    const QString path = logFilePath();

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return;
    }

    QTextStream ts(&f);

    ts << "RemoteControl - Encoder Probe Report\n";
    ts << "====================================\n";
    ts << "Time     : " << QDateTime::currentDateTime().toString(Qt::ISODate) << "\n";
    ts << "FFmpeg   : " << (g_ffmpegOk ? QStringLiteral("linked")
                                       : QStringLiteral("NOT linked")) << "\n";
    ts << "Version  : " << g_version << "\n";
    ts << "Decoder  : " << g_decoderInfo << "\n";
    ts << "\n";

    ts << "ENCODERS\n";
    ts << "--------\n";
    for (const EncoderProbe& p : g_probes) {
        ts << QString("  %1  %2  %3  %4\n")
              .arg(p.name, -13)
              .arg(p.usable ? QStringLiteral("OK  ") : QStringLiteral("FAIL"))
              .arg(encoderDisplayName(p.type), -18)
              .arg(p.detail);
    }
    ts << "\n";

    ts << "RESULT\n";
    ts << "------\n";

    EncoderType best = detect();
    QString bestFfName;
    for (const EncoderProbe& p : g_probes) {
        if (p.type == best && p.usable) {
            bestFfName = p.name;
            break;
        }
    }

    ts << "detect()    = " << detectName() << "\n";
    ts << "ffmpeg name = " << (bestFfName.isEmpty() ? QStringLiteral("(none)")
                                                    : bestFfName) << "\n";
    ts << "canUseH264  = " << (canUseH264() ? QStringLiteral("yes")
                                            : QStringLiteral("no (fallback to JPEG)")) << "\n";

    if (!g_lastError.isEmpty()) {
        ts << "lastError   = " << g_lastError << "\n";
    }

    ts << "\nlog path = " << path << "\n";
    ts.flush();
    f.close();
}

// ---------------------------------------------------------------------------
bool EncoderDetector::hasFile(const QString& path)
{
    return QFile::exists(path);
}
