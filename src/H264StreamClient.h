#pragma once

#include <QByteArray>
#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>
#include <QTcpSocket>
#include <QTimer>

struct AVCodecContext;
struct AVFrame;
struct SwsContext;

class H264StreamClient : public QObject {
    Q_OBJECT
public:
    static constexpr quint16 PORT = 45457;

    explicit H264StreamClient(QObject* parent = nullptr);
    ~H264StreamClient() override;

    void connectToHost(const QString& host, quint16 port = PORT);
    void disconnectFromHost();

    bool    isConnected() const;
    QString host()        const { return m_host; }
    quint16 port()        const { return m_port; }
    QSize   streamSize()  const { return QSize(m_width, m_height); }

signals:
    void connected();
    void disconnected();
    void connectionFailed(const QString& message);
    void frameReady(const QImage& image);
    void bytesReceived(qint64 bytes);

private slots:
    void onSocketConnected();
    void onSocketDisconnected();
    void onReadyRead();
    void onReconnectTimeout();

private:
    void handleError(const QString& message);
    void feedPacket(const QByteArray& data);
    void scheduleReconnect();
    void resetDecoder();
    bool ensureDecoder();
    bool ensureSwscale(int w, int h, int srcFmt);
    void drainDecoder();

    QTcpSocket* m_socket = nullptr;
    QTimer*     m_reconnectTimer = nullptr;

    QString  m_host;
    quint16  m_port = PORT;
    bool     m_wantConnection = false;
    QByteArray m_buffer;

    AVCodecContext* m_decCtx   = nullptr;
    AVFrame*        m_decFrame = nullptr;
    SwsContext*     m_sws      = nullptr;

    int m_width  = 0;
    int m_height = 0;
    int m_srcFmt = -1;
};
