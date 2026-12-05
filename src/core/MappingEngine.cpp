#include "MappingEngine.h"

#include <algorithm>
#include <cmath>

namespace pcm::mapping {

using control::TouchCmd;
using control::TouchPhase;

namespace {
constexpr float kLookBaseGain = 0.0012f;     // height units per mouse count at sensitivity 1
constexpr int64_t kTapHoldUs = 30'000;        // finger-down time of a synthetic tap
constexpr int64_t kSwipeStepUs = 8'000;
constexpr float kEdgeMargin = 0.01f;
constexpr float kAimRange = 0.40f;            // cursor this far from the character = full skill range
constexpr float kMoveDeadZone = 0.02f;        // move-to-cursor: cursor on the character = stand still
constexpr int64_t kPinchUs = 140'000;
constexpr int kPinchSteps = 7;

std::string labelOf(const Mapping& m) { return m.label.empty() ? std::string("mapping") : m.label; }
}  // namespace

void MappingEngine::setProfile(const Profile& p) {
    releaseAll();
    profile_ = p;
    lookToggled_.clear();
}

void MappingEngine::setMaxTouches(int n) {
    n = std::max(0, n);
    if (n < activeTouches()) releaseAll();
    maxTouches_ = n;
}

void MappingEngine::setMouseLocked(bool locked) {
    mouseLocked_ = locked;
    if (!locked) {
        for (int i = 0; i < static_cast<int>(profile_.mappings.size()); ++i) {
            const auto& m = profile_.mappings[static_cast<size_t>(i)];
            if (m.type != MappingType::MouseLook || m.key != 0) continue;
            if (slotOf(i) >= 0) {
                emitTouch(TouchPhase::Up, slotOf(i), fingerPos_[i]);
                releaseSlot(i);
            }
            if (suspended_ == i) suspended_ = -1;
        }
    }
}

void MappingEngine::setEnabled(bool on) {
    if (!on) releaseAll();
    enabled_ = on;
}

bool MappingEngine::modeAllows(const Mapping& m) const {
    switch (m.mode) {
        case MappingMode::ShootingOnly: return mouseLocked_;
        case MappingMode::CursorOnly: return !mouseLocked_;
        default: return true;
    }
}

int MappingEngine::activeLook() const {
    for (int i = 0; i < static_cast<int>(profile_.mappings.size()); ++i) {
        const Mapping& m = profile_.mappings[static_cast<size_t>(i)];
        if (m.type != MappingType::MouseLook || !modeAllows(m)) continue;
        auto t = lookToggled_.find(i);
        const bool toggled = t != lookToggled_.end() && t->second;
        if ((m.key == 0 && mouseLocked_) || (m.key != 0 && toggled)) return i;
    }
    return -1;
}

bool MappingEngine::holdLookActive() const {
    for (const auto& kv : lookToggled_) {
        if (!kv.second || kv.first >= static_cast<int>(profile_.mappings.size())) continue;
        const Mapping& m = profile_.mappings[static_cast<size_t>(kv.first)];
        if (m.type == MappingType::MouseLook && m.hold) return true;
    }
    return false;
}

const Mapping& MappingEngine::mappingOf(int owner) const {
    const int i = owner >= kSecondFinger ? owner - kSecondFinger : owner;
    return profile_.mappings[static_cast<size_t>(i)];
}

int MappingEngine::slotOf(int owner) const {
    auto it = slotOwner_.find(owner);
    return it == slotOwner_.end() ? -1 : it->second;
}

int MappingEngine::acquireSlot(int owner) {
    const int existing = slotOf(owner);
    if (existing >= 0) return existing;
    for (int s = 0; s < maxTouches_; ++s) {
        bool used = false;
        for (const auto& kv : slotOwner_)
            if (kv.second == s) used = true;
        if (!used) {
            slotOwner_[owner] = s;
            return s;
        }
    }
    const int idx = owner >= kSecondFinger ? owner - kSecondFinger : owner;
    if (idx == suspended_) return -1;  // waits silently for the action that borrowed its finger
    const Mapping& m = mappingOf(owner);

    // One finger: an action borrows it from a background control.
    if (maxTouches_ == 1 && suspended_ < 0 && priority(m.type) > 0) {
        for (auto it = slotOwner_.begin(); it != slotOwner_.end(); ++it) {
            const int holder = it->first;
            if (holder >= kSecondFinger || priority(mappingOf(holder).type) > 0) continue;
            const int s = it->second;
            auto fp = fingerPos_.find(holder);
            emitTouch(TouchPhase::Up, s, fp != fingerPos_.end() ? fp->second : mappingOf(holder).point);
            fingerPos_.erase(holder);
            slotOwner_.erase(it);
            suspended_ = holder;
            slotOwner_[owner] = s;
            return s;
        }
    }
    if (maxTouches_ == 1 && priority(m.type) == 0)
        warn("Bluetooth chỉ có 1 điểm chạm: \"" + labelOf(m) + "\" chờ khi điều khiển khác đang giữ ngón");
    else
        warn("Không đủ điểm chạm: backend hiện tại chỉ hỗ trợ " + std::to_string(maxTouches_) +
             " ngón, bỏ qua \"" + labelOf(m) + "\"");
    return -1;
}

void MappingEngine::releaseSlot(int owner) {
    slotOwner_.erase(owner);
    fingerPos_.erase(owner);
}

void MappingEngine::finishAction(int owner) {
    releaseSlot(owner);
    resumeSuspended();
}

void MappingEngine::resumeSuspended() {
    if (suspended_ < 0 || static_cast<int>(slotOwner_.size()) >= maxTouches_) return;
    const int i = suspended_;
    suspended_ = -1;
    if (i >= static_cast<int>(profile_.mappings.size())) return;
    switch (profile_.mappings[static_cast<size_t>(i)].type) {
        case MappingType::Joystick: handleJoystick(i); break;  // presses again if keys are still held
        case MappingType::MoveToCursor:
            if (held_.count(i)) pressHeld(i);
            break;
        default: break;  // the camera takes the finger again on the next mouse move
    }
}

void MappingEngine::emitTouch(TouchPhase ph, int slot, NormPoint p) {
    p.x = std::clamp(p.x, 0.f, 1.f);
    p.y = std::clamp(p.y, 0.f, 1.f);
    if (sink_) sink_(TouchCmd{ph, slot, p});
}

void MappingEngine::warn(const std::string& w) {
    if (warnings_.size() >= 32) return;
    if (std::find(warnings_.begin(), warnings_.end(), w) != warnings_.end()) return;
    warnings_.push_back(w);
}

std::vector<std::string> MappingEngine::takeWarnings() {
    std::vector<std::string> out;
    out.swap(warnings_);
    return out;
}

NormPoint MappingEngine::offsetPoint(NormPoint c, float dxH, float dyH) const {
    return NormPoint{std::clamp(c.x + dxH / aspect_, 0.f, 1.f), std::clamp(c.y + dyH, 0.f, 1.f)};
}

NormPoint MappingEngine::aimedPoint(const Mapping& m) const {
    const float dx = (cursor_.x - m.origin.x) * aspect_;  // picture heights
    const float dy = cursor_.y - m.origin.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (m.radius <= 0.f || len < 1e-4f) return m.point;
    float reach = m.radius;
    if (m.type == MappingType::SkillCast) reach *= std::min(1.f, len / kAimRange);  // range follows distance
    else if (len < kMoveDeadZone) return m.point;
    return offsetPoint(m.point, dx / len * reach, dy / len * reach);
}

void MappingEngine::pressHeld(int i) {
    const Mapping& m = profile_.mappings[static_cast<size_t>(i)];
    const int s = acquireSlot(i);
    if (s < 0) return;
    emitTouch(TouchPhase::Down, s, m.point);
    fingerPos_[i] = m.point;
    if (m.type == MappingType::SkillCast || m.type == MappingType::MoveToCursor) aimHeld(i);
}

void MappingEngine::aimHeld(int i) {
    const int s = slotOf(i);
    if (s < 0) return;
    const NormPoint t = aimedPoint(profile_.mappings[static_cast<size_t>(i)]);
    const NormPoint cur = fingerPos_[i];
    if (std::fabs(t.x - cur.x) < 1e-5f && std::fabs(t.y - cur.y) < 1e-5f) return;
    emitTouch(TouchPhase::Move, s, t);
    fingerPos_[i] = t;
}

void MappingEngine::moveFreeLook(float dxH, float dyH) {
    const int i = freeLook_;
    const int s = i >= 0 ? slotOf(i) : -1;
    if (s < 0) return;
    const Mapping& m = profile_.mappings[static_cast<size_t>(i)];
    NormPoint pos = offsetPoint(fingerPos_[i], dxH, dyH);
    const float ddx = (pos.x - m.point.x) * aspect_, ddy = pos.y - m.point.y;
    const float len = std::sqrt(ddx * ddx + ddy * ddy);
    if (m.radius > 0.f && len > m.radius) {  // stay on the look button's drag area
        const float k = m.radius / len;
        pos = offsetPoint(m.point, ddx * k, ddy * k);
    }
    emitTouch(TouchPhase::Move, s, pos);
    fingerPos_[i] = pos;
}

void MappingEngine::startPinch(int i, bool spread, int64_t nowUs) {
    const Mapping& m = profile_.mappings[static_cast<size_t>(i)];
    const int second = i + kSecondFinger;
    if (slotOf(i) >= 0 || slotOf(second) >= 0) return;  // a pinch is running
    if (maxTouches_ < 2) {
        warn("Zoom cần 2 ngón cùng lúc nhưng backend hiện tại chỉ có " + std::to_string(maxTouches_) +
             " điểm chạm (Bluetooth). Dùng WebDriverAgent hoặc nút zoom trong game.");
        return;
    }
    const int a = acquireSlot(i);
    if (a < 0) return;
    const int b = acquireSlot(second);
    if (b < 0) {
        releaseSlot(i);
        return;
    }
    const float r = m.radius > 0.f ? m.radius : 0.10f;
    const float from = spread ? r * 0.3f : r, to = spread ? r : r * 0.3f;
    const NormPoint a0 = offsetPoint(m.point, -from, 0.f), b0 = offsetPoint(m.point, from, 0.f);
    emitTouch(TouchPhase::Down, a, a0);
    emitTouch(TouchPhase::Down, b, b0);
    fingerPos_[i] = a0;
    fingerPos_[second] = b0;
    for (int k = 1; k <= kPinchSteps; ++k) {
        const float d = from + (to - from) * static_cast<float>(k) / static_cast<float>(kPinchSteps);
        const int64_t at = nowUs + kPinchUs * k / kPinchSteps;
        scheduled_.push_back({at, i, TouchCmd{TouchPhase::Move, a, offsetPoint(m.point, -d, 0.f)}});
        scheduled_.push_back({at, second, TouchCmd{TouchPhase::Move, b, offsetPoint(m.point, d, 0.f)}});
    }
    const int64_t end = nowUs + kPinchUs + kSwipeStepUs;
    scheduled_.push_back({end, i, TouchCmd{TouchPhase::Up, a, offsetPoint(m.point, -to, 0.f)}});
    scheduled_.push_back({end, second, TouchCmd{TouchPhase::Up, b, offsetPoint(m.point, to, 0.f)}});
}

void MappingEngine::startMacro(int i, int64_t nowUs) {
    const Mapping& m = profile_.mappings[static_cast<size_t>(i)];
    if (m.steps.empty()) return;
    const int s = acquireSlot(i);
    if (s < 0) return;
    int64_t t = nowUs;
    for (size_t k = 0; k < m.steps.size(); ++k) {
        const MacroStep& st = m.steps[k];
        const bool last = k + 1 == m.steps.size();
        if (k == 0) {
            emitTouch(TouchPhase::Down, s, st.p);
            fingerPos_[i] = st.p;
        } else {
            scheduled_.push_back({t, i, TouchCmd{TouchPhase::Down, s, st.p}, false});
        }
        t += std::max<int64_t>(16'000, static_cast<int64_t>(st.holdMs) * 1000);
        scheduled_.push_back({t, i, TouchCmd{TouchPhase::Up, s, st.p}, last});
        t += std::max<int64_t>(0, static_cast<int64_t>(st.delayMs) * 1000);
    }
}

bool MappingEngine::onKey(InputCode code, bool down, int64_t nowUs) {
    if (!enabled_ || code == 0) return false;
    const bool autoRepeat = down && pressed_.count(code) != 0;
    if (down) pressed_.insert(code);
    else pressed_.erase(code);

    // Which mappings see this event: on press, those allowed in the current
    // mode (shooting / cursor); repeat and release go to the same ones, so a
    // key is never released by a different mapping than the one it pressed.
    std::vector<int> owners;
    if (down && !autoRepeat) {
        for (int i = 0; i < static_cast<int>(profile_.mappings.size()); ++i)
            if (modeAllows(profile_.mappings[static_cast<size_t>(i)])) owners.push_back(i);
        downOwners_[code] = owners;
    } else {
        auto it = downOwners_.find(code);
        if (it == downOwners_.end()) return false;  // pressed before the profile / mode was set
        owners = it->second;
        if (!down) downOwners_.erase(it);
    }

    bool consumed = false;
    for (const int i : owners) {
        if (i >= static_cast<int>(profile_.mappings.size())) continue;
        const Mapping& m = profile_.mappings[static_cast<size_t>(i)];
        const bool mine = m.key == code || m.key2 == code || (m.type == MappingType::Joystick &&
                          (code == m.up || code == m.down || code == m.left || code == m.right));
        if (mine && down && !autoRepeat && m.exitShooting && mouseLocked_) unlockRequested_ = true;
        switch (m.type) {
            case MappingType::Tap:
                if (m.key != code) break;
                consumed = true;
                if (autoRepeat) break;
                if (down) {
                    const int s = acquireSlot(i);
                    if (s >= 0) {
                        emitTouch(TouchPhase::Down, s, m.point);
                        fingerPos_[i] = m.point;
                    }
                } else if (slotOf(i) >= 0) {
                    emitTouch(TouchPhase::Up, slotOf(i), m.point);
                    finishAction(i);
                }
                break;

            case MappingType::RepeatTap:
                if (m.key != code) break;
                consumed = true;
                if (autoRepeat) break;
                if (down) repeating_[i] = nowUs;
                else repeating_.erase(i);  // a pending synthetic Up still releases the slot
                break;

            case MappingType::Swipe: {
                if (m.key != code) break;
                consumed = true;
                if (!down || autoRepeat || slotOf(i) >= 0) break;
                const int s = acquireSlot(i);
                if (s < 0) break;
                emitTouch(TouchPhase::Down, s, m.point);
                fingerPos_[i] = m.point;
                const int64_t dur = std::max<int64_t>(16'000, static_cast<int64_t>(m.durationMs) * 1000);
                const int steps = static_cast<int>(std::max<int64_t>(1, dur / kSwipeStepUs));
                for (int k = 1; k <= steps; ++k) {
                    const float t = static_cast<float>(k) / static_cast<float>(steps);
                    NormPoint p{m.point.x + (m.point2.x - m.point.x) * t, m.point.y + (m.point2.y - m.point.y) * t};
                    scheduled_.push_back({nowUs + dur * k / steps, i, TouchCmd{TouchPhase::Move, s, p}});
                }
                scheduled_.push_back({nowUs + dur + kSwipeStepUs, i, TouchCmd{TouchPhase::Up, s, m.point2}});
                break;
            }

            case MappingType::Joystick:
                if (code != m.up && code != m.down && code != m.left && code != m.right) break;
                consumed = true;
                if (!autoRepeat) handleJoystick(i);
                break;

            case MappingType::MouseLook:
                if (m.key == 0 || m.key != code) break;
                consumed = true;
                if (autoRepeat) break;
                if (m.hold) {  // e.g. hold right mouse to turn the camera
                    lookToggled_[i] = down;
                    if (!down) {
                        if (slotOf(i) >= 0) {
                            emitTouch(TouchPhase::Up, slotOf(i), fingerPos_[i]);
                            releaseSlot(i);
                        }
                        if (suspended_ == i) suspended_ = -1;
                    }
                    break;
                }
                if (!down) break;
                lookToggled_[i] = !lookToggled_[i];
                if (!lookToggled_[i]) {
                    if (slotOf(i) >= 0) {
                        emitTouch(TouchPhase::Up, slotOf(i), fingerPos_[i]);
                        releaseSlot(i);
                    }
                    if (suspended_ == i) suspended_ = -1;
                }
                break;

            case MappingType::FreeLook:
            case MappingType::SkillCast:
            case MappingType::MoveToCursor:
                if (m.key != code) break;
                consumed = true;
                if (autoRepeat) break;
                if (down) {
                    held_.insert(i);
                    if (m.type == MappingType::FreeLook) freeLook_ = i;
                    pressHeld(i);
                } else {
                    held_.erase(i);
                    if (freeLook_ == i) freeLook_ = -1;
                    if (suspended_ == i) suspended_ = -1;
                    if (slotOf(i) >= 0) {
                        if (m.type == MappingType::SkillCast) aimHeld(i);  // cast where the cursor is now
                        emitTouch(TouchPhase::Up, slotOf(i), fingerPos_[i]);
                        if (m.type == MappingType::MoveToCursor) releaseSlot(i);
                        else finishAction(i);
                    }
                }
                break;

            case MappingType::Zoom:
                if (code != m.key && code != m.key2) break;
                consumed = true;
                if (down && !autoRepeat) startPinch(i, code == m.key, nowUs);
                break;

            case MappingType::Macro:
                if (m.key != code) break;
                consumed = true;
                if (down && !autoRepeat && slotOf(i) < 0) startMacro(i, nowUs);
                break;
        }
    }
    if (down && !autoRepeat && !consumed) downOwners_.erase(code);  // its release is not ours either
    return consumed;
}

void MappingEngine::handleJoystick(int i) {
    const Mapping& m = profile_.mappings[static_cast<size_t>(i)];
    const float dx = static_cast<float>(isPressed(m.right)) - static_cast<float>(isPressed(m.left));
    const float dy = static_cast<float>(isPressed(m.down)) - static_cast<float>(isPressed(m.up));
    if (dx == 0.f && dy == 0.f) {
        if (slotOf(i) >= 0) {
            emitTouch(TouchPhase::Up, slotOf(i), fingerPos_[i]);
            releaseSlot(i);
        }
        if (suspended_ == i) suspended_ = -1;
        return;
    }
    const float len = std::sqrt(dx * dx + dy * dy);
    const NormPoint target = offsetPoint(m.point, dx / len * m.radius, dy / len * m.radius);
    int s = slotOf(i);
    if (s < 0) {
        s = acquireSlot(i);
        if (s < 0) return;
        emitTouch(TouchPhase::Down, s, m.point);
    }
    emitTouch(TouchPhase::Move, s, target);
    fingerPos_[i] = target;
}

bool MappingEngine::onMouseRelative(int dx, int dy, int64_t /*nowUs*/) {
    if (!enabled_ || (dx == 0 && dy == 0)) return false;
    if (freeLook_ >= 0) {  // holding free look: the mouse looks around instead of aiming
        const Mapping& fl = profile_.mappings[static_cast<size_t>(freeLook_)];
        const float gx = kLookBaseGain * (fl.sensitivity > 0.f ? fl.sensitivity : 1.f);
        const float gy = kLookBaseGain * (fl.sensitivityY > 0.f ? fl.sensitivityY : 1.f) * (fl.invertY ? -1.f : 1.f);
        moveFreeLook(static_cast<float>(dx) * gx, static_cast<float>(dy) * gy);
        return true;
    }
    const int idx = activeLook();
    if (idx < 0) return false;
    const Mapping& m = profile_.mappings[static_cast<size_t>(idx)];
    const float gx = kLookBaseGain * (m.sensitivity > 0.f ? m.sensitivity : 1.f);
    const float gy = kLookBaseGain * (m.sensitivityY > 0.f ? m.sensitivityY : 1.f) * (m.invertY ? -1.f : 1.f);
    moveLook(idx, static_cast<float>(dx) * gx, static_cast<float>(dy) * gy);
    return true;
}

void MappingEngine::moveLook(int idx, float dxH, float dyH) {
    const Mapping& m = profile_.mappings[static_cast<size_t>(idx)];
    int s = slotOf(idx);
    if (s < 0) {
        s = acquireSlot(idx);
        if (s < 0) return;
        emitTouch(TouchPhase::Down, s, m.point);
        fingerPos_[idx] = m.point;
    }
    NormPoint pos = offsetPoint(fingerPos_[idx], dxH, dyH);
    const float ddx = (pos.x - m.point.x) * aspect_;
    const float ddy = pos.y - m.point.y;
    const bool atEdge = pos.x <= kEdgeMargin || pos.x >= 1.f - kEdgeMargin || pos.y <= kEdgeMargin ||
                        pos.y >= 1.f - kEdgeMargin;
    if (std::sqrt(ddx * ddx + ddy * ddy) > m.radius || atEdge) {
        // Lift and put the finger back on the anchor: the game sees a new drag,
        // so turning never runs out of room.
        emitTouch(TouchPhase::Up, s, fingerPos_[idx]);
        emitTouch(TouchPhase::Down, s, m.point);
        pos = offsetPoint(m.point, dxH, dyH);
    }
    emitTouch(TouchPhase::Move, s, pos);
    fingerPos_[idx] = pos;
}

bool MappingEngine::onPointer(NormPoint p) {
    const NormPoint prev = cursor_;
    const bool had = haveCursor_;
    cursor_ = p;
    haveCursor_ = true;
    if (!enabled_) return false;
    bool used = false;
    for (int i : held_) {
        const MappingType t = profile_.mappings[static_cast<size_t>(i)].type;
        if (t == MappingType::SkillCast || t == MappingType::MoveToCursor) {
            aimHeld(i);
            used = true;
        }
    }
    if (!had || mouseLocked_) return used;
    const float dxH = (p.x - prev.x) * aspect_, dyH = p.y - prev.y;
    if (freeLook_ >= 0) {
        const Mapping& fl = profile_.mappings[static_cast<size_t>(freeLook_)];
        moveFreeLook(dxH * (fl.sensitivity > 0.f ? fl.sensitivity : 1.f),
                     dyH * (fl.sensitivityY > 0.f ? fl.sensitivityY : 1.f) * (fl.invertY ? -1.f : 1.f));
        return true;
    }
    if (holdLookActive()) {  // cursor not captured: turn by the cursor's own movement
        const int idx = activeLook();
        if (idx >= 0) {
            const Mapping& m = profile_.mappings[static_cast<size_t>(idx)];
            moveLook(idx, dxH * (m.sensitivity > 0.f ? m.sensitivity : 1.f),
                     dyH * (m.sensitivityY > 0.f ? m.sensitivityY : 1.f) * (m.invertY ? -1.f : 1.f));
        }
        return true;
    }
    return used;
}

void MappingEngine::tick(int64_t nowUs) {
    if (!scheduled_.empty()) {
        std::stable_sort(scheduled_.begin(), scheduled_.end(),
                         [](const Scheduled& a, const Scheduled& b) { return a.atUs < b.atUs; });
        size_t done = 0;
        std::vector<int> finished;
        while (done < scheduled_.size() && scheduled_[done].atUs <= nowUs) {
            const Scheduled e = scheduled_[done];
            emitTouch(e.cmd.phase, e.cmd.slot, e.cmd.p);
            if (e.cmd.phase == TouchPhase::Up && e.releases) finished.push_back(e.owner);
            else fingerPos_[e.owner] = e.cmd.p;
            ++done;
        }
        scheduled_.erase(scheduled_.begin(), scheduled_.begin() + static_cast<std::ptrdiff_t>(done));
        for (int owner : finished) finishAction(owner);
    }

    for (auto& kv : repeating_) {
        const int i = kv.first;
        if (nowUs < kv.second || slotOf(i) >= 0) continue;
        const Mapping& m = profile_.mappings[static_cast<size_t>(i)];
        const int s = acquireSlot(i);
        if (s < 0) continue;
        emitTouch(TouchPhase::Down, s, m.point);
        fingerPos_[i] = m.point;
        scheduled_.push_back({nowUs + kTapHoldUs, i, TouchCmd{TouchPhase::Up, s, m.point}});
        kv.second = nowUs + std::max<int64_t>(40'000, static_cast<int64_t>(m.intervalMs) * 1000);
    }
}

void MappingEngine::releaseAll() {
    for (const auto& kv : slotOwner_) {
        auto it = fingerPos_.find(kv.first);
        const NormPoint p = it != fingerPos_.end() ? it->second : mappingOf(kv.first).point;
        emitTouch(TouchPhase::Up, kv.second, p);
    }
    slotOwner_.clear();
    fingerPos_.clear();
    scheduled_.clear();
    repeating_.clear();
    pressed_.clear();
    downOwners_.clear();
    held_.clear();
    for (auto& kv : lookToggled_)
        if (kv.first < static_cast<int>(profile_.mappings.size()) && profile_.mappings[static_cast<size_t>(kv.first)].hold)
            kv.second = false;
    freeLook_ = -1;
    suspended_ = -1;
}

}  // namespace pcm::mapping
