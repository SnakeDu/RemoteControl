#pragma once

#include <QSettings>
#include <QString>
#include "LanguageManager.h"

class SettingsManager {
public:
    static SettingsManager& instance();

    Lang language() const;
    void setLanguage(Lang lang);

    QString localPasswordHash() const;
    void setLocalPassword(const QString& password);
    bool needPassword() const;

    QString defaultResolution() const;
    void setDefaultResolution(const QString& value);

    int defaultFps() const;
    void setDefaultFps(int fps);

    QString defaultQuality() const;
    void setDefaultQuality(const QString& value);

    int maxConnections() const;
    void setMaxConnections(int value);

    bool autoPreview() const;
    void setAutoPreview(bool value);

    QString deviceId() const;

    QString rememberedPassword(const QString& hostId) const;
    void saveRememberedPassword(const QString& hostId, const QString& plain, bool remember);

private:
    SettingsManager();
    QSettings m_settings;
};
