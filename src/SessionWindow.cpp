#include "SessionWindow.h"

#include <QToolBar>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMenu>
#include <QMessageBox>
#include <QInputDialog>
#include <QAction>
#include <QStringList>
#include <QPoint>
#include <QPixmap>
#include <QEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QFile>
#include <QFileInfo>
#include <QUrl>
#include <QSysInfo>

SessionWindow::SessionWindow(const HostInfo& host, QWidget* parent)
    : QMainWindow(parent)
    , m_host(host) {
    m_resolution = SettingsManager::instance().defaultResolution();
    m_fps = SettingsManager::instance().defaultFps();
    m_quality = SettingsManager::instance().defaultQuality();

    setWindowTitle("RemoteControl - " + host.displayName());
    resize(1024, 640);
    setMinimumSize(640, 480);
    setAcceptDrops(true);

    buildUi();
    applyLanguage();
    startStream();
    startInput();
}

SessionWindow::~SessionWindow() {
    stopStream();
    stopInput();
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
    m_videoWidget->setAcceptDrops(true);
    layout->addWidget(m_videoWidget, 1);

    auto* videoLayout = new QVBoxLayout(m_videoWidget);
    videoLayout->setContentsMargins(0, 0, 0, 0);
    videoLayout->setSpacing(0);

    m_videoLabel = new QLabel(m_videoWidget);
    m_videoLabel->setAlignment(Qt::AlignCenter);
    m_videoLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_videoLabel->setFocusPolicy(Qt::StrongFocus);
    m_videoLabel->setAcceptDrops(true);
    videoLayout->addWidget(m_videoLabel, 1);

    m_videoWidget->installEventFilter(this);
    m_videoLabel->installEventFilter(this);

    m_floatBar = new QWidget(m_videoWidget);
    m_floatBar->setFixedSize(220, 36);
    m_floatBar->setStyleSheet(
        "QWidget { background: rgba(0, 0, 0, 160); border-radius: 6px; }"
        "QPushButton { color: white; background: transparent; border: none; }");
    auto* floatLayout = new QHBoxLayout(m_floatBar);
    floatLayout->setContentsMargins(4, 2, 4, 2);
    floatLayout->setSpacing(4);

    m_floatDisconnect = new QPushButton(LanguageManager::tr("disconnect"), m_floatBar);
    connect(m_floatDisconnect, &QPushButton::clicked, this, &SessionWindow::onExitClicked);
    floatLayout->addWidget(m_floatDisconnect);

    m_floatWindow = new QPushButton(LanguageManager::tr("window"), m_floatBar);
    connect(m_floatWindow, &QPushButton::clicked, this, &SessionWindow::onWindowClicked);
    floatLayout->addWidget(m_floatWindow);
    m_floatBar->hide();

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
    if (m_floatDisconnect) m_floatDisconnect->setText(LanguageManager::tr("disconnect"));
    if (m_floatWindow) m_floatWindow->setText(LanguageManager::tr("window"));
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
    updateFloatBar();
}

void SessionWindow::setFullscreen(bool value) {
    m_fullscreen = value;
    if (m_fullscreen) {
        setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
        showFullScreen();
    } else {
        setWindowFlags(Qt::Window);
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
    emit disconnected();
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

void SessionWindow::startInput() {
    m_inputClient = new InputClient(this);
    connect(m_inputClient, &InputClient::connected,
            this, &SessionWindow::onInputConnected);
    connect(m_inputClient, &InputClient::disconnected,
            this, &SessionWindow::onInputDisconnected);
    m_inputClient->connectToHost(m_host.ip, QSysInfo::machineHostName());
}

void SessionWindow::stopInput() {
    if (m_inputClient) {
        m_inputClient->disconnectFromHost();
        m_inputClient->deleteLater();
        m_inputClient = nullptr;
    }
}

void SessionWindow::updateFloatBar() {
    if (!m_floatBar) return;
    if (!m_fullscreen) {
        m_floatBar->hide();
        return;
    }
    if (!m_videoWidget) return;
    int x = m_videoWidget->width() - m_floatBar->width() - 10;
    if (x < 10) x = 10;
    m_floatBar->move(x, 10);
    m_floatBar->show();
    m_floatBar->raise();
}

quint32 SessionWindow::qtKeyToVk(int qtKey) const {
    switch (qtKey) {
        case Qt::Key_Escape: return 0x1B;
        case Qt::Key_Tab: return 0x09;
        case Qt::Key_Backspace: return 0x08;
        case Qt::Key_Return:
        case Qt::Key_Enter: return 0x0D;
        case Qt::Key_Shift: return 0x10;
        case Qt::Key_Control: return 0x11;
        case Qt::Key_Alt: return 0x12;
        case Qt::Key_Pause: return 0x13;
        case Qt::Key_CapsLock: return 0x14;
        case Qt::Key_PageUp: return 0x21;
        case Qt::Key_PageDown: return 0x22;
        case Qt::Key_End: return 0x23;
        case Qt::Key_Home: return 0x24;
        case Qt::Key_Left: return 0x25;
        case Qt::Key_Up: return 0x26;
        case Qt::Key_Right: return 0x27;
        case Qt::Key_Down: return 0x28;
        case Qt::Key_Insert: return 0x2D;
        case Qt::Key_Delete: return 0x2E;
        case Qt::Key_Space: return 0x20;
        case Qt::Key_Meta: return 0x5B;
        case Qt::Key_NumLock: return 0x90;
        case Qt::Key_ScrollLock: return 0x91;
        default: break;
    }
    if (qtKey >= Qt::Key_F1 && qtKey <= Qt::Key_F24) {
        return static_cast<quint32>(0x70 + (qtKey - Qt::Key_F1));
    }
    if (qtKey >= Qt::Key_0 && qtKey <= Qt::Key_9) {
        return static_cast<quint32>(qtKey);
    }
    if (qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z) {
        return static_cast<quint32>(qtKey);
    }
    return static_cast<quint32>(qtKey);
}

void SessionWindow::sendMouseAt(const QPoint& pos, int type, int button, int wheelDelta) {
    if (!m_inputClient || !m_videoLabel) return;
    if (m_videoLabel->width() <= 0 || m_videoLabel->height() <= 0) return;
    double nx = pos.x() / static_cast<double>(m_videoLabel->width());
    double ny = pos.y() / static_cast<double>(m_videoLabel->height());
    if (nx < 0.0) nx = 0.0;
    if (nx > 1.0) nx = 1.0;
    if (ny < 0.0) ny = 0.0;
    if (ny > 1.0) ny = 1.0;
    if (type == 0) m_inputClient->sendMouseMove(nx, ny);
    else if (type == 1) m_inputClient->sendMouseDown(nx, ny, button);
    else if (type == 2) m_inputClient->sendMouseUp(nx, ny, button);
    else if (type == 3) m_inputClient->sendMouseWheel(nx, ny, wheelDelta);
}

bool SessionWindow::eventFilter(QObject* watched, QEvent* event) {
    if (watched != m_videoLabel && watched != m_videoWidget) {
        return QMainWindow::eventFilter(watched, event);
    }
    switch (event->type()) {
        case QEvent::MouseButtonPress: {
            auto* me = static_cast<QMouseEvent*>(event);
            int btn = me->button() == Qt::LeftButton ? 0
                    : me->button() == Qt::RightButton ? 1 : 2;
            m_pressedButton = btn;
            sendMouseAt(me->position().toPoint(), 1, btn, 0);
            return true;
        }
        case QEvent::MouseButtonRelease: {
            auto* me = static_cast<QMouseEvent*>(event);
            int btn = me->button() == Qt::LeftButton ? 0
                    : me->button() == Qt::RightButton ? 1 : 2;
            m_pressedButton = -1;
            sendMouseAt(me->position().toPoint(), 2, btn, 0);
            return true;
        }
        case QEvent::MouseButtonDblClick: {
            auto* me = static_cast<QMouseEvent*>(event);
            int btn = me->button() == Qt::LeftButton ? 0
                    : me->button() == Qt::RightButton ? 1 : 2;
            sendMouseAt(me->position().toPoint(), 1, btn, 0);
            sendMouseAt(me->position().toPoint(), 2, btn, 0);
            return true;
        }
        case QEvent::MouseMove: {
            auto* me = static_cast<QMouseEvent*>(event);
            sendMouseAt(me->position().toPoint(), 0, m_pressedButton, 0);
            return true;
        }
        case QEvent::Wheel: {
            auto* we = static_cast<QWheelEvent*>(event);
            sendMouseAt(we->position().toPoint(), 3, 0, we->angleDelta().y());
            return true;
        }
        case QEvent::KeyPress: {
            auto* ke = static_cast<QKeyEvent*>(event);
            if (m_inputClient) m_inputClient->sendKeyDown(qtKeyToVk(ke->key()));
            return true;
        }
        case QEvent::KeyRelease: {
            auto* ke = static_cast<QKeyEvent*>(event);
            if (m_inputClient) m_inputClient->sendKeyUp(qtKeyToVk(ke->key()));
            return true;
        }
        case QEvent::DragEnter: {
            auto* de = static_cast<QDragEnterEvent*>(event);
            if (de->mimeData()->hasUrls()) de->acceptProposedAction();
            return true;
        }
        case QEvent::DragMove: {
            auto* de = static_cast<QDragMoveEvent*>(event);
            if (de->mimeData()->hasUrls()) de->acceptProposedAction();
            return true;
        }
        case QEvent::Drop: {
            auto* de = static_cast<QDropEvent*>(event);
            if (m_inputClient) {
                for (const QUrl& url : de->mimeData()->urls()) {
                    if (!url.isLocalFile()) continue;
                    QFile f(url.toLocalFile());
                    if (!f.open(QIODevice::ReadOnly)) continue;
                    const QByteArray data = f.readAll();
                    f.close();
                    m_inputClient->sendFileDrop(QFileInfo(url.toLocalFile()).fileName(), data);
                }
            }
            de->acceptProposedAction();
            return true;
        }
        default:
            break;
    }
    return QMainWindow::eventFilter(watched, event);
}

void SessionWindow::keyPressEvent(QKeyEvent* event) {
    if (m_inputClient) m_inputClient->sendKeyDown(qtKeyToVk(event->key()));
    event->accept();
}

void SessionWindow::keyReleaseEvent(QKeyEvent* event) {
    if (m_inputClient) m_inputClient->sendKeyUp(qtKeyToVk(event->key()));
    event->accept();
}

void SessionWindow::onFrameReceived(const QImage& frame) {
    if (!m_videoLabel || frame.isNull()) return;
    QPixmap pix = QPixmap::fromImage(frame);
    QSize target = m_videoLabel->size();
    if (!pix.isNull() && !target.isEmpty()) {
        pix = pix.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    m_videoLabel->setPixmap(pix);
    updateFloatBar();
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

void SessionWindow::onInputConnected() {
    if (m_statusLabel) m_statusLabel->setText("Input Connected");
}

void SessionWindow::onInputDisconnected() {
    if (m_statusLabel) m_statusLabel->setText("Input Disconnected");
}
