#pragma once

#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QList>
#include <QMap>
#include <QString>
#include <QByteArray>

class InputServer : public QObject {
    Q_OBJECT
public:
    static constexpr quint16 PORT = 45456;

    explicit InputServer(QObject* parent = nullptr);
    ~InputServer() override;

    void start();
    void stop();
    void disconnectClients();

    int clientCount() const;
    QString controllerName() const;

signals:
    void clientConnected(const QString& controllerName);
    void clientDisconnected();

private slots:
    void onNewConnection();
    void onClientDisconnected();
    void onReadyRead();

private:
    void handlePacket(const QByteArray& payload);
    void injectMouse(const QString& type, double nx, double ny,
                     int button, int wheelDelta);
    void injectKey(quint32 vk, bool down);
    void handleFileDrop(const QString& fileName, const QByteArray& data);

    QTcpServer* m_server = nullptr;
    QList<QTcpSocket*> m_clients;
    QMap<QTcpSocket*, QByteArray> m_buffers;
    QString m_controllerName;
};
