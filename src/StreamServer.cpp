#include "StreamServer.h"
#include "H264StreamServer.h"
#include "EncoderDetector.h"

#include <QGuiApplication>
#include <QScreen>
#include <QPixmap>
#include <QImage>
#include <QBuffer>
#include <QAbstractSocket>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QDateTime>
#include <QtEndian>
#include <cstring>

// ---------------------------------------------------------------------------
QString StreamServer::serverLogPath()
{
    return QDir::tempPath() + QStringLiteral("/RemoteControl-server.log");
}

// ---------------------------------------------------------------------------
StreamServer::StreamServer(QObject* parent)
    : QObject(parent)
{
    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection,
            this, &StreamServer::onNewConnection);

    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout,
            this, &StreamServer::captureAndSend);
}

StreamServer::~StreamServer()
{
    stop();
}

// ---------------------------------------------------------------------------
// 启动日志：验证 FFmpeg DLL 有成功载入 + 记录走了哪条路
// ---------------------------------------------------------------------------
void StreamServer::dumpStartupLog()
{
    const QString path = serverLogPath();

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        return;
    }

    QTextStream ts(&f);

    ts << "RemoteControl - Stream Server Startup\n";
    ts << "=====================================\n";
    ts << "Time         : " << QDateTime::currentDateTime().toString(Qt::ISODate) << "\n";
    ts << "FFmpeg linked: " << (EncoderDetector::ffmpegAvailable() ? "yes" : "no") << "\n";
    ts << "FFmpeg ver   : " << EncoderDetector::versionString() << "\n";
    ts << "H264 decoder : " << EncoderDetector::decoderInfo() << "\n";
    ts << "canUseH264   : " << (EncoderDetector::canUseH264() ? "yes" : "no") << "\n";
    ts << "\nENCODER CANDIDATES\n";
    ts << "------------------\n";

    const QVector<EncoderProbe> ps = EncoderDetector::probes();
    for (const EncoderProbe& p : ps) {
        ts << QString("  %1  %2  %3\n")
              .arg(p.name, -13)
              .arg(p.usable ? QStringLiteral("OK  ") : QStringLiteral("FAIL"))
              .arg(p.detail);
    }

    ts << "\nACTIVE MODE\n";
    ts << "-----------\n";
    if (m_h264Active && m_h264) {
        ts << "mode   = H.264\n";
        ts << "port   = " << H264StreamServer::PORT << "\n";
        ts << "ffmpeg = " << m_h264->encoderName() << "\n";
        ts << "label  = " << m_h264->encoderLabel() << "\n";
        ts << "fps    = " << m_fps << "\n";
        ts << "quality= " << m_quality << "\n";
    } else {
        ts << "mode   = JPEG (fallback)\n";
        ts << "port   = " << PORT << "\n";
    }

    ts << "\nlog path = " << path << "\n";
    ts.flush();
    f.close();
}

// ---------------------------------------------------------------------------
void StreamServer::start()
{
    if (m_started) return;

    EncoderDetector::initialize();

    // ---- 能编 H.264 就只跑 H.264，完全不碰 JPEG（省 CPU）----
    if (EncoderDetector::canUseH264()) {
        H264StreamServer* h264 = new H264StreamServer(this);
        h264->setFps(m_fps);
        h264->setQuality(m_quality);

        connect(h264, &H264StreamServer::clientConnected,
                this, &StreamServer::clientConnected);
        connect(h264, &H264StreamServer::clientDisconnected,
                this, &StreamServer::clientDisconnected);
        connect(h264, &H264StreamServer::errorOccurred,
                this, [](const QString& msg) {
                    qWarning().noquote() << "StreamServer[H264]:" << msg;
                });

        h264->start();

        if (h264->isListening()) {
            m_h264       = h264;
            m_h264Active = true;
            m_started    = true;

            qInfo().noquote() << "StreamServer: H.264 mode on port"
                              << H264StreamServer::PORT
                              << "encoder =" << h264->encoderName();

            dumpStartupLog();
            return;
        }

        // listen 失败（埠被占）-> 砍掉，退回 JPEG
        qWarning() << "StreamServer: H.264 listen failed, falling back to JPEG";
        delete h264;
    }

    // ---- JPEG 路径（原本的行为，原封不动）----
    if (!m_server->isListening()) {
        if (!m_server->listen(QHostAddress::AnyIPv4, PORT)) {
            qWarning() << "StreamServer listen failed" << PORT;
            return;
        }
    }

    if (!m_timer->isActive()) {
        m_timer->setInterval(1000 / m_fps);
        m_timer->start();
    }

    m_started = true;
    dumpStartupLog();
}

// ---------------------------------------------------------------------------
void StreamServer::stop()
{
    m_started = false;

    if (m_h264) {
        m_h264->stop();
        delete m_h264;
        m_h264 = nullptr;
    }
    m_h264Active = false;

    if (m_timer) m_timer->stop();

    const QList<QTcpSocket*> snapshot = m_clients;
    for (QTcpSocket* client : snapshot) {
        if (client) {
            client->disconnectFromHost();
            client->deleteLater();
        }
    }
    m_clients.clear();

    if (m_server && m_server->isListening()) {
        m_server->close();
    }
}

// ---------------------------------------------------------------------------
void StreamServer::setFps(int fps)
{
    m_fps = fps <= 0 ? 30 : fps;

    if (m_h264Active && m_h264) {
        m_h264->setFps(m_fps);
        return;
    }

    if (m_timer) {
        m_timer->setInterval(1000 / m_fps);
        if (!m_timer->isActive()) m_timer->start();
    }
}

void StreamServer::setQuality(int quality)
{
    if (quality < 1)   quality = 1;
    if (quality > 100) quality = 100;
    m_quality = quality;

    if (m_h264Active && m_h264) {
        m_h264->setQuality(m_quality);
    }
}

int StreamServer::clientCount() const
{
    if (m_h264Active && m_h264) {
        return m_h264->clientCount();
    }
    return m_clients.size();
}

QString StreamServer::activeEncoderName() const
{
    if (m_h264Active && m_h264) {
        const QString n = m_h264->encoderName();
        return n.isEmpty() ? QStringLiteral("(none)") : n;
    }
    return QStringLiteral("JPEG");
}

// ---------------------------------------------------------------------------
void StreamServer::onNewConnection()
{
    if (m_h264Active) return;   // H.264 模式由 H264StreamServer 处理

    while (m_server->hasPendingConnections()) {
        QTcpSocket* client = m_server->nextPendingConnection();
        if (!client) continue;
        m_clients.append(client);
        connect(client, &QTcpSocket::disconnected,
                this, &StreamServer::onClientDisconnected);
        emit clientConnected();
    }
}

void StreamServer::onClientDisconnected()
{
    if (m_h264Active) return;

    auto* client = qobject_cast<QTcpSocket*>(sender());
    if (client) {
        m_clients.removeAll(client);
        client->deleteLater();
    }
    emit clientDisconnected();
}

// ---------------------------------------------------------------------------
// JPEG 路径（保留原逻辑，只在 H.264 模式下不跑）
// ---------------------------------------------------------------------------
void StreamServer::captureAndSend()
{
    if (m_h264Active) return;
    if (m_clients.isEmpty()) return;

    QScreen* screen = QGuiApplication::primaryScreen();
    if (!screen) return;

    QPixmap pix = screen->grabWindow(0);
    if (pix.isNull()) return;

    QImage image = pix.toImage();
    if (image.width() > 1280 || image.height() > 720) {
        image = image.scaled(1280, 720, Qt::KeepAspectRatio,
                             Qt::SmoothTransformation);
    }

    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "JPEG", m_quality)) {
        buffer.close();
        return;
    }
    const QByteArray jpeg = buffer.data();
    buffer.close();

    if (jpeg.isEmpty()) return;

    const quint32 len = static_cast<quint32>(jpeg.size());
    const quint32 lenBE = qToBigEndian(len);

    QByteArray packet;
    packet.resize(4);
    std::memcpy(packet.data(), &lenBE, sizeof(lenBE));
    packet.append(jpeg);

    const QList<QTcpSocket*> snapshot = m_clients;
    for (QTcpSocket* client : snapshot) {
        if (client && client->state() == QAbstractSocket::ConnectedState) {
            client->write(packet);
        }
    }
}
