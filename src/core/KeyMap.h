// Key-mapping profile model (serialised to JSON by ui/KeyMapStore).
// The control types follow what Android emulators such as BlueStacks offer,
// so profiles feel familiar: tap spot, repeated tap, D-pad, aim/pan/shoot,
// free look, swipe, MOBA skill casting and move-to-cursor, zoom, macro.
#pragma once

#include <string>
#include <vector>

#include "ControlTypes.h"
#include "HidUsage.h"

namespace pcm::mapping {

using hid::InputCode;
using control::NormPoint;

// The numeric order is used by the editor's type list: append only.
enum class MappingType {
    Tap,           // key held  -> finger held at `point`
    RepeatTap,     // key held  -> taps at `point` every `intervalMs`
    Swipe,         // key press -> drag from `point` to `point2` over `durationMs`
    Joystick,      // up/down/left/right keys -> drag around `point` within `radius` (D-pad)
    MouseLook,     // relative mouse -> drag around `point` (camera / aim), re-centres at `radius`
    FreeLook,      // key held  -> finger on `point` dragged by the mouse (look around), lifted on release
    SkillCast,     // key held  -> finger on the skill button aimed toward the cursor; release casts (MOBA)
    MoveToCursor,  // key held  -> joystick at `point` pushed toward the cursor (MOBA right-click move)
    Zoom,          // `key` / `key2` (e.g. wheel up / down) -> two-finger pinch out / in around `point`
    Macro,         // key press -> taps `steps` one after another
};

struct MacroStep {
    NormPoint p;
    int holdMs = 40;   // finger-down time
    int delayMs = 80;  // pause before the next step
};

struct Mapping {
    MappingType type = MappingType::Tap;
    std::string label;
    InputCode key = 0;                         // trigger; toggle for MouseLook; zoom-in for Zoom
    InputCode key2 = 0;                        // Zoom: zoom-out key
    NormPoint point;                           // tap point / joystick centre / look anchor / swipe start
    NormPoint point2;                          // swipe end
    NormPoint origin{0.5f, 0.5f};              // SkillCast / MoveToCursor: your character on screen
    InputCode up = 0, down = 0, left = 0, right = 0;  // joystick keys
    float radius = 0.10f;                      // fraction of video height
    float sensitivity = 1.0f;                  // MouseLook / FreeLook gain
    int durationMs = 120;                      // Swipe duration
    int intervalMs = 80;                       // RepeatTap interval
    std::vector<MacroStep> steps;              // Macro
};

struct Profile {
    std::string name = "Default";
    std::string appHint;        // free text, e.g. the game's name
    bool landscape = true;      // orientation the points were authored in
    InputCode lockKey = 0;      // toggles mouse lock = shooting mode (BlueStacks uses F1)
    std::vector<Mapping> mappings;
};

// With a single finger (Bluetooth pointer) an action briefly takes the finger
// from a background control (movement, camera), which resumes afterwards.
inline int priority(MappingType t) {
    switch (t) {
        case MappingType::Joystick:
        case MappingType::MouseLook:
        case MappingType::MoveToCursor: return 0;
        default: return 1;
    }
}

inline const char* toString(MappingType t) {
    switch (t) {
        case MappingType::Tap: return "tap";
        case MappingType::RepeatTap: return "repeat";
        case MappingType::Swipe: return "swipe";
        case MappingType::Joystick: return "joystick";
        case MappingType::MouseLook: return "mouselook";
        case MappingType::FreeLook: return "freelook";
        case MappingType::SkillCast: return "skill";
        case MappingType::MoveToCursor: return "moveto";
        case MappingType::Zoom: return "zoom";
        case MappingType::Macro: return "macro";
    }
    return "tap";
}

inline MappingType mappingTypeFromString(const std::string& s) {
    if (s == "repeat") return MappingType::RepeatTap;
    if (s == "swipe") return MappingType::Swipe;
    if (s == "joystick" || s == "dpad") return MappingType::Joystick;
    if (s == "mouselook" || s == "aim") return MappingType::MouseLook;
    if (s == "freelook") return MappingType::FreeLook;
    if (s == "skill") return MappingType::SkillCast;
    if (s == "moveto") return MappingType::MoveToCursor;
    if (s == "zoom") return MappingType::Zoom;
    if (s == "macro") return MappingType::Macro;
    return MappingType::Tap;
}

}  // namespace pcm::mapping
