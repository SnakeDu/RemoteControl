#include "SessionWindow.h"
#include "InputClient.h"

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
#include <QImage>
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
#include <QDateTime>
#include <QTimer>
#include <QResizeEvent>

namespace {

// ---------- Windows Virtual-Key 碼 ----------
enum Vk : quint32 {
    VK_BACK       = 0x08,
    VK_TAB        = 0x09,
    VK_RETURN     = 0x0D,
    VK_SHIFT      = 0x10,
    VK_CONTROL    = 0x11,
    VK_MENU       = 0x12,
    VK_PAUSE      = 0x13,
    VK_CAPITAL    = 0x14,
    VK_ESCAPE     = 0x1B,
    VK_SPACE      = 0x20,

    VK_0          = 0x30,
    VK_1          = 0x31,
    VK_2          = 0x32,
    VK_3          = 0x33,
    VK_4          = 0x34,
    VK_5          = 0x35,
    VK_6          = 0x36,
    VK_7          = 0x37,
    VK_8          = 0x38,
    VK_9          = 0x39,

    VK_PRIOR      = 0x21,
    VK_NEXT       = 0x22,
    VK_END        = 0x23,
    VK_HOME       = 0x24,
    VK_LEFT       = 0x25,
    VK_UP         = 0x26,
    VK_RIGHT      = 0x27,
    VK_DOWN       = 0x28,
    VK_SNAPSHOT   = 0x2C,
    VK_INSERT     = 0x2D,
    VK_DELETE     = 0x2E,

    VK_LWIN       = 0x5B,

    VK_F1         = 0x70,

    VK_NUMLOCK    = 0x90,
    VK_SCROLL     = 0x91,

    VK_OEM_1      = 0xBA,
    VK_OEM_PLUS   = 0xBB,
    VK_OEM_COMMA  = 0xBC,
    VK_OEM_MINUS  = 0xBD,
    VK_OEM_PERIOD = 0xBE,
    VK_OEM_2      = 0xBF,
    VK_OEM_3      = 0xC0,
    VK_OEM_4      = 0xDB,
    VK_OEM_5      = 0xDC,
    VK_OEM_6      = 0xDD,
    VK_OEM_7      = 0xDE
};

struct QtKeyMapping {
    quint32 vk = 0;
    bool    shift = false;
};

// Qt 鍵碼 -> Windows VK（含標點 / 符號 / OEM 鍵 / Shift 修正）
bool mapQtKey(int qtKey, QtKeyMapping& out)
{
    out.vk = 0;
    out.shift = false;

    // ---- 符號 / 標點（US 鍵盤配置）----
    switch (qtKey) {
        case Qt::Key_Exclam:       out.vk = VK_1;         out.shift = true;  return true; // !
        case Qt::Key_QuoteDbl:     out.vk = VK_OEM_7;     out.shift = true;  return true; // "
        case Qt::Key_NumberSign:   out.vk = VK_3;         out.shift = true;  return true; // #
        case Qt::Key_Dollar:       out.vk = VK_4;         out.shift = true;  return true; // $
        case Qt::Key_Percent:      out.vk = VK_5;         out.shift = true;  return true; // %
        case Qt::Key_Ampersand:    out.vk = VK_7;         out.shift = true;  return true; // &
        case Qt::Key_Apostrophe:   out.vk = VK_OEM_7;                             return true; // '
        case Qt::Key_ParenLeft:    out.vk = VK_9;         out.shift = true;  return true; // (
        case Qt::Key_ParenRight:   out.vk = VK_0;         out.shift = true;  return true; // )
        case Qt::Key_Asterisk:     out.vk = VK_8;         out.shift = true;  return true; // *
        case Qt::Key_Plus:         out.vk = VK_OEM_PLUS;  out.shift = true;  return true; // +
        case Qt::Key_Comma:        out.vk = VK_OEM_COMMA;                          return true; // ,
        case Qt::Key_Minus:        out.vk = VK_OEM_MINUS;                          return true; // -
        case Qt::Key_Period:       out.vk = VK_OEM_PERIOD;                         return true; // .
        case Qt::Key_Slash:        out.vk = VK_OEM_2;                              return true; // /
        case Qt::Key_Colon:        out.vk = VK_OEM_1;      out.shift = true;  return true; // :
        case Qt::Key_Semicolon:    out.vk = VK_OEM_1;                              return true; // ;
        case Qt::Key_Less:         out.vk = VK_OEM_COMMA;  out.shift = true;  return true; // <
        case Qt::Key_Equal:        out.vk = VK_OEM_PLUS;                           return true; // =
        case Qt::Key_Greater:      out.vk = VK_OEM_PERIOD; out.shift = true;  return true; // >
        case Qt::Key_Question:     out.vk = VK_OEM_2;      out.shift = true;  return true; // ?
        case Qt::Key_At:           out.vk = VK_2;          out.shift = true;  return true; // @
        case Qt::Key_BracketLeft:  out.vk = VK_OEM_4;                              return true; // [
        case Qt::Key_Backslash:    out.vk = VK_OEM_5;                              return true; // backslash
        case Qt::Key_BracketRight: out.vk = VK_OEM_6;                              return true; // ]
        case Qt::Key_AsciiCircum:  out.vk = VK_OEM_5;      out.shift = true;  return true; // ^
        case Qt::Key_Underscore:   out.vk = VK_OEM_MINUS;  out.shift = true;  return true; // _
        case Qt::Key_QuoteLeft:    out.vk = VK_OEM_3;                              return true; // `
        case Qt::Key_BraceLeft:    out.vk = VK_OEM_4;                              return true; // {
        case Qt::Key_Bar:          out.vk = VK_OEM_5;                              return true; // |
        case Qt::Key_BraceRight:   out.vk = VK_OEM_6;                              return true; // }
        case Qt::Key_AsciiTilde:   out.vk = VK_OEM_3;                              return true; // ~
        default: break;
    }

    // ---- 特殊鍵 / 修飾鍵 ----
    switch (qtKey) {
        case Qt::Key_Escape:     out.vk = VK_ESCAPE;   return true;
        case Qt::Key_Tab:        out.vk = VK_TAB;      return true;
        case Qt::Key_Backtab:    out.vk = VK_TAB;      out.shift = true; return true;
        case Qt::Key_Backspace:  out.vk = VK_BACK;     return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:      out.vk = VK_RETURN;   return true;
        case Qt::Key_Insert:     out.vk = VK_INSERT;   return true;
        case Qt::Key_Delete:     out.vk = VK_DELETE;   return true;
        case Qt::Key_Pause:      out.vk = VK_PAUSE;    return true;
        case Qt::Key_Print:      out.vk = VK_SNAPSHOT; return true;
        case Qt::Key_Home:       out.vk = VK_HOME;     return true;
        case Qt::Key_End:        out.vk = VK_END;      return true;
        case Qt::Key_Left:       out.vk = VK_LEFT;     return true;
        case Qt::Key_Up:         out.vk = VK_UP;       return true;
        case Qt::Key_Right:      out.vk = VK_RIGHT;    return true;
        case Qt::Key_Down:       out.vk = VK_DOWN;     return true;
        case Qt::Key_PageUp:     out.vk = VK_PRIOR;    return true;
        case Qt::Key_PageDown:   out.vk = VK_NEXT;     return true;
        case Qt::Key_Space:      out.vk = VK_SPACE;    return true;

        case Qt::Key_Shift:      out.vk = VK_SHIFT;    return true;
        case Qt::Key_Control:    out.vk = VK_CONTROL;  return true;
        case Qt::Key_Alt:        out.vk = VK_MENU;     return true;
        case Qt::Key_Meta:       out.vk = VK_LWIN;     return true;
        case Qt::Key_CapsLock:   out.vk = VK_CAPITAL;  return true;
        case Qt::Key_NumLock:    out.vk = VK_NUMLOCK;  return true;
        case Qt::Key_ScrollLock: out.vk = VK_SCROLL;   return true;
        default: break;
    }

    // ---- 字母（Qt 值剛好等於 VK）----
    if (qtKey >= Qt::Key_A && qtKey <= Qt::Key_Z) {
        out.vk = static_cast<quint32>(qtKey);
        return true;
    }

    // ---- 數字（Qt 值剛好等於 VK）----
    if (qtKey >= Qt::Key_0 && qtKey <= Qt::Key_9) {
        out.vk = static_cast<quint32>(qtKey);
        return true;
    }

    // ---- F1 ~ F24 ----
    if (qtKey >= Qt::Key_F1 && qtKey <= Qt::Key_F24) {
        out.vk = static_cast<quint32>(VK_F1)
               + static_cast<quint32>(qtKey - Qt::Key_F1);
        return true;
    }

    out.vk = 0;
    return false;
}

bool g_skipKeyRelease = false;

void sendKeyPress(InputClient* client, int qtKey)
{
    if (!client || !client->isConnected()) return;

    QtKeyMapping m{};
    if (!mapQtKey(qtKey, m) || m.vk == 0) return;

    if (m.shift) {
        client->sendKeyDown(static_cast<int>(VK_SHIFT));
        client->sendKeyDown(static_cast<int>(m.vk));
        client->sendKeyUp(static_cast<int>(m.vk));
        client->sendKeyUp(static_cast<int>(VK_SHIFT));
        g_skipKeyRelease = true;
        return;
    }

    g_skipKeyRelease = false;
    client->sendKeyDown(static_cast<int>(m.vk));
}

void sendKeyRelease(InputClient* client, int qtKey)
{
    if (!client || !client->isConnected()) return;

    QtKeyMapping m{};
    if (!mapQtKey(qtKey, m) || m.vk == 0) return;

    if (g_skipKeyRelease) {
        g_skipKeyRelease = false;
        return;
    }
    if (m.shift) return;

    client->sendKeyUp(static_cast<int>(m.vk));
}

QString buildStatusText(const QString& stream, const QString& input)
{
    auto mark = [](const QString& v) {
        if (v == QLatin1String("connected")) return QString::fromUtf8("OK");
        if (v == QLatin1String("disconnected")) return QString::fromUtf8("X");
        return QString::fromUtf8("--");
    };
    return QString::fromUtf8("Stream: %1   Input: %2")
        .arg(mark(stream), mark(input));
}

// ---------- 畫質 / 解析度 標籤 ----------
QString qualityLabel(const QString& key)
{
    if (key == QLatin1String("fluent"))  return LanguageManager::tr("fluent");
    if (key == QLatin1String("clear"))   return LanguageManager::tr("clear");
    if (key == QLatin1String("custom"))  return LanguageManager::tr("custom");
    if (key == QLatin1String("extreme")) return QString::fromUtf8("極致");
    return key;
}

QString resolutionLabel(const QString& key)
{
    if (key == QLatin1String("auto")) return QString::fromUtf8("跟隨主控端");
    return key;
}

void applyStatsStyle(QLabel* label, bool hover)
{
    if (!label) return;
    const int alpha = hover ? 153 : 77;   // 60% / 30%
    label->setStyleSheet(QString::fromUtf8(
        "QLabel { background: rgba(0, 0, 0, %1); color: #FFFFFF;"
        " border-radius: 4px; padding: 8px;"
        " font-size: 12px; }").arg(alpha));
}

QRect displayedRect(const QLabel* label, int pmW, int pmH)
{
    const QSize ls = label ? label->size() : QSize();
    if (ls.isEmpty() || pmW <= 0 || pmH <= 0) {
        return QRect(0, 0, ls.width(), ls.height());
    }
    const double sc = qMin(double(ls.width()) / double(pmW),
                           double(ls.height()) / double(pmH));
    const int w = qMax(1, int(pmW * sc));
    const int h = qMax(1, int(pmH * sc));
    const int x = (ls.width() - w) / 2;
    const int y = (ls.height() - h) / 2;
    return QRect(x, y, w, h);
}

} // namespace

SessionWindow::SessionWindow(const HostInfo& host, QWidget* parent)
    : QMainWindow(parent)
    , m_host(host)
{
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

SessionWindow::~SessionWindow()
{
    stopStream();
    stopInput();
}

void SessionWindow::buildUi()
{
    auto* central = new QWidget(this);
    auto* layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    setCentralWidget(central);

    m_videoWidget = new QWidget(central);
    m_videoWidget->setStyleSheet("background: black;");
    m_videoWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_videoWidget->setMouseTracking(true);
    layout->addWidget(m_videoWidget, 1);

    auto* videoLayout = new QVBoxLayout(m_videoWidget);
    videoLayout->setContentsMargins(0, 0, 0, 0);
    videoLayout->setSpacing(0);

    m_videoLabel = new QLabel(m_videoWidget);
    m_videoLabel->setAlignment(Qt::AlignCenter);
    m_videoLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_videoLabel->setFocusPolicy(Qt::StrongFocus);
    m_videoLabel->setMouseTracking(true);
    m_videoLabel->setAcceptDrops(true);
    videoLayout->addWidget(m_videoLabel, 1);

    m_videoWidget->installEventFilter(this);
    m_videoLabel->installEventFilter(this);

    // ---------- 全螢幕浮動列 ----------
    m_floatBar = new QWidget(m_videoWidget);
    m_floatBar->setFixedHeight(36);
    m_floatBar->setStyleSheet(
        "QWidget { background: rgba(0, 0, 0, 160); border-radius: 6px; }"
        "QPushButton { color: white; background: transparent; border: none;"
        " padding: 4px 8px; }"
        "QPushButton:hover { background: rgba(255, 255, 255, 40);"
        " border-radius: 4px; }");
    auto* floatLayout = new QHBoxLayout(m_floatBar);
    floatLayout->setContentsMargins(4, 2, 4, 2);
    floatLayout->setSpacing(4);

    m_floatDisconnect = new QPushButton(LanguageManager::tr("disconnect"), m_floatBar);
    m_floatDisconnect->setFocusPolicy(Qt::NoFocus);
    connect(m_floatDisconnect, &QPushButton::clicked, this, &SessionWindow::onExitClicked);
    floatLayout->addWidget(m_floatDisconnect);

    m_floatWindow = new QPushButton(LanguageManager::tr("window"), m_floatBar);
    m_floatWindow->setFocusPolicy(Qt::NoFocus);
    connect(m_floatWindow, &QPushButton::clicked, this, &SessionWindow::onWindowClicked);
    floatLayout->addWidget(m_floatWindow);

    m_floatMenu = new QPushButton(QString::fromUtf8("⋯"), m_floatBar);
    m_floatMenu->setFocusPolicy(Qt::NoFocus);
    connect(m_floatMenu, &QPushButton::clicked, this, [this]() {
        auto* menu = new QMenu(this);
        menu->setAttribute(Qt::WA_DeleteOnClose);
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
        if (m_floatMenu) {
            menu->popup(m_floatMenu->mapToGlobal(QPoint(0, m_floatMenu->height())));
        }
        if (m_videoLabel) m_videoLabel->setFocus();
    });
    floatLayout->addWidget(m_floatMenu);

    m_floatBar->adjustSize();

    // ---------- 自動隱藏計時器 ----------
    m_floatBarTimer = new QTimer(this);
    m_floatBarTimer->setSingleShot(true);
    m_floatBarTimer->setInterval(2500);
    connect(m_floatBarTimer, &QTimer::timeout, this, [this]() {
        setFloatBarVisible(false);
    });

    // ---------- StatsOverlay ----------
    buildStatsOverlay();

    // ---------- 下方資訊列 ----------
    m_statusLabel = new QLabel(central);
    m_statusLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_statusLabel);

    m_infoLabel = new QLabel(central);
    m_infoLabel->setAlignment(Qt::AlignCenter);
    m_infoLabel->setStyleSheet("color: #666; padding: 4px;");
    layout->addWidget(m_infoLabel);

    // ---------- 工具列 ----------
    m_menuBar = addToolBar("SessionMenu");
    m_menuBar->setMovable(false);
    m_menuBar->setFloatable(false);

    auto* btnExit = new QPushButton(LanguageManager::tr("exit_connection"), m_menuBar);
    btnExit->setFocusPolicy(Qt::NoFocus);
    connect(btnExit, &QPushButton::clicked, this, &SessionWindow::onExitClicked);
    m_menuBar->addWidget(btnExit);

    m_btnWindow = new QPushButton(LanguageManager::tr("window"), m_menuBar);
    m_btnWindow->setFocusPolicy(Qt::NoFocus);
    connect(m_btnWindow, &QPushButton::clicked, this, &SessionWindow::onWindowClicked);
    m_menuBar->addWidget(m_btnWindow);

    m_btnFullscreen = new QPushButton(LanguageManager::tr("fullscreen"), m_menuBar);
    m_btnFullscreen->setFocusPolicy(Qt::NoFocus);
    connect(m_btnFullscreen, &QPushButton::clicked, this, &SessionWindow::onFullscreenClicked);
    m_menuBar->addWidget(m_btnFullscreen);

    auto* menuBtn = new QPushButton(QString::fromUtf8("⋯"), m_menuBar);
    menuBtn->setFocusPolicy(Qt::NoFocus);
    connect(menuBtn, &QPushButton::clicked, this, [this, menuBtn]() {
        auto* menu = new QMenu(this);
        menu->setAttribute(Qt::WA_DeleteOnClose);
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
        if (m_videoLabel) m_videoLabel->setFocus();
    });
    m_menuBar->addWidget(menuBtn);

    setProperty("streamState", QString());
    setProperty("inputState", QString());
    setProperty("streamError", QString());
    setProperty("lastMoveMs", qint64(0));
    setProperty("skipNextRelease", false);
    setProperty("lastPmW", 0);
    setProperty("lastPmH", 0);

    refreshStatusText();
}

void SessionWindow::buildStatsOverlay()
{
    if (!m_videoWidget) return;

    m_statsLabel = new QLabel(m_videoWidget);
    m_statsLabel->setText(QString());
    m_statsLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_statsLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_statsLabel->setMargin(8);
    applyStatsStyle(m_statsLabel, false);
    m_statsLabel->setText(statsText());
    m_statsLabel->adjustSize();
    layoutStatsOverlay();

    m_statsTimer = new QTimer(this);
    m_statsTimer->setInterval(500);
    connect(m_statsTimer, &QTimer::timeout, this, &SessionWindow::refreshStatsOverlay);
    m_statsTimer->start();
}

void SessionWindow::layoutStatsOverlay()
{
    if (!m_statsLabel || !m_videoWidget) return;

    m_statsLabel->adjustSize();

    const int margin = 12;
    const int w = m_videoWidget->width();
    const int h = m_videoWidget->height();

    const int x = qMax(margin, w - m_statsLabel->width() - margin);
    const int y = qMax(margin, h - m_statsLabel->height() - margin);

    m_statsLabel->move(x, y);
    m_statsLabel->raise();
    m_statsLabel->show();
}

QString SessionWindow::statsText() const
{
    QString actual;
    if (m_actualSize.isValid() && !m_actualSize.isEmpty()) {
        actual = QString("%1x%2").arg(m_actualSize.width()).arg(m_actualSize.height());
    } else {
        actual = QStringLiteral("--");
    }

    const QString req = resolutionLabel(m_resolution);
    const QString qLabel = qualityLabel(m_quality);

    // 串流管线固定是 H.264，直接显示真实编码
    return QString::fromUtf8("H.264   %1 → %2\n"
                             "%3\n"
                             "%4 FPS   %5 %6 ms\n"
                             "%7 Mbps")
        .arg(actual, req)
        .arg(qLabel)
        .arg(m_shownFps, 0, 'f', 1)
        .arg(QString::fromUtf8("延遲"))
        .arg(m_shownDecodeMs, 0, 'f', 1)
        .arg(m_shownMbps, 0, 'f', 1);
}

void SessionWindow::refreshStatsOverlay()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    // 清掉 1 秒以外的旧数据
    while (!m_statWindow.isEmpty() && now - m_statWindow.first().tMs > 1000) {
        m_statWindow.removeFirst();
    }
    // 防止异常情况下无限增长
    while (m_statWindow.size() > 600) {
        m_statWindow.removeFirst();
    }

    const int n = m_statWindow.size();

    if (n <= 0) {
        m_shownFps = 0.0;
        m_shownMbps = 0.0;
        m_shownDecodeMs = 0.0;
    } else {
        qint64 bytes = 0;
        qint64 decodeSum = 0;
        int decodeCount = 0;
        for (const FrameStat& s : m_statWindow) {
            bytes += s.bytes;
            if (s.decodeMs > 0) {
                decodeSum += s.decodeMs;
                ++decodeCount;
            }
        }

        double span = 1.0;
        if (n >= 2) {
            span = double(m_statWindow.last().tMs - m_statWindow.first().tMs) / 1000.0;
            if (span < 0.05) span = 0.05;
        }

        m_shownFps = double(n) / span;
        m_shownMbps = (double(bytes) * 8.0) / (span * 1000000.0);
        m_shownDecodeMs = decodeCount > 0
                        ? double(decodeSum) / double(decodeCount)
                        : 0.0;
    }

    if (m_statsLabel) {
        m_statsLabel->setText(statsText());
        layoutStatsOverlay();
    }
}

void SessionWindow::refreshStatusText()
{
    if (!m_statusLabel) return;

    const QString err = property("streamError").toString();
    if (!err.isEmpty()) {
        m_statusLabel->setText(err);
        return;
    }

    const QString s = property("streamState").toString();
    const QString i = property("inputState").toString();
    m_statusLabel->setText(buildStatusText(s, i));
}

void SessionWindow::applyLanguage()
{
    setWindowTitle("RemoteControl - " + m_host.displayName());
    if (m_btnWindow) m_btnWindow->setText(LanguageManager::tr("window"));
    if (m_btnFullscreen) m_btnFullscreen->setText(LanguageManager::tr("fullscreen"));
    if (m_floatDisconnect) m_floatDisconnect->setText(LanguageManager::tr("disconnect"));
    if (m_floatWindow) m_floatWindow->setText(LanguageManager::tr("window"));
    if (m_floatBar) m_floatBar->adjustSize();

    if (m_infoLabel) {
        m_infoLabel->setText(QString("%1 • %2 • %3 • %4")
            .arg(resolutionLabel(m_resolution))
            .arg(QString::number(m_fps))
            .arg(qualityLabel(m_quality))
            .arg(m_host.encoder));
    }

    refreshStatusText();

    if (m_statsLabel) {
        m_statsLabel->setText(statsText());
        layoutStatsOverlay();
    }

    updateFloatBar();
}

void SessionWindow::setFullscreen(bool value)
{
    if (m_fullscreen == value) return;

    m_fullscreen = value;

    if (m_fullscreen) {
        setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
        showFullScreen();
    } else {
        setWindowFlags(Qt::Window);
        showNormal();
    }

    applyFullscreenLayout();
    applyLanguage();

    if (m_videoLabel) {
        m_videoLabel->setFocus();
    }
}

void SessionWindow::applyFullscreenLayout()
{
    if (m_menuBar)      m_menuBar->setVisible(!m_fullscreen);
    if (m_statusLabel)  m_statusLabel->setVisible(!m_fullscreen);
    if (m_infoLabel)    m_infoLabel->setVisible(!m_fullscreen);

    if (m_fullscreen) {
        updateFloatBar();
    } else {
        setFloatBarVisible(false);
    }
}

bool SessionWindow::isFullscreen() const
{
    return m_fullscreen;
}

void SessionWindow::setResolution(const QString& value)
{
    m_resolution = value;
    SettingsManager::instance().setDefaultResolution(value);
    applyLanguage();
}

QString SessionWindow::resolution() const
{
    return m_resolution;
}

void SessionWindow::setFps(int value)
{
    m_fps = value;
    SettingsManager::instance().setDefaultFps(value);
    applyLanguage();
}

int SessionWindow::fps() const
{
    return m_fps;
}

void SessionWindow::setQuality(const QString& value)
{
    m_quality = value;
    SettingsManager::instance().setDefaultQuality(value);
    applyLanguage();
}

QString SessionWindow::quality() const
{
    return m_quality;
}

HostInfo SessionWindow::host() const
{
    return m_host;
}

void SessionWindow::disconnectHost()
{
    close();
}

void SessionWindow::onExitClicked()
{
    emit disconnected();
    close();
}

void SessionWindow::onFullscreenClicked()
{
    setFullscreen(true);
}

void SessionWindow::onWindowClicked()
{
    setFullscreen(false);
}

void SessionWindow::onResolutionClicked()
{
    QStringList items = {
        resolutionLabel("auto"),
        "3840x2160",
        "2560x1440",
        "1920x1080",
        "1280x720"
    };
    QStringList keys = {
        "auto",
        "3840x2160",
        "2560x1440",
        "1920x1080",
        "1280x720"
    };
    int current = keys.indexOf(m_resolution);
    if (current < 0) current = 0;

    bool ok = false;
    QString value = QInputDialog::getItem(this, LanguageManager::tr("resolution"),
        LanguageManager::tr("resolution"), items, current, false, &ok);
    if (ok && !value.isEmpty()) {
        const int idx = items.indexOf(value);
        if (idx >= 0) setResolution(keys.at(idx));
    }
}

void SessionWindow::onFpsClicked()
{
    QStringList items = {"30", "60", "120", "144"};
    int current = items.indexOf(QString::number(m_fps));
    if (current < 0) current = 0;

    bool ok = false;
    QString value = QInputDialog::getItem(this, LanguageManager::tr("fps"),
        LanguageManager::tr("fps"), items, current, false, &ok);
    if (ok && !value.isEmpty()) {
        const int idx = items.indexOf(value);
        if (idx >= 0) setFps(items.at(idx).toInt());
    }
}

void SessionWindow::onQualityClicked()
{
    QStringList items = {
        LanguageManager::tr("fluent"),
        LanguageManager::tr("clear"),
        QString::fromUtf8("極致"),
        LanguageManager::tr("custom")
    };
    QStringList keys = {"fluent", "clear", "extreme", "custom"};

    int current = keys.indexOf(m_quality);
    if (current < 0) current = 1;

    bool ok = false;
    QString value = QInputDialog::getItem(this, LanguageManager::tr("quality"),
        LanguageManager::tr("quality"), items, current, false, &ok);
    if (ok && !value.isEmpty()) {
        const int idx = items.indexOf(value);
        if (idx < 0) return;
        const QString key = keys.at(idx);

        // 前三档是预设，自动套用解析度 + FPS；自定义档不动
        if (key == QLatin1String("fluent")) {
            setFps(30);
            setResolution(QStringLiteral("1280x720"));
        } else if (key == QLatin1String("clear")) {
            setFps(30);
            setResolution(QStringLiteral("1920x1080"));
        } else if (key == QLatin1String("extreme")) {
            setFps(60);
            setResolution(QStringLiteral("2560x1440"));
        }
        setQuality(key);
    }
}

void SessionWindow::onFileTransferClicked()
{
    QMessageBox::information(this, LanguageManager::tr("file_transfer"),
        m_host.displayName());
}

void SessionWindow::onClipboardClicked()
{
    QMessageBox::information(this, LanguageManager::tr("clipboard"),
        m_host.displayName());
}

void SessionWindow::onAudioClicked()
{
    QMessageBox::information(this, LanguageManager::tr("audio"),
        m_host.displayName());
}

void SessionWindow::startStream()
{
    m_client = new StreamClient(this);
    m_client->setFps(m_fps);

    connect(m_client, &StreamClient::frameBytesReceived,
            this, &SessionWindow::onFrameBytesReceived);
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

void SessionWindow::stopStream()
{
    if (m_client) {
        m_client->disconnectFromHost();
        m_client->deleteLater();
        m_client = nullptr;
    }
}

void SessionWindow::startInput()
{
    m_inputClient = new InputClient(this);
    connect(m_inputClient, &InputClient::connected,
            this, &SessionWindow::onInputConnected);
    connect(m_inputClient, &InputClient::disconnected,
            this, &SessionWindow::onInputDisconnected);
    connect(m_inputClient, &InputClient::errorOccurred,
            this, &SessionWindow::onStreamError);

    m_inputClient->connectToHost(m_host.ip, InputClient::PORT,
                                 QSysInfo::machineHostName());
}

void SessionWindow::stopInput()
{
    if (m_inputClient) {
        m_inputClient->disconnectFromHost();
        m_inputClient->deleteLater();
        m_inputClient = nullptr;
    }
}

void SessionWindow::updateFloatBar()
{
    if (!m_floatBar) return;

    if (!m_fullscreen || !m_floatBarVisible || !m_videoWidget) {
        m_floatBar->hide();
        return;
    }

    m_floatBar->adjustSize();

    const int margin = 10;
    const int x = qMax(margin,
                       m_videoWidget->width() - m_floatBar->width() - margin);
    m_floatBar->move(x, margin);
    m_floatBar->show();
    m_floatBar->raise();
}

void SessionWindow::setFloatBarVisible(bool show)
{
    if (!m_floatBar) return;

    if (!m_fullscreen) show = false;

    if (show) {
        m_floatBarVisible = true;
        updateFloatBar();
        if (m_floatBarTimer) m_floatBarTimer->start();
        return;
    }

    m_floatBarVisible = false;
    m_floatBar->hide();
    if (m_floatBarTimer) m_floatBarTimer->stop();
}

quint32 SessionWindow::qtKeyToVk(int qtKey) const
{
    QtKeyMapping m{};
    if (mapQtKey(qtKey, m) && m.vk != 0) {
        return m.vk;
    }
    return static_cast<quint32>(qtKey);
}

QPoint SessionWindow::mapToVideo(const QPoint& pos) const
{
    if (!m_videoLabel) return QPoint(0, 0);

    const int pmW = property("lastPmW").toInt();
    const int pmH = property("lastPmH").toInt();
    const QRect r = displayedRect(m_videoLabel, pmW, pmH);
    if (r.width() <= 0 || r.height() <= 0) {
        return QPoint(0, 0);
    }

    double nx = double(pos.x() - r.x()) / double(r.width());
    double ny = double(pos.y() - r.y()) / double(r.height());
    if (nx < 0.0) nx = 0.0;
    if (nx > 1.0) nx = 1.0;
    if (ny < 0.0) ny = 0.0;
    if (ny > 1.0) ny = 1.0;

    return QPoint(qRound(nx * 10000.0), qRound(ny * 10000.0));
}

void SessionWindow::sendMouseAt(const QPoint& pos, int type, int button, int wheelDelta)
{
    if (!m_inputClient || !m_videoLabel) return;
    if (!m_inputClient->isConnected()) return;

    const QPoint mapped = mapToVideo(pos);
    const double nx = mapped.x() / 10000.0;
    const double ny = mapped.y() / 10000.0;

    if (type == 0) m_inputClient->sendMouseMove(nx, ny);
    else if (type == 1) m_inputClient->sendMouseDown(nx, ny, button);
    else if (type == 2) m_inputClient->sendMouseUp(nx, ny, button);
    else if (type == 3) m_inputClient->sendMouseWheel(nx, ny, wheelDelta);
}

bool SessionWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched != m_videoLabel && watched != m_videoWidget) {
        return QMainWindow::eventFilter(watched, event);
    }

    switch (event->type()) {
        case QEvent::MouseButtonPress: {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() != Qt::LeftButton
                && me->button() != Qt::RightButton
                && me->button() != Qt::MiddleButton) {
                break;
            }
            if (m_videoLabel) m_videoLabel->setFocus();
            const int btn = me->button() == Qt::LeftButton ? 0
                          : me->button() == Qt::RightButton ? 1 : 2;
            m_pressedButton = btn;
            setProperty("skipNextRelease", false);
            sendMouseAt(me->position().toPoint(), 1, btn, 0);
            return true;
        }
        case QEvent::MouseButtonDblClick: {
            auto* me = static_cast<QMouseEvent*>(event);
            const int btn = me->button() == Qt::LeftButton ? 0
                          : me->button() == Qt::RightButton ? 1 : 2;
            sendMouseAt(me->position().toPoint(), 1, btn, 0);
            sendMouseAt(me->position().toPoint(), 2, btn, 0);
            setProperty("skipNextRelease", true);
            return true;
        }
        case QEvent::MouseButtonRelease: {
            auto* me = static_cast<QMouseEvent*>(event);
            const int btn = me->button() == Qt::LeftButton ? 0
                          : me->button() == Qt::RightButton ? 1 : 2;
            m_pressedButton = -1;

            if (property("skipNextRelease").toBool()) {
                setProperty("skipNextRelease", false);
                return true;
            }
            sendMouseAt(me->position().toPoint(), 2, btn, 0);
            return true;
        }
        case QEvent::MouseMove: {
            auto* me = static_cast<QMouseEvent*>(event);

            // 把坐标换算到 m_videoWidget 坐标系
            QPoint pInWidget = me->position().toPoint();
            if (watched == m_videoLabel && m_videoLabel && m_videoWidget) {
                pInWidget = m_videoLabel->mapTo(m_videoWidget, me->position().toPoint());
            }

            // ---- StatsOverlay 悬停判断（不受节流影响）----
            if (m_statsLabel && m_statsLabel->isVisible()) {
                const bool over = m_statsLabel->geometry().contains(pInWidget);
                if (over != m_statsHovered) {
                    m_statsHovered = over;
                    applyStatsStyle(m_statsLabel, over);
                }
            } else if (m_statsHovered) {
                m_statsHovered = false;
            }

            // ---- 全螢幕顶部感应：浮出浮动列 ----
            if (m_fullscreen) {
                if (pInWidget.y() <= 60) {
                    setFloatBarVisible(true);
                } else if (m_floatBarVisible && m_floatBarTimer) {
                    // 滑鼠还在动就续命 2.5 秒
                    m_floatBarTimer->start();
                }
            }

            // ---- 节流后的远端鼠标移动 ----
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            const qint64 last = property("lastMoveMs").toLongLong();
            if (now - last < 12) {
                return true;
            }
            setProperty("lastMoveMs", now);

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
            sendKeyPress(m_inputClient, ke->key());
            return true;
        }
        case QEvent::KeyRelease: {
            auto* ke = static_cast<QKeyEvent*>(event);
            sendKeyRelease(m_inputClient, ke->key());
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
            if (m_inputClient && m_inputClient->isConnected()) {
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

void SessionWindow::keyPressEvent(QKeyEvent* event)
{
    sendKeyPress(m_inputClient, event->key());
    event->accept();
}

void SessionWindow::keyReleaseEvent(QKeyEvent* event)
{
    sendKeyRelease(m_inputClient, event->key());
    event->accept();
}

void SessionWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    layoutStatsOverlay();
    updateFloatBar();
}

void SessionWindow::onFrameBytesReceived(qint64 bytes)
{
    if (bytes > 0) {
        m_pendingBytes += bytes;
    }
}

void SessionWindow::onFrameReceived(const QImage& frame)
{
    if (!m_videoLabel || frame.isNull()) return;

    const qint64 t0 = QDateTime::currentMSecsSinceEpoch();

    QPixmap pix = QPixmap::fromImage(frame);
    const QSize target = m_videoLabel->size();
    if (!pix.isNull() && !target.isEmpty()) {
        pix = pix.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    const qint64 decodeMs = QDateTime::currentMSecsSinceEpoch() - t0;

    setProperty("lastPmW", pix.width());
    setProperty("lastPmH", pix.height());

    m_actualSize = frame.size();

    FrameStat s;
    s.tMs = t0;
    s.bytes = m_pendingBytes;
    s.decodeMs = decodeMs;
    m_pendingBytes = 0;
    m_statWindow.append(s);

    // 防止异常情况下无限增长
    while (m_statWindow.size() > 600) {
        m_statWindow.removeFirst();
    }

    m_shownDecodeMs = double(decodeMs);

    m_videoLabel->setPixmap(pix);
    updateFloatBar();
}

void SessionWindow::onStreamConnected()
{
    setProperty("streamState", QStringLiteral("connected"));
    setProperty("streamError", QString());
    refreshStatusText();
}

void SessionWindow::onStreamDisconnected()
{
    setProperty("streamState", QStringLiteral("disconnected"));
    refreshStatusText();
}

void SessionWindow::onStreamError(const QString& message)
{
    setProperty("streamError", message);
    refreshStatusText();
}

void SessionWindow::onInputConnected()
{
    setProperty("inputState", QStringLiteral("connected"));
    refreshStatusText();
    if (m_videoLabel) m_videoLabel->setFocus();
}

void SessionWindow::onInputDisconnected()
{
    setProperty("inputState", QStringLiteral("disconnected"));
    refreshStatusText();
}
