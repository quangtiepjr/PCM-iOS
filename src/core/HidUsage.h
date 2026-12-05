// Canonical key identities. easyMirror uses USB HID Keyboard/Keypad page (0x07)
// usages as the single key vocabulary: PC keys are translated to it once, key
// maps store it, and HID backends send it unchanged to the iPhone.
// Mouse buttons and wheel steps are encoded above 0x1000 so a key map can bind
// them like keys.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace pcm::hid {

using InputCode = uint16_t;

constexpr InputCode kMouseLeft = 0x1001;
constexpr InputCode kMouseRight = 0x1002;
constexpr InputCode kMouseMiddle = 0x1003;
constexpr InputCode kMouseX1 = 0x1004;
constexpr InputCode kMouseX2 = 0x1005;
constexpr InputCode kWheelUp = 0x1010;
constexpr InputCode kWheelDown = 0x1011;

// Keyboard usages used directly in code.
constexpr uint8_t kKeyA = 0x04;
constexpr uint8_t kKeyH = 0x0B;
constexpr uint8_t kKeyV = 0x19;
constexpr uint8_t kKeyEnter = 0x28;
constexpr uint8_t kKeyEscape = 0x29;
constexpr uint8_t kKeyBackspace = 0x2A;
constexpr uint8_t kKeyTab = 0x2B;
constexpr uint8_t kKeySpace = 0x2C;
constexpr uint8_t kKeyRight = 0x4F;
constexpr uint8_t kKeyLeft = 0x50;
constexpr uint8_t kKeyDown = 0x51;
constexpr uint8_t kKeyUp = 0x52;
constexpr uint8_t kLeftCtrl = 0xE0;
constexpr uint8_t kLeftShift = 0xE1;
constexpr uint8_t kLeftAlt = 0xE2;
constexpr uint8_t kLeftGui = 0xE3;  // Command on iOS
constexpr uint8_t kRightCtrl = 0xE4;
constexpr uint8_t kRightShift = 0xE5;
constexpr uint8_t kRightAlt = 0xE6;
constexpr uint8_t kRightGui = 0xE7;

// Consumer page (0x0C) usages that iOS honours from HID accessories.
constexpr uint16_t kConsumerVolumeUp = 0x00E9;
constexpr uint16_t kConsumerVolumeDown = 0x00EA;
constexpr uint16_t kConsumerPlayPause = 0x00CD;
constexpr uint16_t kConsumerAcHome = 0x0223;

inline bool isModifier(uint8_t usage) { return usage >= 0xE0 && usage <= 0xE7; }
inline uint8_t modifierBit(uint8_t usage) {
    return isModifier(usage) ? static_cast<uint8_t>(1u << (usage - 0xE0)) : uint8_t{0};
}
inline bool isMouseCode(InputCode c) { return c >= 0x1000; }

// Windows virtual-key + scan code (as delivered by WM_KEYDOWN / Qt's
// nativeVirtualKey()/nativeScanCode(); bit 8 of scanCode = extended key).
// Returns 0 when the key has no HID equivalent.
uint8_t fromWindowsVk(uint32_t vk, uint32_t scanCode);

// Stable names for key-map files ("W", "Space", "LeftShift", "Mouse1"...).
std::string name(InputCode code);
InputCode fromName(std::string_view name);  // 0 if unknown (case-insensitive)
// Short UTF-8 label for on-screen key hints ("LMB", "Shift", "Space", "↑").
std::string shortName(InputCode code);

}  // namespace pcm::hid
