#include "EncoderDetector.h"
#include <QFile>

EncoderType EncoderDetector::detect() {
    if (hasNvenc()) return EncoderType::NVENC;
    if (hasQsv()) return EncoderType::QSV;
    if (hasAmf()) return EncoderType::AMF;
    return EncoderType::Software;
}

QString EncoderDetector::detectName() {
    switch (detect()) {
        case EncoderType::NVENC: return "NVENC";
        case EncoderType::QSV: return "QSV";
        case EncoderType::AMF: return "AMF";
        case EncoderType::Software:
        default: return "Software";
    }
}

QString EncoderDetector::bestEncoderName() {
    return detectName();
}

bool EncoderDetector::hasNvenc() {
    return hasFile("C:/Windows/System32/nvcuda.dll")
        || hasFile("C:/Windows/System32/nvapi.dll")
        || hasFile("C:/Windows/System32/nvapi64.dll");
}

bool EncoderDetector::hasQsv() {
    return hasFile("C:/Windows/System32/mfxhw64.dll")
        || hasFile("C:/Program Files (x86)/Intel/Media/DLL/libmfx.dll")
        || hasFile("C:/Program Files (x86)/Intel/Media/DLL/mfxhw64.dll");
}

bool EncoderDetector::hasAmf() {
    return hasFile("C:/Windows/System32/amfrt64.dll")
        || hasFile("C:/Program Files/AMD/CNext/CNext/amfrt64.dll")
        || hasFile("C:/Program Files/AMD/Stealth/amfrt64.dll");
}

bool EncoderDetector::hasFile(const QString& path) {
    return QFile::exists(path);
}
