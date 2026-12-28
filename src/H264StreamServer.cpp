#include "H264StreamServer.h"
#include "H264Encoder.h"
#include "EncoderDetector.h"

#include <QAbstractSocket>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QPixmap>
#include <QScreen>
#include <QTextStream>
#include <QtEndian>
#include <cstring>

#ifdef Q_OS_WIN
#include <d3d11.h>
#include <dxgi1_4.h>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#endif

// ---------------------------------------------------------------------------
// 封包格式：4 bytes big-endian 长度 + payload
// ---------------------------------------------------------------------------
static QByteArray makePacket(const QByteArray& payload)
{
    const quint32 lenBE = qToBigEndian<quint32>(quint32(payload.size()));

    QByteArray packet;
    packet.reserve(4 + payload.size());
    packet.append(reinterpret_cast<const char*>(&lenBE), 4);
    packet.append(payload);
    return packet;
}

// ---------------------------------------------------------------------------
// 诊断日志：写到 %TEMP%\RemoteControl-h264.log
// ---------------------------------------------------------------------------
static void h264Log(const QString& msg)
{
    static QFile file;
    if (!file.isOpen()) {
        file.setFileName(QDir::tempPath() + QStringLiteral("/RemoteControl-h264.log"));
        file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
    }
    if (file.isOpen()) {
        QTextStream out(&file);
        out << msg << '\n';
        out.flush();
    }
}

// ---------------------------------------------------------------------------
// DXGI Desktop Duplication 截屏：GPU 直接拿画面，4K 也能 60 FPS
// （grabWindow 走 GDI，4K 一次要 100ms，是掉帧的根源）
//
// 注意：不调用 IDXGIOutputDuplication::GetDesc（部分 SDK 标头下会让
// MSVC 报 void->HRESULT 错误），改为从抓到的帧纹理读尺寸/格式，
// 暂存纹理延迟创建，解析度变化时自动重建。
// ---------------------------------------------------------------------------
#ifdef Q_OS_WIN

class DxgiScreenCapturer
{
public:
    DxgiScreenCapturer() = default;
    ~DxgiScreenCapturer()
    {
        release();
        if (m_coInit) CoUninitialize();
    }

    static QString hrStr(HRESULT hr)
    {
        return QStringLiteral("0x%1")
            .arg(static_cast<quint32>(hr), 8, 16, QLatin1Char('0'));
    }

    bool init()
    {
        release();
        m_firstGrabLogged = false;

        // --- 诊断：程式跑在哪个工作阶段？console = 本机实体登录 ---
        {
            DWORD mySession = 0;
            ProcessIdToSessionId(GetCurrentProcessId(), &mySession);
            const DWORD console = WTSGetActiveConsoleSessionId();
            h264Log(QStringLiteral("dxgi: session mine=%1 console=%2%3")
                    .arg(mySession).arg(console)
                    .arg(mySession == console ? QString()
                                              : QStringLiteral("  <-- MISMATCH!")));
        }

        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        m_coInit = SUCCEEDED(hr);
        if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
            m_err = QStringLiteral("CoInitializeEx failed (%1)").arg(hrStr(hr));
            return false;
        }

        IDXGIFactory1* factory = nullptr;
        hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
        if (FAILED(hr) || !factory) {
            m_err = QStringLiteral("CreateDXGIFactory1 failed (%1)").arg(hrStr(hr));
            release();
            return false;
        }

        // 遍历所有显卡 x 所有输出
        for (UINT ai = 0; ; ++ai) {
            IDXGIAdapter* adapter = nullptr;
            if (FAILED(factory->EnumAdapters(ai, &adapter))) break;

            // 记录显卡名称（确认是 NVIDIA 还是「微软基本转译器」）
            DXGI_ADAPTER_DESC adesc = {};
            QString desc = QStringLiteral("?");
            if (SUCCEEDED(adapter->GetDesc(&adesc))) {
                desc = QString::fromWCharArray(adesc.Description);
                h264Log(QStringLiteral("dxgi: adapter #%1 = \"%2\" (vendor=0x%3)")
                        .arg(ai).arg(desc)
                        .arg(adesc.VendorId, 4, 16, QLatin1Char('0')));
            }

            // ★ 明确在这张卡上建 D3D11 装置（确保装置与复制输出同卡）
            ID3D11Device* dev = nullptr;
            ID3D11DeviceContext* ctx = nullptr;
            const HRESULT hd = D3D11CreateDevice(
                adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0,
                nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx);
            if (FAILED(hd) || !dev || !ctx) {
                h264Log(QStringLiteral("dxgi: D3D11CreateDevice on adapter #%1 "
                                       "failed (%2)")
                        .arg(ai).arg(hrStr(hd)));
                if (dev) dev->Release();
                if (ctx) ctx->Release();
                adapter->Release();
                continue;
            }

            for (UINT oi = 0; ; ++oi) {
                IDXGIOutput* output = nullptr;
                if (FAILED(adapter->EnumOutputs(oi, &output))) break;

                IDXGIOutput1* output1 = nullptr;
                const HRESULT hq = output->QueryInterface(IID_PPV_ARGS(&output1));

                IDXGIOutputDuplication* dupl = nullptr;
                HRESULT hu = E_NOINTERFACE;
                if (SUCCEEDED(hq) && output1) {
                    hu = output1->DuplicateOutput(dev, &dupl);
                    output1->Release();
                }

                output->Release();

                if (SUCCEEDED(hu) && dupl) {
                    m_dupl    = dupl;
                    m_device  = dev;
                    m_context = ctx;
                    dev = nullptr;               // 所有权转移给成员
                    ctx = nullptr;
                    m_which = QStringLiteral("adapter #%1 (%2) output #%3")
                                  .arg(ai).arg(desc).arg(oi);
                    h264Log(QStringLiteral("dxgi: using %1").arg(m_which));
                    factory->Release();
                    return true;
                }

                h264Log(QStringLiteral("dxgi: adapter #%1 output #%2 "
                                       "DuplicateOutput failed (%3)")
                        .arg(ai).arg(oi).arg(hrStr(hu)));
            }

            // 这张卡不行，清干净试下一张
            if (dev) dev->Release();
            if (ctx) ctx->Release();
            adapter->Release();
        }
        factory->Release();

        m_err = QStringLiteral("no output supports duplication");
        release();
        return false;
    }

    // 抓最新一帧；失败返回 false（调用方负责退回 grabWindow）
    bool grab(QImage* out)
    {
        if (!out || !m_dupl || !m_context) return false;

        IDXGIResource* res = nullptr;
        DXGI_OUTDUPL_FRAME_INFO info = {};

        HRESULT hr = m_dupl->AcquireNextFrame(8, &info, &res);
        int tries = 0;
        while (FAILED(hr) && tries < 3
               && (hr == DXGI_ERROR_WAIT_TIMEOUT || hr == DXGI_ERROR_MORE_DATA)) {
            if (res) { res->Release(); res = nullptr; }
            hr = m_dupl->AcquireNextFrame(0, &info, &res);
            ++tries;
        }

        if (FAILED(hr) || !res) {
            if (res) res->Release();
            if (!m_firstGrabLogged) {
                m_firstGrabLogged = true;
                m_err = QStringLiteral("AcquireNextFrame failed (%1)").arg(hrStr(hr));
                h264Log(QStringLiteral("dxgi: %1").arg(m_err));
            }
            return false;
        }

        ID3D11Texture2D* frame = nullptr;
        const HRESULT hrQ = res->QueryInterface(IID_PPV_ARGS(&frame));
        res->Release();
        if (FAILED(hrQ) || !frame) return false;

        // 从帧纹理本身读尺寸/格式（不依赖 duplication 的 GetDesc）
        D3D11_TEXTURE2D_DESC fdesc = {};
        frame->GetDesc(&fdesc);

        const DXGI_FORMAT fmt = fdesc.Format;
        if (fmt != DXGI_FORMAT_B8G8R8A8_UNORM
            && fmt != DXGI_FORMAT_R8G8B8A8_UNORM) {
            frame->Release();
            m_err = QStringLiteral("unsupported desktop format");
            return false;
        }

        // 第一次抓帧 / 解析度或格式变了 -> 重建暂存纹理
        if (!m_staging || m_stageW != fdesc.Width
                         || m_stageH != fdesc.Height
                         || m_stageFmt != fmt) {
            releaseStaging();

            D3D11_TEXTURE2D_DESC tdesc = {};
            tdesc.Width            = fdesc.Width;
            tdesc.Height           = fdesc.Height;
            tdesc.MipLevels        = 1;
            tdesc.ArraySize        = 1;
            tdesc.Format           = fmt;
            tdesc.SampleDesc.Count = 1;
            tdesc.Usage            = D3D11_USAGE_STAGING;
            tdesc.CPUAccessFlags   = D3D11_CPU_ACCESS_READ;
            tdesc.BindFlags        = D3D11_BIND_SHADER_RESOURCE;

            if (FAILED(m_device->CreateTexture2D(&tdesc, nullptr, &m_staging))
                || !m_staging) {
                frame->Release();
                m_err = QStringLiteral("staging texture failed");
                return false;
            }

            m_stageW   = fdesc.Width;
            m_stageH   = fdesc.Height;
            m_stageFmt = fmt;
        }

        m_context->CopyResource(m_staging, frame);
        frame->Release();

        D3D11_MAPPED_SUBRESOURCE mapped = {};
        if (FAILED(m_context->Map(m_staging, 0, D3D11_MAP_READ, 0, &mapped))) {
            return false;
        }

        const int w = int(m_stageW);
        const int h = int(m_stageH);
        const QImage::Format qfmt = (fmt == DXGI_FORMAT_B8G8R8A8_UNORM)
                                    ? QImage::Format_ARGB32
                                    : QImage::Format_RGBA8888;

        QImage img(w, h, qfmt);
        const int lineBytes = w * 4;
        for (int y = 0; y < h; ++y) {
            memcpy(img.scanLine(y),
                   static_cast<const char*>(mapped.pData) + y * mapped.RowPitch,
                   size_t(lineBytes));
        }

        m_context->Unmap(m_staging, 0);
        *out = img;
        return true;
    }

    void release()
    {
        releaseStaging();
        if (m_dupl)    { m_dupl->Release();    m_dupl = nullptr; }
        if (m_context) { m_context->Release(); m_context = nullptr; }
        if (m_device)  { m_device->Release();  m_device = nullptr; }
    }

    QString lastError() const { return m_err; }
    QString used()      const { return m_which; }

private:
    void releaseStaging()
    {
        if (m_staging) { m_staging->Release(); m_staging = nullptr; }
        m_stageW = 0;
        m_stageH = 0;
        m_stageFmt = DXGI_FORMAT_UNKNOWN;
    }

    ID3D11Device*           m_device  = nullptr;
    ID3D11DeviceContext*    m_context = nullptr;
    IDXGIOutputDuplication* m_dupl    = nullptr;
    ID3D11Texture2D*        m_staging = nullptr;
    quint32                 m_stageW   = 0;
    quint32                 m_stageH   = 0;
    DXGI_FORMAT             m_stageFmt = DXGI_FORMAT_UNKNOWN;
    QString                 m_err;
    QString                 m_which;
    bool                    m_coInit   = false;
    bool                    m_firstGrabLogged = false;
};

#endif // Q_OS_WIN

// ---------------------------------------------------------------------------
// 目标解析度：长边上限 3840（4K），且必须是偶数（yuv420p 要求）
// ---------------------------------------------------------------------------
static QSize computeTargetSize(const QSize& native)
{
    static constexpr int kMaxSide = 3840;

    QSize s = native;
    if (s.width() > kMaxSide || s.height() > kMaxSide) {
        s.scale(kMaxSide, kMaxSide, Qt::KeepAspectRatio);
    }

    int w = s.width()  & ~1;
    int h = s.height() & ~1;
    if (w < 2) w = 2;
    if (h < 2) h = 2;
    return QSize(w, h);
}

// ---------------------------------------------------------------------------
// 取得实体解析度（screen->size() 在 200% 缩放下只会给逻辑值）
// ---------------------------------------------------------------------------
static QSize physicalSize(QScreen* screen)
{
    if (!screen) return QSize();
    const qreal dpr = screen->devicePixelRatio();
    return QSize(qRound(screen->size().width()  * dpr),
                 qRound(screen->size().height() * dpr));
}

// ---------------------------------------------------------------------------
H264StreamServer::H264StreamServer(QObject* parent)
    : QObject(parent)
{
    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection,
            this, &H264StreamServer::onNewConnection);

    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout,
            this, &H264StreamServer::captureAndEncode);
}

H264StreamServer::~H264StreamServer()
{
    stop();
}

// ---------------------------------------------------------------------------
void H264StreamServer::start()
{
    if (m_listening) return;

    if (H264Encoder::bestEncoderName().isEmpty()) {
        emit errorOccurred(QStringLiteral("no usable H.264 encoder on this machine"));
        return;
    }

    if (!m_server->listen(QHostAddress::AnyIPv4, PORT)) {
        emit errorOccurred(QStringLiteral("listen failed on port %1: %2")
                               .arg(PORT)
                               .arg(m_server->errorString()));
        return;
    }
    m_listening = true;
    m_errorReported = false;

    m_encoder = new H264Encoder();

    // 先预设解析度，让启动日志立刻看得到用哪个编码器
    if (QScreen* screen = QGuiApplication::primaryScreen()) {
        const QSize phys = physicalSize(screen);
        const QSize t    = computeTargetSize(phys);
        m_encoder->configure(t.width(), t.height(), m_fps, m_quality);

        h264Log(QStringLiteral("start: screen=%1x%2 dpr=%3 physical=%4x%5 "
                               "target=%6x%7 fps=%8 quality=%9 encoder=%10")
                .arg(screen->size().width()).arg(screen->size().height())
                .arg(screen->devicePixelRatio())
                .arg(phys.width()).arg(phys.height())
                .arg(t.width()).arg(t.height())
                .arg(m_fps).arg(m_quality)
                .arg(m_encoder->encoderLabel()));
    }

    if (!m_timer->isActive()) {
        m_timer->setInterval(1000 / m_fps);
        m_timer->start();
    }
}

void H264StreamServer::stop()
{
    if (m_timer) m_timer->stop();

    const QList<QTcpSocket*> snapshot = m_clients;
    for (QTcpSocket* c : snapshot) {
        if (c) {
            c->disconnectFromHost();
            c->deleteLater();
        }
    }
    m_clients.clear();

    if (m_server && m_server->isListening()) {
        m_server->close();
    }
    m_listening = false;

    if (m_encoder) {
        m_encoder->reset();
        delete m_encoder;
        m_encoder = nullptr;
    }

    m_lastKeyframe.clear();
    m_expectKeyframe = false;
    m_errorReported  = false;
}

// ---------------------------------------------------------------------------
void H264StreamServer::setFps(int fps)
{
    if (fps <= 0)   fps = 30;
    if (fps > 240)  fps = 240;
    m_fps = fps;

    if (m_timer) {
        m_timer->setInterval(1000 / m_fps);
        if (!m_timer->isActive()) m_timer->start();
    }
}

void H264StreamServer::setQuality(int quality)
{
    if (quality < 1)   quality = 1;
    if (quality > 100) quality = 100;
    m_quality = quality;
}

int  H264StreamServer::clientCount() const { return m_clients.size(); }
bool H264StreamServer::isListening() const { return m_listening; }

QString H264StreamServer::encoderName() const
{
    return m_encoder ? m_encoder->encoderName() : QString();
}

QString H264StreamServer::encoderLabel() const
{
    return m_encoder ? m_encoder->encoderLabel() : QString();
}

// ---------------------------------------------------------------------------
void H264StreamServer::onNewConnection()
{
    while (m_server->hasPendingConnections()) {
        QTcpSocket* client = m_server->nextPendingConnection();
        if (!client) continue;

        client->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        client->setSocketOption(QAbstractSocket::KeepAliveOption, 1);

        m_clients.append(client);
        connect(client, &QTcpSocket::disconnected,
                this, &H264StreamServer::onClientDisconnected);

        // 要求下一帧出 IDR
        if (m_encoder) m_encoder->requestKeyframe();
        m_expectKeyframe = true;

        // 马上把缓存的 IDR 丢给他，免得他黑画面等最多 1 秒
        sendCachedKeyframeTo(client);

        emit clientConnected();
    }
}

void H264StreamServer::onClientDisconnected()
{
    auto* client = qobject_cast<QTcpSocket*>(sender());
    if (client) {
        m_clients.removeAll(client);
        client->deleteLater();
    }
    emit clientDisconnected();
}

void H264StreamServer::sendCachedKeyframeTo(QTcpSocket* client)
{
    if (!client) return;
    if (m_lastKeyframe.isEmpty()) return;
    client->write(makePacket(m_lastKeyframe));
}

void H264StreamServer::sendToClients(const QByteArray& payload)
{
    if (payload.isEmpty()) return;

    const QByteArray packet = makePacket(payload);

    // 客户端跟不上就丢帧，避免 write buffer 无限成长
    static constexpr qint64 kMaxBacklog = 4 * 1024 * 1024;

    const QList<QTcpSocket*> snapshot = m_clients;
    for (QTcpSocket* c : snapshot) {
        if (!c || c->state() != QAbstractSocket::ConnectedState) continue;
        if (c->bytesToWrite() > kMaxBacklog) continue;
        c->write(packet);
    }
}

// ---------------------------------------------------------------------------
void H264StreamServer::captureAndEncode()
{
    if (m_clients.isEmpty()) return;

    QElapsedTimer total;
    total.start();

    QScreen* screen = QGuiApplication::primaryScreen();
    if (!screen) return;

    // -------------------------------------------------------------------------
    // 截屏：优先 DXGI 桌面复制（GPU 直出），失败自动退回 grabWindow
    // -------------------------------------------------------------------------
#ifdef Q_OS_WIN
    static DxgiScreenCapturer s_dxgi;
    static bool s_dxgiTried    = false;
    static bool s_dxgiDead     = false;
    static int  s_dxgiFails    = 0;
    static int  s_dxgiReinits  = 0;

    if (!s_dxgiTried) {
        s_dxgiTried = true;
        if (s_dxgi.init()) {
            h264Log(QStringLiteral("dxgi: desktop duplication ready (%1)")
                    .arg(s_dxgi.used()));
        } else {
            s_dxgiDead = true;
            h264Log(QStringLiteral("dxgi: init failed (%1) -> grabWindow")
                    .arg(s_dxgi.lastError()));
        }
    }
#endif

    QImage img;
    bool grabbed = false;

#ifdef Q_OS_WIN
    if (!s_dxgiDead) {
        if (s_dxgi.grab(&img)) {
            grabbed = true;
            s_dxgiFails = 0;
        } else if (++s_dxgiFails >= 30) {
            // 连续失败：先尝试重建（锁屏/分辨率切换会让复制通道失效），
            // 重建也救不回来才永久退回 grabWindow
            s_dxgiFails = 0;
            ++s_dxgiReinits;
            if (s_dxgiReinits <= 3) {
                h264Log(QStringLiteral("dxgi: reinitializing (#%1)...")
                        .arg(s_dxgiReinits));
                if (!s_dxgi.init()) {
                    s_dxgiDead = true;
                    h264Log(QStringLiteral("dxgi: reinit failed (%1) -> grabWindow")
                            .arg(s_dxgi.lastError()));
                }
            } else {
                s_dxgiDead = true;
                h264Log(QStringLiteral("dxgi: giving up -> grabWindow"));
            }
        }
    }
#endif

    if (!grabbed) {
        QPixmap pix = screen->grabWindow(0);
        if (pix.isNull()) return;
        img = pix.toImage();
        if (img.isNull()) return;
    }

    const qint64 grabMs = total.elapsed();          // ← 计时点 1：抓画面

    // --- 诊断：记录第一次擷取的方式与尺寸 ---
    static bool s_diagLogged = false;
    if (!s_diagLogged) {
        s_diagLogged = true;
        h264Log(QStringLiteral("capture: %1 %2x%3 (dpr=%4)")
                .arg(grabbed ? QStringLiteral("dxgi")
                             : QStringLiteral("grabWindow"))
                .arg(img.width()).arg(img.height())
                .arg(screen->devicePixelRatio()));
    }

    // --- 目标解析度：以「实体解析度」为基准 ---
    QSize target = computeTargetSize(physicalSize(screen));

    // 防护：若拿到的图比目标小，硬放大只会更糊 → 退回实际拿到的尺寸
    if (img.width() < target.width() || img.height() < target.height()) {
        static bool s_warned = false;
        if (!s_warned) {
            s_warned = true;
            const QSize fb = computeTargetSize(img.size());
            h264Log(QStringLiteral("WARNING: capture only returned %1x%2, "
                                   "cannot reach %3x%4 - falling back to %5x%6")
                    .arg(img.width()).arg(img.height())
                    .arg(target.width()).arg(target.height())
                    .arg(fb.width()).arg(fb.height()));
        }
        target = computeTargetSize(img.size());
    }

    if (img.size() != target) {
        img = img.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    const qint64 scaleMs = total.elapsed() - grabMs;   // ← 计时点 2：缩放

    if (!m_encoder) return;

    // 解析度 / FPS / 画质有变 -> configure() 会自动重建，没变就秒回
    if (!m_encoder->configure(target.width(), target.height(), m_fps, m_quality)) {
        if (!m_errorReported) {
            m_errorReported = true;
            emit errorOccurred(QStringLiteral("encoder configure failed: %1")
                                   .arg(m_encoder->lastError()));
        }
        return;
    }

    QByteArray payload;
    payload.reserve(512 * 1024);

    if (!m_encoder->encodeFrame(img, &payload)) {
        if (!m_errorReported) {
            m_errorReported = true;
            emit errorOccurred(QStringLiteral("encode failed: %1")
                                   .arg(m_encoder->lastError()));
        }
        return;
    }

    const qint64 encodeMs = total.elapsed() - grabMs - scaleMs;  // ← 计时点 3：编码

    // 空 payload = 编码器还在缓冲，正常现象
    if (payload.isEmpty()) return;

    if (m_expectKeyframe) {
        m_lastKeyframe   = payload;
        m_expectKeyframe = false;
    }

    m_errorReported = false;
    sendToClients(payload);

    const qint64 sendMs = total.elapsed() - grabMs - scaleMs - encodeMs;  // ← 计时点 4：发送

    // -------------------------------------------------------------------------
    // 统计：每 60 帧写一行，看瓶颈在哪
    // -------------------------------------------------------------------------
    static qint64 s_frames = 0;
    static qint64 s_grab = 0, s_scale = 0, s_encode = 0, s_send = 0, s_total = 0;
    static QElapsedTimer s_wall;
    static int s_wallFrames = 0;

    if (!s_wall.isValid()) s_wall.start();

    ++s_frames;
    ++s_wallFrames;
    s_grab   += grabMs;
    s_scale  += scaleMs;
    s_encode += encodeMs;
    s_send   += sendMs;
    s_total  += total.elapsed();

    if (s_frames % 60 == 0) {
        const double wallSec = s_wall.restart() / 1000.0;
        const double fps     = s_wallFrames / wallSec;
        h264Log(QStringLiteral("stats: fps=%1 avg grab=%2ms scale=%3ms "
                               "encode=%4ms send=%5ms total=%6ms")
                .arg(fps, 0, 'f', 1)
                .arg(s_grab   / 60)
                .arg(s_scale  / 60)
                .arg(s_encode / 60)
                .arg(s_send   / 60)
                .arg(s_total  / 60));
        s_grab = s_scale = s_encode = s_send = s_total = 0;
        s_wallFrames = 0;
    }
}
