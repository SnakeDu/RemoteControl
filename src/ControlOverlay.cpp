#include "ControlOverlay.h"

#include <QGuiApplication>
#include <QScreen>
#include <QLabel>
#include <QVBoxLayout>

ControlOverlay::ControlOverlay(QWidget* parent)
    : QWidget(parent) {
    setWindowFlags(Qt::Window | Qt::WindowStaysOnTopHint |
                   Qt::FramelessWindowHint | Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground, true);
    buildUi();

    m_hideTimer = new QTimer(this);
    m_hideTimer->setSingleShot(true);
    connect(m_hideTimer, &QTimer::timeout,
            this, &ControlOverlay::onTimeout);
}

ControlOverlay::~ControlOverlay() = default;

void ControlOverlay::buildUi() {
    resize(360, 56);
    setStyleSheet(
        "background: rgba(0, 0, 0, 180); "
        "color: white; "
        "border-radius: 8px; "
        "padding: 8px;");

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_messageLabel = new QLabel(this);
    m_messageLabel->setAlignment(Qt::AlignCenter);
    m_messageLabel->setStyleSheet("color: white; background: transparent;");
    layout->addWidget(m_messageLabel);
}

void ControlOverlay::showForController(const QString& controllerName,
                                       int durationMs) {
    m_controllerName = controllerName;
    if (m_messageLabel) {
        m_messageLabel->setText(
            QStringLiteral("正在被 %1 控制").arg(controllerName.isEmpty()
                                                  ? QStringLiteral("?")
                                                  : controllerName));
    }

    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        const QRect avail = screen->availableGeometry();
        move((avail.width() - width()) / 2, 10);
    }

    show();
    raise();
    activateWindow();

    if (m_hideTimer) {
        m_hideTimer->stop();
        m_hideTimer->setInterval(durationMs <= 0 ? 10000 : durationMs);
        m_hideTimer->start();
    }
}

void ControlOverlay::hideOverlay() {
    if (m_hideTimer) m_hideTimer->stop();
    hide();
}

void ControlOverlay::onTimeout() {
    hide();
}
