// Bounded hand-off between the network receiver thread and the decoder thread.
//
// Low-latency policy (see docs/PERFORMANCE.md):
//  * a keyframe flushes everything queued before it — those frames can never
//    be shown sooner than the keyframe itself, so decoding them only adds lag;
//  * if the queue overflows we flush and wait for the next keyframe instead of
//    letting latency grow; the caller then asks the device for an IDR.
#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

#include "PcmProtocol.h"

namespace pcm::video {

struct EncodedFrame {
    std::vector<uint8_t> data;   // Annex-B access unit
    bool keyframe = false;
    uint64_t deviceTsUs = 0;     // capture time on the device clock
    int64_t hostRecvUs = 0;      // when the last byte arrived on the host
    proto::Rotation rotation = proto::Rotation::R0;
    uint32_t seq = 0;
};

class FrameQueue {
public:
    enum class PushResult { Queued, DroppedWaitingKeyframe, OverflowFlushed, Closed };

    explicit FrameQueue(size_t maxDepth = 3) : maxDepth_(maxDepth ? maxDepth : 1) {}

    PushResult push(EncodedFrame&& f, bool flushOnKeyframe = true) {
        std::lock_guard<std::mutex> lock(m_);
        if (closed_) return PushResult::Closed;
        if (f.keyframe) {
            if (flushOnKeyframe && !q_.empty()) {
                skipped_ += q_.size();
                q_.clear();
            }
            waitingKeyframe_ = false;
        } else if (waitingKeyframe_) {
            ++dropped_;
            return PushResult::DroppedWaitingKeyframe;
        } else if (q_.size() >= maxDepth_) {
            dropped_ += q_.size() + 1;
            q_.clear();
            waitingKeyframe_ = true;
            return PushResult::OverflowFlushed;
        }
        q_.push_back(std::move(f));
        cv_.notify_one();
        return PushResult::Queued;
    }

    // Blocks up to timeoutMs. Returns false on timeout or when closed and empty.
    bool pop(EncodedFrame& out, int timeoutMs) {
        std::unique_lock<std::mutex> lock(m_);
        cv_.wait_for(lock, std::chrono::milliseconds(timeoutMs), [&] { return closed_ || !q_.empty(); });
        if (q_.empty()) return false;
        out = std::move(q_.front());
        q_.pop_front();
        return true;
    }

    // Decoder hit an error: drop pending frames and resync on the next keyframe.
    void resyncOnKeyframe() {
        std::lock_guard<std::mutex> lock(m_);
        dropped_ += q_.size();
        q_.clear();
        waitingKeyframe_ = true;
    }

    void clear() {
        std::lock_guard<std::mutex> lock(m_);
        q_.clear();
        waitingKeyframe_ = false;
    }

    void close() {
        std::lock_guard<std::mutex> lock(m_);
        closed_ = true;
        cv_.notify_all();
    }

    void reopen() {
        std::lock_guard<std::mutex> lock(m_);
        closed_ = false;
        q_.clear();
        waitingKeyframe_ = false;
    }

    void setMaxDepth(size_t d) {
        std::lock_guard<std::mutex> lock(m_);
        maxDepth_ = d ? d : 1;
    }

    size_t size() const {
        std::lock_guard<std::mutex> lock(m_);
        return q_.size();
    }
    bool waitingForKeyframe() const {
        std::lock_guard<std::mutex> lock(m_);
        return waitingKeyframe_;
    }
    uint64_t droppedCount() const {
        std::lock_guard<std::mutex> lock(m_);
        return dropped_;
    }
    uint64_t skippedByKeyframe() const {
        std::lock_guard<std::mutex> lock(m_);
        return skipped_;
    }

private:
    mutable std::mutex m_;
    std::condition_variable cv_;
    std::deque<EncodedFrame> q_;
    size_t maxDepth_;
    bool waitingKeyframe_ = false;
    bool closed_ = false;
    uint64_t dropped_ = 0;
    uint64_t skipped_ = 0;
};

}  // namespace pcm::video
