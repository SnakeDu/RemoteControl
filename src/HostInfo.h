#pragma once

#include <QString>
#include <QDateTime>

struct HostInfo {
    QString id;
    QString name;
    QString ip;
    int port = 45454;
    QString os;
    QString encoder;
    qint64 lastSeenMs = 0;

    bool isOnline() const {
        if (lastSeenMs == 0) return false;
        return QDateTime::currentMSecsSinceEpoch() - lastSeenMs < 3000;
    }

    QString displayName() const {
        if (name.isEmpty()) return ip;
        return name + " (" + ip + ")";
    }
};
