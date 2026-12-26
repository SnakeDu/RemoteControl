#include "SessionWindow.h"

#include <QToolBar>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMenu>
#include <QMessageBox>
#include <QInputDialog>
#include <QInputDialog>
#include <QAction>
#include <QApplication>
#include <QStringList>
#include <QPoint>
#include <QPixmap>
#include <QScrollBar>
#include <QVBoxLayout>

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
    m_videoWidget->setMinimumSize(640, 360);
    m_videoWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    layout->addWidget(m_video... 
