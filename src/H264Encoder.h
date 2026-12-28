#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>

// FFmpeg 型别前置宣告（避免在 header 里 include C 标头）
struct AVCodecContext;
struct AVFrame;
struct AVPacket;
struct SwsContext;

class H264Encoder {
public:
    H264Encoder();
    ~H264Encoder();

    // 持有 FFmpeg 资源，不可复制
    H264Encoder(const H264Encoder&) = delete;
    H264Encoder& operator=(const H264Encoder&) = delete;

    // 设定解析度 / 帧率 / 画质(1..100)。参数改变会自动重建。
    bool configure(int width, int height, int fps, int quality);
    bool isConfigured() const;

    // 输入一帧影像；成功的资料 append 到 outPacket（Annex-B）
    // 回传 true = 没错误（outPacket 可能是空的，代表编码器还在缓冲）
    bool encodeFrame(const QImage& image, QByteArray* outPacket);

    // 要求下一帧产生 IDR（新客户端接入时呼叫）
    void requestKeyframe();

    void reset();

    QString encoderName()  const;   // "h264_nvenc"
    QString encoderLabel() const;   // "NVIDIA NVENC"
    QString lastError()    const;

    int    width()   const { return m_width; }
    int    height()  const { return m_height; }
    int    fps()     const { return m_fps; }
    int    quality() const { return m_quality; }
    int    gopSize() const { return m_gopSize; }
    qint64 bitrate() const { return m_bitrate; }

    // 找出这台机器最好用的 H.264 编码器名称（没有回传空字串）
    static QString bestEncoderName();

private:
    bool openContext();

    // 把编码器输出队列里所有现成的 packet 全部搬出来
    // （EAGAIN 壅塞时呼叫，解除编码器阻塞，防止画面卡死变灰屏）
    bool drainPackets(QByteArray* outPacket);

    AVCodecContext* m_ctx   = nullptr;
    AVFrame*        m_frame = nullptr;
    AVPacket*       m_pkt   = nullptr;
    SwsContext*     m_sws   = nullptr;

    QString m_encoderName;
    QString m_encoderLabel;
    QString m_lastError;

    int    m_width   = 0;
    int    m_height  = 0;
    int    m_fps     = 30;
    int    m_quality = 70;
    int    m_gopSize = 30;
    qint64 m_bitrate = 0;

    bool m_forceKeyframe = false;
};
