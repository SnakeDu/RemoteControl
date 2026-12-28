#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

enum class EncoderType {
    Auto,
    NVENC,
    QSV,
    AMF,
    Software
};

// 单一候选编码器的探测结果
struct EncoderProbe {
    EncoderType type = EncoderType::Software;
    QString name;      // FFmpeg 编码器名，例如 "h264_nvenc"
    QString detail;    // 成功=描述，失败=错误原因
    bool usable = false;
};

class EncoderDetector {
public:
    // ---------- 初始化 / 状态 ----------
    static void initialize();                 // 幂等，只做一次
    static bool isReady();
    static bool ffmpegAvailable();
    static QString versionString();           // 例如 "n7.1-hardened"

    // ---------- 主要查询（签名与 v0.8 完全相同）----------
    static EncoderType detect();
    static QString detectName();              // "NVENC" / "QSV" / "AMF" / "Software"
    static QString bestEncoderName();         // 同 detectName()

    static bool hasNvenc();
    static bool hasQsv();
    static bool hasAmf();

    // ---------- v0.9 新增 ----------
    static bool hasSoftware();
    static QVector<EncoderProbe> probes();
    static QStringList availableNames();      // 可用的 FFmpeg 编码器名
    static QString encoderDisplayName(EncoderType t);
    static bool canUseH264();                 // 有硬编 或 有软编
    static QString lastError();

    static QString decoderInfo();             // H.264 解码器是否可用

    // ---------- 日志 ----------
    static QString logFilePath();
    static void dumpLog();

private:
    static bool hasFile(const QString& path);
    static void ensureInit();
    static EncoderProbe probeEncoder(const QString& encoderName, EncoderType type);
    static bool probeWithOpen(const QString& encoderName, QString* detailOut);

    static bool   g_inited;
    static bool   g_ffmpegOk;
    static QString g_version;
    static QString g_lastError;
    static QVector<EncoderProbe> g_probes;
    static QString g_decoderInfo;
};
