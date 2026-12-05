// Shared logic for backends that drive the iPhone as a Bluetooth HID
// accessory (AssistiveTouch pointer + keyboard). Converts touches into
// relative mouse reports via PointerTracker; subclasses only move reports.
//
// Pacing: a Bluetooth link delivers only a few dozen reports per second
// (one per connection event), far fewer than a PC mouse produces. Pointer
// motion (drag moves, hover) and wheel steps are therefore coalesced while the
// transport has a backlog: only the latest target is sent once the link
// drains, so the iPhone never runs seconds behind the PC mouse. Button and
// key events are never dropped or reordered.
#pragma once

#include <QTimer>

#include "ControlBackend.h"
#include "core/KeyboardState.h"
#include "core/PointerTracker.h"

namespace pcm {

class HidBackendBase : public ControlBackend {
    Q_OBJECT
public:
    explicit HidBackendBase(QObject* parent = nullptr);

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
    // Reports handed to the transport but not yet delivered to the iPhone.
    virtual int backlog() const { return 0; }

private:
    static constexpr int kMaxBacklog = 2;
    bool linkBusy() const { return backlog() > kMaxBacklog; }
    void deferMove(control::NormPoint p);
    void flushWheel();
    void pump();
    void dropPending();

    void moveTo(control::NormPoint p);
    void dragGesture(control::NormPoint from, control::NormPoint to, int steps);
    void tapKeyCombo(uint8_t modifier, uint8_t key);

    control::PointerTracker tracker_;
    hid::KeyboardState kb_;
    uint8_t buttons_ = 0;
    int activeSlot_ = -1;

    QTimer pump_;
    bool pendingMove_ = false;
    control::NormPoint pendingMovePt_{};
    int pendingWheelV_ = 0, pendingWheelH_ = 0;
    control::NormPoint pendingWheelAt_{};
};

}  // namespace pcm
