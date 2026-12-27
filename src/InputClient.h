#ifndef INPUTCLIENT_H
#define INPUTCLIENT_H

#include <QObject>
#include <QTcpSocket>
#include <QByteArray>
#include <QString>
#include <QJsonObject>
#include <QImage>

class InputClient : public QObject
{
    Q_OBJECT

public:
    static constexpr quint16 PORT = 45456;
    static constexpr int MAX_PACKET = 32 * 1024 * 1024;
    static constexpr int RECONNECT_MS = 3000;

    explicit InputClient(QObject* parent = nullptr);
    ~InputClient() override;

    void connectToHost(const QString& ip, quint16 port = PORT,
                       const QString& name = QString());
    void disconnectFromHost();

    bool isConnected() const;
    QString peerName() const;

    static QByteArray frameEncode(const QJsonObject& obj);

    void sendMouseMove(double nx, double ny);
    void sendMouseDown(double nx, double ny, int button);
    void sendMouseUp(double nx, double ny, int button);
    void sendMouseWheel(double nx, double ny, int delta);
    void sendKeyDown(int vk);
    void sendKeyUp(int vk);
    void sendFileDrop(const QString& name, const QByteArray& data);

signals:
    void connected();
    void disconnected();
    void errorOccurred(const QString& message);
    void logMessage(const QString& message);

private slots:
    void onConnected();
    void onDisconnected();
    void onSocketError();

private:
    bool sendJson(const QJsonObject& obj);
    void scheduleReconnect();

    QTcpSocket* m_socket = nullptr;
    QString m_ip;
    QString m_name;
    quint16 m_port = PORT;
    QString m_lastError;
    bool m_wantConnect = false;
    bool m_reconnectPending = false;
};

#endif // INPUTCLIENT_H
