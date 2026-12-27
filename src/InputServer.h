#ifndef INPUTSERVER_H
#define INPUTSERVER_H

#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QDateTime>
#include <QString>

class InputServer : public QObject
{
    Q_OBJECT

public:
    static constexpr quint16 PORT = 45456;
    static constexpr int MAX_CLIENTS = 4;
    static constexpr int MAX_PACKET = 32 * 1024 * 1024;

    explicit InputServer(QObject* parent = nullptr);
    ~InputServer() override;

    bool start();
    void stop();

    bool isRunning() const;
    int clientCount() const;

    void disconnectClients();

    static QByteArray frameEncode(const QJsonObject& obj);

signals:
    void clientConnected(const QString& name);
    void clientDisconnected(const QString& name);
    void logMessage(const QString& text);

private slots:
    void onNewConnection();
    void onReadyRead();
    void onSocketDisconnected();

private:
    struct ClientState
    {
        QByteArray buffer;
        QString name;
        QDateTime connectedAt;
        int lastKeyCode = 0;
    };

    void resetState(QTcpSocket* socket);
    void drainBuffer(QTcpSocket* socket);
    void dispatch(QTcpSocket* socket, const QJsonObject& obj);

    void handleHello(QTcpSocket* socket, const QJsonObject& obj);
    void handleMouseMove(const QJsonObject& obj);
    void handleMouseDown(const QJsonObject& obj);
    void handleMouseUp(const QJsonObject& obj);
    void handleMouseWheel(const QJsonObject& obj);
    void handleKeyDown(const QJsonObject& obj);
    void handleKeyUp(const QJsonObject& obj);
    void handleFileDrop(const QJsonObject& obj);

    void sendJson(QTcpSocket* socket, const QJsonObject& obj);

    QTcpServer* m_server = nullptr;
    QHash<QTcpSocket*, ClientState> m_clients;
    bool m_running = false;
};

#endif // INPUTSERVER_H
