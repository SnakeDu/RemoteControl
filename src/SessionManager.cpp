#include "SessionManager.h"
#include <QMessageBox>
#include "SettingsManager.h"

SessionManager::SessionManager(QObject* parent)
    : QObject(parent) {
}

SessionManager::~SessionManager() {
    closeAll();
}

bool SessionManager::openSession(const HostInfo& host, QWidget* parent) {
    if (isOpen(host.id)) {
        return true;
    }
    if (count() >= maxConnections()) {
        if (parent) {
            QMessageBox::warning(parent, "RemoteControl",
                QString("Max connections: %1").arg(maxConnections()));
        }
        return false;
    }

    const QString hostId = host.id;

    auto* window = new SessionWindow(host, parent);
    window->setAttribute(Qt::WA_DeleteOnClose, true);
    window->show();
    m_sessions.append(window);

    connect(window, &QObject::destroyed, this,
            [this, window, hostId]() {
        const int idx = m_sessions.indexOf(window);
        if (idx >= 0) {
            m_sessions.removeAt(idx);
            emit sessionClosed(hostId);
        }
    });

    emit sessionOpened(hostId);
    return true;
}

void SessionManager::closeSession(const QString& hostId) {
    for (SessionWindow* window : m_sessions) {
        if (window && window->host().id == hostId) {
            window->close();
            return;
        }
    }
}

void SessionManager::closeAll() {
    const QVector<SessionWindow*> copy = m_sessions;
    m_sessions.clear();
    for (SessionWindow* window : copy) {
        if (window) {
            window->deleteLater();
        }
    }
}

int SessionManager::count() const {
    return m_sessions.size();
}

bool SessionManager::isOpen(const QString& hostId) const {
    for (const SessionWindow* window : m_sessions) {
        if (window && window->host().id == hostId) {
            return true;
        }
    }
    return false;
}

int SessionManager::maxConnections() const {
    return SettingsManager::instance().maxConnections();
}

void SessionManager::onSessionDestroyed(QObject* obj) {
    const int idx = m_sessions.indexOf(static_cast<SessionWindow*>(obj));
    if (idx >= 0) {
        m_sessions.removeAt(idx);
    }
}
