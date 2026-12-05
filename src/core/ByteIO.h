// Bounds-checked big/little-endian helpers used by the wire protocols.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace pcm {

class ByteWriter {
public:
    explicit ByteWriter(std::vector<uint8_t>& out) : out_(out) {}

    void u8(uint8_t v) { out_.push_back(v); }
    void u16be(uint16_t v) {
        out_.push_back(static_cast<uint8_t>(v >> 8));
        out_.push_back(static_cast<uint8_t>(v));
    }
    void u32be(uint32_t v) {
        for (int s = 24; s >= 0; s -= 8) out_.push_back(static_cast<uint8_t>(v >> s));
    }
    void u64be(uint64_t v) {
        for (int s = 56; s >= 0; s -= 8) out_.push_back(static_cast<uint8_t>(v >> s));
    }
    void u16le(uint16_t v) {
        out_.push_back(static_cast<uint8_t>(v));
        out_.push_back(static_cast<uint8_t>(v >> 8));
    }
    void i16le(int16_t v) { u16le(static_cast<uint16_t>(v)); }
    void bytes(const uint8_t* p, size_t n) { out_.insert(out_.end(), p, p + n); }
    // u16 big-endian length prefix + UTF-8 bytes (truncated to 65535).
    void str16(const std::string& s) {
        const size_t n = s.size() > 0xFFFF ? 0xFFFF : s.size();
        u16be(static_cast<uint16_t>(n));
        bytes(reinterpret_cast<const uint8_t*>(s.data()), n);
    }

private:
    std::vector<uint8_t>& out_;
};

class ByteReader {
public:
    ByteReader(const uint8_t* data, size_t size) : p_(data), n_(size) {}
    explicit ByteReader(const std::vector<uint8_t>& v) : p_(v.data()), n_(v.size()) {}

    bool ok() const { return ok_; }
    size_t remaining() const { return n_ - pos_; }
    const uint8_t* cursor() const { return p_ + pos_; }

    uint8_t u8() {
        if (!need(1)) return 0;
        return p_[pos_++];
    }
    uint16_t u16be() {
        if (!need(2)) return 0;
        const uint16_t v = static_cast<uint16_t>((p_[pos_] << 8) | p_[pos_ + 1]);
        pos_ += 2;
        return v;
    }
    uint32_t u32be() {
        if (!need(4)) return 0;
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v = (v << 8) | p_[pos_ + i];
        pos_ += 4;
        return v;
    }
    uint64_t u64be() {
        if (!need(8)) return 0;
        uint64_t v = 0;
        for (int i = 0; i < 8; ++i) v = (v << 8) | p_[pos_ + i];
        pos_ += 8;
        return v;
    }
    uint16_t u16le() {
        if (!need(2)) return 0;
        const uint16_t v = static_cast<uint16_t>(p_[pos_] | (p_[pos_ + 1] << 8));
        pos_ += 2;
        return v;
    }
    int16_t i16le() { return static_cast<int16_t>(u16le()); }
    std::string str16() {
        const uint16_t len = u16be();
        if (!need(len)) return {};
        std::string s(reinterpret_cast<const char*>(p_ + pos_), len);
        pos_ += len;
        return s;
    }
    std::vector<uint8_t> rest() {
        std::vector<uint8_t> v(p_ + pos_, p_ + n_);
        pos_ = n_;
        return v;
    }

private:
    bool need(size_t k) {
        if (!ok_ || n_ - pos_ < k) {
            ok_ = false;
            return false;
        }
        return true;
    }
    const uint8_t* p_;
    size_t n_;
    size_t pos_ = 0;
    bool ok_ = true;
};

}  // namespace pcm
