bool EncoderDetector::probeWithOpen(const QString& encoderName, QString* detailOut)
{
    QString detail;

#if RC_WITH_FFMPEG
    const QByteArray nameUtf8 = encoderName.toUtf8();
    const AVCodec* codec = avcodec_find_encoder_by_name(nameUtf8.constData());

    if (!codec) {
        detail = QStringLiteral("not compiled into this FFmpeg build");
    } else {
        AVCodecContext* ctx = avcodec_alloc_context3(codec);
        if (!ctx) {
            detail = QStringLiteral("avcodec_alloc_context3() failed");
        } else {
            ctx->codec_type   = AVMEDIA_TYPE_VIDEO;
            ctx->width        = 1920;
            ctx->height       = 1080;
            ctx->pix_fmt      = AV_PIX_FMT_YUV420P;
            ctx->gop_size     = 60;
            ctx->max_b_frames = 0;
            ctx->time_base    = AVRational{1, 30};
            ctx->framerate    = AVRational{30, 1};

            // 给一个明确的码率目标：某些硬件编码器在 bit_rate=0 时会拒绝初始化
            ctx->bit_rate     = 8000000;

            // 硬件编码器需要明确指定低延迟参数，
            // 否则会走内建默认路径，在部分驱动上会初始化失败
            if (encoderName.startsWith(QStringLiteral("h264_nvenc"))) {
                av_opt_set(ctx->priv_data, "preset", "p4",  0);   // p4 = 速度/画质平衡
                av_opt_set(ctx->priv_data, "tune",   "ll",  0);   // ll = low latency
                av_opt_set(ctx->priv_data, "rc",     "vbr", 0);   // 可变码率
            }

            const int ret = avcodec_open2(ctx, codec, nullptr);
            if (ret == 0) {
                // 注意：用 codec->name 而不是 avcodec_get_name(codec->id)
                detail = QString::fromLatin1(codec->name);
                avcodec_free_context(&ctx);
                if (detailOut) *detailOut = detail;
                return true;
            }

            char errbuf[AV_ERROR_MAX_STRING_SIZE] = {0};
            av_make_error_string(errbuf, sizeof(errbuf), ret);
            detail = QString::fromLatin1(errbuf);
            avcodec_free_context(&ctx);
        }
    }
#else
    detail = QStringLiteral("FFmpeg not linked (RC_WITH_FFMPEG=0)");
#endif

    if (detailOut) *detailOut = detail;
    return false;
}
