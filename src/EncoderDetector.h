#pragma once

#include <QString>

enum class EncoderType {
    Auto,
    NVENC,
    QSV,
    AMF,
    Software
};

class EncoderDetector {
public:
    static EncoderType detect();
    static QString detectName();
    static QString bestEncoderName();

    static bool hasNvenc();
    static bool hasQsv();
    static bool hasAmf();

private:
    static bool hasFile(const QString& path);
};
