#pragma once

#include <QList>
#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QString>

class H264StreamServer;

class StreamServer : public QObject {
    Q_OBJECT
public:
    static constexpr quint16 PORT     = 45455;  // JPEG（旧，保留）
    static constexpr quint16 H264_PORT = 45457; // H.264（新）

    explicit StreamServer(QObject* parent = nullptr);
    ~StreamServer() override;

    void start();
    void stop();

    void setFps(int fps);
    void setQuality(int quality);

    int clientCount() const;

    // 现在跑的是哪种模式
    bool    isH264Mode()        const { return m_h264Active; }
    QString activeEncoderName() const;

    static QString serverLogPath();

signals:
    void clientConnected();
    void clientDisconnected();

private slots:
    void onNewConnection();
    void onClientDisconnected();
    void captureAndSend();

private:
    void dumpStartupLog();

    QTcpServer* m_server = nullptr;
    QTimer*     m_timer  = nullptr;
    QList<QTcpSocket*> m_clients;

    int m_fps     = 30;
    int m_quality = 70;

    bool m_started    = false;
    bool m_h264Active = false;
    H264StreamServer* m_h264 = nullptr;
};
