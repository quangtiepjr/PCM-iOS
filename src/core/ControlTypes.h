// Types shared by the input router, key-mapping engine and control backends.
#pragma once

#include <cstdint>
#include <string>

namespace pcm::control {

// Normalised position in the *displayed* (upright, rotated) video: 0..1.
struct NormPoint {
    float x = 0.5f;
    float y = 0.5f;
};

enum class TouchPhase : uint8_t { Down, Move, Up };

struct TouchCmd {
    TouchPhase phase = TouchPhase::Down;
    int slot = 0;          // finger index, 0..maxTouches-1
    NormPoint p;
};

// What a backend can physically do on a non-jailbroken iPhone.
struct Capabilities {
    int maxTouches = 0;          // 0 = view only, 1 = single pointer, >1 = multi-touch
    bool keyboard = false;       // HID keyboard reports
    bool textPaste = false;      // arbitrary Unicode text (via companion pasteboard)
    bool scroll = false;         // wheel / scroll gesture
    bool hover = false;          // pointer visible & movable without touching
    bool relativeOnly = false;   // pointer driven by relative deltas (HID mouse)
    int typicalLatencyMs = 0;    // rough input-to-effect figure for the UI
};

enum class SystemAction : uint8_t {
    Home,
    AppSwitcher,
    ControlCenter,
    NotificationCenter,
    Spotlight,
    VolumeUp,
    VolumeDown,
    PlayPause,
    Back,          // left-edge swipe
};

enum class BackendState : uint8_t { Disabled, Connecting, Ready, Error };

inline const char* toString(BackendState s) {
    switch (s) {
        case BackendState::Disabled: return "Disabled";
        case BackendState::Connecting: return "Connecting";
        case BackendState::Ready: return "Ready";
        case BackendState::Error: return "Error";
    }
    return "?";
}

}  // namespace pcm::control
