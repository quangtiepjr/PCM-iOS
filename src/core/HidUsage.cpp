#include "HidUsage.h"

#include <cctype>

namespace pcm::hid {
namespace {

struct NamedCode {
    InputCode code;
    const char* name;
};

// Order matters only for name(): the first entry for a code wins.
constexpr NamedCode kNames[] = {
    {0x04, "A"}, {0x05, "B"}, {0x06, "C"}, {0x07, "D"}, {0x08, "E"}, {0x09, "F"}, {0x0A, "G"},
    {0x0B, "H"}, {0x0C, "I"}, {0x0D, "J"}, {0x0E, "K"}, {0x0F, "L"}, {0x10, "M"}, {0x11, "N"},
    {0x12, "O"}, {0x13, "P"}, {0x14, "Q"}, {0x15, "R"}, {0x16, "S"}, {0x17, "T"}, {0x18, "U"},
    {0x19, "V"}, {0x1A, "W"}, {0x1B, "X"}, {0x1C, "Y"}, {0x1D, "Z"},
    {0x1E, "1"}, {0x1F, "2"}, {0x20, "3"}, {0x21, "4"}, {0x22, "5"}, {0x23, "6"}, {0x24, "7"},
    {0x25, "8"}, {0x26, "9"}, {0x27, "0"},
    {0x28, "Enter"}, {0x29, "Escape"}, {0x2A, "Backspace"}, {0x2B, "Tab"}, {0x2C, "Space"},
    {0x2D, "Minus"}, {0x2E, "Equal"}, {0x2F, "LeftBracket"}, {0x30, "RightBracket"},
    {0x31, "Backslash"}, {0x33, "Semicolon"}, {0x34, "Quote"}, {0x35, "Grave"},
    {0x36, "Comma"}, {0x37, "Period"}, {0x38, "Slash"}, {0x39, "CapsLock"},
    {0x3A, "F1"}, {0x3B, "F2"}, {0x3C, "F3"}, {0x3D, "F4"}, {0x3E, "F5"}, {0x3F, "F6"},
    {0x40, "F7"}, {0x41, "F8"}, {0x42, "F9"}, {0x43, "F10"}, {0x44, "F11"}, {0x45, "F12"},
    {0x46, "PrintScreen"}, {0x47, "ScrollLock"}, {0x48, "Pause"}, {0x49, "Insert"},
    {0x4A, "Home"}, {0x4B, "PageUp"}, {0x4C, "Delete"}, {0x4D, "End"}, {0x4E, "PageDown"},
    {0x4F, "Right"}, {0x50, "Left"}, {0x51, "Down"}, {0x52, "Up"},
    {0x53, "NumLock"}, {0x54, "NumDivide"}, {0x55, "NumMultiply"}, {0x56, "NumMinus"},
    {0x57, "NumPlus"}, {0x58, "NumEnter"}, {0x59, "Num1"}, {0x5A, "Num2"}, {0x5B, "Num3"},
    {0x5C, "Num4"}, {0x5D, "Num5"}, {0x5E, "Num6"}, {0x5F, "Num7"}, {0x60, "Num8"},
    {0x61, "Num9"}, {0x62, "Num0"}, {0x63, "NumPeriod"}, {0x65, "Menu"},
    {0xE0, "LeftCtrl"}, {0xE1, "LeftShift"}, {0xE2, "LeftAlt"}, {0xE3, "LeftWin"},
    {0xE4, "RightCtrl"}, {0xE5, "RightShift"}, {0xE6, "RightAlt"}, {0xE7, "RightWin"},
    {kMouseLeft, "Mouse1"}, {kMouseRight, "Mouse2"}, {kMouseMiddle, "Mouse3"},
    {kMouseX1, "Mouse4"}, {kMouseX2, "Mouse5"}, {kWheelUp, "WheelUp"}, {kWheelDown, "WheelDown"},
};

bool iequals(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    return true;
}

}  // namespace

uint8_t fromWindowsVk(uint32_t vk, uint32_t scanCode) {
    const bool extended = (scanCode & 0x100) != 0;
    const uint32_t sc = scanCode & 0xFF;

    if (vk >= 'A' && vk <= 'Z') return static_cast<uint8_t>(0x04 + (vk - 'A'));
    if (vk >= '1' && vk <= '9') return static_cast<uint8_t>(0x1E + (vk - '1'));
    if (vk == '0') return 0x27;
    if (vk >= 0x70 && vk <= 0x7B) return static_cast<uint8_t>(0x3A + (vk - 0x70));       // F1..F12
    if (vk >= 0x61 && vk <= 0x69) return static_cast<uint8_t>(0x59 + (vk - 0x61));       // Numpad1..9

    switch (vk) {
        case 0x0D: return extended ? 0x58 : 0x28;  // Enter / NumEnter
        case 0x1B: return 0x29;
        case 0x08: return 0x2A;
        case 0x09: return 0x2B;
        case 0x20: return 0x2C;
        case 0xBD: return 0x2D;  // OEM_MINUS
        case 0xBB: return 0x2E;  // OEM_PLUS (=)
        case 0xDB: return 0x2F;  // [
        case 0xDD: return 0x30;  // ]
        case 0xDC: return 0x31;  // backslash
        case 0xBA: return 0x33;  // ;
        case 0xDE: return 0x34;  // '
        case 0xC0: return 0x35;  // `
        case 0xBC: return 0x36;  // ,
        case 0xBE: return 0x37;  // .
        case 0xBF: return 0x38;  // /
        case 0x14: return 0x39;  // CapsLock
        case 0x2C: return 0x46;  // PrintScreen
        case 0x91: return 0x47;  // ScrollLock
        case 0x13: return 0x48;  // Pause
        case 0x2D: return 0x49;
        case 0x24: return 0x4A;
        case 0x21: return 0x4B;
        case 0x2E: return 0x4C;
        case 0x23: return 0x4D;
        case 0x22: return 0x4E;
        case 0x27: return 0x4F;
        case 0x25: return 0x50;
        case 0x28: return 0x51;
        case 0x26: return 0x52;
        case 0x90: return 0x53;
        case 0x6F: return 0x54;
        case 0x6A: return 0x55;
        case 0x6D: return 0x56;
        case 0x6B: return 0x57;
        case 0x60: return 0x62;
        case 0x6E: return 0x63;
        case 0x5D: return 0x65;
        case 0xA0: return kLeftShift;
        case 0xA1: return kRightShift;
        case 0xA2: return kLeftCtrl;
        case 0xA3: return kRightCtrl;
        case 0xA4: return kLeftAlt;
        case 0xA5: return kRightAlt;
        case 0x5B: return kLeftGui;
        case 0x5C: return kRightGui;
        // Generic modifiers: disambiguate with scan code / extended flag.
        case 0x10: return sc == 0x36 ? kRightShift : kLeftShift;
        case 0x11: return extended ? kRightCtrl : kLeftCtrl;
        case 0x12: return extended ? kRightAlt : kLeftAlt;
        default: return 0;
    }
}

std::string name(InputCode code) {
    for (const auto& n : kNames)
        if (n.code == code) return n.name;
    char buf[16];
    static const char* hex = "0123456789ABCDEF";
    buf[0] = '0';
    buf[1] = 'x';
    buf[2] = hex[(code >> 12) & 0xF];
    buf[3] = hex[(code >> 8) & 0xF];
    buf[4] = hex[(code >> 4) & 0xF];
    buf[5] = hex[code & 0xF];
    buf[6] = 0;
    return buf;
}

std::string shortName(InputCode code) {
    if (code == 0) return {};
    static const struct {
        InputCode code;
        const char* text;
    } kShort[] = {
        {kMouseLeft, "LMB"},       {kMouseRight, "RMB"},      {kMouseMiddle, "MMB"},
        {kMouseX1, "M4"},          {kMouseX2, "M5"},          {kWheelUp, "Wheel\xE2\x86\x91"},
        {kWheelDown, "Wheel\xE2\x86\x93"},
        {kKeyUp, "\xE2\x86\x91"},  {kKeyDown, "\xE2\x86\x93"},  {kKeyLeft, "\xE2\x86\x90"},
        {kKeyRight, "\xE2\x86\x92"},
        {kLeftShift, "Shift"},     {kRightShift, "RShift"},   {kLeftCtrl, "Ctrl"},
        {kRightCtrl, "RCtrl"},     {kLeftAlt, "Alt"},         {kRightAlt, "RAlt"},
        {kLeftGui, "Win"},         {kRightGui, "RWin"},       {kKeyEscape, "Esc"},
        {kKeyBackspace, "Bksp"},   {0x39, "Caps"},            {0x35, "`"},
        {0x2D, "-"},               {0x2E, "="},               {0x2F, "["},
        {0x30, "]"},               {0x31, "\\"},            {0x33, ";"},
        {0x34, "'"},               {0x36, ","},               {0x37, "."},
        {0x38, "/"},               {0x4B, "PgUp"},            {0x4E, "PgDn"},
        {0x4C, "Del"},             {0x49, "Ins"},
    };
    for (const auto& e : kShort)
        if (e.code == code) return e.text;
    return name(code);
}

InputCode fromName(std::string_view n) {
    for (const auto& e : kNames)
        if (iequals(e.name, n)) return e.code;
    if (n.size() > 2 && n[0] == '0' && (n[1] == 'x' || n[1] == 'X')) {
        InputCode v = 0;
        for (size_t i = 2; i < n.size(); ++i) {
            const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(n[i])));
            int d = -1;
            if (c >= '0' && c <= '9') d = c - '0';
            else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
            if (d < 0) return 0;
            v = static_cast<InputCode>((v << 4) | d);
        }
        return v;
    }
    return 0;
}

}  // namespace pcm::hid
