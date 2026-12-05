// Performance Monitoring Module: aggregates pipeline statistics twice a
// second, samples process CPU/RAM, and runs the automatic quality ladder.
#pragma once

#include <QMetaType>
#include <QObject>
#include <QString>
#include <QTimer>

#include <functional>

#include "core/PcmProtocol.h"

namespace pcm {

class StreamSession;
class DecodeWorker;
class D3D11Renderer;

struct PerfSnapshot {
    double recvFps = 0, decodeFps = 0, presentFps = 0;
    double bitrateMbps = 0;
    double glassMs = 0, glassP95 = 0;     // capture -> present (needs clock sync)
    double networkToDecodeMs = 0;         // queue wait
    double decodeMs = 0, decodeP95 = 0;
    double decodeToPresentMs = 0;
    double renderMs = 0;
    double rttMs = 0;
    double inputLatencyMs = 0;            // backend estimate
    double cpuPercent = 0;
    double ramMB = 0;
    uint64_t queueDrops = 0, decodeErrors = 0, reconnects = 0, keyframes = 0;
    uint32_t deviceEncodeUs = 0, deviceDropped = 0, deviceMemKB = 0;
    QString decoder;
    bool hardwareDecode = false;
    bool tearing = false;
    bool clockValid = false;
    int videoWidth = 0, videoHeight = 0;
    int qualityLevel = 0;
};

class PerfMonitor : public QObject {
    Q_OBJECT
public:
    explicit PerfMonitor(QObject* parent = nullptr);

    void attach(StreamSession* s, DecodeWorker* d, D3D11Renderer* r);
    void setInputLatencySource(std::function<double()> f) { inputLatency_ = std::move(f); }
    void setBaseConfig(const proto::StreamConfig& c);
    void setAutoQuality(bool on);
    const PerfSnapshot& last() const { return last_; }

signals:
    void updated(const pcm::PerfSnapshot& s);
    void qualityChanged(int level, const QString& reason);

private:
    void sample();
    void autoQuality(const PerfSnapshot& s);
    proto::StreamConfig configForLevel(int level) const;
    void sampleProcess(double& cpu, double& ramMB);

    QTimer timer_;
    StreamSession* session_ = nullptr;
    DecodeWorker* decoder_ = nullptr;
    D3D11Renderer* renderer_ = nullptr;
    std::function<double()> inputLatency_;
    PerfSnapshot last_;
    proto::StreamConfig base_;
    bool autoQuality_ = true;
    int level_ = 0;
    int badStreak_ = 0, goodStreak_ = 0;
    uint64_t lastDrops_ = 0;
    // CPU sampling
    unsigned long long lastProcTime_ = 0, lastWallTime_ = 0;
};

}  // namespace pcm

Q_DECLARE_METATYPE(pcm::PerfSnapshot)
