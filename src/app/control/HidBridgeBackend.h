#pragma once

#include <QString>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#include "HidBackendBase.h"
#include "SerialPort.h"
#include "core/HidBridgeProtocol.h"

namespace pcm {

// Talks to firmware/hid-bridge over USB CDC. Writer and reader run on their
// own threads so the UI thread never blocks on the serial port.
class HidBridgeBackend final : public HidBackendBase {
    Q_OBJECT
public:
    explicit HidBridgeBackend(QObject* parent = nullptr);
    ~HidBridgeBackend() override;

    QString id() const override { return QStringLiteral("hid-bridge"); }
    QString displayName() const override { return tr("Bridge BLE HID (ESP32-S3 / nRF52840)"); }
    bool start() override;
    void stop() override;
    double inputLatencyEstimateMs() const override;

    void setPort(const QString& port) { port_ = port; }
    QString port() const { return port_; }
    void setBridgeMode(bridge::Mode mode);

protected:
    void sendMouse(uint8_t buttons, int16_t dx, int16_t dy, int8_t wheel, int8_t pan) override;
    void sendKeyboard(uint8_t modifiers, const std::array<uint8_t, 6>& keys) override;
    void sendConsumer(uint16_t usage) override;
    void sendReleaseAll() override;
    int backlog() const override;

private:
    void enqueue(std::vector<uint8_t> frame);
    void writerLoop();
    void readerLoop();
    void handleFrame(const bridge::Frame& f);

    QString port_;
    SerialPort serial_;
    std::thread writer_, reader_;
    std::atomic<bool> running_{false};
    mutable std::mutex qm_;
    std::condition_variable qcv_;
    std::deque<std::vector<uint8_t>> queue_;
    std::atomic<int> framesInWrite_{0};  // frames in the WriteFile that is in progress
    std::atomic<uint32_t> pingToken_{0};
    std::atomic<int64_t> pingSentUs_{0};
    std::atomic<double> serialRttMs_{0};
    std::atomic<bool> bleConnected_{false};
    std::atomic<int64_t> lastPongUs_{0};
    std::atomic<int> connIntervalUnits_{0};  // 1.25 ms units, reported by firmware
};

}  // namespace pcm
