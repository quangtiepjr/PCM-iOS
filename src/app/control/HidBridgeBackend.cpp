#include "HidBridgeBackend.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "core/Log.h"
#include "core/Time.h"

namespace pcm {

namespace {
constexpr const char* kLog = "hid-bridge";
constexpr size_t kMaxQueuedFrames = 2048;  // ~2 s of pointer traffic; older moves are worthless
}  // namespace

HidBridgeBackend::HidBridgeBackend(QObject* parent) : HidBackendBase(parent) {}

HidBridgeBackend::~HidBridgeBackend() { stop(); }

bool HidBridgeBackend::start() {
    stop();
    if (port_.isEmpty()) {
        for (const auto& p : SerialPort::enumerate())
            if (p.likelyBridge) {
                port_ = p.port;
                break;
            }
    }
    if (port_.isEmpty()) {
        setState(control::BackendState::Error, tr("Không tìm thấy bridge. Cắm board và chọn cổng COM."));
        return false;
    }
    QString err;
    if (!serial_.open(port_, bridge::kBaudRate, &err)) {
        setState(control::BackendState::Error, err);
        return false;
    }
    running_ = true;
    setState(control::BackendState::Connecting, tr("Đã mở %1, đang hỏi firmware…").arg(port_));
    writer_ = std::thread([this] { writerLoop(); });
    reader_ = std::thread([this] { readerLoop(); });
    PCM_INFO(kLog, "opened {}", port_.toStdString());
    return true;
}

void HidBridgeBackend::stop() {
    if (running_.exchange(false)) {
        // Make sure nothing stays pressed on the iPhone.
        const auto f = bridge::releaseAllFrame();
        serial_.write(f.data(), f.size());
    }
    qcv_.notify_all();
    if (writer_.joinable()) writer_.join();
    if (reader_.joinable()) reader_.join();
    serial_.close();
    {
        std::lock_guard<std::mutex> lk(qm_);
        queue_.clear();
    }
    setState(control::BackendState::Disabled, {});
}

void HidBridgeBackend::setBridgeMode(bridge::Mode mode) { enqueue(bridge::setModeFrame(mode)); }

void HidBridgeBackend::enqueue(std::vector<uint8_t> frame) {
    if (!running_) return;
    {
        std::lock_guard<std::mutex> lk(qm_);
        if (queue_.size() >= kMaxQueuedFrames) queue_.pop_front();
        queue_.push_back(std::move(frame));
    }
    qcv_.notify_one();
}

void HidBridgeBackend::sendMouse(uint8_t buttons, int16_t dx, int16_t dy, int8_t wheel, int8_t pan) {
    enqueue(bridge::mouseFrame(buttons, dx, dy, wheel, pan));
}
void HidBridgeBackend::sendKeyboard(uint8_t modifiers, const std::array<uint8_t, 6>& keys) {
    enqueue(bridge::keyboardFrame(modifiers, keys));
}
void HidBridgeBackend::sendConsumer(uint16_t usage) { enqueue(bridge::consumerFrame(usage)); }
void HidBridgeBackend::sendReleaseAll() { enqueue(bridge::releaseAllFrame()); }

int HidBridgeBackend::backlog() const {
    std::lock_guard<std::mutex> lk(qm_);
    return static_cast<int>(queue_.size()) + framesInWrite_.load();
}

void HidBridgeBackend::writerLoop() {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
#endif
    std::vector<uint8_t> batch;
    int64_t lastPing = 0;
    while (running_) {
        {
            std::unique_lock<std::mutex> lk(qm_);
            qcv_.wait_for(lk, std::chrono::milliseconds(250), [&] { return !running_ || !queue_.empty(); });
            batch.clear();
            // Coalesce everything pending into one WriteFile (one USB transfer).
            int frames = 0;
            while (!queue_.empty() && batch.size() < 4096) {
                auto& f = queue_.front();
                batch.insert(batch.end(), f.begin(), f.end());
                queue_.pop_front();
                ++frames;
            }
            framesInWrite_ = frames;  // WriteFile blocks while the board's USB buffer is full
        }
        const int64_t now = nowUs();
        if (now - lastPing > 2'000'000) {
            lastPing = now;
            const uint32_t token = ++pingToken_;
            pingSentUs_ = now;
            const auto p = bridge::pingFrame(token);
            batch.insert(batch.end(), p.begin(), p.end());
        }
        if (!batch.empty() && !serial_.write(batch.data(), batch.size())) {
            PCM_ERROR(kLog, "serial write failed — bridge unplugged?");
            setState(control::BackendState::Error, tr("Mất kết nối với bridge trên %1").arg(port_));
            running_ = false;
        }
        framesInWrite_ = 0;
        if (lastPongUs_ > 0 && now - lastPongUs_ > 6'000'000 && state() == control::BackendState::Ready)
            setState(control::BackendState::Error, tr("Firmware không phản hồi"));
    }
}

void HidBridgeBackend::readerLoop() {
    bridge::FrameDecoder dec;
    uint8_t buf[256];
    while (running_) {
        const int n = serial_.read(buf, sizeof(buf), 100);
        if (n < 0) {
            if (running_) setState(control::BackendState::Error, tr("Lỗi đọc cổng %1").arg(port_));
            break;
        }
        if (n == 0) continue;
        dec.feed(buf, static_cast<size_t>(n));
        bridge::Frame f;
        while (dec.next(f)) handleFrame(f);
    }
}

void HidBridgeBackend::handleFrame(const bridge::Frame& f) {
    switch (f.cmd) {
        case bridge::Cmd::Pong: {
            if (f.payload.size() < 8) return;
            const uint32_t token = static_cast<uint32_t>(f.payload[0] | (f.payload[1] << 8) | (f.payload[2] << 16) |
                                                         (static_cast<uint32_t>(f.payload[3]) << 24));
            const int64_t now = nowUs();
            if (token == pingToken_) serialRttMs_ = static_cast<double>(now - pingSentUs_) / 1000.0;
            lastPongUs_ = now;
            bleConnected_ = f.payload[4] != 0;
            if (f.payload.size() >= 10) connIntervalUnits_ = f.payload[8] | (f.payload[9] << 8);
            const QString fw = QStringLiteral("%1.%2").arg(int(f.payload[6])).arg(int(f.payload[7]));
            if (bleConnected_)
                setState(control::BackendState::Ready,
                         tr("Bridge %1 (fw %2) — iPhone đã kết nối Bluetooth").arg(port_, fw));
            else
                setState(control::BackendState::Connecting,
                         tr("Bridge %1 (fw %2) — chờ iPhone ghép nối Bluetooth \"easyMirror HID\"").arg(port_, fw));
            break;
        }
        case bridge::Cmd::Status:
            if (!f.payload.empty()) {
                const bool was = bleConnected_.exchange(f.payload[0] != 0);
                if (was != bleConnected_) {
                    emit notice(bleConnected_ ? tr("iPhone đã kết nối với bridge Bluetooth")
                                              : tr("iPhone ngắt kết nối Bluetooth khỏi bridge"));
                    setState(bleConnected_ ? control::BackendState::Ready : control::BackendState::Connecting,
                             bleConnected_ ? tr("Bridge %1 — sẵn sàng").arg(port_)
                                           : tr("Bridge %1 — chờ iPhone").arg(port_));
                }
            }
            break;
        case bridge::Cmd::Log:
            PCM_DEBUG(kLog, "fw: {}", std::string(f.payload.begin(), f.payload.end()));
            break;
        default:
            break;
    }
}

double HidBridgeBackend::inputLatencyEstimateMs() const {
    // Half the serial round trip + on average half a BLE connection interval
    // (+ one interval worst case) for the HID notification to reach iOS.
    const double interval = connIntervalUnits_ > 0 ? connIntervalUnits_ * 1.25 : 15.0;
    return serialRttMs_.load() / 2.0 + interval;
}

}  // namespace pcm
