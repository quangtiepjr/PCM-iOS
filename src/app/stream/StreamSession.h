// Video Streaming Module: owns the receiver thread that talks the PCM protocol
// to the companion broadcast extension and feeds encoded frames into the
// decoder queue. Reconnects automatically (cable unplug, broadcast restart).
#pragma once

#include <QObject>
#include <QString>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "core/ClockSync.h"
#include "core/FrameQueue.h"
#include "core/PcmProtocol.h"
#include "core/Stats.h"
#include "transport/Transport.h"

Q_DECLARE_METATYPE(pcm::proto::Hello)
Q_DECLARE_METATYPE(pcm::proto::VideoConfig)

namespace pcm {

class StreamSession : public QObject {
    Q_OBJECT
public:
    enum class State { Idle, Connecting, WaitingForBroadcast, Handshaking, Streaming, Reconnecting };
    Q_ENUM(State)

    using TransportFactory = std::function<std::unique_ptr<ITransport>()>;

    struct Counters {
        double bitrateBps = 0;
        double framesPerSec = 0;
        uint64_t framesTotal = 0;
        uint64_t keyframes = 0;
        uint64_t queueDrops = 0;
        uint64_t reconnects = 0;
        double rttMs = 0;
        bool clockValid = false;
        proto::DeviceStats device;
    };

    StreamSession(video::FrameQueue* queue, std::shared_ptr<sync::ClockSync> clock, QObject* parent = nullptr);
    ~StreamSession() override;

    void start(TransportFactory factory, const QString& label);
    void stop();
    bool running() const { return running_.load(); }
    State state() const { return state_.load(); }

    void setConfig(const proto::StreamConfig& cfg);
    proto::StreamConfig config() const;
    void requestKeyframe();
    void sendText(const QString& text);

    Counters counters();
    proto::Hello hello() const;
    proto::VideoConfig videoConfig() const;

signals:
    void stateChanged(pcm::StreamSession::State state, const QString& detail);
    void helloReceived(const pcm::proto::Hello& hello);
    void videoConfigChanged(const pcm::proto::VideoConfig& cfg);
    void textPasteResult(bool ok);

private:
    void run(TransportFactory factory);
    bool session(ITransport& t);
    void handle(proto::Message& m, ITransport& t, bool& alive);
    void setState(State s, const QString& detail = {});
    bool send(ITransport& t, proto::MsgType type, const std::vector<uint8_t>& payload);
    void sleepInterruptible(int ms);

    video::FrameQueue* queue_;
    std::shared_ptr<sync::ClockSync> clock_;
    std::thread thread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> stop_{false};
    std::atomic<State> state_{State::Idle};
    QString label_;

    mutable std::mutex m_;  // guards everything below
    proto::StreamConfig config_;
    bool configDirty_ = false;
    bool keyframeRequested_ = false;
    std::string pendingText_;
    bool textPending_ = false;
    proto::Hello hello_;
    proto::VideoConfig videoConfig_;
    proto::DeviceStats deviceStats_;

    stats::RateMeter bytesIn_;
    stats::RateMeter framesIn_;
    std::atomic<uint64_t> keyframes_{0};
    std::atomic<uint64_t> reconnects_{0};
    uint32_t seq_ = 0;
    int64_t lastKeyframeRequestUs_ = 0;
};

}  // namespace pcm
