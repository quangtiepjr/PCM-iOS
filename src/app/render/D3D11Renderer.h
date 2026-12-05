// Rendering Module: Direct3D 11 flip-model swap chain with a waitable
// frame-latency object. Decoded frames stay on the GPU: D3D11VA decoder
// surfaces are copied GPU-to-GPU into the display texture and converted
// YUV->RGB in a pixel shader. Software-decoded frames are uploaded once.
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <dxgi1_5.h>
#include <windows.h>
#include <wrl/client.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core/ClockSync.h"
#include "core/PcmProtocol.h"
#include "core/Stats.h"

extern "C" {
struct AVFrame;
}

namespace pcm {

using Microsoft::WRL::ComPtr;

struct FrameMeta {
    uint64_t deviceTsUs = 0;  // capture time, device clock
    int64_t hostRecvUs = 0;
    int64_t decodedUs = 0;
    proto::Rotation rotation = proto::Rotation::R0;
    uint32_t seq = 0;
};

struct VideoRect {
    float x = 0, y = 0, w = 0, h = 0;  // client pixels
};

struct RenderStats {
    double presentFps = 0;
    double renderMsAvg = 0;
    double glassLatencyMsAvg = 0;  // capture on iPhone -> Present() on PC
    double glassLatencyMsP95 = 0;
    double decodeToPresentMsAvg = 0;
    int videoWidth = 0;
    int videoHeight = 0;
    bool tearing = false;
    bool hardwareFrames = false;
    uint64_t presented = 0;
};

class D3D11Renderer {
public:
    D3D11Renderer();
    ~D3D11Renderer();

    bool initialize(HWND hwnd, int width, int height, std::string* error);
    void shutdown();

    ID3D11Device* device() const { return device_.Get(); }
    // Shared with FFmpeg's AVD3D11VADeviceContext so decoder and renderer never
    // interleave command sequences on the immediate context.
    static void lockCallback(void* ctx);
    static void unlockCallback(void* ctx);
    void* lockContext() { return &devMutex_; }

    void submit(const AVFrame* frame, const FrameMeta& meta);  // decoder thread
    void resize(int width, int height);                       // any thread
    void setUserRotation(int quarterTurns);
    void setLowLatency(bool on);    // Present without waiting for vblank
    void setAllowTearing(bool on);  // Gaming Mode: tear instead of waiting for composition
    void requestRedraw();
    void setClock(std::shared_ptr<sync::ClockSync> clock);

    VideoRect videoRect() const;
    // Size of the picture as displayed (after rotation); 0x0 before the first frame.
    void displaySize(int& w, int& h) const;
    int effectiveRotation() const;  // quarter turns, stream + user
    RenderStats stats();

    using SnapshotCallback = std::function<void(std::vector<uint8_t> bgra, int width, int height)>;
    void requestSnapshot(SnapshotCallback cb);  // callback runs on the render thread

    // Click-to-photon measurement (docs/PERFORMANCE.md §4). While enabled, the
    // luma of an 8x8 block at (nx, ny) of the *displayed* picture is sampled on
    // every decoded frame. fireProbe() records when the touch was sent; the
    // first frame whose luma departs from the baseline completes the sample.
    void setProbe(bool enabled, float nx, float ny);
    void fireProbe(int64_t touchSentUs);
    // Returns true when a result is available: ms >= 0 latency, ms < 0 timeout.
    bool takeProbeResult(double& ms);

private:
    struct Vertex {
        float x, y, u, v;
    };
    struct ColorCB {
        float m0[4], m1[4], m2[4], offsets[4];
        uint32_t planar;
        float pad[3];
    };

    bool createDevice(std::string* error);
    bool createSwapChain(HWND hwnd, int w, int h, std::string* error);
    bool createPipeline(std::string* error);
    void createRenderTarget();
    void renderLoop();
    void draw(ID3D11RenderTargetView* rtv, int targetW, int targetH, bool letterbox);
    void doSnapshot(SnapshotCallback cb);
    bool ensureHwTexture(DXGI_FORMAT fmt, int w, int h);
    bool ensureSwTextures(bool nv12, int w, int h);
    void uploadPlane(ID3D11Texture2D* tex, const uint8_t* src, int srcStride, int rowBytes, int rows);
    void updateColor(int colorspace, int range, bool planar);
    void probe(const AVFrame* frame);
    double sampleLuma(const AVFrame* frame, int sx, int sy);
    VideoRect computeRect(int cw, int ch) const;

    // D3D objects
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> ctx_;
    ComPtr<IDXGISwapChain1> swap_;
    ComPtr<ID3D11RenderTargetView> rtv_;
    ComPtr<ID3D11VertexShader> vs_;
    ComPtr<ID3D11PixelShader> ps_;
    ComPtr<ID3D11InputLayout> layout_;
    ComPtr<ID3D11Buffer> vb_;
    ComPtr<ID3D11Buffer> cb_;
    ComPtr<ID3D11SamplerState> sampler_;
    HANDLE waitable_ = nullptr;
    bool tearingSupported_ = false;
    UINT swapFlags_ = 0;

    // Display textures (written by submit, read by draw; both under devMutex_).
    ComPtr<ID3D11Texture2D> hwTex_;                 // NV12 / P010, GPU-only
    ComPtr<ID3D11ShaderResourceView> srvY_, srvC_, srvV_;
    ComPtr<ID3D11Texture2D> swY_, swC_, swV_;       // dynamic planes for software frames
    DXGI_FORMAT hwFormat_ = DXGI_FORMAT_UNKNOWN;
    int texW_ = 0, texH_ = 0;                       // allocated texture size
    int frameW_ = 0, frameH_ = 0;                   // visible picture size
    bool planar_ = false;
    bool hasFrame_ = false;
    bool hwFrames_ = false;
    ColorCB color_{};
    int colorKey_ = -1;

    std::recursive_mutex devMutex_;

    // Render thread signalling
    std::thread thread_;
    std::mutex sigMutex_;
    std::condition_variable sigCv_;
    bool newFrame_ = false;
    bool redraw_ = false;
    bool resizePending_ = false;
    bool running_ = false;
    int pendingW_ = 0, pendingH_ = 0;
    int clientW_ = 0, clientH_ = 0;
    FrameMeta pendingMeta_;
    SnapshotCallback snapshotCb_;

    std::atomic<int> streamRotation_{0};
    std::atomic<int> userRotation_{0};
    std::atomic<bool> lowLatency_{true};
    std::atomic<bool> allowTearing_{false};
    mutable std::mutex rectMutex_;
    VideoRect rect_;
    std::atomic<int> dispW_{0}, dispH_{0};

    std::shared_ptr<sync::ClockSync> clock_;
    std::mutex clockMutex_;

    // Stats
    stats::RateMeter presentRate_;
    stats::Rolling renderMs_{120};
    stats::Rolling glassMs_{240};
    stats::Rolling decodeToPresentMs_{120};
    std::atomic<uint64_t> presented_{0};

    // Latency probe
    std::mutex probeMutex_;
    bool probeEnabled_ = false;
    bool probeFired_ = false;
    bool probeHasResult_ = false;
    float probeX_ = 0.5f, probeY_ = 0.5f;
    int64_t probeSentUs_ = 0;
    double probeLast_ = -1;     // luma of the latest frame (baseline before firing)
    double probeBaseline_ = -1;
    double probeResultMs_ = -1;
    ComPtr<ID3D11Texture2D> probeStaging_;
};

}  // namespace pcm
