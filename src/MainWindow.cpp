#include "MainWindow.h"

#include <QToolBar>
#include <QLineEdit>
#include <QPushButton>
#include <QListWidget>
#include <QListWidgetItem>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QSplitter>
#include <QFrame>
#include <QMessageBox>
#include <QInputDialog>
#include <QDialog>
#include <QFormLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QSpinBox>
#include <QDialogButtonBox>
#include <QSettings>
#include <QSysInfo>
#include <QBrush>
#include <QColor>
#include <algorithm>

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent) {
    setWindowTitle("RemoteControl");
    resize(1024, 640);
    setMinimumSize(800, 600);

    buildUi();
    applyLanguage();

    m_discovery = new DiscoveryManager(this);
    HostInfo local;
    local.id = SettingsManager::instance().deviceId();
    local.name = QSysInfo::machineHostName();
    local.os = QStringLiteral("Windows");
    local.encoder = QStringLiteral("auto");
    local.port = DiscoveryManager::PORT;
    m_discovery->setLocalHost(local);

    connect(m_discovery, &DiscoveryManager::hostsUpdated,
            this, &MainWindow::onHostsUpdated);
    connect(m_discovery, &DiscoveryManager::hostDiscovered,
            this, &MainWindow::onHostDiscovered);
    connect(m_discovery, &DiscoveryManager::hostRemoved,
            this, &MainWindow::onHostRemoved);

    m_sessionManager = new SessionManager(this);

    m_streamServer = new StreamServer(this);
    m_streamServer->setFps(SettingsManager::instance().defaultFps());
    m_streamServer->start();

    m_inputServer = new InputServer(this);
    connect(m_inputServer, &InputServer::clientConnected,
            this, &MainWindow::onInputClientConnected);
    connect(m_inputServer, &InputServer::clientDisconnected,
            this, &MainWindow::onInputClientDisconnected);
    m_inputServer->start();

    m_controlOverlay = new ControlOverlay(this);
    connect(m_controlOverlay, &ControlOverlay::disconnectClicked,
            this, &MainWindow::onControlOverlayDisconnectClicked);

    m_discovery->start();
    refreshHosts();
}

MainWindow::~MainWindow() {
    if (m_streamServer) m_streamServer->stop();
    if (m_inputServer) m_inputServer->stop();
    if (m_discovery) m_discovery->stop();
}

void MainWindow::buildUi() {
    m_toolbar = addToolBar("Toolbar");
    m_toolbar->setMovable(false);

    auto* logo = new QLabel("RemoteControl", m_toolbar);
    logo->setStyleSheet("font-weight: bold; font-size: 16px;");
    m_toolbar->addWidget(logo);

    m_search = new QLineEdit(m_toolbar);
    m_search->setPlaceholderText(LanguageManager::tr("search"));
    m_search->setClearButtonEnabled(true);
    m_search->setMinimumWidth(200);
    connect(m_search, &QLineEdit::textChanged,
            this, &MainWindow::onSearchChanged);
    m_toolbar->addWidget(m_search);

    m_btnAdd = new QPushButton(LanguageManager::tr("add"), m_toolbar);
    connect(m_btnAdd, &QPushButton::clicked, this, &MainWindow::onAddClicked);
    m_toolbar->addWidget(m_btnAdd);

    m_btnRefresh = new QPushButton(LanguageManager::tr("refresh"), m_toolbar);
    connect(m_btnRefresh, &QPushButton::clicked, this, &MainWindow::onRefreshClicked);
    m_toolbar->addWidget(m_btnRefresh);

    m_btnLang = new QPushButton("繁", m_toolbar);
    connect(m_btnLang, &QPushButton::clicked, this, &MainWindow::onLanguageClicked);
    m_toolbar->addWidget(m_btnLang);

    m_btnSettings = new QPushButton(LanguageManager::tr("settings"), m_toolbar);
    connect(m_btnSettings, &QPushButton::clicked, this, &MainWindow::onSettingsClicked);
    m_toolbar->addWidget(m_btnSettings);

    m_btnDisconnect = new QPushButton(LanguageManager::tr("disconnect"), m_toolbar);
    connect(m_btnDisconnect, &QPushButton::clicked, this, &MainWindow::onDisconnectClicked);
    m_toolbar->addWidget(m_btnDisconnect);
    m_btnDisconnect->setVisible(false);

    auto* central = new QWidget(this);
    auto* mainLayout = new QVBoxLayout(central);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    setCentralWidget(central);

    m_splitter = new QSplitter(Qt::Horizontal, central);
    mainLayout->addWidget(m_splitter);
    m_splitter->setHandleWidth(6);
    m_splitter->setChildrenCollapsible(false);

    auto* leftPanel = new QWidget(m_splitter);
    auto* leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setContentsMargins(8, 8, 8, 8);
    leftLayout->setSpacing(8);

    m_localCard = new QFrame(leftPanel);
    m_localCard->setStyleSheet(
        "QFrame { border: 1px solid #ccc; border-radius: 8px; "
        "padding: 8px; background: #f8fafc; }");
    auto* localLayout = new QVBoxLayout(m_localCard);
    m_localNameLabel = new QLabel(QSysInfo::machineHostName(), m_localCard);
    m_localNameLabel->setStyleSheet("font-weight: bold;");
    m_localInfoLabel = new QLabel("Windows • auto", m_localCard);
    m_localInfoLabel->setStyleSheet("color: #666;");
    localLayout->addWidget(m_localNameLabel);
    localLayout->addWidget(m_localInfoLabel);
    auto* localBtn = new QPushButton(LanguageManager::tr("local"), m_localCard);
    connect(localBtn, &QPushButton::clicked, this, &MainWindow::onLocalCardClicked);
    localLayout->addWidget(localBtn);
    leftLayout->addWidget(m_localCard);

    auto* onlineLabel = new QLabel(LanguageManager::tr("online"), leftPanel);
    onlineLabel->setStyleSheet("font-weight: bold;");
    leftLayout->addWidget(onlineLabel);

    m_hostList = new QListWidget(leftPanel);
    connect(m_hostList, &QListWidget::itemClicked,
            this, &MainWindow::onHostListItemClicked);
    leftLayout->addWidget(m_hostList, 1);

    auto* rightPanel = new QWidget(m_splitter);
    auto* rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->setContentsMargins(8, 8, 8, 8);
    rightLayout->setSpacing(8);

    m_thumbScroll = new QScrollArea(rightPanel);
    m_thumbScroll->setWidgetResizable(true);
    m_thumbScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_thumbContainer = new QWidget(m_thumbScroll);
    m_thumbLayout = new QVBoxLayout(m_thumbContainer);
    m_thumbLayout->setContentsMargins(0, 0, 0, 0);
    m_thumbLayout->setSpacing(8);
    m_thumbScroll->setWidget(m_thumbContainer);
    rightLayout->addWidget(m_thumbScroll, 1);

    m_versionLabel = new QLabel("RemoteControl v0.8", rightPanel);
    m_versionLabel->setAlignment(Qt::AlignRight | Qt::AlignBottom);
    m_versionLabel->setStyleSheet("color: #888;");
    rightLayout->addWidget(m_versionLabel);

    m_splitter->setSizes({320, 704});
}

void MainWindow::applyLanguage() {
    auto& settings = SettingsManager::instance();
    LanguageManager::setCurrent(settings.language());

    Lang cur = LanguageManager::current();
    m_btnLang->setText(cur == Lang::ZH_TW ? "繁"
                       : cur == Lang::ZH_CN ? "簡" : "EN");

    m_search->setPlaceholderText(LanguageManager::tr("search"));
    m_btnAdd->setText(LanguageManager::tr("add"));
    m_btnRefresh->setText(LanguageManager::tr("refresh"));
    m_btnSettings->setText(LanguageManager::tr("settings"));
    if (m_btnDisconnect) m_btnDisconnect->setText(LanguageManager::tr("disconnect"));
    m_versionLabel->setText("RemoteControl v0.8");

    rebuildHostList();
    rebuildThumbnails();
    refreshBeingControlledUi();
}

void MainWindow::refreshHosts() {
    if (m_discovery) m_discovery->requestRefresh();
    rebuildHostList();
    rebuildThumbnails();
}

void MainWindow::connectToHost(const HostInfo& host) {
    if (m_beingControlled) return;
    const HostInfo hostCopy = host;
    showPasswordAndConnect(hostCopy);
}

void MainWindow::setSelectedHost(const QString& hostId) {
    m_selectedHostId = hostId;
    updateSelectionHighlight();
}

void MainWindow::setBeingControlled(bool value, const QString& controllerName) {
    m_beingControlled = value;
    m_controllerName = value ? controllerName : QString();
    if (m_controlOverlay) {
        if (value) {
            m_controlOverlay->showForController(m_controllerName, 10000);
        } else {
            m_controlOverlay->hideOverlay();
        }
    }
    refreshBeingControlledUi();
}

void MainWindow::refreshBeingControlledUi() {
    const bool locked = m_beingControlled;
    if (m_btnDisconnect) m_btnDisconnect->setVisible(locked);
    if (m_search) m_search->setEnabled(!locked);
    if (m_btnAdd) m_btnAdd->setEnabled(!locked);
    if (m_btnRefresh) m_btnRefresh->setEnabled(!locked);
    if (m_btnLang) m_btnLang->setEnabled(!locked);
    if (m_btnSettings) m_btnSettings->setEnabled(!locked);
    if (m_hostList) m_hostList->setEnabled(!locked);
    rebuildHostList();
    rebuildThumbnails();
}

void MainWindow::onSearchChanged(const QString& text) {
    m_searchText = text;
    rebuildHostList();
    rebuildThumbnails();
}

void MainWindow::onAddClicked() {
    if (m_beingControlled) return;
    bool ok = false;
    QString ip = QInputDialog::getText(this, LanguageManager::tr("add"),
                                       "IP:", QLineEdit::Normal, "", &ok);
    if (!ok || ip.trimmed().isEmpty()) return;
    if (m_discovery) m_discovery->addManualHost(ip.trimmed());
    refreshHosts();
}

void MainWindow::onRefreshClicked() {
    if (m_beingControlled) return;
    refreshHosts();
}

void MainWindow::onLanguageClicked() {
    Lang cur = LanguageManager::current();
    Lang next = (cur == Lang::ZH_TW) ? Lang::ZH_CN
               : (cur == Lang::ZH_CN) ? Lang::EN : Lang::ZH_TW;
    SettingsManager::instance().setLanguage(next);
    applyLanguage();
}

void MainWindow::onSettingsClicked() {
    if (m_beingControlled) return;
    auto& s = SettingsManager::instance();
    QDialog dlg(this);
    dlg.setWindowTitle(LanguageManager::tr("settings"));
    dlg.resize(420, 480);

    auto* form = new QFormLayout(&dlg);

    auto* pw = new QLineEdit(&dlg);
    pw->setEchoMode(QLineEdit::Password);
    pw->setPlaceholderText("SHA-256");
    form->addRow("Password:", pw);

    auto* res = new QComboBox(&dlg);
    res->addItems({"1920x1080", "2560x1440", "3840x2160", "1280x720"});
    res->setCurrentText(s.defaultResolution());
    form->addRow(LanguageManager::tr("resolution"), res);

    auto* fps = new QComboBox(&dlg);
    fps->addItems({"15", "30", "60", "120"});
    fps->setCurrentText(QString::number(s.defaultFps()));
    form->addRow(LanguageManager::tr("fps"), fps);

    auto* quality = new QComboBox(&dlg);
    quality->addItem(LanguageManager::tr("fluent"), "fluent");
    quality->addItem(LanguageManager::tr("clear"), "clear");
    quality->addItem(LanguageManager::tr("custom"), "custom");
    int qi = quality->findData(s.defaultQuality());
    if (qi >= 0) quality->setCurrentIndex(qi);
    form->addRow(LanguageManager::tr("quality"), quality);

    auto* maxConn = new QSpinBox(&dlg);
    maxConn->setRange(1, 8);
    maxConn->setValue(s.maxConnections());
    form->addRow("Max Connections:", maxConn);

    auto* autoPreview = new QCheckBox(&dlg);
    autoPreview->setChecked(s.autoPreview());
    form->addRow("Auto Preview:", autoPreview);

    QSettings qs("SnakeDu", "RemoteControl");
    auto* autostart = new QCheckBox(&dlg);
    autostart->setChecked(qs.value("ui/autostart", false).toBool());
    form->addRow("Autostart:", autostart);

    auto* port = new QSpinBox(&dlg);
    port->setRange(1000, 65535);
    port->setValue(qs.value("discovery/port", 45454).toInt());
    form->addRow("Discovery Port:", port);

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    if (dlg.exec() != QDialog::Accepted) return;

    s.setLocalPassword(pw->text());
    s.setDefaultResolution(res->currentText());
    s.setDefaultFps(fps->currentText().toInt());
    s.setDefaultQuality(quality->currentData().toString());
    s.setMaxConnections(maxConn->value());
    s.setAutoPreview(autoPreview->isChecked());
    qs.setValue("ui/autostart", autostart->isChecked());
    qs.setValue("discovery/port", port->value());
}

void MainWindow::onHostListItemClicked(QListWidgetItem* item) {
    if (m_beingControlled) return;
    QString id = item->data(Qt::UserRole).toString();
    if (id.isEmpty()) return;
    HostInfo copy;
    bool found = false;
    for (const HostInfo& h : m_hosts) {
        if (h.id == id) { copy = h; found = true; break; }
    }
    if (!found) return;
    setSelectedHost(copy.id);
    connectToHost(copy);
}

void MainWindow::onThumbnailClicked(const QString& hostId) {
    if (m_beingControlled) return;
    HostInfo copy;
    bool found = false;
    for (const HostInfo& h : m_hosts) {
        if (h.id == hostId) { copy = h; found = true; break; }
    }
    if (!found) return;
    setSelectedHost(copy.id);
    connectToHost(copy);
}

void MainWindow::onHostsUpdated(const QVector<HostInfo>& hosts) {
    m_hosts = hosts;
    rebuildHostList();
    rebuildThumbnails();
}

void MainWindow::onHostDiscovered(const HostInfo& host) {
    bool found = false;
    for (const HostInfo& h : m_hosts) {
        if (h.id == host.id) { found = true; break; }
    }
    if (!found) m_hosts.append(host);
    rebuildHostList();
    rebuildThumbnails();
}

void MainWindow::onHostRemoved(const QString& hostId) {
    QVector<HostInfo> filtered;
    for (const HostInfo& h : m_hosts) {
        if (h.id != hostId) filtered.append(h);
    }
    m_hosts = filtered;
    rebuildHostList();
    rebuildThumbnails();
}

void MainWindow::onLocalCardClicked() {
    HostInfo local = m_discovery ? m_discovery->localHost() : HostInfo{};
    QMessageBox::information(this, LanguageManager::tr("local"),
        QString("%1\n%2 • %3 • %4").arg(local.displayName())
            .arg(local.ip).arg(local.os).arg(local.encoder));
}

void MainWindow::onDisconnectClicked() {
    if (m_inputServer) m_inputServer->disconnectClients();
    if (m_streamServer) {
        m_streamServer->stop();
        m_streamServer->start();
    }
    setBeingControlled(false, QString());
}

void MainWindow::onInputClientConnected(const QString& controllerName) {
    setBeingControlled(true, controllerName);
}

void MainWindow::onInputClientDisconnected() {
    if (m_inputServer && m_inputServer->clientCount() == 0) {
        setBeingControlled(false, QString());
    }
}

void MainWindow::onControlOverlayDisconnectClicked() {
    onDisconnectClicked();
}

void MainWindow::rebuildHostList() {
    if (!m_hostList) return;
    m_hostList->clear();

    int visible = 0;
    for (const HostInfo& h : m_hosts) {
        if (!m_searchText.isEmpty()
            && !h.name.contains(m_searchText, Qt::CaseInsensitive)
            && !h.ip.contains(m_searchText, Qt::CaseInsensitive)) continue;

        auto* item = new QListWidgetItem(h.displayName());
        item->setData(Qt::UserRole, h.id);
        if (h.id == m_selectedHostId) {
            item->setBackground(QBrush(QColor("#dbeafe")));
        }
        m_hostList->addItem(item);
        ++visible;
    }
    if (visible == 0) {
        auto* item = new QListWidgetItem(LanguageManager::tr("no_hosts"));
        item->setData(Qt::UserRole, "");
        m_hostList->addItem(item);
    }
}

void MainWindow::rebuildThumbnails() {
    if (!m_thumbLayout) return;
    while (m_thumbLayout->count() > 0) {
        QLayoutItem* item = m_thumbLayout->takeAt(0);
        if (!item) break;
        QWidget* w = item->widget();
        delete item;
        if (w) w->deleteLater();
    }

    int visible = 0;
    for (const HostInfo& h : m_hosts) {
        if (!m_searchText.isEmpty()
            && !h.name.contains(m_searchText, Qt::CaseInsensitive)
            && !h.ip.contains(m_searchText, Qt::CaseInsensitive)) continue;

        auto* btn = new QPushButton(
            QString("%1\n%2\n%3 • 16:9").arg(h.displayName())
                .arg(h.ip).arg(h.encoder), m_thumbContainer);
        btn->setMinimumHeight(180);
        btn->setEnabled(!m_beingControlled);
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        if (h.id == m_selectedHostId) {
            btn->setStyleSheet(
                "border: 2px solid #2563eb; background: #eff6ff;");
        } else {
            btn->setStyleSheet(
                "border: 1px solid #ccc; background: #f8fafc;");
        }
        QString hostId = h.id;
        connect(btn, &QPushButton::clicked, this, [this, hostId]() {
            onThumbnailClicked(hostId);
        });
        m_thumbLayout->addWidget(btn);
        ++visible;
    }
    if (visible == 0) {
        auto* label = new QLabel(LanguageManager::tr("no_hosts"), m_thumbContainer);
        label->setAlignment(Qt::AlignCenter);
        m_thumbLayout->addWidget(label);
    }
    m_thumbLayout->addStretch();
}

void MainWindow::updateSelectionHighlight() {
    for (int i = 0; i < m_hostList->count(); ++i) {
        auto* item = m_hostList->item(i);
        if (item->data(Qt::UserRole).toString() == m_selectedHostId) {
            item->setBackground(QBrush(QColor("#dbeafe")));
        } else {
            item->setBackground(QBrush(QColor(Qt::white)));
        }
    }
    rebuildThumbnails();
}

void MainWindow::showPasswordAndConnect(const HostInfo& host) {
    if (m_beingControlled) return;
    const HostInfo hostCopy = host;
    auto& s = SettingsManager::instance();
    QString key = hostCopy.id.isEmpty() ? hostCopy.ip : hostCopy.id;

    QDialog dlg(this);
    dlg.setWindowTitle(hostCopy.displayName());
    auto* layout = new QVBoxLayout(&dlg);
    auto* pw = new QLineEdit(&dlg);
    pw->setEchoMode(QLineEdit::Password);
    pw->setText(s.rememberedPassword(key));
    layout->addWidget(new QLabel(LanguageManager::tr("password"), &dlg));
    layout->addWidget(pw);
    auto* remember = new QCheckBox(LanguageManager::tr("remember"), &dlg);
    remember->setChecked(!s.rememberedPassword(key).isEmpty());
    layout->addWidget(remember);

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    if (dlg.exec() != QDialog::Accepted) return;
    s.saveRememberedPassword(key, pw->text(), remember->isChecked());

    openSessionWindow(hostCopy);
}

void MainWindow::openSessionWindow(const HostInfo& host) {
    if (m_beingControlled || !m_sessionManager) return;
    const HostInfo hostCopy = host;
    m_sessionManager->openSession(hostCopy, this);
}
