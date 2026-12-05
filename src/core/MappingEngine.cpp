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
            if (m.type == MappingType::MouseLook && m.key == 0 && slotOf(i) >= 0) {
                emitTouch(TouchPhase::Up, slotOf(i), fingerPos_[i]);
                releaseSlot(i);
            }
        }
    }
}

void MappingEngine::setEnabled(bool on) {
    if (!on) releaseAll();
    enabled_ = on;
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
    const auto& label = profile_.mappings[static_cast<size_t>(owner)].label;
    warn("Không đủ điểm chạm: backend hiện tại chỉ hỗ trợ " + std::to_string(maxTouches_) +
         " ngón, bỏ qua \"" + (label.empty() ? std::string("mapping") : label) + "\"");
    return -1;
}

void MappingEngine::releaseSlot(int owner) {
    slotOwner_.erase(owner);
    fingerPos_.erase(owner);
}

void MappingEngine::emitTouch(TouchPhase ph, int slot, NormPoint p) {
    p.x = std::clamp(p.x, 0.f, 1.f);
    p.y = std::clamp(p.y, 0.f, 1.f);
    if (sink_) sink_(TouchCmd{ph, slot, p});
}

void MappingEngine::warn(const std::string& w) {
    if (warnings_.size() < 32) warnings_.push_back(w);
}

std::vector<std::string> MappingEngine::takeWarnings() {
    std::vector<std::string> out;
    out.swap(warnings_);
    return out;
}

NormPoint MappingEngine::offsetPoint(NormPoint c, float dxH, float dyH) const {
    return NormPoint{std::clamp(c.x + dxH / aspect_, 0.f, 1.f), std::clamp(c.y + dyH, 0.f, 1.f)};
}

bool MappingEngine::onKey(InputCode code, bool down, int64_t nowUs) {
    if (!enabled_ || code == 0) return false;
    const bool autoRepeat = down && pressed_.count(code) != 0;
    if (down) pressed_.insert(code);
    else pressed_.erase(code);

    bool consumed = false;
    for (int i = 0; i < static_cast<int>(profile_.mappings.size()); ++i) {
        const Mapping& m = profile_.mappings[static_cast<size_t>(i)];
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
                    releaseSlot(i);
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
                if (!down || autoRepeat) break;
                lookToggled_[i] = !lookToggled_[i];
                if (!lookToggled_[i] && slotOf(i) >= 0) {
                    emitTouch(TouchPhase::Up, slotOf(i), fingerPos_[i]);
                    releaseSlot(i);
                }
                break;
        }
    }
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
    int idx = -1;
    for (int i = 0; i < static_cast<int>(profile_.mappings.size()); ++i) {
        const Mapping& m = profile_.mappings[static_cast<size_t>(i)];
        if (m.type != MappingType::MouseLook) continue;
        const bool active = (m.key == 0 && mouseLocked_) || (m.key != 0 && lookToggled_[i]);
        if (active) {
            idx = i;
            break;
        }
    }
    if (idx < 0) return false;

    const Mapping& m = profile_.mappings[static_cast<size_t>(idx)];
    const float g = kLookBaseGain * (m.sensitivity > 0.f ? m.sensitivity : 1.f);
    int s = slotOf(idx);
    if (s < 0) {
        s = acquireSlot(idx);
        if (s < 0) return true;
        emitTouch(TouchPhase::Down, s, m.point);
        fingerPos_[idx] = m.point;
    }
    NormPoint pos = offsetPoint(fingerPos_[idx], static_cast<float>(dx) * g, static_cast<float>(dy) * g);
    const float ddx = (pos.x - m.point.x) * aspect_;
    const float ddy = pos.y - m.point.y;
    const bool atEdge = pos.x <= kEdgeMargin || pos.x >= 1.f - kEdgeMargin || pos.y <= kEdgeMargin ||
                        pos.y >= 1.f - kEdgeMargin;
    if (std::sqrt(ddx * ddx + ddy * ddy) > m.radius || atEdge) {
        // Lift and put the finger back on the anchor: the game sees a new drag.
        emitTouch(TouchPhase::Up, s, fingerPos_[idx]);
        emitTouch(TouchPhase::Down, s, m.point);
        pos = offsetPoint(m.point, static_cast<float>(dx) * g, static_cast<float>(dy) * g);
    }
    emitTouch(TouchPhase::Move, s, pos);
    fingerPos_[idx] = pos;
    return true;
}

void MappingEngine::tick(int64_t nowUs) {
    if (!scheduled_.empty()) {
        std::stable_sort(scheduled_.begin(), scheduled_.end(),
                         [](const Scheduled& a, const Scheduled& b) { return a.atUs < b.atUs; });
        size_t done = 0;
        while (done < scheduled_.size() && scheduled_[done].atUs <= nowUs) {
            const Scheduled& e = scheduled_[done];
            emitTouch(e.cmd.phase, e.cmd.slot, e.cmd.p);
            if (e.cmd.phase == TouchPhase::Up) releaseSlot(e.owner);
            else fingerPos_[e.owner] = e.cmd.p;
            ++done;
        }
        scheduled_.erase(scheduled_.begin(), scheduled_.begin() + static_cast<std::ptrdiff_t>(done));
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
        NormPoint p = it != fingerPos_.end() ? it->second
                                             : profile_.mappings[static_cast<size_t>(kv.first)].point;
        emitTouch(TouchPhase::Up, kv.second, p);
    }
    slotOwner_.clear();
    fingerPos_.clear();
    scheduled_.clear();
    repeating_.clear();
    pressed_.clear();
}

}  // namespace pcm::mapping
