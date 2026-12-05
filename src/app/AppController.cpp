#include "AppController.h"

#include "mapping/OverlayBuilder.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QStandardPaths>

#include <algorithm>

#include "control/ControlBackend.h"
#include "control/HidBridgeBackend.h"
#include "control/WdaBackend.h"
#include "core/Log.h"
#include "core/Time.h"
#include "decode/VideoDecoder.h"
#include "device/DeviceManager.h"
#include "input/InputRouter.h"
#include "perf/PerfMonitor.h"
#include "render/VideoWidget.h"
#include "stream/StreamSession.h"
#include "transport/Transport.h"
#ifdef PCM_ENABLE_WINRT_BLE
#include "control/WinBleHidBackend.h"
#endif

#ifdef _WIN32
#include <timeapi.h>
#endif

namespace pcm {

namespace {
constexpr const char* kLog = "app";
constexpr int kLatencySamples = 11;  // first one is a warm-up and discarded
}  // namespace

AppController::AppController(QObject* parent)
    : QObject(parent),
      settings_(AppSettings::load()),
      queue_(std::make_unique<video::FrameQueue>(3)),
      clock_(std::make_shared<sync::ClockSync>()) {
    devices_ = new DeviceManager(this);
    session_ = new StreamSession(queue_.get(), clock_, this);
    input_ = new InputRouter(this);
    perf_ = new PerfMonitor(this);
    input_->setSession(session_);

    keymaps_.setSamplesDir(QCoreApplication::applicationDirPath() + "/profiles");
    keymaps_.installSamples(keymaps_.samplesDir());

    connect(devices_, &DeviceManager::deviceReady, this, &AppController::onDeviceReady);
    connect(devices_, &DeviceManager::deviceRemoved, this, &AppController::onDeviceRemoved);
    connect(devices_, &DeviceManager::deviceAdded, this, [this](const QString& udid) {
        emit notify(tr("Đã cắm iPhone"), tr("Đang đọc thông tin %1…").arg(DeviceManager::maskUdid(udid)));
    });
    connect(devices_, &DeviceManager::serviceProblem, this,
            [this](const QString& m) { emit notify(tr("Thiếu thành phần Apple"), m); });

    connect(session_, &StreamSession::helloReceived, this, [this](const proto::Hello& h) {
        hello_ = h;
        lastDispW_ = lastDispH_ = 0;  // force geometry refresh with the new point size
    });
    connect(session_, &StreamSession::videoConfigChanged, this, [this](const proto::VideoConfig& vc) {
        if (decoder_) decoder_->setCodec(vc.codec);
    });
    connect(session_, &StreamSession::stateChanged, this,
            [this](StreamSession::State s, const QString& detail) {
                const bool streaming = s == StreamSession::State::Streaming;
                QString text = detail;
                if (text.isEmpty()) {
                    switch (s) {
                        case StreamSession::State::Idle: text = tr("Chưa phát"); break;
                        case StreamSession::State::Connecting: text = tr("Đang kết nối…"); break;
                        case StreamSession::State::WaitingForBroadcast:
                            text = tr("Mở easyMirror và bấm Bắt đầu phát");
                            break;
                        case StreamSession::State::Handshaking: text = tr("Đang bắt tay…"); break;
                        case StreamSession::State::Streaming: text = tr("Đang phát"); break;
                        case StreamSession::State::Reconnecting: text = tr("Đang kết nối lại…"); break;
                    }
                }
                if (streaming && !streamingAnnounced_) {
                    streamingAnnounced_ = true;
                    emit notify(tr("Đang phát màn hình"), QString::fromStdString(hello_.deviceName));
                }
                if (!streaming && s != StreamSession::State::Handshaking) streamingAnnounced_ = false;
                emit streamStateChanged(text, streaming);
            });
    connect(session_, &StreamSession::textPasteResult, input_, &InputRouter::onTextPasteResult);
    connect(input_, &InputRouter::calibrationPicked, this, [this](control::NormPoint p) {
        int dw = 0, dh = 0;
        if (video_ && video_->renderer()) video_->renderer()->displaySize(dw, dh);
        const double lo = std::min(hello_.pointWidth, hello_.pointHeight);
        const double hi = std::max(hello_.pointWidth, hello_.pointHeight);
        const bool landscape = dw > dh;
        const double wPt = (landscape ? hi : lo) > 0 ? (landscape ? hi : lo) : 393.0;
        const double hPt = (landscape ? lo : hi) > 0 ? (landscape ? lo : hi) : 852.0;
        const double px = p.x * wPt, py = p.y * hPt;
        constexpr int kCounts = 200;
        double cpp = 0;
        int n = 0;
        if (px > 5) {
            cpp += kCounts / px;
            ++n;
        }
        if (py > 5) {
            cpp += kCounts / py;
            ++n;
        }
        if (n == 0) return;
        cpp /= n;
        settings_.countsPerPoint = std::clamp(cpp, 0.1, 20.0);
        applySettings();
        emit calibrationResult(settings_.countsPerPoint);
    });

    geometryTimer_.setInterval(250);
    connect(&geometryTimer_, &QTimer::timeout, this, &AppController::pollGeometry);
    geometryTimer_.start();

    lt_.timer.setInterval(5);
    connect(&lt_.timer, &QTimer::timeout, this, &AppController::latencyStep);

    // Start detection once the UI has connected to our signals.
    QTimer::singleShot(0, this, [this] {
        QString err;
        devices_->start(&err);
        if (!err.isEmpty()) emit notify(tr("Lỗi phát hiện thiết bị"), err);
    });
}

AppController::~AppController() {
    lt_.timer.stop();
    if (backend_) backend_->stop();
    session_->stop();
    if (decoder_) decoder_->stop();
#ifdef _WIN32
    if (settings_.gamingMode) timeEndPeriod(1);
#endif
}

void AppController::attachVideo(VideoWidget* video) {
    video_ = video;
    D3D11Renderer* r = video->renderer();
    if (r) {
        r->setClock(clock_);
        decoder_ = std::make_unique<DecodeWorker>(queue_.get(), r);
        decoder_->onNeedKeyframe = [this] { session_->requestKeyframe(); };
    }
    perf_->attach(session_, decoder_.get(), r);
    perf_->setInputLatencySource([this] { return backend_ ? backend_->inputLatencyEstimateMs() : 0.0; });

    connect(video, &VideoWidget::pointerPressed, input_, &InputRouter::onPointerPressed);
    connect(video, &VideoWidget::pointerMoved, input_, &InputRouter::onPointerMoved);
    connect(video, &VideoWidget::pointerReleased, input_, &InputRouter::onPointerReleased);
    connect(video, &VideoWidget::wheelScrolled, input_, &InputRouter::onWheel);
    connect(video, &VideoWidget::keyEvent, input_, &InputRouter::onKey);
    connect(video, &VideoWidget::rawMouseDelta, input_, &InputRouter::onRawMouse);
    connect(video, &VideoWidget::lockedButton, input_, &InputRouter::onLockedButton);
    connect(video, &VideoWidget::focusLost, input_, &InputRouter::onFocusLost);
    connect(video, &VideoWidget::mouseLockChanged, input_, &InputRouter::setMouseLocked);
    connect(input_, &InputRouter::mouseLockToggleRequested, this,
            [this] { if (video_) setMouseLock(!video_->mouseLocked()); });
    connect(input_, &InputRouter::mouseLockOffRequested, this, [this] { setMouseLock(false); });
    connect(input_, &InputRouter::lookCaptureRequested, video, &VideoWidget::setLookCapture);

    applySettings();
}

void AppController::refreshOverlay() {
    auto* r = video_ ? video_->renderer() : nullptr;
    if (!r) return;
    const bool visible = settings_.overlayKeys && settings_.mappingEnabled;
    r->setOverlay(visible ? buildOverlay(input_->profile()) : std::vector<OverlayItem>{},
                  static_cast<float>(settings_.overlayOpacity) / 100.f, visible);
}

void AppController::setOverlayKeys(bool on) {
    if (settings_.overlayKeys == on) return;
    settings_.overlayKeys = on;
    settings_.save();
    refreshOverlay();
    emit overlayKeysChanged(on);
}

void AppController::setOverlayOpacity(int percent) {
    settings_.overlayOpacity = std::clamp(percent, 10, 100);
    settings_.save();
    refreshOverlay();
}

proto::StreamConfig AppController::streamConfig() const {
    proto::StreamConfig c;
    c.codec = settings_.codec == "hevc" ? proto::Codec::HEVC : proto::Codec::H264;
    c.fps = static_cast<uint16_t>(settings_.fps);
    c.bitrate = static_cast<uint32_t>(settings_.bitrateMbps) * 1'000'000u;
    c.maxLongSide = static_cast<uint16_t>(settings_.maxLongSide);
    c.keyframeIntervalMs = static_cast<uint32_t>(settings_.keyframeIntervalMs);
    c.flags = 0;
    if (settings_.lowLatency || settings_.gamingMode) c.flags |= proto::cfgflags::kLowLatency;
    if (settings_.gamingMode) c.flags |= proto::cfgflags::kGaming;
    return c;
}

void AppController::applySettings() {
    settings_.save();
    log::setLevel(settings_.verboseLog ? log::Level::Debug : log::Level::Info);
    // Settings apply live (no Apply button), so only re-send the stream config
    // when it changed: every config message makes the iPhone restart its encoder.
    const auto cfg = streamConfig();
    const bool cfgChanged = !streamConfigSent_ || cfg.codec != lastStreamConfig_.codec ||
                            cfg.flags != lastStreamConfig_.flags || cfg.fps != lastStreamConfig_.fps ||
                            cfg.bitrate != lastStreamConfig_.bitrate || cfg.maxLongSide != lastStreamConfig_.maxLongSide ||
                            cfg.keyframeIntervalMs != lastStreamConfig_.keyframeIntervalMs;
    if (cfgChanged) {
        perf_->setBaseConfig(cfg);
        session_->setConfig(cfg);
        lastStreamConfig_ = cfg;
        streamConfigSent_ = true;
    }
    perf_->setAutoQuality(settings_.autoQuality);
    // Gaming Mode: one-frame queue, tearing allowed, 1 ms timer resolution.
    queue_->setMaxDepth(settings_.gamingMode ? 2 : 4);
    if (video_ && video_->renderer()) {
        video_->renderer()->setLowLatency(settings_.lowLatency || settings_.gamingMode);
        video_->renderer()->setAllowTearing(settings_.gamingMode);
    }
    if (decoder_) decoder_->setPreferHardware(settings_.hwDecode);
    input_->setCtrlAsCommand(settings_.ctrlAsCommand);
    input_->setRightClick(static_cast<InputRouter::RightClick>(settings_.rightClick));
    input_->setHoverFollow(settings_.hoverFollow);
    input_->setLookSensitivity(settings_.lookSensitivity, settings_.lookSensitivityY);

    // Recreate the backend only when its identity changed.
    const bool needNew = !backend_ || backend_->id() != settings_.backend ||
                         (settings_.backend == "hid-bridge" &&
                          static_cast<HidBridgeBackend*>(backend_.data())->port() != settings_.comPort &&
                          !settings_.comPort.isEmpty());
    if (needNew) createBackend();
    if (auto* hid = qobject_cast<HidBackendBase*>(backend_.data()))
        hid->setPointerTuning(settings_.countsPerPoint, settings_.maxStep, settings_.rehomeEvery);
    if (auto* bridge = qobject_cast<HidBridgeBackend*>(backend_.data()))
        bridge->setBridgeMode(static_cast<bridge::Mode>(settings_.bridgeMode));
    lastDispW_ = lastDispH_ = 0;

    if (settings_.mappingEnabled && !settings_.activeProfile.isEmpty()) activateProfile(settings_.activeProfile);
    input_->setMappingActive(settings_.mappingEnabled);
    refreshOverlay();
}

void AppController::createBackend() {
    if (backend_) {
        backend_->stop();
        backend_->deleteLater();
        backend_ = nullptr;
    }
    ControlBackend* b = nullptr;
    if (settings_.backend == "hid-bridge") {
        auto* h = new HidBridgeBackend(this);
        h->setPort(settings_.comPort);
        b = h;
    } else if (settings_.backend == "win-ble") {
#ifdef PCM_ENABLE_WINRT_BLE
        b = new WinBleHidBackend(this);
#else
        emit notify(tr("Không hỗ trợ"), tr("Bản build này không có backend Bluetooth của Windows."));
#endif
    } else if (settings_.backend == "wda") {
        auto* w = new WdaBackend(this);
        w->setDevice(devices_->activeUdid());
        w->setPort(settings_.wdaPort);
        b = w;
    }
    if (!b) b = new ViewOnlyBackend(this);
    backend_ = b;
    connect(b, &ControlBackend::stateChanged, this, [this, b](control::BackendState s, const QString& status) {
        emit backendStatus(status.isEmpty() ? QString::fromLatin1(control::toString(s)) : status,
                           s == control::BackendState::Ready);
        // The USB bridge can be unplugged/re-plugged or reboot after a mode change:
        // keep trying to reopen it instead of giving up.
        if (s == control::BackendState::Error && b->id() == QLatin1String("hid-bridge")) {
            QPointer<ControlBackend> guard(b);
            QTimer::singleShot(3000, this, [guard] {
                if (guard && guard->state() == control::BackendState::Error) guard->start();
            });
        }
    });
    connect(b, &ControlBackend::notice, this, [this](const QString& m) { emit notify(tr("Điều khiển"), m); });
    input_->setBackend(b);
    PCM_INFO(kLog, "control backend: {}", b->id().toStdString());
    b->start();
}

void AppController::restartBackend() {
    if (backend_) backend_->stop();
    createBackend();
    applySettings();
}

void AppController::onDeviceReady(const QString& udid) {
    if (settings_.backend == "wda" && (!backend_ || backend_->state() != control::BackendState::Ready)) createBackend();
    if (settings_.autoStartMirroring && !mirroring_) {
        devices_->setActive(udid);
        startMirroring();
    }
}

void AppController::onDeviceRemoved(const QString& udid) {
    if (udid == mirrorUdid_) {
        emit notify(tr("iPhone đã rút cáp"), tr("easyMirror sẽ tự kết nối lại khi cắm lại."));
        if (input_) input_->onFocusLost();
    }
}

void AppController::startMirroring() {
    if (!decoder_) {
        emit notify(tr("Không thể phát"), tr("Không khởi tạo được Direct3D 11 — xem log."));
        return;
    }
    StreamSession::TransportFactory factory;
    QString label;
    if (!settings_.debugTcpEndpoint.isEmpty()) {
        const QString host = settings_.debugTcpEndpoint.section(':', 0, 0);
        const uint16_t port = static_cast<uint16_t>(settings_.debugTcpEndpoint.section(':', 1, 1).toUInt());
        factory = [h = host.toStdString(), port] { return makeTcpTransport(h, port ? port : proto::kDefaultDevicePort); };
        label = "debug " + settings_.debugTcpEndpoint;
        mirrorUdid_.clear();
    } else {
        mirrorUdid_ = devices_->activeUdid();
        if (mirrorUdid_.isEmpty()) {
            emit notify(tr("Chưa có iPhone"), tr("Cắm iPhone bằng cáp USB rồi thử lại."));
            return;
        }
        const auto port = static_cast<uint16_t>(settings_.devicePort);
        factory = [u = mirrorUdid_.toStdString(), port] { return makeUsbmuxTransport(u, port); };
        label = DeviceManager::maskUdid(mirrorUdid_);
    }
    session_->setConfig(streamConfig());
    decoder_->setCodec(streamConfig().codec);
    decoder_->start();
    session_->start(factory, label);
    mirroring_ = true;
    PCM_INFO(kLog, "mirroring started ({})", label.toStdString());
    emit mirroringChanged(true);
}

void AppController::stopMirroring() {
    if (!mirroring_) return;
    session_->stop();
    if (decoder_) decoder_->stop();
    if (input_) input_->onFocusLost();
    mirroring_ = false;
    emit mirroringChanged(false);
}

void AppController::toggleMirroring() { mirroring_ ? stopMirroring() : startMirroring(); }

void AppController::setGamingMode(bool on) {
    if (settings_.gamingMode == on) return;
    settings_.gamingMode = on;
#ifdef _WIN32
    if (on) {
        timeBeginPeriod(1);
        SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
    } else {
        timeEndPeriod(1);
        SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS);
    }
#endif
    applySettings();
    emit gamingModeChanged(on);
}

void AppController::setMappingEnabled(bool on) {
    settings_.mappingEnabled = on;
    if (on && settings_.activeProfile.isEmpty()) {
        const auto names = keymaps_.names();
        if (!names.isEmpty()) settings_.activeProfile = names.first();
    }
    applySettings();
    emit mappingChanged(on, settings_.activeProfile);
}

void AppController::activateProfile(const QString& name) {
    const auto p = keymaps_.load(name);
    if (!p) {
        emit notify(tr("Key Mapping"), tr("Không đọc được profile \"%1\"").arg(name));
        return;
    }
    settings_.activeProfile = name;
    settings_.save();
    input_->setProfile(*p);
    refreshOverlay();
    emit mappingChanged(settings_.mappingEnabled, name);
}

void AppController::reloadActiveProfile() {
    if (!settings_.activeProfile.isEmpty()) activateProfile(settings_.activeProfile);
}

void AppController::rotate() {
    userRotation_ = (userRotation_ + 1) & 3;
    if (video_ && video_->renderer()) video_->renderer()->setUserRotation(userRotation_);
}

void AppController::setMouseLock(bool on) {
    if (video_) video_->setMouseLock(on);
}

void AppController::screenshot() {
    if (!video_ || !video_->renderer()) return;
    QPointer<AppController> self(this);
    video_->renderer()->requestSnapshot([self](std::vector<uint8_t> bgra, int w, int h) {
        if (bgra.empty() || w <= 0 || h <= 0) return;
        QImage img(bgra.data(), w, h, w * 4, QImage::Format_ARGB32);
        QImage copy = img.copy();  // detach from the vector before leaving the render thread
        QMetaObject::invokeMethod(qApp, [self, copy] {
            if (!self) return;
            const QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/easyMirror";
            QDir().mkpath(dir);
            const QString path =
                dir + "/iphone-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".png";
            copy.save(path);
            QGuiApplication::clipboard()->setImage(copy);
            emit self->screenshotSaved(path);
        });
    });
}

void AppController::sendText(const QString& text) { input_->sendText(text); }

void AppController::systemAction(control::SystemAction a) { input_->systemAction(a); }

void AppController::pollGeometry() {
    if (!video_ || !video_->renderer()) return;
    int w = 0, h = 0;
    video_->renderer()->displaySize(w, h);
    if (w == lastDispW_ && h == lastDispH_) return;
    lastDispW_ = w;
    lastDispH_ = h;
    input_->setDisplayGeometry(w, h, hello_.pointWidth, hello_.pointHeight);
}

void AppController::startCalibration() {
    auto* hid = qobject_cast<HidBackendBase*>(backend_.data());
    if (!hid || hid->state() != control::BackendState::Ready) {
        emit notify(tr("Hiệu chỉnh con trỏ"), tr("Cần backend Bluetooth HID đang ở trạng thái sẵn sàng."));
        return;
    }
    hid->calibrationMove(200);
    input_->beginCalibrationPick();
    emit notify(tr("Hiệu chỉnh con trỏ"),
                tr("Con trỏ AssistiveTouch vừa được đưa về góc rồi dịch chuyển. Hãy bấm chuột vào đúng vị trí của nó "
                   "trên hình phản chiếu."));
}

// --- Click-to-photon latency test (docs/PERFORMANCE.md §4) -----------------------

void AppController::runLatencyTest() {
    if (lt_.running) return;
    if (!video_ || !video_->renderer() || !backend_ || backend_->state() != control::BackendState::Ready ||
        session_->state() != StreamSession::State::Streaming) {
        emit latencyTestFinished(tr("Cần đang phát màn hình và backend điều khiển sẵn sàng. "
                                    "Mở màn hình \"Đo độ trễ\" trong easyMirror trước khi chạy."));
        return;
    }
    lt_.running = true;
    lt_.remaining = kLatencySamples;
    lt_.samples.clear();
    lt_.phase = 0;
    lt_.phaseStartMs = QDateTime::currentMSecsSinceEpoch();
    video_->renderer()->setProbe(true, 0.5f, 0.5f);
    session_->requestKeyframe();  // guarantees a baseline frame on a static screen
    lt_.timer.start();
    emit latencyTestProgress(tr("Chuẩn bị…"));
}

void AppController::latencyStep() {
    D3D11Renderer* r = video_ ? video_->renderer() : nullptr;
    if (!r) return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 elapsed = now - lt_.phaseStartMs;
    switch (lt_.phase) {
        case 0:  // settle
            if (elapsed < 600) return;
            input_->probeTouch({0.5f, 0.5f}, true);
            r->fireProbe(nowUs());
            lt_.phase = 1;
            lt_.phaseStartMs = now;
            return;
        case 1: {  // wait for the screen to react
            double ms = 0;
            if (!r->takeProbeResult(ms)) return;
            input_->probeTouch({0.5f, 0.5f}, false);
            if (ms >= 0 && lt_.remaining < kLatencySamples) lt_.samples.push_back(ms);
            --lt_.remaining;
            emit latencyTestProgress(ms >= 0 ? tr("Mẫu %1: %2 ms").arg(kLatencySamples - lt_.remaining).arg(ms, 0, 'f', 1)
                                             : tr("Mẫu %1: không thấy thay đổi").arg(kLatencySamples - lt_.remaining));
            lt_.phase = 2;
            lt_.phaseStartMs = now;
            return;
        }
        case 2:  // let the test screen return to black
            if (elapsed < 500) return;
            if (lt_.remaining > 0) {
                lt_.phase = 0;
                lt_.phaseStartMs = now - 300;
                return;
            }
            break;
    }
    lt_.timer.stop();
    lt_.running = false;
    r->setProbe(false, 0.5f, 0.5f);
    if (lt_.samples.isEmpty()) {
        emit latencyTestFinished(tr("Không đo được: màn hình thử không đổi màu. Kiểm tra easyMirror đang ở màn "
                                    "\"Đo độ trễ\" và con trỏ/backend hoạt động."));
        return;
    }
    QVector<double> s = lt_.samples;
    std::sort(s.begin(), s.end());
    const double median = s[s.size() / 2];
    const double video = perf_->last().glassMs;
    emit latencyTestFinished(
        tr("Chạm → hình (đến lúc giải mã xong): trung vị %1 ms, nhỏ nhất %2 ms, lớn nhất %3 ms (%4 mẫu). "
           "Riêng đường hình ảnh ≈ %5 ms → phần điều khiển + phản hồi của iOS ≈ %6 ms.")
            .arg(median, 0, 'f', 1)
            .arg(s.front(), 0, 'f', 1)
            .arg(s.back(), 0, 'f', 1)
            .arg(s.size())
            .arg(video, 0, 'f', 1)
            .arg(std::max(0.0, median - video), 0, 'f', 1));
}

}  // namespace pcm
