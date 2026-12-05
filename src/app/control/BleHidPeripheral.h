// Plain C++ facade over the C++/WinRT GATT server so that WinRT headers never
// meet Qt's moc keywords in the same translation unit.
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace pcm {

class BleHidPeripheral {
public:
    enum class Status { Stopped, Advertising, Connected, Failed };
    using StatusCallback = std::function<void(Status, const std::string& detail)>;

    BleHidPeripheral();
    ~BleHidPeripheral();

    void setStatusCallback(StatusCallback cb) { statusCb_ = std::move(cb); }
    void start();
    void stop();
    void sendReport(uint8_t reportId, std::vector<uint8_t> data);
    // Reports queued or being notified; the caller coalesces motion above a few.
    int backlog() const;

private:
    struct Impl;
    void run();
    void report(Status s, const std::string& detail);

    std::unique_ptr<Impl> impl_;
    std::thread thread_;
    std::atomic<bool> running_{false};
    mutable std::mutex m_;
    std::condition_variable cv_;
    std::atomic<int> inFlight_{0};
    std::deque<std::pair<uint8_t, std::vector<uint8_t>>> queue_;
    StatusCallback statusCb_;
};

}  // namespace pcm
