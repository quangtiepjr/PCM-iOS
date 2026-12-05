// Firmware side of src/core/HidBridgeProtocol.h — keep both in sync.
// Frame: A5 5A | cmd | len | payload | crc8(cmd,len,payload), poly 0x07.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace bridge {

constexpr uint8_t kSync0 = 0xA5;
constexpr uint8_t kSync1 = 0x5A;

enum Cmd : uint8_t {
    Mouse = 0x01,
    Keyboard = 0x02,
    Consumer = 0x03,
    ReleaseAll = 0x04,
    Ping = 0x05,
    SetMode = 0x06,
    Pong = 0x85,
    Status = 0x86,
    Log = 0x87,
};

enum Mode : uint8_t { Composite = 0, KeyboardOnly = 1, MouseOnly = 2 };

inline uint8_t crc8(const uint8_t* d, size_t n) {
    uint8_t c = 0;
    for (size_t i = 0; i < n; ++i) {
        c ^= d[i];
        for (int b = 0; b < 8; ++b) c = (c & 0x80) ? static_cast<uint8_t>((c << 1) ^ 0x07) : static_cast<uint8_t>(c << 1);
    }
    return c;
}

// Byte-at-a-time decoder with resynchronisation; no heap.
class Decoder {
public:
    // Returns true when a complete, CRC-valid frame is available in cmd()/payload()/len().
    bool push(uint8_t b) {
        switch (state_) {
            case 0: state_ = b == kSync0 ? 1 : 0; return false;
            case 1: state_ = b == kSync1 ? 2 : (b == kSync0 ? 1 : 0); return false;
            case 2: buf_[0] = b; state_ = 3; return false;
            case 3:
                buf_[1] = b;
                n_ = 0;
                state_ = b == 0 ? 5 : (b <= kMaxPayload ? 4 : 0);
                return false;
            case 4:
                buf_[2 + n_++] = b;
                if (n_ == buf_[1]) state_ = 5;
                return false;
            case 5: {
                state_ = 0;
                const bool ok = crc8(buf_, 2u + buf_[1]) == b;
                if (!ok) ++crcErrors;
                return ok;
            }
        }
        state_ = 0;
        return false;
    }
    uint8_t cmd() const { return buf_[0]; }
    uint8_t len() const { return buf_[1]; }
    const uint8_t* payload() const { return buf_ + 2; }
    uint32_t crcErrors = 0;

private:
    static constexpr uint8_t kMaxPayload = 64;
    uint8_t buf_[2 + kMaxPayload] = {};
    uint8_t state_ = 0;
    uint8_t n_ = 0;
};

inline size_t encode(uint8_t* out, uint8_t cmd, const uint8_t* payload, uint8_t len) {
    out[0] = kSync0;
    out[1] = kSync1;
    out[2] = cmd;
    out[3] = len;
    for (uint8_t i = 0; i < len; ++i) out[4 + i] = payload[i];
    out[4 + len] = crc8(out + 2, 2u + len);
    return 5u + len;
}

}  // namespace bridge
