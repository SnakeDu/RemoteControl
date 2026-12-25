#pragma once

#include <QObject>
#include <QWidget>
#include <QVector>
#include "HostInfo.h"
#include "SessionWindow.h"

class SessionManager : public QObject {
    Q_OBJECT
public:
    explicit SessionManager(QObject* parent = nullptr);
    ~SessionManager() override;

    bool openSession(const HostInfo& host, QWidget* parent = nullptr);
    void closeSession(const QString& hostId);
    void closeAll();

    int count() const;
    bool isOpen(const QString& hostId) const;
    int maxConnections() const;

signals:
    void sessionOpened(const QString& hostId);
    void sessionClosed(const QString& hostId);

private slots:
    void onSessionDestroyed(QObject* obj);

private:
    QVector<SessionWindow*> m_sessions;
};
