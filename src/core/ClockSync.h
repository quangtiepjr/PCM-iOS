// NTP-style offset estimation between the host steady clock and the device's
// monotonic clock (mach_absolute_time converted to microseconds). Used to turn
// the capture timestamp of every video frame into a host-side latency figure.
#pragma once

#include <cstdint>
#include <deque>
#include <mutex>

namespace pcm::sync {

class ClockSync {
public:
    struct Sample {
        int64_t offsetUs;  // device - host
        int64_t rttUs;
        int64_t atHostUs;
    };

    explicit ClockSync(size_t window = 16) : window_(window) {}

    // t0: host send, t1: device receive, t2: device send, t3: host receive.
    void addSample(int64_t t0, int64_t t1, int64_t t2, int64_t t3) {
        const int64_t rtt = (t3 - t0) - (t2 - t1);
        if (rtt < 0) return;  // clock went backwards or bogus sample
        const int64_t offset = ((t1 - t0) + (t2 - t3)) / 2;
        std::lock_guard<std::mutex> lock(m_);
        samples_.push_back({offset, rtt, t3});
        while (samples_.size() > window_) samples_.pop_front();
        // Minimum-RTT sample has the least queuing asymmetry: best offset estimate.
        best_ = samples_.front();
        for (const auto& s : samples_)
            if (s.rttUs < best_.rttUs) best_ = s;
        valid_ = true;
    }

    bool valid() const {
        std::lock_guard<std::mutex> lock(m_);
        return valid_;
    }
    int64_t offsetUs() const {
        std::lock_guard<std::mutex> lock(m_);
        return best_.offsetUs;
    }
    int64_t bestRttUs() const {
        std::lock_guard<std::mutex> lock(m_);
        return best_.rttUs;
    }
    int64_t lastRttUs() const {
        std::lock_guard<std::mutex> lock(m_);
        return samples_.empty() ? 0 : samples_.back().rttUs;
    }
    int64_t deviceToHost(int64_t deviceUs) const {
        std::lock_guard<std::mutex> lock(m_);
        return deviceUs - best_.offsetUs;
    }
    void reset() {
        std::lock_guard<std::mutex> lock(m_);
        samples_.clear();
        best_ = {};
        valid_ = false;
    }

private:
    mutable std::mutex m_;
    size_t window_;
    std::deque<Sample> samples_;
    Sample best_{0, 0, 0};
    bool valid_ = false;
};

}  // namespace pcm::sync
