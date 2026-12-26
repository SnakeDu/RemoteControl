#pragma once

#include <QObject>
#include <QTcpSocket>
#include <QString>
#include <QJsonObject>

class InputClient : public QObject {
    Q_OBJECT
public:
    static constexpr quint16 PORT = 45456;

    explicit InputClient(QObject* parent = nullptr);
    ~InputClient() override;

    void connectToHost(const QString& ip, const QString& controllerName);
    void disconnectFromHost();

    void sendMouseMove(double nx, double ny);
    void sendMouseDown(double nx, double ny, int button);
    void sendMouseUp(double nx, double ny, int button);
    void sendMouseWheel(double nx, double ny, int delta);

    void sendKeyDown(quint32 vk);
    void sendKeyUp(quint32 vk);

    void sendFileDrop(const QString& fileName, const QByteArray& data);

    bool isConnected() const;

signals:
    void connected();
    void disconnected();
    void errorOccurred(const QString& message);

private slots:
    void onConnected();
    void onDisconnected();
    void onError(QTcpSocket::SocketError error);

private:
    void sendPacket(const QJsonObject& obj);
    void sendHello();

    QTcpSocket* m_socket = nullptr;
    QString m_ip;
    QString m_controllerName;
};
