#pragma once

#include <QObject>
#include <QList>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

class StreamServer : public QObject {
    Q_OBJECT
public:
    static constexpr quint16 PORT = 45455;

    explicit StreamServer(QObject* parent = nullptr);
    ~StreamServer() override;

    void start();
    void stop();

    void setFps(int fps);
    void setQuality(int quality);
    int clientCount() const;

signals:
    void clientConnected();
    void clientDisconnected();

private slots:
    void onNewConnection();
    void onClientDisconnected();
    void captureAndSend();

private:
    QTcpServer* m_server = nullptr;
    QList<QTcpSocket*> m_clients;
    QTimer* m_timer = nullptr;
    int m_fps = 30;
    int m_quality = 70;
};
