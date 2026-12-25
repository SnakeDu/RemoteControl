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

    auto* window = new SessionWindow(host, parent);
    window->show();
    connect(window, &QObject::destroyed, this, &SessionManager::onSessionDestroyed);
    m_sessions.append(window);
    emit sessionOpened(host.id);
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
    while (!m_sessions.isEmpty()) {
        SessionWindow* window = m_sessions.takeFirst();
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
    for (int i = 0; i < m_sessions.size(); ++i) {
        if (m_sessions.at(i) == obj) {
            const QString hostId = m_sessions.at(i)->host().id;
            m_sessions.removeAt(i);
            emit sessionClosed(hostId);
            return;
        }
    }
}
