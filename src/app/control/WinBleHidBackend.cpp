#include "WinBleHidBackend.h"

#include <QPointer>

#include "BleHidPeripheral.h"
#include "core/HidDescriptor.h"

namespace pcm {

WinBleHidBackend::WinBleHidBackend(QObject* parent)
    : HidBackendBase(parent), peripheral_(std::make_unique<BleHidPeripheral>()) {
    QPointer<WinBleHidBackend> self(this);
    peripheral_->setStatusCallback([self](BleHidPeripheral::Status s, const std::string& detail) {
        if (!self) return;
        const QString d = QString::fromStdString(detail);
        switch (s) {
            case BleHidPeripheral::Status::Advertising:
                self->setState(control::BackendState::Connecting, d);
                break;
            case BleHidPeripheral::Status::Connected:
                self->setState(control::BackendState::Ready, d);
                break;
            case BleHidPeripheral::Status::Failed:
                self->setState(control::BackendState::Error, d);
                break;
            case BleHidPeripheral::Status::Stopped:
                self->setState(control::BackendState::Disabled, {});
                break;
        }
    });
}

WinBleHidBackend::~WinBleHidBackend() { peripheral_->stop(); }

bool WinBleHidBackend::start() {
    setState(control::BackendState::Connecting, tr("Đang khởi tạo dịch vụ Bluetooth HID…"));
    peripheral_->start();
    return true;
}

void WinBleHidBackend::stop() {
    releaseAll();
    peripheral_->stop();
    setState(control::BackendState::Disabled, {});
}

void WinBleHidBackend::sendMouse(uint8_t buttons, int16_t dx, int16_t dy, int8_t wheel, int8_t pan) {
    const uint16_t ux = static_cast<uint16_t>(dx), uy = static_cast<uint16_t>(dy);
    peripheral_->sendReport(hid::kReportIdMouse,
                            {buttons, static_cast<uint8_t>(ux), static_cast<uint8_t>(ux >> 8), static_cast<uint8_t>(uy),
                             static_cast<uint8_t>(uy >> 8), static_cast<uint8_t>(wheel), static_cast<uint8_t>(pan)});
}

void WinBleHidBackend::sendKeyboard(uint8_t modifiers, const std::array<uint8_t, 6>& keys) {
    peripheral_->sendReport(hid::kReportIdKeyboard,
                            {modifiers, 0, keys[0], keys[1], keys[2], keys[3], keys[4], keys[5]});
}

void WinBleHidBackend::sendConsumer(uint16_t usage) {
    peripheral_->sendReport(hid::kReportIdConsumer, {static_cast<uint8_t>(usage), static_cast<uint8_t>(usage >> 8)});
}

int WinBleHidBackend::backlog() const { return peripheral_->backlog(); }

void WinBleHidBackend::sendReleaseAll() {
    sendKeyboard(0, {});
    sendMouse(0, 0, 0, 0, 0);
    sendConsumer(0);
}

}  // namespace pcm
