#include "D3D11Renderer.h"

#include <avrt.h>
#include <d3d11_4.h>
#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
#include <cstring>

extern "C" {
#include <libavutil/frame.h>
#include <libavutil/pixfmt.h>
}

#include "core/Log.h"
#include "core/Time.h"

namespace pcm {
namespace {

constexpr const char* kLog = "render";

const char kShaderSource[] = R"(
cbuffer Color : register(b0) {
    float4 m0; float4 m1; float4 m2; float4 offsets; uint planar; float3 pad;
};
Texture2D texY : register(t0);
Texture2D texC : register(t1);
Texture2D texV : register(t2);
SamplerState samp : register(s0);
struct VSIn { float2 pos : POSITION; float2 uv : TEXCOORD0; };
struct PSIn { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };
PSIn VSMain(VSIn i) { PSIn o; o.pos = float4(i.pos, 0.0, 1.0); o.uv = i.uv; return o; }
float4 PSMain(PSIn i) : SV_TARGET {
    float y = texY.Sample(samp, i.uv).r;
    float2 c = planar != 0 ? float2(texC.Sample(samp, i.uv).r, texV.Sample(samp, i.uv).r)
                           : texC.Sample(samp, i.uv).rg;
    float3 yuv = float3(y, c.x, c.y) - offsets.xyz;
    float3 rgb = float3(dot(m0.xyz, yuv), dot(m1.xyz, yuv), dot(m2.xyz, yuv));
    return float4(saturate(rgb), 1.0);
}
)";

bool compile(const char* entry, const char* target, ComPtr<ID3DBlob>& out, std::string* error) {
    ComPtr<ID3DBlob> err;
    const HRESULT hr = D3DCompile(kShaderSource, sizeof(kShaderSource) - 1, "pcm_yuv", nullptr, nullptr, entry,
                                  target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &out, &err);
    if (FAILED(hr)) {
        if (error)
            *error = std::string("shader compile failed: ") +
                     (err ? static_cast<const char*>(err->GetBufferPointer()) : "unknown");
        return false;
    }
    return true;
}

}  // namespace

D3D11Renderer::D3D11Renderer() = default;
D3D11Renderer::~D3D11Renderer() { shutdown(); }

void D3D11Renderer::lockCallback(void* ctx) { static_cast<std::recursive_mutex*>(ctx)->lock(); }
void D3D11Renderer::unlockCallback(void* ctx) { static_cast<std::recursive_mutex*>(ctx)->unlock(); }

bool D3D11Renderer::initialize(HWND hwnd, int width, int height, std::string* error) {
    hwnd_ = hwnd;
    if (!createDevice(error) || !createSwapChain(hwnd, width, height, error) || !createPipeline(error)) return false;
    if (!createOverlayResources()) PCM_WARN(kLog, "Direct2D unavailable: key hints will not be drawn over the video");
    clientW_ = std::max(1, width);
    clientH_ = std::max(1, height);
    createRenderTarget();
    {
        std::lock_guard<std::mutex> lk(sigMutex_);
        running_ = true;
        redraw_ = true;
    }
    thread_ = std::thread([this] { renderLoop(); });
    PCM_INFO(kLog, "Direct3D 11 renderer ready (tearing {})", tearingSupported_ ? "supported" : "unsupported");
    return true;
}

void D3D11Renderer::shutdown() {
    {
        std::lock_guard<std::mutex> lk(sigMutex_);
        running_ = false;
    }
    sigCv_.notify_all();
    if (thread_.joinable()) thread_.join();
    std::lock_guard<std::recursive_mutex> lk(devMutex_);
    if (ctx_) {
        ctx_->ClearState();
        ctx_->Flush();
    }
    if (waitable_) {
        CloseHandle(waitable_);
        waitable_ = nullptr;
    }
    releaseRenderTarget();
    swap_.Reset();
}

bool D3D11Renderer::createDevice(std::string* error) {
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT;
#ifdef PCM_D3D_DEBUG
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
    D3D_FEATURE_LEVEL got{};
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, 2, D3D11_SDK_VERSION,
                                   &device_, &got, &ctx_);
    if (hr == E_INVALIDARG)  // runtimes without 11_1
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels + 1, 1,
                               D3D11_SDK_VERSION, &device_, &got, &ctx_);
    if (FAILED(hr)) {
        PCM_WARN(kLog, "hardware device with video support failed (0x{}), trying without",
                 static_cast<unsigned long>(hr));
        flags &= ~D3D11_CREATE_DEVICE_VIDEO_SUPPORT;
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels + 1, 1, D3D11_SDK_VERSION,
                               &device_, &got, &ctx_);
    }
    if (FAILED(hr)) {
        PCM_WARN(kLog, "falling back to WARP software rasteriser");
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels + 1, 1, D3D11_SDK_VERSION,
                               &device_, &got, &ctx_);
    }
    if (FAILED(hr)) {
        if (error) *error = "D3D11CreateDevice failed";
        return false;
    }
    ComPtr<ID3D11Multithread> mt;
    if (SUCCEEDED(ctx_.As(&mt))) mt->SetMultithreadProtected(TRUE);
    return true;
}

bool D3D11Renderer::createSwapChain(HWND hwnd, int w, int h, std::string* error) {
    ComPtr<IDXGIDevice> dxgiDevice;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(device_.As(&dxgiDevice)) || FAILED(dxgiDevice->GetAdapter(&adapter)) ||
        FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) {
        if (error) *error = "DXGI factory unavailable";
        return false;
    }
    ComPtr<IDXGIFactory5> f5;
    if (SUCCEEDED(factory.As(&f5))) {
        BOOL allow = FALSE;
        if (SUCCEEDED(f5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allow, sizeof(allow))))
            tearingSupported_ = allow == TRUE;
    }
    DXGI_SWAP_CHAIN_DESC1 d{};
    d.Width = static_cast<UINT>(std::max(1, w));
    d.Height = static_cast<UINT>(std::max(1, h));
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.BufferCount = 2;
    d.Scaling = DXGI_SCALING_STRETCH;
    d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    d.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    swapFlags_ = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT |
                 (tearingSupported_ ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0u);
    d.Flags = swapFlags_;
    const HRESULT hr = factory->CreateSwapChainForHwnd(device_.Get(), hwnd, &d, nullptr, nullptr, &swap_);
    if (FAILED(hr)) {
        if (error) *error = "CreateSwapChainForHwnd failed";
        return false;
    }
    factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
    ComPtr<IDXGISwapChain2> sc2;
    if (SUCCEEDED(swap_.As(&sc2))) {
        sc2->SetMaximumFrameLatency(1);  // never queue more than one frame
        waitable_ = sc2->GetFrameLatencyWaitableObject();
    }
    return true;
}

bool D3D11Renderer::createPipeline(std::string* error) {
    ComPtr<ID3DBlob> vsb, psb;
    if (!compile("VSMain", "vs_4_0", vsb, error) || !compile("PSMain", "ps_4_0", psb, error)) return false;
    if (FAILED(device_->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, &vs_)) ||
        FAILED(device_->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, &ps_))) {
        if (error) *error = "shader creation failed";
        return false;
    }
    const D3D11_INPUT_ELEMENT_DESC il[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    device_->CreateInputLayout(il, 2, vsb->GetBufferPointer(), vsb->GetBufferSize(), &layout_);

    D3D11_BUFFER_DESC vbd{};
    vbd.ByteWidth = sizeof(Vertex) * 4;
    vbd.Usage = D3D11_USAGE_DYNAMIC;
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    vbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device_->CreateBuffer(&vbd, nullptr, &vb_);

    D3D11_BUFFER_DESC cbd{};
    cbd.ByteWidth = sizeof(ColorCB);
    cbd.Usage = D3D11_USAGE_DEFAULT;
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    device_->CreateBuffer(&cbd, nullptr, &cb_);

    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    device_->CreateSamplerState(&sd, &sampler_);
    updateColor(1 /*BT709*/, 1 /*MPEG*/, false);
    return layout_ && vb_ && cb_ && sampler_;
}

void D3D11Renderer::createRenderTarget() {
    ComPtr<ID3D11Texture2D> back;
    if (FAILED(swap_->GetBuffer(0, IID_PPV_ARGS(&back)))) return;
    device_->CreateRenderTargetView(back.Get(), nullptr, &rtv_);
    if (!d2d_) return;
    // Buffer 0 always names the current back buffer of a D3D11 flip-model chain.
    ComPtr<IDXGISurface> surface;
    if (FAILED(back.As(&surface))) return;
    const D2D1_BITMAP_PROPERTIES1 bp =
        D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
    if (FAILED(d2d_->CreateBitmapFromDxgiSurface(surface.Get(), &bp, &d2dTarget_))) d2dTarget_.Reset();
}

void D3D11Renderer::releaseRenderTarget() {
    // Every reference to the back buffers must go before ResizeBuffers.
    if (ctx_) ctx_->OMSetRenderTargets(0, nullptr, nullptr);
    if (d2d_) d2d_->SetTarget(nullptr);
    d2dTarget_.Reset();
    rtv_.Reset();
    if (ctx_) ctx_->Flush();
}

bool D3D11Renderer::createOverlayResources() {
    D2D1_FACTORY_OPTIONS fo{};
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, __uuidof(ID2D1Factory1), &fo,
                                 reinterpret_cast<void**>(d2dFactory_.GetAddressOf()))))
        return false;
    ComPtr<IDXGIDevice> dxgi;
    if (FAILED(device_.As(&dxgi)) || FAILED(d2dFactory_->CreateDevice(dxgi.Get(), &d2dDevice_)) ||
        FAILED(d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &d2d_)) ||
        FAILED(d2d_->CreateSolidColorBrush(D2D1::ColorF(1.f, 1.f, 1.f, 1.f), &d2dBrush_)) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(dwrite_.GetAddressOf())))) {
        d2d_.Reset();
        return false;
    }
    d2d_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    return true;
}

void D3D11Renderer::setOverlay(std::vector<OverlayItem> items, float opacity, bool visible) {
    {
        std::lock_guard<std::mutex> lk(overlayMutex_);
        overlay_ = std::move(items);
        overlayOpacity_ = std::clamp(opacity, 0.f, 1.f);
        overlayVisible_ = visible;
    }
    requestRedraw();
}

void D3D11Renderer::drawOverlay() {
    if (!d2d_ || !d2dTarget_ || !hasFrame_) return;
    std::vector<OverlayItem> items;
    float opacity = 0;
    {
        std::lock_guard<std::mutex> lk(overlayMutex_);
        if (!overlayVisible_ || overlay_.empty() || overlayOpacity_ <= 0.f) return;
        items = overlay_;
        opacity = overlayOpacity_;
    }
    const VideoRect vr = computeRect(clientW_, clientH_);
    if (vr.w <= 1 || vr.h <= 1) return;
    const float fs = std::clamp(vr.h * 0.026f, 10.f, 22.f);
    if (!textFormat_ || std::fabs(fs - textSize_) > 0.5f) {
        textFormat_.Reset();
        if (SUCCEEDED(dwrite_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, fs, L"",
                                                &textFormat_))) {
            textFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            textFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            textFormat_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
        textSize_ = fs;
    }
    d2d_->SetTarget(d2dTarget_.Get());
    d2d_->BeginDraw();
    for (const auto& it : items) {
        const float cx = vr.x + it.x * vr.w + it.dx * vr.h;
        const float cy = vr.y + it.y * vr.h + it.dy * vr.h;
        if (it.ring > 0.f) {
            const float r = it.ring * vr.h;
            d2dBrush_->SetColor(D2D1::ColorF(1.f, 1.f, 1.f, 0.5f * opacity));
            d2d_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), d2dBrush_.Get(), 2.f);
        }
        if (!it.text.empty() && textFormat_) {
            const float w = std::max(fs * 1.9f, fs * 0.62f * static_cast<float>(it.text.size()) + fs * 0.9f);
            const float h = fs * 1.55f;
            const D2D1_ROUNDED_RECT box =
                D2D1::RoundedRect(D2D1::RectF(cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2), h / 2, h / 2);
            d2dBrush_->SetColor(D2D1::ColorF(0.f, 0.f, 0.f, 0.55f * opacity));
            d2d_->FillRoundedRectangle(box, d2dBrush_.Get());
            d2dBrush_->SetColor(D2D1::ColorF(1.f, 1.f, 1.f, 0.85f * opacity));
            d2d_->DrawRoundedRectangle(box, d2dBrush_.Get(), 1.f);
            d2d_->DrawText(it.text.c_str(), static_cast<UINT32>(it.text.size()), textFormat_.Get(), box.rect,
                           d2dBrush_.Get());
        }
    }
    const HRESULT hr = d2d_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        d2d_->SetTarget(nullptr);
        d2dTarget_.Reset();
        PCM_WARN(kLog, "Direct2D target lost; key hints will return after the next resize");
    }
}

bool D3D11Renderer::windowMinimized() const {
    const HWND root = hwnd_ ? GetAncestor(hwnd_, GA_ROOT) : nullptr;
    return root && IsIconic(root);
}

// --------------------------------------------------------------------------
// Colour
// --------------------------------------------------------------------------

void D3D11Renderer::updateColor(int colorspace, int range, bool planar) {
    const bool full = range == AVCOL_RANGE_JPEG;
    const bool bt601 = colorspace == AVCOL_SPC_BT470BG || colorspace == AVCOL_SPC_SMPTE170M;
    const int key = (full ? 1 : 0) | (bt601 ? 2 : 0) | (planar ? 4 : 0);
    if (key == colorKey_) return;
    colorKey_ = key;
    ColorCB c{};
    const float ys = full ? 1.0f : 1.164384f;
    // Rows: R, G, B; columns: Y, U, V (limited-range chroma scale folded in).
    float r[3], g[3], b[3];
    if (bt601) {
        if (full) {
            r[0] = 1; r[1] = 0;          r[2] = 1.402f;
            g[0] = 1; g[1] = -0.344136f; g[2] = -0.714136f;
            b[0] = 1; b[1] = 1.772f;     b[2] = 0;
        } else {
            r[0] = ys; r[1] = 0;          r[2] = 1.596027f;
            g[0] = ys; g[1] = -0.391762f; g[2] = -0.812968f;
            b[0] = ys; b[1] = 2.017232f;  b[2] = 0;
        }
    } else {  // BT.709 (VideoToolbox default for screen content)
        if (full) {
            r[0] = 1; r[1] = 0;          r[2] = 1.5748f;
            g[0] = 1; g[1] = -0.187324f; g[2] = -0.468124f;
            b[0] = 1; b[1] = 1.8556f;    b[2] = 0;
        } else {
            r[0] = ys; r[1] = 0;          r[2] = 1.792741f;
            g[0] = ys; g[1] = -0.213249f; g[2] = -0.532909f;
            b[0] = ys; b[1] = 2.112402f;  b[2] = 0;
        }
    }
    for (int i = 0; i < 3; ++i) {
        c.m0[i] = r[i];
        c.m1[i] = g[i];
        c.m2[i] = b[i];
    }
    c.offsets[0] = full ? 0.f : 16.f / 255.f;
    c.offsets[1] = c.offsets[2] = 128.f / 255.f;
    c.planar = planar ? 1u : 0u;
    color_ = c;
    ctx_->UpdateSubresource(cb_.Get(), 0, nullptr, &color_, 0, 0);
}

// --------------------------------------------------------------------------
// Frame upload (decoder thread)
// --------------------------------------------------------------------------

bool D3D11Renderer::ensureHwTexture(DXGI_FORMAT fmt, int w, int h) {
    const int w2 = (w + 1) & ~1;
    const int h2 = (h + 1) & ~1;
    if (hwTex_ && hwFormat_ == fmt && texW_ == w2 && texH_ == h2) return true;
    DXGI_FORMAT lumaFmt, chromaFmt;
    if (fmt == DXGI_FORMAT_NV12) {
        lumaFmt = DXGI_FORMAT_R8_UNORM;
        chromaFmt = DXGI_FORMAT_R8G8_UNORM;
    } else if (fmt == DXGI_FORMAT_P010) {
        lumaFmt = DXGI_FORMAT_R16_UNORM;
        chromaFmt = DXGI_FORMAT_R16G16_UNORM;
    } else {
        PCM_ERROR(kLog, "unsupported decoder surface format {}", static_cast<int>(fmt));
        return false;
    }
    hwTex_.Reset();
    srvY_.Reset();
    srvC_.Reset();
    srvV_.Reset();
    swY_.Reset();
    swC_.Reset();
    swV_.Reset();
    D3D11_TEXTURE2D_DESC d{};
    d.Width = static_cast<UINT>(w2);
    d.Height = static_cast<UINT>(h2);
    d.MipLevels = 1;
    d.ArraySize = 1;
    d.Format = fmt;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_DEFAULT;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(device_->CreateTexture2D(&d, nullptr, &hwTex_))) {
        PCM_ERROR(kLog, "cannot create {}x{} display texture", w2, h2);
        return false;
    }
    D3D11_SHADER_RESOURCE_VIEW_DESC sv{};
    sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    sv.Texture2D.MipLevels = 1;
    sv.Format = lumaFmt;  // D3D11 selects the plane from the view format
    device_->CreateShaderResourceView(hwTex_.Get(), &sv, &srvY_);
    sv.Format = chromaFmt;
    device_->CreateShaderResourceView(hwTex_.Get(), &sv, &srvC_);
    hwFormat_ = fmt;
    texW_ = w2;
    texH_ = h2;
    planar_ = false;
    hwFrames_ = true;
    probeStaging_.Reset();
    PCM_INFO(kLog, "zero-copy display texture {}x{} ({})", w2, h2, fmt == DXGI_FORMAT_NV12 ? "NV12" : "P010");
    return srvY_ && srvC_;
}

bool D3D11Renderer::ensureSwTextures(bool nv12, int w, int h) {
    if (swY_ && !hwFrames_ && planar_ == !nv12 && texW_ == w && texH_ == h) return true;
    hwTex_.Reset();
    srvY_.Reset();
    srvC_.Reset();
    srvV_.Reset();
    swY_.Reset();
    swC_.Reset();
    swV_.Reset();
    auto make = [&](DXGI_FORMAT f, int tw, int th, ComPtr<ID3D11Texture2D>& tex, ComPtr<ID3D11ShaderResourceView>& srv) {
        D3D11_TEXTURE2D_DESC d{};
        d.Width = static_cast<UINT>(tw);
        d.Height = static_cast<UINT>(th);
        d.MipLevels = 1;
        d.ArraySize = 1;
        d.Format = f;
        d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_DYNAMIC;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        return SUCCEEDED(device_->CreateTexture2D(&d, nullptr, &tex)) &&
               SUCCEEDED(device_->CreateShaderResourceView(tex.Get(), nullptr, &srv));
    };
    const int cw = (w + 1) / 2, ch = (h + 1) / 2;
    bool ok = make(DXGI_FORMAT_R8_UNORM, w, h, swY_, srvY_);
    if (nv12) {
        ok = ok && make(DXGI_FORMAT_R8G8_UNORM, cw, ch, swC_, srvC_);
    } else {
        ok = ok && make(DXGI_FORMAT_R8_UNORM, cw, ch, swC_, srvC_) && make(DXGI_FORMAT_R8_UNORM, cw, ch, swV_, srvV_);
    }
    texW_ = w;
    texH_ = h;
    planar_ = !nv12;
    hwFrames_ = false;
    hwFormat_ = DXGI_FORMAT_UNKNOWN;
    PCM_INFO(kLog, "software-upload textures {}x{} ({})", w, h, nv12 ? "NV12" : "I420");
    return ok;
}

void D3D11Renderer::uploadPlane(ID3D11Texture2D* tex, const uint8_t* src, int srcStride, int rowBytes, int rows) {
    D3D11_MAPPED_SUBRESOURCE m{};
    if (FAILED(ctx_->Map(tex, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    auto* dst = static_cast<uint8_t*>(m.pData);
    const size_t n = std::min<size_t>(static_cast<size_t>(rowBytes), m.RowPitch);
    for (int y = 0; y < rows; ++y) std::memcpy(dst + static_cast<size_t>(y) * m.RowPitch, src + static_cast<ptrdiff_t>(y) * srcStride, n);
    ctx_->Unmap(tex, 0);
}

void D3D11Renderer::submit(const AVFrame* frame, const FrameMeta& meta) {
    if (!frame || !device_) return;
    {
        std::lock_guard<std::recursive_mutex> lk(devMutex_);
        const int w = frame->width, h = frame->height;
        if (frame->format == AV_PIX_FMT_D3D11) {
            auto* src = reinterpret_cast<ID3D11Texture2D*>(frame->data[0]);
            const UINT index = static_cast<UINT>(reinterpret_cast<intptr_t>(frame->data[1]));
            D3D11_TEXTURE2D_DESC sd{};
            src->GetDesc(&sd);
            if (!ensureHwTexture(sd.Format, w, h)) return;
            D3D11_BOX box{0, 0, 0, std::min<UINT>(static_cast<UINT>(texW_), sd.Width),
                          std::min<UINT>(static_cast<UINT>(texH_), sd.Height), 1};
            ctx_->CopySubresourceRegion(hwTex_.Get(), 0, 0, 0, 0, src, index, &box);
        } else if (frame->format == AV_PIX_FMT_YUV420P || frame->format == AV_PIX_FMT_YUVJ420P) {
            if (!ensureSwTextures(false, w, h)) return;
            const int cw = (w + 1) / 2, ch = (h + 1) / 2;
            uploadPlane(swY_.Get(), frame->data[0], frame->linesize[0], w, h);
            uploadPlane(swC_.Get(), frame->data[1], frame->linesize[1], cw, ch);
            uploadPlane(swV_.Get(), frame->data[2], frame->linesize[2], cw, ch);
        } else if (frame->format == AV_PIX_FMT_NV12) {
            if (!ensureSwTextures(true, w, h)) return;
            const int cw = (w + 1) / 2, ch = (h + 1) / 2;
            uploadPlane(swY_.Get(), frame->data[0], frame->linesize[0], w, h);
            uploadPlane(swC_.Get(), frame->data[1], frame->linesize[1], cw * 2, ch);
        } else {
            static bool warned = false;
            if (!warned) PCM_ERROR(kLog, "unsupported pixel format {}", frame->format);
            warned = true;
            return;
        }
        frameW_ = w;
        frameH_ = h;
        lastFrameW_ = w;
        lastFrameH_ = h;
        updateColor(frame->colorspace, frame->color_range, planar_);
        hasFrame_ = true;
        streamRotation_ = static_cast<int>(meta.rotation) & 3;
        const int r = effectiveRotation();
        dispW_ = (r & 1) ? h : w;
        dispH_ = (r & 1) ? w : h;
        probe(frame);
    }
    {
        std::lock_guard<std::mutex> lk(sigMutex_);
        pendingMeta_ = meta;
        newFrame_ = true;
    }
    sigCv_.notify_one();
}

// --------------------------------------------------------------------------
// Render thread
// --------------------------------------------------------------------------

VideoRect D3D11Renderer::computeRect(int cw, int ch) const {
    VideoRect r;
    const int dw = dispW_.load(), dh = dispH_.load();
    if (dw <= 0 || dh <= 0 || cw <= 0 || ch <= 0) return r;
    const float s = std::min(static_cast<float>(cw) / static_cast<float>(dw),
                             static_cast<float>(ch) / static_cast<float>(dh));
    r.w = static_cast<float>(dw) * s;
    r.h = static_cast<float>(dh) * s;
    r.x = (static_cast<float>(cw) - r.w) * 0.5f;
    r.y = (static_cast<float>(ch) - r.h) * 0.5f;
    return r;
}

void D3D11Renderer::draw(ID3D11RenderTargetView* rtv, int tw, int th, bool letterbox) {
    const float clearColor[4] = {0.f, 0.f, 0.f, 1.f};
    ctx_->ClearRenderTargetView(rtv, clearColor);
    if (!hasFrame_ || tw <= 0 || th <= 0) return;

    const VideoRect vr = letterbox ? computeRect(tw, th) : VideoRect{0, 0, static_cast<float>(tw), static_cast<float>(th)};
    const float l = vr.x / static_cast<float>(tw) * 2.f - 1.f;
    const float rt = (vr.x + vr.w) / static_cast<float>(tw) * 2.f - 1.f;
    const float t = 1.f - vr.y / static_cast<float>(th) * 2.f;
    const float b = 1.f - (vr.y + vr.h) / static_cast<float>(th) * 2.f;
    // Visible part of the (possibly padded) texture.
    const float um = static_cast<float>(frameW_) / static_cast<float>(std::max(1, texW_));
    const float vm = static_cast<float>(frameH_) / static_cast<float>(std::max(1, texH_));
    const float src[4][2] = {{0, 0}, {um, 0}, {um, vm}, {0, vm}};  // TL TR BR BL of the source
    const int rot = effectiveRotation();
    // For a clockwise display rotation of `rot` quarter turns, displayed corner k
    // shows source corner (k - rot) mod 4.
    auto corner = [&](int k) { return src[(k - rot + 4) & 3]; };
    const Vertex v[4] = {
        {l, t, corner(0)[0], corner(0)[1]},   // TL
        {rt, t, corner(1)[0], corner(1)[1]},  // TR
        {l, b, corner(3)[0], corner(3)[1]},   // BL
        {rt, b, corner(2)[0], corner(2)[1]},  // BR
    };
    D3D11_MAPPED_SUBRESOURCE m{};
    if (SUCCEEDED(ctx_->Map(vb_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
        std::memcpy(m.pData, v, sizeof(v));
        ctx_->Unmap(vb_.Get(), 0);
    }
    D3D11_VIEWPORT vp{0, 0, static_cast<float>(tw), static_cast<float>(th), 0, 1};
    ctx_->RSSetViewports(1, &vp);
    ctx_->OMSetRenderTargets(1, &rtv, nullptr);
    // Direct2D (key hints) shares this device: start from default pipeline state.
    ctx_->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    ctx_->OMSetDepthStencilState(nullptr, 0);
    ctx_->RSSetState(nullptr);
    ctx_->GSSetShader(nullptr, nullptr, 0);
    ctx_->HSSetShader(nullptr, nullptr, 0);
    ctx_->DSSetShader(nullptr, nullptr, 0);
    const UINT stride = sizeof(Vertex), offset = 0;
    ID3D11Buffer* vbs[] = {vb_.Get()};
    ctx_->IASetVertexBuffers(0, 1, vbs, &stride, &offset);
    ctx_->IASetInputLayout(layout_.Get());
    ctx_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx_->VSSetShader(vs_.Get(), nullptr, 0);
    ctx_->PSSetShader(ps_.Get(), nullptr, 0);
    ID3D11ShaderResourceView* srvs[3] = {srvY_.Get(), srvC_.Get(), srvV_.Get()};
    ctx_->PSSetShaderResources(0, 3, srvs);
    ID3D11SamplerState* ss[] = {sampler_.Get()};
    ctx_->PSSetSamplers(0, 1, ss);
    ID3D11Buffer* cbs[] = {cb_.Get()};
    ctx_->PSSetConstantBuffers(0, 1, cbs);
    ctx_->Draw(4, 0);
    ID3D11ShaderResourceView* none[3] = {nullptr, nullptr, nullptr};
    ctx_->PSSetShaderResources(0, 3, none);  // the decoder thread writes these next
}

void D3D11Renderer::renderLoop() {
    // MMCSS "Games": keeps presenting on time when the window is in the
    // background and Windows throttles the process (laptops on battery).
    DWORD mmTask = 0;
    const HANDLE mm = AvSetMmThreadCharacteristicsW(L"Games", &mmTask);
    bool deferredResize = false;
    int deferredW = 0, deferredH = 0;
    for (;;) {
        bool frame = false, resize = false;
        int rw = 0, rh = 0;
        FrameMeta meta;
        SnapshotCallback snap;
        {
            std::unique_lock<std::mutex> lk(sigMutex_);
            sigCv_.wait_for(lk, std::chrono::milliseconds(250),
                            [&] { return !running_ || newFrame_ || redraw_ || resizePending_ || snapshotCb_; });
            if (!running_) break;
            frame = newFrame_;
            const bool redraw = redraw_;
            resize = resizePending_;
            rw = pendingW_;
            rh = pendingH_;
            meta = pendingMeta_;
            snap = std::move(snapshotCb_);
            snapshotCb_ = nullptr;
            newFrame_ = redraw_ = resizePending_ = false;
            if (!frame && !redraw && !resize && !snap) continue;
        }
        if (resize) {
            deferredResize = true;
            deferredW = rw;
            deferredH = rh;
        }
        // Minimised: nothing is visible, so skip drawing and presenting (and the
        // frame-latency wait, which would not be signalled) until restored.
        if (windowMinimized()) {
            if (snap) {
                std::lock_guard<std::recursive_mutex> lk(devMutex_);
                doSnapshot(std::move(snap));
            }
            continue;
        }
        // Block until DXGI can take another frame *before* rendering, so the
        // picture we draw is the newest one when it reaches the screen.
        if (waitable_) WaitForSingleObjectEx(waitable_, 100, TRUE);
        {
            std::lock_guard<std::mutex> lk(sigMutex_);
            if (newFrame_) {  // a newer frame arrived while waiting: draw that one
                meta = pendingMeta_;
                newFrame_ = false;
                frame = true;
            }
        }
        const int64_t t0 = nowUs();
        {
            std::lock_guard<std::recursive_mutex> lk(devMutex_);
            if (deferredResize && deferredW > 0 && deferredH > 0) {
                releaseRenderTarget();
                const HRESULT hr = swap_->ResizeBuffers(0, static_cast<UINT>(deferredW), static_cast<UINT>(deferredH),
                                                        DXGI_FORMAT_UNKNOWN, swapFlags_);
                if (FAILED(hr)) PCM_ERROR(kLog, "ResizeBuffers failed 0x{}", static_cast<unsigned long>(hr));
                clientW_ = deferredW;
                clientH_ = deferredH;
                createRenderTarget();
            }
            deferredResize = false;
            if (rtv_) draw(rtv_.Get(), clientW_, clientH_, true);
            {
                std::lock_guard<std::mutex> rl(rectMutex_);
                rect_ = computeRect(clientW_, clientH_);
            }
            if (snap) doSnapshot(std::move(snap));  // before the hints: snapshots show the game only
            if (rtv_) drawOverlay();
        }
        const bool ll = lowLatency_.load();
        const UINT sync = ll ? 0u : 1u;
        const UINT flags = (ll && allowTearing_.load() && tearingSupported_) ? DXGI_PRESENT_ALLOW_TEARING : 0u;
        const HRESULT hr = swap_->Present(sync, flags);
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
            PCM_CRITICAL(kLog, "GPU device lost (0x{}); restart mirroring", static_cast<unsigned long>(hr));
        }
        const int64_t t1 = nowUs();
        renderMs_.add(static_cast<double>(t1 - t0) / 1000.0);
        presentRate_.add(t1);
        presented_++;
        if (frame && meta.decodedUs > 0) {
            decodeToPresentMs_.add(static_cast<double>(t1 - meta.decodedUs) / 1000.0);
            std::shared_ptr<sync::ClockSync> clock;
            {
                std::lock_guard<std::mutex> cl(clockMutex_);
                clock = clock_;
            }
            if (clock && clock->valid()) {
                const double ms = static_cast<double>(t1 - clock->deviceToHost(static_cast<int64_t>(meta.deviceTsUs))) / 1000.0;
                if (ms > 0 && ms < 2000) glassMs_.add(ms);
            }
        }
    }
    if (mm) AvRevertMmThreadCharacteristics(mm);
}

void D3D11Renderer::doSnapshot(SnapshotCallback cb) {
    const int dw = dispW_.load(), dh = dispH_.load();
    if (!cb) return;
    if (!hasFrame_ || dw <= 0 || dh <= 0) {
        cb({}, 0, 0);
        return;
    }
    D3D11_TEXTURE2D_DESC d{};
    d.Width = static_cast<UINT>(dw);
    d.Height = static_cast<UINT>(dh);
    d.MipLevels = 1;
    d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_DEFAULT;
    d.BindFlags = D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> target, staging;
    ComPtr<ID3D11RenderTargetView> rtv;
    if (FAILED(device_->CreateTexture2D(&d, nullptr, &target)) ||
        FAILED(device_->CreateRenderTargetView(target.Get(), nullptr, &rtv))) {
        cb({}, 0, 0);
        return;
    }
    draw(rtv.Get(), dw, dh, false);
    d.Usage = D3D11_USAGE_STAGING;
    d.BindFlags = 0;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(device_->CreateTexture2D(&d, nullptr, &staging))) {
        cb({}, 0, 0);
        return;
    }
    ctx_->CopyResource(staging.Get(), target.Get());
    D3D11_MAPPED_SUBRESOURCE m{};
    std::vector<uint8_t> out(static_cast<size_t>(dw) * static_cast<size_t>(dh) * 4);
    if (SUCCEEDED(ctx_->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &m))) {
        for (int y = 0; y < dh; ++y)
            std::memcpy(out.data() + static_cast<size_t>(y) * dw * 4,
                        static_cast<const uint8_t*>(m.pData) + static_cast<size_t>(y) * m.RowPitch,
                        static_cast<size_t>(dw) * 4);
        ctx_->Unmap(staging.Get(), 0);
    }
    // Restore the swap-chain target for the next present.
    if (rtv_) {
        ID3D11RenderTargetView* rt[] = {rtv_.Get()};
        ctx_->OMSetRenderTargets(1, rt, nullptr);
    }
    cb(std::move(out), dw, dh);
}

// --------------------------------------------------------------------------
// Public helpers
// --------------------------------------------------------------------------

void D3D11Renderer::resize(int width, int height) {
    {
        std::lock_guard<std::mutex> lk(sigMutex_);
        pendingW_ = width;
        pendingH_ = height;
        resizePending_ = true;
    }
    sigCv_.notify_one();
}

void D3D11Renderer::setUserRotation(int quarterTurns) {
    // GUI thread: never wait for devMutex_. The render thread can hold it inside
    // DXGI calls that send messages to this (window-owning) thread.
    userRotation_ = ((quarterTurns % 4) + 4) % 4;
    const int r = effectiveRotation();
    const int w = lastFrameW_.load(), h = lastFrameH_.load();
    dispW_ = (r & 1) ? h : w;
    dispH_ = (r & 1) ? w : h;
    requestRedraw();
}

void D3D11Renderer::setLowLatency(bool on) { lowLatency_ = on; }
void D3D11Renderer::setAllowTearing(bool on) { allowTearing_ = on; }

void D3D11Renderer::requestRedraw() {
    {
        std::lock_guard<std::mutex> lk(sigMutex_);
        redraw_ = true;
    }
    sigCv_.notify_one();
}

void D3D11Renderer::setClock(std::shared_ptr<sync::ClockSync> clock) {
    std::lock_guard<std::mutex> lk(clockMutex_);
    clock_ = std::move(clock);
}

VideoRect D3D11Renderer::videoRect() const {
    std::lock_guard<std::mutex> lk(rectMutex_);
    return rect_;
}

void D3D11Renderer::displaySize(int& w, int& h) const {
    w = dispW_.load();
    h = dispH_.load();
}

int D3D11Renderer::effectiveRotation() const { return (streamRotation_.load() + userRotation_.load()) & 3; }

RenderStats D3D11Renderer::stats() {
    RenderStats s;
    const int64_t now = nowUs();
    s.presentFps = presentRate_.perSecond(now);
    s.renderMsAvg = renderMs_.avg();
    s.glassLatencyMsAvg = glassMs_.avg();
    s.glassLatencyMsP95 = glassMs_.percentile(0.95);
    s.decodeToPresentMsAvg = decodeToPresentMs_.avg();
    s.videoWidth = dispW_.load();
    s.videoHeight = dispH_.load();
    s.tearing = tearingSupported_ && lowLatency_.load() && allowTearing_.load();
    s.hardwareFrames = hwFrames_;
    s.presented = presented_.load();
    return s;
}

void D3D11Renderer::requestSnapshot(SnapshotCallback cb) {
    {
        std::lock_guard<std::mutex> lk(sigMutex_);
        snapshotCb_ = std::move(cb);
    }
    sigCv_.notify_one();
}

// --------------------------------------------------------------------------
// Latency probe
// --------------------------------------------------------------------------

void D3D11Renderer::setProbe(bool enabled, float nx, float ny) {
    std::lock_guard<std::mutex> lk(probeMutex_);
    probeEnabled_ = enabled;
    probeX_ = std::clamp(nx, 0.f, 1.f);
    probeY_ = std::clamp(ny, 0.f, 1.f);
    probeFired_ = false;
    probeHasResult_ = false;
    probeLast_ = -1;
}

void D3D11Renderer::fireProbe(int64_t touchSentUs) {
    std::lock_guard<std::mutex> lk(probeMutex_);
    probeFired_ = true;
    probeHasResult_ = false;
    probeSentUs_ = touchSentUs;
    probeBaseline_ = probeLast_;
}

bool D3D11Renderer::takeProbeResult(double& ms) {
    std::lock_guard<std::mutex> lk(probeMutex_);
    if (probeFired_ && nowUs() - probeSentUs_ > 3'000'000) {  // nothing changed on screen
        probeFired_ = false;
        probeHasResult_ = true;
        probeResultMs_ = -1;
    }
    if (!probeHasResult_) return false;
    probeHasResult_ = false;
    ms = probeResultMs_;
    return true;
}

double D3D11Renderer::sampleLuma(const AVFrame* frame, int sx, int sy) {
    constexpr int kBlock = 8;
    double sum = 0;
    if (frame->format == AV_PIX_FMT_D3D11) {
        if (!probeStaging_) {
            D3D11_TEXTURE2D_DESC d{};
            d.Width = d.Height = kBlock;
            d.MipLevels = d.ArraySize = 1;
            d.Format = hwFormat_;
            d.SampleDesc.Count = 1;
            d.Usage = D3D11_USAGE_STAGING;
            d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            if (FAILED(device_->CreateTexture2D(&d, nullptr, &probeStaging_))) return -1;
        }
        D3D11_BOX box{static_cast<UINT>(sx), static_cast<UINT>(sy), 0, static_cast<UINT>(sx + kBlock),
                      static_cast<UINT>(sy + kBlock), 1};
        ctx_->CopySubresourceRegion(probeStaging_.Get(), 0, 0, 0, 0, hwTex_.Get(), 0, &box);
        D3D11_MAPPED_SUBRESOURCE m{};
        if (FAILED(ctx_->Map(probeStaging_.Get(), 0, D3D11_MAP_READ, 0, &m))) return -1;
        const bool p010 = hwFormat_ == DXGI_FORMAT_P010;
        for (int y = 0; y < kBlock; ++y) {
            const uint8_t* row = static_cast<const uint8_t*>(m.pData) + static_cast<size_t>(y) * m.RowPitch;
            for (int x = 0; x < kBlock; ++x)
                sum += p010 ? (reinterpret_cast<const uint16_t*>(row)[x] >> 8) : row[x];
        }
        ctx_->Unmap(probeStaging_.Get(), 0);
    } else {
        for (int y = 0; y < kBlock; ++y) {
            const uint8_t* row = frame->data[0] + static_cast<ptrdiff_t>(sy + y) * frame->linesize[0];
            for (int x = 0; x < kBlock; ++x) sum += row[sx + x];
        }
    }
    return sum / (kBlock * kBlock);
}

void D3D11Renderer::probe(const AVFrame* frame) {
    std::lock_guard<std::mutex> lk(probeMutex_);
    if (!probeEnabled_ || frameW_ < 16 || frameH_ < 16) return;
    // Displayed (u,v) -> source (sx,sy), inverse of the display rotation.
    const float u = probeX_, v = probeY_;
    float su = u, sv = v;
    switch (effectiveRotation()) {
        case 1: su = v; sv = 1.f - u; break;
        case 2: su = 1.f - u; sv = 1.f - v; break;
        case 3: su = 1.f - v; sv = u; break;
        default: break;
    }
    const int sx = std::clamp(static_cast<int>(su * static_cast<float>(frameW_)) & ~1, 0, frameW_ - 9) & ~1;
    const int sy = std::clamp(static_cast<int>(sv * static_cast<float>(frameH_)) & ~1, 0, frameH_ - 9) & ~1;
    const double luma = sampleLuma(frame, sx, sy);
    if (luma < 0) return;
    if (probeFired_ && probeBaseline_ >= 0 && std::fabs(luma - probeBaseline_) > 40.0) {
        probeResultMs_ = static_cast<double>(nowUs() - probeSentUs_) / 1000.0;
        probeHasResult_ = true;
        probeFired_ = false;
    }
    probeLast_ = luma;
}

}  // namespace pcm
