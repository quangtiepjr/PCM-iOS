#include "InputRouter.h"

#include <algorithm>
#include <cmath>

#include "core/HidUsage.h"
#include "core/Log.h"
#include "core/Time.h"
#include "stream/StreamSession.h"

namespace pcm {

using control::NormPoint;
using control::TouchCmd;
using control::TouchPhase;

namespace {
constexpr int kDirectSlot = 0;
}  // namespace

InputRouter::InputRouter(QObject* parent) : QObject(parent) {
    engine_.setSink([this](const TouchCmd& c) { forwardTouch(c); });
    tick_.setInterval(4);
    tick_.setTimerType(Qt::PreciseTimer);
    connect(&tick_, &QTimer::timeout, this, &InputRouter::tick);
    warnClock_.start();
    longPress_.setSingleShot(true);
    longPress_.setInterval(650);
    connect(&longPress_, &QTimer::timeout, this, [this] {
        forwardTouch({TouchPhase::Up, kDirectSlot, longPressPoint_});
    });
}

void InputRouter::setBackend(ControlBackend* backend) {
    if (backend_) backend_->releaseAll();
    engine_.releaseAll();
    backend_ = backend;
    engine_.setMaxTouches(backend ? backend->capabilities().maxTouches : 0);
}

void InputRouter::setDisplayGeometry(int dispW, int dispH, double portraitPtW, double portraitPtH) {
    if (dispW <= 0 || dispH <= 0) return;
    engine_.setAspect(static_cast<float>(dispW) / static_cast<float>(dispH));
    if (portraitPtW <= 0 || portraitPtH <= 0) {  // unknown: assume 3x density
        portraitPtW = std::min(dispW, dispH) / 3.0;
        portraitPtH = std::max(dispW, dispH) / 3.0;
    }
    const double lo = std::min(portraitPtW, portraitPtH), hi = std::max(portraitPtW, portraitPtH);
    const bool landscape = dispW > dispH;
    if (backend_) backend_->setScreenGeometry(landscape ? hi : lo, landscape ? lo : hi);
}

void InputRouter::setMappingActive(bool on) {
    mappingActive_ = on;
    engine_.setEnabled(on);
    if (!on) tick_.stop();
    afterMappingEvent();
}

void InputRouter::setProfile(const mapping::Profile& p) {
    engine_.setProfile(p);
    if (backend_) engine_.setMaxTouches(backend_->capabilities().maxTouches);
    int needed = 0;
    for (const auto& m : p.mappings)
        if (m.type == mapping::MappingType::Joystick || m.type == mapping::MappingType::MouseLook) ++needed;
    const int max = backend_ ? backend_->capabilities().maxTouches : 0;
    if (needed > 1 && max < 2)
        emit mappingWarning(tr("Profile \"%1\": backend hiện tại chỉ có %2 điểm chạm (Bluetooth). Nút hành động "
                               "(bắn, nhảy, kỹ năng…) mượn ngón của joystick/camera rồi trả lại; joystick và camera "
                               "không chạy cùng lúc.")
                                .arg(QString::fromStdString(p.name))
                                .arg(max));
}

void InputRouter::setMouseLocked(bool on) {
    mouseLocked_ = on;
    engine_.setMouseLocked(on);
}

void InputRouter::forwardTouch(const TouchCmd& c) {
    if (backend_) backend_->touch(c);
}

void InputRouter::flushWarnings() {
    for (const auto& w : engine_.takeWarnings()) {
        const QString msg = QString::fromStdString(w);
        const qint64 now = warnClock_.elapsed();
        auto it = warnedAt_.find(msg);
        if (it != warnedAt_.end() && now - it.value() < 6000) continue;
        warnedAt_[msg] = now;
        emit mappingWarning(msg);
    }
}

void InputRouter::afterMappingEvent() {
    if (engine_.hasPendingWork()) tick_.start();
    if (engine_.takeUnlockRequest()) emit mouseLockOffRequested();
    const bool wantCapture = mappingActive_ && engine_.holdLookActive();
    if (wantCapture != lookCapture_) {
        lookCapture_ = wantCapture;
        emit lookCaptureRequested(wantCapture);
    }
    flushWarnings();
}

void InputRouter::tick() {
    engine_.tick(nowUs());
    flushWarnings();
    if (!engine_.hasPendingWork()) tick_.stop();
}

hid::InputCode InputRouter::mouseCode(Qt::MouseButton b) {
    switch (b) {
        case Qt::LeftButton: return hid::kMouseLeft;
        case Qt::RightButton: return hid::kMouseRight;
        case Qt::MiddleButton: return hid::kMouseMiddle;
        case Qt::BackButton: return hid::kMouseX1;
        case Qt::ForwardButton: return hid::kMouseX2;
        default: return 0;
    }
}

void InputRouter::onPointerPressed(NormPoint p, Qt::MouseButton b) {
    if (calibrating_ && b == Qt::LeftButton) {
        calibrating_ = false;
        emit calibrationPicked(p);
        return;
    }
    if (mappingActive_) {
        engine_.onPointer(p);  // skills and move-to-cursor aim at the click
        const bool used = engine_.onKey(mouseCode(b), true, nowUs());
        afterMappingEvent();
        if (used) return;
    }
    if (!backend_) return;
    switch (b) {
        case Qt::LeftButton:
            leftDown_ = true;
            forwardTouch({TouchPhase::Down, kDirectSlot, p});
            break;
        case Qt::RightButton:
            if (rightClick_ == RightClick::LongPress && !leftDown_) {
                longPressPoint_ = p;
                forwardTouch({TouchPhase::Down, kDirectSlot, p});
                longPress_.start();
            } else if (rightClick_ == RightClick::Back) {
                backend_->systemAction(control::SystemAction::Back);
            } else if (rightClick_ == RightClick::Home) {
                backend_->systemAction(control::SystemAction::Home);
            }
            break;
        case Qt::MiddleButton: backend_->systemAction(control::SystemAction::Home); break;
        case Qt::BackButton: backend_->systemAction(control::SystemAction::Back); break;
        default: break;
    }
}

void InputRouter::onPointerMoved(NormPoint p, bool buttonsDown) {
    if (!backend_) return;
    if (mappingActive_ && engine_.onPointer(p)) {  // a held skill / move / free look follows the cursor
        flushWarnings();
        return;
    }
    if (leftDown_ && buttonsDown) {
        forwardTouch({TouchPhase::Move, kDirectSlot, p});
        return;
    }
    // The AssistiveTouch pointer follows the mouse. The HID backend coalesces
    // motion to what the Bluetooth link can carry, so every event is passed on
    // (the last position of a movement is never dropped).
    if (hoverFollow_ && !buttonsDown && backend_->capabilities().hover) backend_->hover(p);
}

void InputRouter::onPointerReleased(NormPoint p, Qt::MouseButton b) {
    if (mappingActive_) {
        engine_.onPointer(p);
        const bool used = engine_.onKey(mouseCode(b), false, nowUs());
        afterMappingEvent();
        if (used) return;
    }
    if (b == Qt::LeftButton && leftDown_) {
        leftDown_ = false;
        forwardTouch({TouchPhase::Up, kDirectSlot, p});
    }
}

void InputRouter::onWheel(NormPoint p, int vSteps, int hSteps) {
    if (mappingActive_) {
        bool used = false;
        for (int i = 0; i < std::abs(vSteps); ++i) {
            const auto code = vSteps > 0 ? hid::kWheelUp : hid::kWheelDown;
            used |= engine_.onKey(code, true, nowUs());
            engine_.onKey(code, false, nowUs());
        }
        afterMappingEvent();  // pinch zoom runs on the tick
        if (used) return;
    }
    if (backend_) backend_->scroll(p, vSteps, hSteps);
}

void InputRouter::onKey(quint32 vk, quint32 scanCode, bool down, bool autoRepeat) {
    uint8_t usage = hid::fromWindowsVk(vk, scanCode);
    if (usage == 0) return;
    if (mappingActive_ && engine_.lockKey() != 0 && usage == engine_.lockKey()) {
        if (down && !autoRepeat) emit mouseLockToggleRequested();  // shooting mode on/off
        return;
    }
    if (mappingActive_) {
        const bool used = engine_.onKey(usage, down, nowUs());
        afterMappingEvent();
        if (used) return;
    }
    if (!backend_ || autoRepeat) return;  // iOS generates its own key repeat
    if (ctrlAsCmd_) {
        if (usage == hid::kLeftCtrl) usage = hid::kLeftGui;
        else if (usage == hid::kRightCtrl) usage = hid::kRightGui;
    }
    backend_->key(usage, down);
}

void InputRouter::onRawMouse(int dx, int dy) {
    if (!mappingActive_) return;
    // Sub-count accumulation so low sensitivities stay smooth.
    const double fx = dx * lookScaleX_ + lookRemX_, fy = dy * lookScaleY_ + lookRemY_;
    const int ix = static_cast<int>(std::trunc(fx)), iy = static_cast<int>(std::trunc(fy));
    lookRemX_ = fx - ix;
    lookRemY_ = fy - iy;
    if (ix || iy) engine_.onMouseRelative(ix, iy, nowUs());
    flushWarnings();
}

void InputRouter::onLockedButton(Qt::MouseButton b, bool down) {
    if (mappingActive_) engine_.onKey(mouseCode(b), down, nowUs());
    afterMappingEvent();
}

void InputRouter::onFocusLost() {
    engine_.releaseAll();
    if (lookCapture_) {
        lookCapture_ = false;
        emit lookCaptureRequested(false);
    }
    leftDown_ = false;
    longPress_.stop();
    if (backend_) backend_->releaseAll();
}

void InputRouter::probeTouch(NormPoint p, bool down) {
    forwardTouch({down ? TouchPhase::Down : TouchPhase::Up, kDirectSlot, p});
}

void InputRouter::systemAction(control::SystemAction a) {
    if (backend_) backend_->systemAction(a);
}

void InputRouter::sendText(const QString& text) {
    if (text.isEmpty() || !backend_) return;
    // 1) WebDriverAgent types any Unicode string natively.
    if (backend_->typeText(text)) {
        emit textRouteInfo(tr("Đã gửi qua WebDriverAgent"));
        return;
    }
    // 2) Companion pasteboard + Cmd+V: works for Vietnamese and emoji.
    if (session_ && (session_->hello().capabilities & proto::caps::kTextPaste) &&
        session_->state() == StreamSession::State::Streaming) {
        pendingPaste_ = text;
        session_->sendText(text);
        emit textRouteInfo(tr("Đã chép vào bộ nhớ tạm của iPhone, đang dán…"));
        return;
    }
    // 3) Plain HID typing (ASCII only).
    typeAsciiViaHid(text);
}

void InputRouter::onTextPasteResult(bool ok) {
    if (pendingPaste_.isEmpty() || !backend_) return;
    if (ok) {
        backend_->key(hid::kLeftGui, true);
        backend_->key(hid::kKeyV, true);
        backend_->key(hid::kKeyV, false);
        backend_->key(hid::kLeftGui, false);
        emit textRouteInfo(tr("Đã dán văn bản (⌘V)"));
    } else {
        emit textRouteInfo(tr("iPhone không nhận bộ nhớ tạm, chuyển sang gõ từng phím"));
        typeAsciiViaHid(pendingPaste_);
    }
    pendingPaste_.clear();
}

void InputRouter::typeAsciiViaHid(const QString& text) {
    static const char* row1 = "1234567890";
    static const char* row1s = "!@#$%^&*()";
    static const char* punct = "-=[]\\;'`,./";
    static const char* puncts = "_+{}|:\"~<>?";
    static const uint8_t punctUsage[] = {0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38};
    bool skipped = false;
    for (const QChar qc : text) {
        const char16_t c = qc.unicode();
        uint8_t u = 0;
        bool shift = false;
        if (c >= 'a' && c <= 'z') u = static_cast<uint8_t>(0x04 + (c - 'a'));
        else if (c >= 'A' && c <= 'Z') {
            u = static_cast<uint8_t>(0x04 + (c - 'A'));
            shift = true;
        } else if (c == ' ') u = hid::kKeySpace;
        else if (c == '\n') u = hid::kKeyEnter;
        else if (c == '\t') u = hid::kKeyTab;
        else if (c < 128) {
            for (int i = 0; i < 10 && !u; ++i) {
                if (row1[i] == c) u = static_cast<uint8_t>(i == 9 ? 0x27 : 0x1E + i);
                if (row1s[i] == c) {
                    u = static_cast<uint8_t>(i == 9 ? 0x27 : 0x1E + i);
                    shift = true;
                }
            }
            for (int i = 0; i < 11 && !u; ++i) {
                if (punct[i] == c) u = punctUsage[i];
                if (puncts[i] == c) {
                    u = punctUsage[i];
                    shift = true;
                }
            }
        }
        if (!u) {
            skipped = true;
            continue;
        }
        if (shift) backend_->key(hid::kLeftShift, true);
        backend_->key(u, true);
        backend_->key(u, false);
        if (shift) backend_->key(hid::kLeftShift, false);
    }
    if (skipped)
        emit textRouteInfo(tr("Một số ký tự không gõ được qua bàn phím HID. Hãy bật easyMirror để dán Unicode, "
                              "hoặc dùng bàn phím tiếng Việt (Telex) trên iPhone."));
}

}  // namespace pcm
