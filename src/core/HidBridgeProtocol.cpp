#include "HidBridgeProtocol.h"

namespace pcm::bridge {

uint8_t crc8(const uint8_t* data, size_t len) {
    uint8_t crc = 0;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) crc = (crc & 0x80) ? static_cast<uint8_t>((crc << 1) ^ 0x07) : static_cast<uint8_t>(crc << 1);
    }
    return crc;
}

std::vector<uint8_t> encodeFrame(Cmd cmd, const uint8_t* payload, uint8_t len) {
    std::vector<uint8_t> f;
    f.reserve(5u + len);
    f.push_back(kSync0);
    f.push_back(kSync1);
    f.push_back(static_cast<uint8_t>(cmd));
    f.push_back(len);
    for (uint8_t i = 0; i < len; ++i) f.push_back(payload[i]);
    f.push_back(crc8(f.data() + 2, 2u + len));
    return f;
}

std::vector<uint8_t> mouseFrame(uint8_t buttons, int16_t dx, int16_t dy, int8_t wheel, int8_t pan) {
    const uint16_t ux = static_cast<uint16_t>(dx);
    const uint16_t uy = static_cast<uint16_t>(dy);
    const uint8_t p[7] = {buttons,
                          static_cast<uint8_t>(ux & 0xFF), static_cast<uint8_t>(ux >> 8),
                          static_cast<uint8_t>(uy & 0xFF), static_cast<uint8_t>(uy >> 8),
                          static_cast<uint8_t>(wheel), static_cast<uint8_t>(pan)};
    return encodeFrame(Cmd::Mouse, p, sizeof(p));
}

std::vector<uint8_t> keyboardFrame(uint8_t modifiers, const std::array<uint8_t, 6>& keys) {
    uint8_t p[7] = {modifiers, 0, 0, 0, 0, 0, 0};
    for (int i = 0; i < 6; ++i) p[1 + i] = keys[static_cast<size_t>(i)];
    return encodeFrame(Cmd::Keyboard, p, sizeof(p));
}

std::vector<uint8_t> consumerFrame(uint16_t usage) {
    const uint8_t p[2] = {static_cast<uint8_t>(usage & 0xFF), static_cast<uint8_t>(usage >> 8)};
    return encodeFrame(Cmd::Consumer, p, sizeof(p));
}

std::vector<uint8_t> releaseAllFrame() { return encodeFrame(Cmd::ReleaseAll, nullptr, 0); }

std::vector<uint8_t> pingFrame(uint32_t token) {
    const uint8_t p[4] = {static_cast<uint8_t>(token), static_cast<uint8_t>(token >> 8),
                          static_cast<uint8_t>(token >> 16), static_cast<uint8_t>(token >> 24)};
    return encodeFrame(Cmd::Ping, p, sizeof(p));
}

std::vector<uint8_t> setModeFrame(Mode mode) {
    const uint8_t p[1] = {static_cast<uint8_t>(mode)};
    return encodeFrame(Cmd::SetMode, p, sizeof(p));
}

void FrameDecoder::feed(const uint8_t* data, size_t len) { buf_.insert(buf_.end(), data, data + len); }

bool FrameDecoder::next(Frame& out) {
    for (;;) {
        // Find sync.
        size_t i = 0;
        while (i + 1 < buf_.size() && !(buf_[i] == kSync0 && buf_[i + 1] == kSync1)) ++i;
        if (i > 0) buf_.erase(buf_.begin(), buf_.begin() + static_cast<std::ptrdiff_t>(i));
        if (buf_.size() < 5) return false;
        const uint8_t len = buf_[3];
        const size_t total = 5u + len;
        if (buf_.size() < total) return false;
        const uint8_t crc = crc8(buf_.data() + 2, 2u + len);
        if (crc != buf_[total - 1]) {
            ++crcErrors_;
            buf_.erase(buf_.begin());  // skip this sync byte and rescan
            continue;
        }
        out.cmd = static_cast<Cmd>(buf_[2]);
        out.payload.assign(buf_.begin() + 4, buf_.begin() + 4 + len);
        buf_.erase(buf_.begin(), buf_.begin() + static_cast<std::ptrdiff_t>(total));
        return true;
    }
}

}  // namespace pcm::bridge
