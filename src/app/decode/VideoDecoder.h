// Video Decoder Module: FFmpeg libavcodec with D3D11VA hardware acceleration
// (falls back to multi-threaded software decoding). Decoder output stays on
// the renderer's D3D11 device, so no GPU->CPU->GPU round trip happens.
#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "core/FrameQueue.h"
#include "core/PcmProtocol.h"
#include "core/Stats.h"

extern "C" {
struct AVCodecContext;
struct AVBufferRef;
struct AVFrame;
struct AVPacket;
}

namespace pcm {

class D3D11Renderer;

class VideoDecoder {
public:
    enum class Result { Ok, NeedKeyframe, Error };

    VideoDecoder() = default;
    ~VideoDecoder();
    VideoDecoder(const VideoDecoder&) = delete;
    VideoDecoder& operator=(const VideoDecoder&) = delete;

    bool open(proto::Codec codec, D3D11Renderer* renderer, bool preferHardware, std::string* error);
    void close();
    bool isOpen() const { return ctx_ != nullptr; }
    bool hardware() const { return hardware_; }
    proto::Codec codec() const { return codec_; }
    std::string description() const;

    Result decode(const video::EncodedFrame& frame, const std::function<void(const AVFrame*)>& onFrame);

    // Used by the libavcodec get_format callback.
    bool hasHwDevice() const { return hwDevice_ != nullptr; }
    void markHwRejected() { hwRejected_ = true; }

private:

    AVCodecContext* ctx_ = nullptr;
    AVBufferRef* hwDevice_ = nullptr;
    AVPacket* pkt_ = nullptr;
    AVFrame* frame_ = nullptr;
    proto::Codec codec_ = proto::Codec::H264;
    bool hardware_ = false;
    bool hwRejected_ = false;
};

// Owns the decoder thread: FrameQueue -> VideoDecoder -> D3D11Renderer.
class DecodeWorker {
public:
    struct Stats {
        double decodeMsAvg = 0;
        double decodeMsP95 = 0;
        double queueWaitMsAvg = 0;  // network arrival -> decode start
        double fps = 0;
        uint64_t decoded = 0;
        uint64_t errors = 0;
        bool hardware = false;
        std::string backend;
    };

    DecodeWorker(video::FrameQueue* queue, D3D11Renderer* renderer);
    ~DecodeWorker();

    void start();
    void stop();
    void setCodec(proto::Codec c) { codec_ = static_cast<int>(c); }
    void setPreferHardware(bool hw) {
        preferHw_ = hw;
        reopen_ = true;
    }
    // Called on the decoder thread when the stream must restart at an IDR.
    std::function<void()> onNeedKeyframe;
    Stats stats();

private:
    void run();

    video::FrameQueue* queue_;
    D3D11Renderer* renderer_;
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::atomic<int> codec_{static_cast<int>(proto::Codec::H264)};
    std::atomic<bool> preferHw_{true};
    std::atomic<bool> reopen_{false};
    std::atomic<bool> hardware_{false};
    std::atomic<uint64_t> decoded_{0};
    std::atomic<uint64_t> errors_{0};
    stats::Rolling decodeMs_{120};
    stats::Rolling waitMs_{120};
    stats::RateMeter fps_;
    std::string backend_;
    std::mutex backendMutex_;
};

}  // namespace pcm
