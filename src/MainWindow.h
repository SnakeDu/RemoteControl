#pragma once

#include <QMainWindow>
#include <QMap>
#include <QString>
#include <QVector>
#include "HostInfo.h"
#include "DiscoveryManager.h"
#include "LanguageManager.h"
#include "SettingsManager.h"
#include "SessionManager.h"
#include "StreamServer.h"

class QToolBar;
class QLineEdit;
class QPushButton;
class QListWidget;
class QListWidgetItem;
class QScrollArea;
class QVBoxLayout;
class QLabel;
class QSplitter;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    void refreshHosts();
    void connectToHost(const HostInfo& host);
    void setSelectedHost(const QString& hostId);

public slots:
    void applyLanguage();

private slots:
    void onSearchChanged(const QString& text);
    void onAddClicked();
    void onRefreshClicked();
    void onLanguageClicked();
    void onSettingsClicked();
    void onHostListItemClicked(QListWidgetItem* item);
    void onThumbnailClicked(const QString& hostId);
    void onHostsUpdated(const QVector<HostInfo>& hosts);
    void onHostDiscovered(const HostInfo& host);
    void onHostRemoved(const QString& hostId);
    void onLocalCardClicked();

private:
    void buildUi();
    void rebuildHostList();
    void rebuildThumbnails();
    void updateSelectionHighlight();
    void showPasswordAndConnect(const HostInfo& host);
    void openSessionWindow(const HostInfo& host);

    QToolBar* m_toolbar = nullptr;
    QLineEdit* m_search = nullptr;
    QPushButton* m_btnAdd = nullptr;
    QPushButton* m_btnRefresh = nullptr;
    QPushButton* m_btnLang = nullptr;
    QPushButton* m_btnSettings = nullptr;

    QSplitter* m_splitter = nullptr;
    QListWidget* m_hostList = nullptr;
    QWidget* m_localCard = nullptr;
    QLabel* m_localNameLabel = nullptr;
    QLabel* m_localInfoLabel = nullptr;

    QScrollArea* m_thumbScroll = nullptr;
    QWidget* m_thumbContainer = nullptr;
    QVBoxLayout* m_thumbLayout = nullptr;
    QLabel* m_versionLabel = nullptr;

    DiscoveryManager* m_discovery = nullptr;
    SessionManager* m_sessionManager = nullptr;
    StreamServer* m_streamServer = nullptr;
    QVector<HostInfo> m_hosts;
    QString m_selectedHostId;
    QString m_searchText;
};
