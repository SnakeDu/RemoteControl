#pragma once

#include <QMainWindow>
#include <QString>
#include "HostInfo.h"
#include "LanguageManager.h"
#include "SettingsManager.h"
#include "StreamClient.h"

class QToolBar;
class QPushButton;
class QLabel;
class QWidget;

class SessionWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit SessionWindow(const HostInfo& host, QWidget* parent = nullptr);
    ~SessionWindow() override;

    void setFullscreen(bool value);
    bool isFullscreen() const;

    void setResolution(const QString& value);
    QString resolution() const;

    void setFps(int value);
    int fps() const;

    void setQuality(const QString& value);
    QString quality() const;

    HostInfo host() const;
    void disconnectHost();

public slots:
    void applyLanguage();

private slots:
    void onExitClicked();
    void onFullscreenClicked();
    void onWindowClicked();
    void onResolutionClicked();
    void onFpsClicked();
    void onQualityClicked();
    void onFileTransferClicked();
    void onClipboardClicked();
    void onAudioClicked();

    void onFrameReceived(const QImage& frame);
    void onStreamConnected();
    void onStreamDisconnected();
    void onStreamError(const QString& message);

private:
    void buildUi();
    void startStream();
    void stopStream();

    HostInfo m_host;
    bool m_fullscreen = false;

    QString m_resolution;
    int m_fps = 30;
    QString m_quality;

    StreamClient* m_client = nullptr;
    QLabel* m_videoLabel = nullptr;
    QWidget* m_videoWidget = nullptr;
    QToolBar* m_menuBar = nullptr;
    QLabel* m_statusLabel = nullptr;
    QLabel* m_infoLabel = nullptr;
    QPushButton* m_btnFullscreen = nullptr;
    QPushButton* m_btnWindow = nullptr;
};
