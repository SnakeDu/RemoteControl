#pragma once

#include <QObject>
#include <QTcpSocket>
#include <QTimer>

class StreamClient : public QObject {
    Q_OBJECT
public:
    static constexpr quint16 PORT = 45455;

    explicit StreamClient(QObject* parent = nullptr);
    ~StreamClient() override;

    void connectToHost(const QString& ip);
    void disconnectFromHost();

    int fps() const;
    void setFps(int fps);

    int quality() const;
    void setQuality(int quality);

signals:
    void frameReceived(const QImage& frame);
    void frameBytesReceived(qint64 bytes);
    void connected();
    void disconnected();
    void errorOccurred(const QString& message);

private slots:
    void onConnected();
    void onDisconnected();
    void onReadyRead();
    void onError(QTcpSocket::SocketError error);

private:
    QTcpSocket* m_socket = nullptr;
    QTimer* m_timer = nullptr;
    int m_fps = 30;
    int m_quality = 70;
    QByteArray m_buffer;
};
