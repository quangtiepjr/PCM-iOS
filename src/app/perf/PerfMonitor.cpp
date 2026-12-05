#include "PerfMonitor.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// clang-format off
#include <psapi.h>
// clang-format on

#include <algorithm>

#include "core/Log.h"
#include "decode/VideoDecoder.h"
#include "render/D3D11Renderer.h"
#include "stream/StreamSession.h"

namespace pcm {

namespace {
constexpr int kBadSamplesToDegrade = 3;    // 1.5 s of trouble
constexpr int kGoodSamplesToUpgrade = 20;  // 10 s of headroom
constexpr int kMaxLevel = 3;

unsigned long long fileTimeToUs(const FILETIME& ft) {
    return ((static_cast<unsigned long long>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime) / 10ull;
}
}  // namespace

PerfMonitor::PerfMonitor(QObject* parent) : QObject(parent) {
    qRegisterMetaType<pcm::PerfSnapshot>("pcm::PerfSnapshot");
    timer_.setInterval(500);
    connect(&timer_, &QTimer::timeout, this, &PerfMonitor::sample);
    timer_.start();
}

void PerfMonitor::attach(StreamSession* s, DecodeWorker* d, D3D11Renderer* r) {
    session_ = s;
    decoder_ = d;
    renderer_ = r;
}

void PerfMonitor::setBaseConfig(const proto::StreamConfig& c) {
    base_ = c;
    level_ = 0;
    badStreak_ = goodStreak_ = 0;
}

void PerfMonitor::setAutoQuality(bool on) {
    autoQuality_ = on;
    if (!on && level_ != 0) {
        level_ = 0;
        if (session_) session_->setConfig(base_);
        emit qualityChanged(0, tr("Tắt tự động điều chỉnh, dùng cấu hình gốc"));
    }
}

void PerfMonitor::sampleProcess(double& cpu, double& ramMB) {
    FILETIME create, exit, kernel, user, now;
    GetSystemTimeAsFileTime(&now);
    if (GetProcessTimes(GetCurrentProcess(), &create, &exit, &kernel, &user)) {
        const unsigned long long proc = fileTimeToUs(kernel) + fileTimeToUs(user);
        const unsigned long long wall = fileTimeToUs(now);
        if (lastWallTime_ && wall > lastWallTime_) {
            SYSTEM_INFO si;
            GetSystemInfo(&si);
            cpu = 100.0 * static_cast<double>(proc - lastProcTime_) /
                  (static_cast<double>(wall - lastWallTime_) * std::max<DWORD>(1, si.dwNumberOfProcessors));
        }
        lastProcTime_ = proc;
        lastWallTime_ = wall;
    }
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc)))
        ramMB = static_cast<double>(pmc.PrivateUsage) / (1024.0 * 1024.0);
}

void PerfMonitor::sample() {
    PerfSnapshot s;
    if (session_) {
        const auto c = session_->counters();
        s.recvFps = c.framesPerSec;
        s.bitrateMbps = c.bitrateBps / 1e6;
        s.rttMs = c.rttMs;
        s.queueDrops = c.queueDrops;
        s.reconnects = c.reconnects;
        s.keyframes = c.keyframes;
        s.clockValid = c.clockValid;
        s.deviceEncodeUs = c.device.avgEncodeUs;
        s.deviceDropped = c.device.droppedFrames;
        s.deviceMemKB = c.device.memoryKB;
    }
    if (decoder_) {
        const auto d = decoder_->stats();
        s.decodeFps = d.fps;
        s.decodeMs = d.decodeMsAvg;
        s.decodeP95 = d.decodeMsP95;
        s.networkToDecodeMs = d.queueWaitMsAvg;
        s.decodeErrors = d.errors;
        s.decoder = QString::fromStdString(d.backend);
        s.hardwareDecode = d.hardware;
    }
    if (renderer_) {
        const auto r = renderer_->stats();
        s.presentFps = r.presentFps;
        s.renderMs = r.renderMsAvg;
        s.glassMs = r.glassLatencyMsAvg;
        s.glassP95 = r.glassLatencyMsP95;
        s.decodeToPresentMs = r.decodeToPresentMsAvg;
        s.videoWidth = r.videoWidth;
        s.videoHeight = r.videoHeight;
        s.tearing = r.tearing;
    }
    if (inputLatency_) s.inputLatencyMs = inputLatency_();
    sampleProcess(s.cpuPercent, s.ramMB);
    s.qualityLevel = level_;
    if (autoQuality_ && session_ && session_->state() == StreamSession::State::Streaming) autoQuality(s);
    s.qualityLevel = level_;
    last_ = s;
    emit updated(s);
}

proto::StreamConfig PerfMonitor::configForLevel(int level) const {
    proto::StreamConfig c = base_;
    const auto shrink = [&](uint16_t side) {
        if (c.maxLongSide == 0 || c.maxLongSide > side) c.maxLongSide = side;
    };
    switch (level) {
        case 0: break;
        case 1: c.bitrate = static_cast<uint32_t>(base_.bitrate * 0.7); break;
        case 2:
            c.bitrate = static_cast<uint32_t>(base_.bitrate * 0.5);
            shrink(1600);
            break;
        default:
            c.bitrate = static_cast<uint32_t>(base_.bitrate * 0.4);
            c.fps = std::min<uint16_t>(base_.fps, 30);
            shrink(1280);
            break;
    }
    c.bitrate = std::max<uint32_t>(c.bitrate, 1'500'000);
    return c;
}

void PerfMonitor::autoQuality(const PerfSnapshot& s) {
    const double budgetMs = 1000.0 / std::max<double>(1, base_.fps);
    const bool newDrops = s.queueDrops > lastDrops_;
    lastDrops_ = s.queueDrops;
    const bool decodeSlow = s.decodeP95 > budgetMs * 0.9;
    const bool laggy = s.clockValid && s.glassMs > 160.0;
    const bool bad = newDrops || decodeSlow || laggy;

    if (bad) {
        goodStreak_ = 0;
        if (++badStreak_ >= kBadSamplesToDegrade && level_ < kMaxLevel) {
            ++level_;
            badStreak_ = 0;
            session_->setConfig(configForLevel(level_));
            const QString why = decodeSlow ? tr("giải mã chậm (%1 ms)").arg(s.decodeP95, 0, 'f', 1)
                                : newDrops ? tr("mất khung hình")
                                           : tr("độ trễ cao (%1 ms)").arg(s.glassMs, 0, 'f', 0);
            PCM_INFO("perf", "quality down to level {}: {}", level_, why.toStdString());
            emit qualityChanged(level_, tr("Giảm chất lượng (mức %1): %2").arg(level_).arg(why));
        }
    } else {
        badStreak_ = 0;
        if (level_ > 0 && ++goodStreak_ >= kGoodSamplesToUpgrade) {
            --level_;
            goodStreak_ = 0;
            session_->setConfig(configForLevel(level_));
            emit qualityChanged(level_, tr("Tăng lại chất lượng (mức %1)").arg(level_));
        }
    }
}

}  // namespace pcm
