// Runtime for key-mapping profiles: converts key / mouse events into touch
// commands. Backend-agnostic: it never assumes more simultaneous touches than
// the active backend reports (BLE HID pointer = 1, WebDriverAgent = several).
//
// Single finger: an action (tap, skill, swipe, macro, free look) briefly takes
// the finger from a background control (joystick, camera, move-to-cursor),
// which is pressed again when the action ends.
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
    InputCode lockKey() const { return profile_.lockKey; }
    void setMaxTouches(int n);
    void setAspect(float widthOverHeight) { aspect_ = widthOverHeight > 0.f ? widthOverHeight : 1.f; }
    void setMouseLocked(bool locked);
    void setEnabled(bool on);
    bool enabled() const { return enabled_; }

    // Returns true when the event was consumed by a mapping.
    bool onKey(InputCode code, bool down, int64_t nowUs);
    bool onMouseRelative(int dx, int dy, int64_t nowUs);
    // Cursor position over the picture (unlocked mouse). Aims skills and
    // move-to-cursor, drives free look. True when a held control used it.
    bool onPointer(NormPoint p);
    // Drives swipes, repeat taps, pinches and macros. Call every few ms while enabled.
    void tick(int64_t nowUs);
    void releaseAll();

    // A hold-to-turn camera (e.g. right mouse held) is active: the caller should
    // capture the mouse so turning is not stopped by the screen edge.
    bool holdLookActive() const;
    // A key that leaves shooting mode (bag, map) was pressed; cleared by reading.
    bool takeUnlockRequest() {
        const bool r = unlockRequested_;
        unlockRequested_ = false;
        return r;
    }

    int activeTouches() const { return static_cast<int>(slotOwner_.size()); }
    bool hasPendingWork() const { return !scheduled_.empty() || !repeating_.empty(); }
    std::vector<std::string> takeWarnings();

private:
    struct Scheduled {
        int64_t atUs;
        int owner;
        control::TouchCmd cmd;
        bool releases = true;  // an Up that frees the owner's slot (false inside macros)
    };
    static constexpr int kSecondFinger = 100000;  // owner id of a mapping's second finger (pinch)

    const Mapping& mappingOf(int owner) const;
    int acquireSlot(int owner);
    void releaseSlot(int owner);
    void finishAction(int owner);  // release + resume a suspended background control
    void resumeSuspended();
    int slotOf(int owner) const;
    void emitTouch(control::TouchPhase ph, int slot, NormPoint p);
    void warn(const std::string& w);

    void handleJoystick(int idx);
    void pressHeld(int idx);
    void aimHeld(int idx);
    NormPoint aimedPoint(const Mapping& m) const;
    void moveFreeLook(float dxH, float dyH);
    void moveLook(int idx, float dxH, float dyH);
    int activeLook() const;
    bool modeAllows(const Mapping& m) const;
    void startPinch(int idx, bool spread, int64_t nowUs);
    void startMacro(int idx, int64_t nowUs);
    NormPoint offsetPoint(NormPoint c, float dxH, float dyH) const;
    bool isPressed(InputCode c) const { return c != 0 && pressed_.count(c) != 0; }

    Profile profile_;
    Sink sink_;
    int maxTouches_ = 1;
    float aspect_ = 16.f / 9.f;
    bool mouseLocked_ = false;
    bool enabled_ = true;

    std::set<InputCode> pressed_;
    std::map<InputCode, std::vector<int>> downOwners_;  // key -> mappings that took its press
    std::map<int, int> slotOwner_;           // owner (mapping index) -> slot
    std::vector<Scheduled> scheduled_;
    std::map<int, int64_t> repeating_;      // mapping index -> next tap time
    std::map<int, NormPoint> fingerPos_;    // owner -> current finger position
    std::map<int, bool> lookToggled_;
    std::set<int> held_;                    // FreeLook / SkillCast / MoveToCursor whose key is down
    int freeLook_ = -1;                     // FreeLook mapping being held
    int suspended_ = -1;                    // background mapping that lent its finger to an action
    bool unlockRequested_ = false;
    NormPoint cursor_{0.5f, 0.5f};
    bool haveCursor_ = false;
    std::vector<std::string> warnings_;
};

}  // namespace pcm::mapping
