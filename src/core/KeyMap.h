// Key-mapping profile model (serialised to JSON by ui/KeyMapStore).
#pragma once

#include <string>
#include <vector>

#include "ControlTypes.h"
#include "HidUsage.h"

namespace pcm::mapping {

using hid::InputCode;
using control::NormPoint;

enum class MappingType {
    Tap,          // key held  -> finger held at `point`
    RepeatTap,    // key held  -> taps at `point` every `intervalMs`
    Swipe,        // key press -> drag from `point` to `point2` over `durationMs`
    Joystick,     // up/down/left/right keys -> drag around `point` within `radius`
    MouseLook,    // relative mouse -> drag around `point` (camera), re-centres at `radius`
};

struct Mapping {
    MappingType type = MappingType::Tap;
    std::string label;
    InputCode key = 0;                         // trigger for Tap/RepeatTap/Swipe; toggle for MouseLook
    NormPoint point;                           // tap point / joystick centre / look anchor / swipe start
    NormPoint point2;                          // swipe end
    InputCode up = 0, down = 0, left = 0, right = 0;  // joystick keys
    float radius = 0.10f;                      // fraction of video height
    float sensitivity = 1.0f;                  // MouseLook gain
    int durationMs = 120;                      // Swipe duration
    int intervalMs = 80;                       // RepeatTap interval
};

struct Profile {
    std::string name = "Default";
    std::string appHint;        // free text, e.g. the game's name
    bool landscape = true;      // orientation the points were authored in
    std::vector<Mapping> mappings;
};

inline const char* toString(MappingType t) {
    switch (t) {
        case MappingType::Tap: return "tap";
        case MappingType::RepeatTap: return "repeat";
        case MappingType::Swipe: return "swipe";
        case MappingType::Joystick: return "joystick";
        case MappingType::MouseLook: return "mouselook";
    }
    return "tap";
}

inline MappingType mappingTypeFromString(const std::string& s) {
    if (s == "repeat") return MappingType::RepeatTap;
    if (s == "swipe") return MappingType::Swipe;
    if (s == "joystick") return MappingType::Joystick;
    if (s == "mouselook") return MappingType::MouseLook;
    return MappingType::Tap;
}

}  // namespace pcm::mapping
