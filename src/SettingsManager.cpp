#include "SettingsManager.h"
#include <QCryptographicHash>
#include <QUuid>

SettingsManager& SettingsManager::instance() {
    static SettingsManager inst;
    return inst;
}

SettingsManager::SettingsManager()
    : m_settings("SnakeDu", "RemoteControl") {
}

Lang SettingsManager::language() const {
    return LanguageManager::fromString(
        m_settings.value("language", "ZH_TW").toString());
}

void SettingsManager::setLanguage(Lang lang) {
    m_settings.setValue("language", LanguageManager::toString(lang));
}

QString SettingsManager::localPasswordHash() const {
    return m_settings.value("local/passwordHash", "").toString();
}

void SettingsManager::setLocalPassword(const QString& password) {
    if (password.isEmpty()) {
        m_settings.remove("local/passwordHash");
        return;
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(password.toUtf8());
    m_settings.setValue("local/passwordHash",
                        QString::fromUtf8(hash.result().toHex()));
}

bool SettingsManager::needPassword() const {
    return !localPasswordHash().isEmpty();
}

QString SettingsManager::defaultResolution() const {
    return m_settings.value("stream/defaultResolution", "1920x1080").toString();
}

void SettingsManager::setDefaultResolution(const QString& value) {
    m_settings.setValue("stream/defaultResolution", value);
}

int SettingsManager::defaultFps() const {
    return m_settings.value("stream/defaultFps", 30).toInt();
}

void SettingsManager::setDefaultFValue(int fps) {
    m_settings.setValue("stream/defaultFps", fps);
}

void SettingsManager::setDefaultFps(int fps) {
    m_settings.setValue("stream/defaultFps", fps);
}

QString SettingsManager::defaultQuality() const {
    return m_settings.value("stream/defaultQuality", "clear").toString();
}

void SettingsManager::setDefaultQuality(const QString& value) {
    m_settings.setValue("stream/defaultQuality", value);
}

int SettingsManager::maxConnections() const {
    return m_settings.value("stream/maxConnections", 4).toInt();
}

void SettingsManager::setMaxConnections(int value) {
    m_settings.setValue("stream/maxConnections", value);
}

bool SettingsManager::autoPreview() const {
    return m_settings.value("ui/autoPreview", true).toBool();
}

void SettingsManager::setAutoPreview(bool value) {
    m_settings.setValue("ui/autoPreview", value);
}

QString SettingsManager::deviceId() const {
    QString id = m_settings.value("device/id", "").toString();
    if (id.isEmpty()) {
        id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        const_cast<QSettings&>(m_settings).setValue("device/id", id);
    }
    return id;
}

QString SettingsManager::rememberedPassword(const QString& hostId) const {
    return m_settings.value("remembered/" + hostId, "").toString();
}

void SettingsManager::saveRememberedPassword(const QString& hostId,
                                             const QString& plain,
                                             bool remember) {
    if (remember) {
        m_settings.setValue("remembered/" + hostId, plain);
    } else {
        m_settings.remove("remembered/" + hostId);
    }
}
