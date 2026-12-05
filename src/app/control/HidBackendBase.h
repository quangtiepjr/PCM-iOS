// Shared logic for backends that drive the iPhone as a Bluetooth HID
// accessory (AssistiveTouch pointer + keyboard). Converts touches into
// relative mouse reports via PointerTracker; subclasses only move reports.
#pragma once

#include "ControlBackend.h"
#include "core/KeyboardState.h"
#include "core/PointerTracker.h"

namespace pcm {

class HidBackendBase : public ControlBackend {
    Q_OBJECT
public:
    using ControlBackend::ControlBackend;

    control::Capabilities capabilities() const override;
    void setScreenGeometry(double widthPt, double heightPt) override;
    void setPointerTuning(double countsPerPoint, int maxStep, int rehomeEvery);
    const control::PointerConfig& pointerConfig() const { return tracker_.config(); }

    void touch(const control::TouchCmd& cmd) override;
    void scroll(control::NormPoint at, int vSteps, int hSteps) override;
    void key(uint8_t hidUsage, bool down) override;
    void consumerKey(uint16_t usage) override;
    void systemAction(control::SystemAction a) override;
    void hover(control::NormPoint p) override;
    void releaseAll() override;

    // Calibration wizard: home, then move exactly `counts` right and down.
    void calibrationMove(int counts);
    void rehome();

protected:
    virtual void sendMouse(uint8_t buttons, int16_t dx, int16_t dy, int8_t wheel, int8_t pan) = 0;
    virtual void sendKeyboard(uint8_t modifiers, const std::array<uint8_t, 6>& keys) = 0;
    virtual void sendConsumer(uint16_t usage) = 0;
    virtual void sendReleaseAll() = 0;

private:
    void moveTo(control::NormPoint p);
    void dragGesture(control::NormPoint from, control::NormPoint to, int steps);
    void tapKeyCombo(uint8_t modifier, uint8_t key);

    control::PointerTracker tracker_;
    hid::KeyboardState kb_;
    uint8_t buttons_ = 0;
    int activeSlot_ = -1;
};

}  // namespace pcm
