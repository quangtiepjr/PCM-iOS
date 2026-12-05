// Serial protocol between easyMirror and the BLE HID bridge firmware
// (firmware/hid-bridge). The bridge enumerates on the PC as a USB CDC serial
// port and presents itself to the iPhone as a Bluetooth LE HID accessory.
//
// Frame: A5 5A | cmd | len | payload[len] | crc8(cmd,len,payload)   (poly 0x07)
// Multi-byte fields are little-endian (matches HID reports).
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace pcm::bridge {

constexpr uint8_t kSync0 = 0xA5;
constexpr uint8_t kSync1 = 0x5A;
constexpr uint32_t kBaudRate = 921600;  // ignored by native USB CDC, used by UART bridges

enum class Cmd : uint8_t {
    Mouse = 0x01,       // u8 buttons, i16 dx, i16 dy, i8 wheel, i8 pan
    Keyboard = 0x02,    // u8 modifiers, u8 keys[6]
    Consumer = 0x03,    // u16 usage (0 = release)
    ReleaseAll = 0x04,  // —
    Ping = 0x05,        // u32 token
    SetMode = 0x06,     // u8 mode (see Mode)
    Pong = 0x85,        // u32 token, u8 bleConnected, u8 mode, u8 fwMajor, u8 fwMinor, u16 connInterval (1.25 ms units)
    Status = 0x86,      // u8 bleConnected, u8 mode
    Log = 0x87,         // UTF-8 text
};

// iOS drops Shift from text input when the same accessory also exposes a
// pointer (Apple forums thread 835175). KeyboardOnly mode lets the user switch
// the bridge to a pure keyboard identity for long text entry.
enum class Mode : uint8_t { Composite = 0, KeyboardOnly = 1, MouseOnly = 2 };

uint8_t crc8(const uint8_t* data, size_t len);

std::vector<uint8_t> encodeFrame(Cmd cmd, const uint8_t* payload, uint8_t len);
std::vector<uint8_t> mouseFrame(uint8_t buttons, int16_t dx, int16_t dy, int8_t wheel = 0, int8_t pan = 0);
std::vector<uint8_t> keyboardFrame(uint8_t modifiers, const std::array<uint8_t, 6>& keys);
std::vector<uint8_t> consumerFrame(uint16_t usage);
std::vector<uint8_t> releaseAllFrame();
std::vector<uint8_t> pingFrame(uint32_t token);
std::vector<uint8_t> setModeFrame(Mode mode);

struct Frame {
    Cmd cmd = Cmd::Status;
    std::vector<uint8_t> payload;
};

// Re-synchronising decoder for frames coming back from the bridge.
class FrameDecoder {
public:
    void feed(const uint8_t* data, size_t len);
    bool next(Frame& out);
    uint32_t crcErrors() const { return crcErrors_; }

private:
    std::vector<uint8_t> buf_;
    uint32_t crcErrors_ = 0;
};

}  // namespace pcm::bridge
