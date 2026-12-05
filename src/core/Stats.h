// Small thread-safe statistics helpers for the performance overlay.
#pragma once

#include <algorithm>
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

namespace pcm::stats {

// Events per second (or bytes per second) over a sliding window.
class RateMeter {
public:
    explicit RateMeter(int64_t windowUs = 1'000'000) : windowUs_(windowUs) {}

    void add(int64_t nowUs, uint64_t amount = 1) {
        std::lock_guard<std::mutex> lock(m_);
        events_.push_back({nowUs, amount});
        total_ += amount;
        trim(nowUs);
    }
    double perSecond(int64_t nowUs) {
        std::lock_guard<std::mutex> lock(m_);
        trim(nowUs);
        uint64_t sum = 0;
        for (const auto& e : events_) sum += e.amount;
        return static_cast<double>(sum) * 1'000'000.0 / static_cast<double>(windowUs_);
    }
    uint64_t total() const {
        std::lock_guard<std::mutex> lock(m_);
        return total_;
    }
    void reset() {
        std::lock_guard<std::mutex> lock(m_);
        events_.clear();
        total_ = 0;
    }

private:
    struct Event {
        int64_t t;
        uint64_t amount;
    };
    void trim(int64_t nowUs) {
        while (!events_.empty() && events_.front().t < nowUs - windowUs_) events_.pop_front();
    }
    mutable std::mutex m_;
    int64_t windowUs_;
    std::deque<Event> events_;
    uint64_t total_ = 0;
};

// Rolling window of samples with average / percentile.
class Rolling {
public:
    explicit Rolling(size_t capacity = 120) : cap_(capacity ? capacity : 1) {}

    void add(double v) {
        std::lock_guard<std::mutex> lock(m_);
        v_.push_back(v);
        while (v_.size() > cap_) v_.pop_front();
    }
    double avg() const {
        std::lock_guard<std::mutex> lock(m_);
        if (v_.empty()) return 0.0;
        double s = 0;
        for (double x : v_) s += x;
        return s / static_cast<double>(v_.size());
    }
    double percentile(double p) const {
        std::lock_guard<std::mutex> lock(m_);
        if (v_.empty()) return 0.0;
        std::vector<double> c(v_.begin(), v_.end());
        std::sort(c.begin(), c.end());
        const double idx = std::clamp(p, 0.0, 1.0) * static_cast<double>(c.size() - 1);
        return c[static_cast<size_t>(idx + 0.5)];
    }
    double last() const {
        std::lock_guard<std::mutex> lock(m_);
        return v_.empty() ? 0.0 : v_.back();
    }
    size_t count() const {
        std::lock_guard<std::mutex> lock(m_);
        return v_.size();
    }
    void reset() {
        std::lock_guard<std::mutex> lock(m_);
        v_.clear();
    }

private:
    mutable std::mutex m_;
    size_t cap_;
    std::deque<double> v_;
};

}  // namespace pcm::stats
