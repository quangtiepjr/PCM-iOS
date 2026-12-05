// Runtime for key-mapping profiles: converts key / mouse events into touch
// commands. Backend-agnostic: it never assumes more simultaneous touches than
// the active backend reports (BLE HID pointer = 1, WebDriverAgent = several).
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "KeyMap.h"

namespace pcm::mapping {

class MappingEngine {
public:
    using Sink = std::function<void(const control::TouchCmd&)>;

    void setSink(Sink s) { sink_ = std::move(s); }
    void setProfile(const Profile& p);
    const Profile& profile() const { return profile_; }
    void setMaxTouches(int n);
    void setAspect(float widthOverHeight) { aspect_ = widthOverHeight > 0.f ? widthOverHeight : 1.f; }
    void setMouseLocked(bool locked);
    void setEnabled(bool on);
    bool enabled() const { return enabled_; }

    // Returns true when the event was consumed by a mapping.
    bool onKey(InputCode code, bool down, int64_t nowUs);
    bool onMouseRelative(int dx, int dy, int64_t nowUs);
    // Drives swipes and repeat taps. Call every few ms while enabled.
    void tick(int64_t nowUs);
    void releaseAll();

    int activeTouches() const { return static_cast<int>(slotOwner_.size()); }
    bool hasPendingWork() const { return !scheduled_.empty() || !repeating_.empty(); }
    std::vector<std::string> takeWarnings();

private:
    struct Scheduled {
        int64_t atUs;
        int owner;
        control::TouchCmd cmd;
    };

    int acquireSlot(int owner);
    void releaseSlot(int owner);
    int slotOf(int owner) const;
    void emitTouch(control::TouchPhase ph, int slot, NormPoint p);
    void warn(const std::string& w);

    void handleJoystick(int idx);
    NormPoint offsetPoint(NormPoint c, float dxH, float dyH) const;
    bool isPressed(InputCode c) const { return c != 0 && pressed_.count(c) != 0; }

    Profile profile_;
    Sink sink_;
    int maxTouches_ = 1;
    float aspect_ = 16.f / 9.f;
    bool mouseLocked_ = false;
    bool enabled_ = true;

    std::set<InputCode> pressed_;
    std::map<int, int> slotOwner_;           // owner (mapping index) -> slot
    std::vector<Scheduled> scheduled_;
    std::map<int, int64_t> repeating_;      // mapping index -> next tap time
    std::map<int, NormPoint> fingerPos_;    // mapping index -> current finger position
    std::map<int, bool> lookToggled_;
    std::vector<std::string> warnings_;
};

}  // namespace pcm::mapping
