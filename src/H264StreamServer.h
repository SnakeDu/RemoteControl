#pragma once

#include <QList>
#include <QObject>
#include <QSize>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QString>

class H264Encoder;

class H264StreamServer : public QObject {
    Q_OBJECT
public:
    static constexpr quint16 PORT = 45457;

    explicit H264StreamServer(QObject* parent = nullptr);
    ~H264StreamServer() override;

    void start();
    void stop();

    void setFps(int fps);
    void setQuality(int quality);

    int  clientCount() const;
    bool isListening() const;

    QString encoderName()  const;
    QString encoderLabel() const;

signals:
    void clientConnected();
    void clientDisconnected();
    void errorOccurred(const QString& message);

private slots:
    void onNewConnection();
    void onClientDisconnected();
    void captureAndEncode();

private:
    void sendToClients(const QByteArray& payload);
    void sendCachedKeyframeTo(QTcpSocket* client);

    QTcpServer*  m_server  = nullptr;
    QList<QTcpSocket*> m_clients;
    QTimer*      m_timer   = nullptr;
    H264Encoder* m_encoder = nullptr;

    int  m_fps     = 30;
    int  m_quality = 70;

    bool m_listening    = false;
    bool m_errorReported = false;
    bool m_expectKeyframe = false;
    QByteArray m_lastKeyframe;
};
