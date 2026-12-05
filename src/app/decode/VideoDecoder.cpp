#include "VideoDecoder.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <windows.h>
#include <avrt.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_d3d11va.h>
#include <libavutil/pixdesc.h>
}

#include <algorithm>
#include <thread>

#include "core/Log.h"
#include "core/Time.h"
#include "render/D3D11Renderer.h"

namespace pcm {
namespace {
constexpr const char* kLog = "decode";

std::string averr(int e) {
    char buf[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(e, buf, sizeof(buf));
    return buf;
}
}  // namespace

VideoDecoder::~VideoDecoder() { close(); }

namespace {
AVPixelFormat pickFormat(AVCodecContext* ctx, const AVPixelFormat* fmts) {
    auto* self = static_cast<VideoDecoder*>(ctx->opaque);
    if (self->hasHwDevice()) {
        for (const AVPixelFormat* p = fmts; *p != AV_PIX_FMT_NONE; ++p)
            if (*p == AV_PIX_FMT_D3D11) return AV_PIX_FMT_D3D11;
        self->markHwRejected();  // stream profile not supported by the GPU decoder
    }
    for (const AVPixelFormat* p = fmts; *p != AV_PIX_FMT_NONE; ++p) {
        const AVPixFmtDescriptor* d = av_pix_fmt_desc_get(*p);
        if (d && !(d->flags & AV_PIX_FMT_FLAG_HWACCEL)) return *p;
    }
    return AV_PIX_FMT_NONE;
}
}  // namespace

bool VideoDecoder::open(proto::Codec codec, D3D11Renderer* renderer, bool preferHardware, std::string* error) {
    close();
    codec_ = codec;
    const AVCodec* dec = avcodec_find_decoder(codec == proto::Codec::HEVC ? AV_CODEC_ID_HEVC : AV_CODEC_ID_H264);
    if (!dec) {
        if (error) *error = "FFmpeg build has no decoder for this codec";
        return false;
    }
    ctx_ = avcodec_alloc_context3(dec);
    pkt_ = av_packet_alloc();
    frame_ = av_frame_alloc();
    if (!ctx_ || !pkt_ || !frame_) {
        close();
        if (error) *error = "out of memory";
        return false;
    }
    ctx_->opaque = this;
    // Output every frame as soon as it is decoded; the companion never emits B-frames.
    ctx_->flags |= AV_CODEC_FLAG_LOW_DELAY;
#ifdef AV_CODEC_FLAG2_FAST
    ctx_->flags2 |= AV_CODEC_FLAG2_FAST;
#endif

    hardware_ = false;
    hwRejected_ = false;
    if (preferHardware && renderer && renderer->device()) {
        hwDevice_ = av_hwdevice_ctx_alloc(AV_HWDEVICE_TYPE_D3D11VA);
        if (hwDevice_) {
            auto* devCtx = reinterpret_cast<AVHWDeviceContext*>(hwDevice_->data);
            auto* d3d = static_cast<AVD3D11VADeviceContext*>(devCtx->hwctx);
            d3d->device = renderer->device();
            d3d->device->AddRef();  // released by FFmpeg when the hw context is freed
            d3d->lock = &D3D11Renderer::lockCallback;
            d3d->unlock = &D3D11Renderer::unlockCallback;
            d3d->lock_ctx = renderer->lockContext();
            const int r = av_hwdevice_ctx_init(hwDevice_);
            if (r < 0) {
                PCM_WARN(kLog, "D3D11VA init failed ({}), using software decoding", averr(r));
                av_buffer_unref(&hwDevice_);
            } else {
                ctx_->hw_device_ctx = av_buffer_ref(hwDevice_);
                ctx_->get_format = &pickFormat;
                ctx_->thread_count = 1;  // frame threading adds a frame of latency per thread
                hardware_ = true;
            }
        }
    }
    if (!hardware_) {
        ctx_->thread_count = static_cast<int>(std::clamp(std::thread::hardware_concurrency(), 1u, 8u));
        ctx_->thread_type = FF_THREAD_SLICE;  // slice threads do not add latency
    }
    const int r = avcodec_open2(ctx_, dec, nullptr);
    if (r < 0) {
        if (error) *error = "avcodec_open2: " + averr(r);
        close();
        return false;
    }
    PCM_INFO(kLog, "decoder ready: {}", description());
    return true;
}

void VideoDecoder::close() {
    if (ctx_) avcodec_free_context(&ctx_);
    if (hwDevice_) av_buffer_unref(&hwDevice_);
    if (pkt_) av_packet_free(&pkt_);
    if (frame_) av_frame_free(&frame_);
    hardware_ = false;
}

std::string VideoDecoder::description() const {
    std::string s = proto::toString(codec_);
    s += hardware_ ? " / D3D11VA (GPU)" : " / FFmpeg software";
    return s;
}

VideoDecoder::Result VideoDecoder::decode(const video::EncodedFrame& f,
                                          const std::function<void(const AVFrame*)>& onFrame) {
    if (!ctx_) return Result::Error;
    // Not ref-counted: libavcodec copies the data into a padded buffer.
    pkt_->data = const_cast<uint8_t*>(f.data.data());
    pkt_->size = static_cast<int>(f.data.size());
    pkt_->pts = f.seq;
    pkt_->flags = f.keyframe ? AV_PKT_FLAG_KEY : 0;
    int r = avcodec_send_packet(ctx_, pkt_);
    pkt_->data = nullptr;
    pkt_->size = 0;
    if (r < 0 && r != AVERROR(EAGAIN)) {
        PCM_WARN(kLog, "send_packet: {}", averr(r));
        return r == AVERROR_INVALIDDATA ? Result::NeedKeyframe : Result::Error;
    }
    for (;;) {
        r = avcodec_receive_frame(ctx_, frame_);
        if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) break;
        if (r < 0) {
            PCM_WARN(kLog, "receive_frame: {}", averr(r));
            return Result::NeedKeyframe;
        }
        if (frame_->decode_error_flags != 0) {
            av_frame_unref(frame_);
            return Result::NeedKeyframe;
        }
        onFrame(frame_);
        av_frame_unref(frame_);
    }
    if (hwRejected_ && hardware_) return Result::Error;  // reopen in software
    return Result::Ok;
}

// ----------------------------------------------------------------------------

DecodeWorker::DecodeWorker(video::FrameQueue* queue, D3D11Renderer* renderer) : queue_(queue), renderer_(renderer) {}

DecodeWorker::~DecodeWorker() { stop(); }

void DecodeWorker::start() {
    stop();
    stop_ = false;
    thread_ = std::thread([this] { run(); });
}

void DecodeWorker::stop() {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
}

DecodeWorker::Stats DecodeWorker::stats() {
    Stats s;
    s.decodeMsAvg = decodeMs_.avg();
    s.decodeMsP95 = decodeMs_.percentile(0.95);
    s.queueWaitMsAvg = waitMs_.avg();
    s.fps = fps_.perSecond(nowUs());
    s.decoded = decoded_.load();
    s.errors = errors_.load();
    s.hardware = hardware_.load();
    std::lock_guard<std::mutex> lk(backendMutex_);
    s.backend = backend_;
    return s;
}

void DecodeWorker::run() {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    // MMCSS: decoding keeps pace while the window is in the background.
    DWORD mmTask = 0;
    const HANDLE mm = AvSetMmThreadCharacteristicsW(L"Games", &mmTask);
#endif
    VideoDecoder dec;
    int consecutiveErrors = 0;
    bool allowHw = true;
    video::EncodedFrame f;
    while (!stop_) {
        if (!queue_->pop(f, 50)) continue;
        const auto codec = static_cast<proto::Codec>(codec_.load());
        if (!dec.isOpen() || dec.codec() != codec || reopen_.exchange(false)) {
            std::string err;
            if (!dec.open(codec, renderer_, preferHw_.load() && allowHw, &err)) {
                PCM_ERROR(kLog, "cannot open decoder: {}", err);
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                continue;
            }
            hardware_ = dec.hardware();
            {
                std::lock_guard<std::mutex> lk(backendMutex_);
                backend_ = dec.description();
            }
            if (!f.keyframe) {  // a fresh decoder needs an IDR to start
                queue_->resyncOnKeyframe();
                if (onNeedKeyframe) onNeedKeyframe();
                continue;
            }
        }
        const int64_t t0 = nowUs();
        waitMs_.add(static_cast<double>(t0 - f.hostRecvUs) / 1000.0);
        FrameMeta meta;
        meta.deviceTsUs = f.deviceTsUs;
        meta.hostRecvUs = f.hostRecvUs;
        meta.rotation = f.rotation;
        meta.seq = f.seq;
        const auto res = dec.decode(f, [&](const AVFrame* frame) {
            meta.decodedUs = nowUs();
            decodeMs_.add(static_cast<double>(meta.decodedUs - t0) / 1000.0);
            fps_.add(meta.decodedUs);
            decoded_++;
            renderer_->submit(frame, meta);
        });
        if (res == VideoDecoder::Result::Ok) {
            consecutiveErrors = 0;
            continue;
        }
        errors_++;
        queue_->resyncOnKeyframe();
        if (onNeedKeyframe) onNeedKeyframe();
        if (res == VideoDecoder::Result::Error || ++consecutiveErrors >= 8) {
            if (dec.hardware()) {
                PCM_WARN(kLog, "hardware decoding unreliable, switching to software");
                allowHw = false;
            }
            dec.close();
            consecutiveErrors = 0;
        }
    }
    dec.close();
#ifdef _WIN32
    if (mm) AvRevertMmThreadCharacteristics(mm);
#endif
}

}  // namespace pcm
