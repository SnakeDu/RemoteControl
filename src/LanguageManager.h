#pragma once

#include <QString>

enum class Lang { ZH_TW, ZH_CN, EN };

class LanguageManager {
public:
    static Lang current();
    static void setCurrent(Lang lang);
    static QString tr(const QString& key);
    static Lang fromString(const QString& value);
    static QString toString(Lang lang);
};
