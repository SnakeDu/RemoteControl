#pragma once

#include <QMainWindow>
#include <QMap>
#include <QString>
#include <QVector>
#include "HostInfo.h"
#include "DiscoveryManager.h"
#include "LanguageManager.h"
#include "SettingsManager.h"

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
    void onHostDiscovered(const Host... 
