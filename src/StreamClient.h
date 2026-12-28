#pragma once

#include <QByteArray>
#include <QObject>
#include <QTcpSocket>
#include <QTimer>

class H264StreamClient;

class StreamClient : public QObject {
    Q_OBJECT
public:
    static constexpr quint16 PORT      = 45455;  // JPEG（备援）
    static constexpr quint16 H264_PORT = 45457;  // H.264（优先）

    explicit StreamClient(QObject* parent = nullptr);
    ~StreamClient() override;

    void connectToHost(const QString& ip);
    void disconnectFromHost();

    int fps() const;
    void setFps(int fps);

    int quality() const;
    void setQuality(int quality);

    // 目前走哪条路
    bool isH264Mode() const { return m_h264Active; }

signals:
    void frameReceived(const QImage& frame);
    void frameBytesReceived(qint64 bytes);
    void connected();
    void disconnected();
    void errorOccurred(const QString& message);

private slots:
    // ---- H.264 路径 ----
    void onH264Connected();
    void onH264Disconnected();
    void onH264Frame(const QImage& image);
    void onH264Bytes(qint64 bytes);
    void onH264Failed(const QString& message);

    // ---- JPEG 路径（原本）----
    void onConnected();
    void onDisconnected();
    void onReadyRead();
    void onError(QTcpSocket::SocketError error);

private:
    void startJpeg();
    void stopH264();
    void giveUpOnH264();

    H264StreamClient* m_h264 = nullptr;
    QTimer* m_h264ProbeTimer = nullptr;

    bool m_h264Active      = false;
    bool m_h264Probing     = false;
    bool m_h264Unavailable = false;
    bool m_jpegEnabled     = false;

    QTcpSocket* m_socket = nullptr;

    int  m_fps     = 30;
    int  m_quality = 70;
    QByteArray m_buffer;

    QString m_host;
};
