#pragma once

#include <memory>

#include "HidBackendBase.h"

namespace pcm {

class BleHidPeripheral;

class WinBleHidBackend final : public HidBackendBase {
    Q_OBJECT
public:
    explicit WinBleHidBackend(QObject* parent = nullptr);
    ~WinBleHidBackend() override;

    QString id() const override { return QStringLiteral("win-ble"); }
    QString displayName() const override { return tr("Bluetooth của máy tính (thử nghiệm)"); }
    bool start() override;
    void stop() override;
    control::Capabilities capabilities() const override {
        auto c = HidBackendBase::capabilities();
        c.typicalLatencyMs = 30;
        return c;
    }

protected:
    void sendMouse(uint8_t buttons, int16_t dx, int16_t dy, int8_t wheel, int8_t pan) override;
    void sendKeyboard(uint8_t modifiers, const std::array<uint8_t, 6>& keys) override;
    void sendConsumer(uint16_t usage) override;
    void sendReleaseAll() override;
    int backlog() const override;

private:
    std::unique_ptr<BleHidPeripheral> peripheral_;
};

}  // namespace pcm
