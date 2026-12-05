#include "HidBackendBase.h"

#include <algorithm>

#include "core/HidUsage.h"
#include "core/Log.h"

namespace pcm {

using control::TouchPhase;

HidBackendBase::HidBackendBase(QObject* parent) : ControlBackend(parent) {
    pump_.setInterval(4);
    pump_.setTimerType(Qt::PreciseTimer);
    connect(&pump_, &QTimer::timeout, this, &HidBackendBase::pump);
}

control::Capabilities HidBackendBase::capabilities() const {
    control::Capabilities c;
    c.maxTouches = 1;  // one AssistiveTouch pointer: iOS has no HID multi-touch for iPhone
    c.keyboard = true;
    c.scroll = true;
    c.hover = true;
    c.relativeOnly = true;
    c.typicalLatencyMs = 25;
    return c;
}

void HidBackendBase::setScreenGeometry(double widthPt, double heightPt) {
    control::PointerConfig cfg = tracker_.config();
    if (cfg.widthPt == widthPt && cfg.heightPt == heightPt) return;
    cfg.widthPt = widthPt;
    cfg.heightPt = heightPt;
    tracker_.configure(cfg);  // also invalidates the home position
}

void HidBackendBase::setPointerTuning(double countsPerPoint, int maxStep, int rehomeEvery) {
    control::PointerConfig cfg = tracker_.config();
    cfg.countsPerPoint = countsPerPoint;
    cfg.maxStep = maxStep;
    cfg.rehomeEvery = rehomeEvery;
    tracker_.configure(cfg);
}

void HidBackendBase::moveTo(control::NormPoint p) {
    for (const auto& s : tracker_.moveTo(p.x, p.y)) sendMouse(buttons_, s.first, s.second, 0, 0);
}

void HidBackendBase::deferMove(control::NormPoint p) {
    pendingMove_ = true;
    pendingMovePt_ = p;
    if (!pump_.isActive()) pump_.start();
}

void HidBackendBase::flushWheel() {
    const auto clampStep = [](int v) { return static_cast<int8_t>(std::clamp(v, -127, 127)); };
    moveTo(pendingWheelAt_);
    sendMouse(buttons_, 0, 0, clampStep(pendingWheelV_), clampStep(pendingWheelH_));
    pendingWheelV_ = pendingWheelH_ = 0;
}

void HidBackendBase::pump() {
    if (state() != control::BackendState::Ready) {
        dropPending();
        return;
    }
    if (linkBusy()) return;
    if (pendingMove_) {
        pendingMove_ = false;
        moveTo(pendingMovePt_);
    } else if (pendingWheelV_ || pendingWheelH_) {
        flushWheel();
    }
    if (!pendingMove_ && !pendingWheelV_ && !pendingWheelH_) pump_.stop();
}

void HidBackendBase::dropPending() {
    pendingMove_ = false;
    pendingWheelV_ = pendingWheelH_ = 0;
    pump_.stop();
}

void HidBackendBase::touch(const control::TouchCmd& cmd) {
    if (state() != control::BackendState::Ready) return;
    // Single pointer: a second finger is ignored (MappingEngine already limits to 1).
    if (activeSlot_ >= 0 && cmd.slot != activeSlot_) return;
    switch (cmd.phase) {
        case TouchPhase::Down:
            pendingMove_ = false;  // a pending hover target is superseded by the press point
            moveTo(cmd.p);
            buttons_ = 0x01;
            sendMouse(buttons_, 0, 0, 0, 0);
            activeSlot_ = cmd.slot;
            break;
        case TouchPhase::Move:
            if (activeSlot_ < 0) return;
            if (linkBusy()) deferMove(cmd.p);  // keep only the latest drag position
            else moveTo(cmd.p);
            break;
        case TouchPhase::Up:
            if (activeSlot_ < 0) return;
            pendingMove_ = false;  // the release point is the final position
            moveTo(cmd.p);
            buttons_ = 0;
            sendMouse(0, 0, 0, 0, 0);
            activeSlot_ = -1;
            tracker_.noteAction();  // may schedule a re-home before the next move
            break;
    }
}

void HidBackendBase::hover(control::NormPoint p) {
    if (state() != control::BackendState::Ready || activeSlot_ >= 0) return;
    if (linkBusy()) deferMove(p);
    else moveTo(p);
}

void HidBackendBase::scroll(control::NormPoint at, int vSteps, int hSteps) {
    if (state() != control::BackendState::Ready) return;
    // Wheel steps add up while the link is busy and go out as one report.
    pendingWheelAt_ = at;
    pendingWheelV_ += vSteps;
    pendingWheelH_ += hSteps;
    if (!linkBusy() && !pendingMove_) flushWheel();
    else if (!pump_.isActive()) pump_.start();
}

void HidBackendBase::key(uint8_t usage, bool down) {
    if (state() != control::BackendState::Ready) return;
    if (kb_.set(usage, down)) sendKeyboard(kb_.modifiers(), kb_.keys());
}

void HidBackendBase::consumerKey(uint16_t usage) {
    if (state() != control::BackendState::Ready) return;
    sendConsumer(usage);
    sendConsumer(0);
}

void HidBackendBase::tapKeyCombo(uint8_t modifier, uint8_t keyUsage) {
    std::array<uint8_t, 6> keys{};
    keys[0] = keyUsage;
    sendKeyboard(hid::modifierBit(modifier), keys);
    sendKeyboard(0, std::array<uint8_t, 6>{});
    kb_.clear();
}

void HidBackendBase::dragGesture(control::NormPoint from, control::NormPoint to, int steps) {
    moveTo(from);
    buttons_ = 0x01;
    sendMouse(buttons_, 0, 0, 0, 0);
    for (int i = 1; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        moveTo({from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t});
    }
    buttons_ = 0;
    sendMouse(0, 0, 0, 0, 0);
}

void HidBackendBase::systemAction(control::SystemAction a) {
    if (state() != control::BackendState::Ready) return;
    using control::SystemAction;
    switch (a) {
        case SystemAction::Home: consumerKey(hid::kConsumerAcHome); break;
        case SystemAction::VolumeUp: consumerKey(hid::kConsumerVolumeUp); break;
        case SystemAction::VolumeDown: consumerKey(hid::kConsumerVolumeDown); break;
        case SystemAction::PlayPause: consumerKey(hid::kConsumerPlayPause); break;
        case SystemAction::Spotlight: tapKeyCombo(hid::kLeftGui, hid::kKeySpace); break;
        case SystemAction::AppSwitcher: tapKeyCombo(hid::kLeftGui, hid::kKeyTab); break;
        // Edge gestures with the pointer: behaviour depends on the iOS version and
        // AssistiveTouch settings; the AssistiveTouch menu is the reliable fallback.
        case SystemAction::ControlCenter: dragGesture({0.92f, 0.0f}, {0.92f, 0.35f}, 8); break;
        case SystemAction::NotificationCenter: dragGesture({0.3f, 0.0f}, {0.3f, 0.45f}, 8); break;
        case SystemAction::Back: dragGesture({0.0f, 0.5f}, {0.55f, 0.5f}, 10); break;
    }
}

void HidBackendBase::releaseAll() {
    dropPending();
    buttons_ = 0;
    activeSlot_ = -1;
    kb_.clear();
    sendReleaseAll();
}

void HidBackendBase::calibrationMove(int counts) {
    for (const auto& s : tracker_.homeSteps()) sendMouse(0, s.first, s.second, 0, 0);
    int left = counts;
    while (left > 0) {
        const int step = std::min(left, tracker_.config().maxStep);
        sendMouse(0, static_cast<int16_t>(step), static_cast<int16_t>(step), 0, 0);
        left -= step;
    }
    tracker_.invalidate();
}

void HidBackendBase::rehome() {
    tracker_.invalidate();
    for (const auto& s : tracker_.homeSteps()) sendMouse(buttons_, s.first, s.second, 0, 0);
}

}  // namespace pcm
