#include "SessionWindow.h"

#include <QToolBar>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QMenu>
#include <QMessageBox>
#include <QInputDialog>
#include <QAction>
#include <QStringList>
#include <QPoint>
#include <QPixmap>

SessionWindow::SessionWindow(const HostInfo& host, QWidget* parent)
    : QMainWindow(parent)
    , m_host(host) {
    m_resolution = SettingsManager::instance().defaultResolution();
    m_fps = SettingsManager::instance().defaultFps();
    m_quality = SettingsManager::instance().defaultQuality();

    setWindowTitle("RemoteControl - " + host.displayName());
    resize(1024, 640);
    setMinimumSize(640, 480);

    buildUi();
    applyLanguage();
    startStream();
}

SessionWindow::~SessionWindow() {
    stopStream();
}

void SessionWindow::buildUi() {
    auto* central = new QWidget(this);
    auto* layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    setCentralWidget(central);

    m_videoWidget = new QWidget(central);
    m_videoWidget->setStyleSheet("background: black;");
    m_videoWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    layout->addWidget(m_videoWidget, 1);

    auto* videoLayout = new QVBoxLayout(m_videoWidget);
    videoLayout->setContentsMargins(0, 0, 0, 0);
    videoLayout->setSpacing(0);

    m_videoLabel = new QLabel(m_videoWidget);
    m_videoLabel->setAlignment(Qt::AlignCenter);
    m_videoLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    videoLayout->addWidget(m_videoLabel, 1);

    m_statusLabel = new QLabel(central);
    m_statusLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_statusLabel);

    m_infoLabel = new QLabel(central);
    m_infoLabel->setAlignment(Qt::AlignCenter);
    m_infoLabel->setStyleSheet("color: #666; padding: 4px;");
    layout->addWidget(m_infoLabel);

    m_menuBar = addToolBar("SessionMenu");
    m_menuBar->setMovable(false);
    m_menuBar->setFloatable(false);

    auto* btnExit = new QPushButton(LanguageManager::tr("exit_connection"), m_menuBar);
    connect(btnExit, &QPushButton::clicked, this, &SessionWindow::onExitClicked);
    m_menuBar->addWidget(btnExit);

    m_btnWindow = new QPushButton(LanguageManager::tr("window"), m_menuBar);
    connect(m_btnWindow, &QPushButton::clicked, this, &SessionWindow::onWindowClicked);
    m_menuBar->addWidget(m_btnWindow);

    m_btnFullscreen = new QPushButton(LanguageManager::tr("fullscreen"), m_menuBar);
    connect(m_btnFullscreen, &QPushButton::clicked, this, &SessionWindow::onFullscreenClicked);
    m_menuBar->addWidget(m_btnFullscreen);

    auto* menuBtn = new QPushButton("⋯", m_menuBar);
    connect(menuBtn, &QPushButton::clicked, this, [this, menuBtn]() {
        auto* menu = new QMenu(this);
        menu->addAction(LanguageManager::tr("exit_connection"), this, &SessionWindow::onExitClicked);
        menu->addSeparator();
        menu->addAction(LanguageManager::tr("window"), this, &SessionWindow::onWindowClicked);
        menu->addAction(LanguageManager::tr("fullscreen"), this, &SessionWindow::onFullscreenClicked);
        menu->addSeparator();
        menu->addAction(LanguageManager::tr("resolution"), this, &SessionWindow::onResolutionClicked);
        menu->addAction(LanguageManager::tr("fps"), this, &SessionWindow::onFpsClicked);
        menu->addAction(LanguageManager::tr("quality"), this, &SessionWindow::onQualityClicked);
        menu->addSeparator();
        menu->addAction(LanguageManager::tr("file_transfer"), this, &SessionWindow::onFileTransferClicked);
        menu->addAction(LanguageManager::tr("clipboard"), this, &SessionWindow::onClipboardClicked);
        menu->addAction(LanguageManager::tr("audio"), this, &SessionWindow::onAudioClicked);
        menu->popup(menuBtn->mapToGlobal(QPoint(0, menuBtn->height())));
    });
    m_menuBar->addWidget(menuBtn);
}

void SessionWindow::applyLanguage() {
    setWindowTitle("RemoteControl - " + m_host.displayName());
    if (m_btnWindow) m_btnWindow->setText(LanguageManager::tr("window"));
    if (m_btnFullscreen) m_btnFullscreen->setText(LanguageManager::tr("fullscreen"));
    if (m_statusLabel) {
        m_statusLabel->setText(m_fullscreen ? LanguageManager::tr("fullscreen")
                                            : LanguageManager::tr("window"));
    }
    if (m_infoLabel) {
        m_infoLabel->setText(QString("%1 • %2 • %3 • %4")
            .arg(m_resolution)
            .arg(QString::number(m_fps))
            .arg(m_quality)
            .arg(m_host.encoder));
    }
}

void SessionWindow::setFullscreen(bool value) {
    m_fullscreen = value;
    if (m_fullscreen) {
        showFullScreen();
    } else {
        showNormal();
    }
    applyLanguage();
}

bool SessionWindow::isFullscreen() const {
    return m_fullscreen;
}

void SessionWindow::setResolution(const QString& value) {
    m_resolution = value;
    SettingsManager::instance().setDefaultResolution(value);
    applyLanguage();
}

QString SessionWindow::resolution() const {
    return m_resolution;
}

void SessionWindow::setFps(int value) {
    m_fps = value;
    SettingsManager::instance().setDefaultFps(value);
    applyLanguage();
}

int SessionWindow::fps() const {
    return m_fps;
}

void SessionWindow::setQuality(const QString& value) {
    m_quality = value;
    SettingsManager::instance().setDefaultQuality(value);
    applyLanguage();
}

QString SessionWindow::quality() const {
    return m_quality;
}

HostInfo SessionWindow::host() const {
    return m_host;
}

void SessionWindow::disconnectHost() {
    close();
}

void SessionWindow::onExitClicked() {
    close();
}

void SessionWindow::onFullscreenClicked() {
    setFullscreen(true);
}

void SessionWindow::onWindowClicked() {
    setFullscreen(false);
}

void SessionWindow::onResolutionClicked() {
    QStringList items = {"3840x2160", "2560x1440", "1920x1080", "1280x720"};
    int current = items.indexOf(m_resolution);
    if (current < 0) current = 2;
    bool ok = false;
    QString value = QInputDialog::getItem(this, LanguageManager::tr("resolution"),
        LanguageManager::tr("resolution"), items, current, false, &ok);
    if (ok && !value.isEmpty()) setResolution(value);
}

void SessionWindow::onFpsClicked() {
    QStringList items = {"15", "30", "60", "120"};
    int current = items.indexOf(QString::number(m_fps));
    if (current < 0) current = 1;
    bool ok = false;
    QString value = QInputDialog::getItem(this, LanguageManager::tr("fps"),
        LanguageManager::tr("fps"), items, current, false, &ok);
    if (ok && !value.isEmpty()) setFps(value.toInt());
}

void SessionWindow::onQualityClicked() {
    QStringList items = {LanguageManager::tr("fluent"),
                         LanguageManager::tr("clear"),
                         LanguageManager::tr("custom")};
    QStringList keys = {"fluent", "clear", "custom"};
    int current = keys.indexOf(m_quality);
    if (current < 0) current = 1;
    bool ok = false;
    QString value = QInputDialog::getItem(this, LanguageManager::tr("quality"),
        LanguageManager::tr("quality"), items, current, false, &ok);
    if (ok && !value.isEmpty()) {
        int idx = items.indexOf(value);
        if (idx >= 0) setQuality(keys.at(idx));
    }
}

void SessionWindow::onFileTransferClicked() {
    QMessageBox::information(this, LanguageManager::tr("file_transfer"),
        m_host.displayName());
}

void SessionWindow::onClipboardClicked() {
    QMessageBox::information(this, LanguageManager::tr("clipboard"),
        m_host.displayName());
}

void SessionWindow::onAudioClicked() {
    QMessageBox::information(this, LanguageManager::tr("audio"),
        m_host.displayName());
}

void SessionWindow::startStream() {
    m_client = new StreamClient(this);
    m_client->setFps(m_fps);
    connect(m_client, &StreamClient::frameReceived,
            this, &SessionWindow::onFrameReceived);
    connect(m_client, &StreamClient::connected,
            this, &SessionWindow::onStreamConnected);
    connect(m_client, &StreamClient::disconnected,
            this, &SessionWindow::onStreamDisconnected);
    connect(m_client, &StreamClient::errorOccurred,
            this, &SessionWindow::onStreamError);
    m_client->connectToHost(m_host.ip);
}

void SessionWindow::stopStream() {
    if (m_client) {
        m_client->disconnectFromHost();
        m_client->deleteLater();
        m_client = nullptr;
    }
}

void SessionWindow::onFrameReceived(const QImage& frame) {
    if (!m_videoLabel || frame.isNull()) return;
    QPixmap pix = QPixmap::fromImage(frame);
    QSize target = m_videoLabel->size();
    if (!pix.isNull() && !target.isEmpty()) {
        pix = pix.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    m_videoLabel->setPixmap(pix);
}

void SessionWindow::onStreamConnected() {
    if (m_statusLabel) m_statusLabel->setText("Connected");
}

void SessionWindow::onStreamDisconnected() {
    if (m_statusLabel) m_statusLabel->setText("Disconnected");
}

void SessionWindow::onStreamError(const QString& message) {
    if (m_statusLabel) m_statusLabel->setText(message);
}
