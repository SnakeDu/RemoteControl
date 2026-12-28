#pragma once

#include <QMainWindow>
#include <QString>
#include <QVector>
#include "HostInfo.h"
#include "LanguageManager.h"
#include "SettingsManager.h"
#include "StreamClient.h"
#include "InputClient.h"

class QToolBar;
class QPushButton;
class QLabel;
class QWidget;
class QKeyEvent;
class QMouseEvent;
class QWheelEvent;
class QTimer;
class QResizeEvent;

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

signals:
    void disconnected();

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

    void onFrameBytesReceived(qint64 bytes);
    void onFrameReceived(const QImage& frame);
    void onStreamConnected();
    void onStreamDisconnected();
    void onStreamError(const QString& message);
    void onInputConnected();
    void onInputDisconnected();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    struct FrameStat {
        qint64 tMs = 0;
        qint64 bytes = 0;
        qint64 decodeMs = 0;
    };

    void buildUi();
    void buildStatsOverlay();
    void startStream();
    void stopStream();
    void startInput();
    void stopInput();
    void updateFloatBar();
    void setFloatBarVisible(bool show);
    void applyFullscreenLayout();
    void refreshStatusText();
    void refreshStatsOverlay();
    void layoutStatsOverlay();
    QString statsText() const;
    QPoint mapToVideo(const QPoint& pos) const;
    quint32 qtKeyToVk(int qtKey) const;
    void sendMouseAt(const QPoint& pos, int type, int button, int wheelDelta);

    HostInfo m_host;
    bool m_fullscreen = false;

    QString m_resolution;
    int m_fps = 30;
    QString m_quality;

    StreamClient* m_client = nullptr;
    InputClient* m_inputClient = nullptr;

    QWidget* m_videoWidget = nullptr;
    QLabel* m_videoLabel = nullptr;
    QToolBar* m_menuBar = nullptr;
    QLabel* m_statusLabel = nullptr;
    QLabel* m_infoLabel = nullptr;
    QPushButton* m_btnFullscreen = nullptr;
    QPushButton* m_btnWindow = nullptr;

    QWidget* m_floatBar = nullptr;
    QPushButton* m_floatDisconnect = nullptr;
    QPushButton* m_floatWindow = nullptr;
    QPushButton* m_floatMenu = nullptr;
    QTimer* m_floatBarTimer = nullptr;
    bool m_floatBarVisible = false;

    QLabel* m_statsLabel = nullptr;
    QTimer* m_statsTimer = nullptr;
    bool m_statsHovered = false;

    QVector<FrameStat> m_statWindow;
    qint64 m_pendingBytes = 0;

    double m_shownFps = 0.0;
    double m_shownMbps = 0.0;
    double m_shownDecodeMs = 0.0;
    QSize m_actualSize;

    int m_pressedButton = -1;
};
