#include "StreamSession.h"

#include <chrono>

#include "core/Log.h"
#include "core/Time.h"

namespace pcm {

namespace {
constexpr const char* kLog = "stream";
constexpr size_t kReadChunk = 512 * 1024;
constexpr int kReadTimeoutMs = 10;
constexpr int64_t kPingIntervalUs = 1'000'000;
constexpr int64_t kIdleTimeoutUs = 6'000'000;  // no bytes at all (pongs included) -> reconnect
constexpr int64_t kKeyframeRequestGapUs = 400'000;
}  // namespace

StreamSession::StreamSession(video::FrameQueue* queue, std::shared_ptr<sync::ClockSync> clock, QObject* parent)
    : QObject(parent), queue_(queue), clock_(std::move(clock)) {
    qRegisterMetaType<pcm::proto::Hello>("pcm::proto::Hello");
    qRegisterMetaType<pcm::proto::VideoConfig>("pcm::proto::VideoConfig");
    qRegisterMetaType<pcm::StreamSession::State>("pcm::StreamSession::State");
}

StreamSession::~StreamSession() { stop(); }

void StreamSession::start(TransportFactory factory, const QString& label) {
    stop();
    label_ = label;
    stop_ = false;
    running_ = true;
    queue_->reopen();
    thread_ = std::thread([this, factory = std::move(factory)] { run(factory); });
}

void StreamSession::stop() {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
    running_ = false;
    queue_->close();
    setState(State::Idle);
}

void StreamSession::setConfig(const proto::StreamConfig& cfg) {
    std::lock_guard<std::mutex> lock(m_);
    config_ = cfg;
    configDirty_ = true;
}

proto::StreamConfig StreamSession::config() const {
    std::lock_guard<std::mutex> lock(m_);
    return config_;
}

void StreamSession::requestKeyframe() {
    std::lock_guard<std::mutex> lock(m_);
    keyframeRequested_ = true;
}

void StreamSession::sendText(const QString& text) {
    std::lock_guard<std::mutex> lock(m_);
    pendingText_ = text.toStdString();
    textPending_ = true;
}

proto::Hello StreamSession::hello() const {
    std::lock_guard<std::mutex> lock(m_);
    return hello_;
}

proto::VideoConfig StreamSession::videoConfig() const {
    std::lock_guard<std::mutex> lock(m_);
    return videoConfig_;
}

StreamSession::Counters StreamSession::counters() {
    const int64_t now = nowUs();
    Counters c;
    c.bitrateBps = bytesIn_.perSecond(now) * 8.0;
    c.framesPerSec = framesIn_.perSecond(now);
    c.framesTotal = framesIn_.total();
    c.keyframes = keyframes_.load();
    c.queueDrops = queue_->droppedCount();
    c.reconnects = reconnects_.load();
    c.clockValid = clock_->valid();
    c.rttMs = static_cast<double>(clock_->lastRttUs()) / 1000.0;
    std::lock_guard<std::mutex> lock(m_);
    c.device = deviceStats_;
    return c;
}

void StreamSession::setState(State s, const QString& detail) {
    const State prev = state_.exchange(s);
    if (prev != s || !detail.isEmpty()) emit stateChanged(s, detail);
}

void StreamSession::sleepInterruptible(int ms) {
    for (int waited = 0; waited < ms && !stop_; waited += 20)
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
}

bool StreamSession::send(ITransport& t, proto::MsgType type, const std::vector<uint8_t>& payload) {
    const auto bytes = proto::encodeMessage(type, 0, static_cast<uint64_t>(nowUs()), payload);
    return t.writeAll(bytes.data(), bytes.size());
}

void StreamSession::run(TransportFactory factory) {
    PCM_INFO(kLog, "session started ({})", label_.toStdString());
    bool first = true;
    while (!stop_) {
        setState(first ? State::Connecting : State::Reconnecting);
        auto transport = factory();
        std::string err;
        if (!transport || !transport->open(&err)) {
            // "refused" means the cable, driver and pairing all work and the
            // iPhone answered, but nothing listens on the port: the broadcast
            // has not been started (or PCM Companion is not installed).
            const bool refused = err.find("refused") != std::string::npos;
            setState(State::WaitingForBroadcast,
                     refused ? tr("iPhone đã kết nối qua cáp nhưng chưa phát hình. Trên iPhone: mở PCM Companion → "
                                  "chạm nút tròn → PCM Broadcast → Bắt đầu phát")
                             : tr("Đang chờ PCM Broadcast trên iPhone (%1)").arg(QString::fromStdString(err)));
            sleepInterruptible(1000);
            continue;
        }
        PCM_INFO(kLog, "connected via {}", transport->describe());
        if (!first) reconnects_++;
        first = false;
        const bool clean = session(*transport);
        transport->close();
        PCM_INFO(kLog, "connection closed ({})", clean ? "bye" : "lost");
        queue_->resyncOnKeyframe();
        if (!stop_) sleepInterruptible(300);
    }
    running_ = false;
    PCM_INFO(kLog, "session stopped");
}

bool StreamSession::session(ITransport& t) {
    setState(State::Handshaking, tr("Đã kết nối, chờ thông tin từ iPhone"));
    clock_->reset();
    proto::StreamParser parser;
    std::vector<uint8_t> buf(kReadChunk);
    bool helloSeen = false;
    bool alive = true;
    int64_t lastRx = nowUs();
    int64_t lastPing = 0;

    while (!stop_ && alive) {
        const int n = t.read(buf.data(), buf.size(), kReadTimeoutMs);
        const int64_t now = nowUs();
        if (n < 0) return false;
        if (n > 0) {
            lastRx = now;
            bytesIn_.add(now, static_cast<uint64_t>(n));
            parser.feed(buf.data(), static_cast<size_t>(n));
            proto::Message msg;
            for (;;) {
                const auto st = parser.next(msg);
                if (st == proto::StreamParser::Status::NeedMore) break;
                if (st == proto::StreamParser::Status::Error) {
                    PCM_ERROR(kLog, "protocol error: {}", parser.error());
                    return false;
                }
                if (msg.header.type == proto::MsgType::Hello) helloSeen = true;
                handle(msg, t, alive);
                if (!alive) break;
            }
        } else if (now - lastRx > kIdleTimeoutUs) {
            PCM_WARN(kLog, "no data for {} ms, reconnecting", (now - lastRx) / 1000);
            return false;
        }

        if (!helloSeen) continue;

        // Outgoing control traffic is produced only on this thread, so the
        // transport never sees concurrent writes.
        if (now - lastPing >= kPingIntervalUs) {
            lastPing = now;
            if (!send(t, proto::MsgType::Ping, proto::encodePing(static_cast<uint64_t>(nowUs())))) return false;
        }
        bool sendCfg = false, sendKey = false, sendTxt = false;
        proto::StreamConfig cfg;
        std::string text;
        {
            std::lock_guard<std::mutex> lock(m_);
            if (configDirty_) {
                sendCfg = true;
                cfg = config_;
                configDirty_ = false;
            }
            if (keyframeRequested_ && now - lastKeyframeRequestUs_ > kKeyframeRequestGapUs) {
                sendKey = true;
                keyframeRequested_ = false;
                lastKeyframeRequestUs_ = now;
            }
            if (textPending_) {
                sendTxt = true;
                text.swap(pendingText_);
                textPending_ = false;
            }
        }
        if (sendCfg && !send(t, proto::MsgType::Config, proto::encodeConfig(cfg))) return false;
        if (sendKey && !send(t, proto::MsgType::RequestKeyframe, {})) return false;
        if (sendTxt && !send(t, proto::MsgType::TextPaste, std::vector<uint8_t>(text.begin(), text.end())))
            return false;
    }
    return !alive;
}

void StreamSession::handle(proto::Message& m, ITransport& t, bool& alive) {
    using proto::MsgType;
    switch (m.header.type) {
        case MsgType::Hello: {
            proto::Hello h;
            if (!proto::decodeHello(m.payload, h)) {
                PCM_ERROR(kLog, "malformed Hello");
                alive = false;
                return;
            }
            PCM_INFO(kLog, "Hello: {} iOS {} {}x{} px, {}x{} pt, companion {}", h.deviceName, h.osVersion,
                     h.screenWidth, h.screenHeight, h.pointWidth, h.pointHeight, h.appVersion);
            proto::StreamConfig cfg;
            {
                std::lock_guard<std::mutex> lock(m_);
                hello_ = h;
                cfg = config_;
                configDirty_ = false;
            }
            if ((h.codecMask & proto::codecmask::kHEVC) == 0 && cfg.codec == proto::Codec::HEVC) {
                PCM_WARN(kLog, "device cannot encode HEVC, falling back to H.264");
                cfg.codec = proto::Codec::H264;
            }
            emit helloReceived(h);
            if (!send(t, MsgType::Config, proto::encodeConfig(cfg))) alive = false;
            break;
        }
        case MsgType::VideoConfig: {
            proto::VideoConfig vc;
            if (!proto::decodeVideoConfig(m.payload, vc)) {
                PCM_ERROR(kLog, "malformed VideoConfig");
                return;
            }
            PCM_INFO(kLog, "VideoConfig: {} {}x{} rotation {}", proto::toString(vc.codec), vc.width, vc.height,
                     static_cast<int>(vc.rotation));
            {
                std::lock_guard<std::mutex> lock(m_);
                videoConfig_ = vc;
            }
            emit videoConfigChanged(vc);
            setState(State::Streaming, tr("Đang truyền %1 %2×%3")
                                           .arg(QString::fromLatin1(proto::toString(vc.codec)))
                                           .arg(vc.width)
                                           .arg(vc.height));
            break;
        }
        case MsgType::VideoFrame: {
            video::EncodedFrame f;
            f.keyframe = proto::isKeyframe(m.header.flags);
            f.rotation = proto::rotationOf(m.header.flags);
            f.deviceTsUs = m.header.timestampUs;
            f.hostRecvUs = nowUs();
            f.seq = ++seq_;
            f.data = std::move(m.payload);  // no extra copy of the access unit
            if (f.keyframe) keyframes_++;
            framesIn_.add(f.hostRecvUs);
            const auto r = queue_->push(std::move(f));
            if (r == video::FrameQueue::PushResult::OverflowFlushed) {
                PCM_WARN(kLog, "decoder behind, flushing queue and requesting keyframe");
                requestKeyframe();
            }
            break;
        }
        case MsgType::Pong: {
            proto::Pong p;
            if (proto::decodePong(m.payload, p))
                clock_->addSample(static_cast<int64_t>(p.hostSendUs), static_cast<int64_t>(p.deviceRecvUs),
                                  static_cast<int64_t>(p.deviceSendUs), nowUs());
            break;
        }
        case MsgType::Stats: {
            proto::DeviceStats s;
            if (proto::decodeStats(m.payload, s)) {
                std::lock_guard<std::mutex> lock(m_);
                deviceStats_ = s;
            }
            break;
        }
        case MsgType::TextPasteAck:
            emit textPasteResult(!m.payload.empty() && m.payload[0] != 0);
            break;
        case MsgType::Bye:
            PCM_INFO(kLog, "device ended the broadcast");
            setState(State::WaitingForBroadcast, tr("Broadcast trên iPhone đã dừng"));
            alive = false;
            break;
        default:
            PCM_DEBUG(kLog, "ignored message {}", proto::toString(m.header.type));
            break;
    }
}

}  // namespace pcm
