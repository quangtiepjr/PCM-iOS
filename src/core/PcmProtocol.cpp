#include "PcmProtocol.h"

#include "ByteIO.h"

#include <algorithm>

namespace pcm::proto {

void encodeHeader(uint8_t out[kHeaderSize], const Header& h) {
    std::vector<uint8_t> v;
    v.reserve(kHeaderSize);
    ByteWriter w(v);
    w.u32be(kMagic);
    w.u8(h.version);
    w.u8(static_cast<uint8_t>(h.type));
    w.u16be(h.flags);
    w.u32be(h.length);
    w.u64be(h.timestampUs);
    for (size_t i = 0; i < kHeaderSize; ++i) out[i] = v[i];
}

bool decodeHeader(const uint8_t in[kHeaderSize], Header& h, std::string* err) {
    ByteReader r(in, kHeaderSize);
    const uint32_t magic = r.u32be();
    if (magic != kMagic) {
        if (err) *err = "bad magic";
        return false;
    }
    h.version = r.u8();
    h.type = static_cast<MsgType>(r.u8());
    h.flags = r.u16be();
    h.length = r.u32be();
    h.timestampUs = r.u64be();
    if (h.version != kVersion) {
        if (err) *err = "unsupported protocol version " + std::to_string(h.version);
        return false;
    }
    if (h.length > kMaxPayload) {
        if (err) *err = "payload too large: " + std::to_string(h.length);
        return false;
    }
    return r.ok();
}

std::vector<uint8_t> encodeMessage(MsgType type, uint16_t flags, uint64_t timestampUs,
                                   const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> out(kHeaderSize + payload.size());
    Header h;
    h.type = type;
    h.flags = flags;
    h.length = static_cast<uint32_t>(payload.size());
    h.timestampUs = timestampUs;
    encodeHeader(out.data(), h);
    if (!payload.empty()) std::copy(payload.begin(), payload.end(), out.begin() + kHeaderSize);
    return out;
}

// --- StreamParser --------------------------------------------------------------

void StreamParser::feed(const uint8_t* data, size_t size) {
    if (failed_ || size == 0) return;
    compact();
    buf_.insert(buf_.end(), data, data + size);
}

void StreamParser::compact() {
    // Drop consumed bytes once they dominate the buffer; keeps memcpy cost bounded.
    if (pos_ > 0 && (pos_ >= buf_.size() || pos_ > 64 * 1024 || pos_ * 2 > buf_.size())) {
        buf_.erase(buf_.begin(), buf_.begin() + static_cast<std::ptrdiff_t>(pos_));
        pos_ = 0;
    }
}

StreamParser::Status StreamParser::next(Message& out) {
    if (failed_) return Status::Error;
    if (buffered() < kHeaderSize) return Status::NeedMore;
    Header h;
    if (!decodeHeader(buf_.data() + pos_, h, &error_)) {
        failed_ = true;
        return Status::Error;
    }
    if (buffered() < kHeaderSize + h.length) return Status::NeedMore;
    out.header = h;
    const auto begin = buf_.begin() + static_cast<std::ptrdiff_t>(pos_ + kHeaderSize);
    out.payload.assign(begin, begin + h.length);
    pos_ += kHeaderSize + h.length;
    return Status::Message;
}

void StreamParser::reset() {
    buf_.clear();
    pos_ = 0;
    error_.clear();
    failed_ = false;
}

// --- payloads --------------------------------------------------------------------

std::vector<uint8_t> encodeHello(const Hello& h) {
    std::vector<uint8_t> v;
    ByteWriter w(v);
    w.u16be(h.protocolVersion);
    w.u32be(h.screenWidth);
    w.u32be(h.screenHeight);
    w.u32be(h.pointWidth);
    w.u32be(h.pointHeight);
    w.u16be(h.maxFps);
    w.u16be(h.codecMask);
    w.u32be(h.capabilities);
    w.str16(h.deviceName);
    w.str16(h.appVersion);
    w.str16(h.osVersion);
    return v;
}

bool decodeHello(const std::vector<uint8_t>& p, Hello& out) {
    ByteReader r(p);
    out.protocolVersion = r.u16be();
    out.screenWidth = r.u32be();
    out.screenHeight = r.u32be();
    out.pointWidth = r.u32be();
    out.pointHeight = r.u32be();
    out.maxFps = r.u16be();
    out.codecMask = r.u16be();
    out.capabilities = r.u32be();
    out.deviceName = r.str16();
    out.appVersion = r.str16();
    out.osVersion = r.str16();
    return r.ok();
}

std::vector<uint8_t> encodeConfig(const StreamConfig& c) {
    std::vector<uint8_t> v;
    ByteWriter w(v);
    w.u8(static_cast<uint8_t>(c.codec));
    w.u8(c.flags);
    w.u16be(c.fps);
    w.u32be(c.bitrate);
    w.u16be(c.maxLongSide);
    w.u32be(c.keyframeIntervalMs);
    return v;
}

bool decodeConfig(const std::vector<uint8_t>& p, StreamConfig& out) {
    ByteReader r(p);
    const uint8_t codec = r.u8();
    out.flags = r.u8();
    out.fps = r.u16be();
    out.bitrate = r.u32be();
    out.maxLongSide = r.u16be();
    out.keyframeIntervalMs = r.u32be();
    if (codec != 1 && codec != 2) return false;
    out.codec = static_cast<Codec>(codec);
    return r.ok();
}

std::vector<uint8_t> encodeVideoConfig(const VideoConfig& c) {
    std::vector<uint8_t> v;
    ByteWriter w(v);
    w.u8(static_cast<uint8_t>(c.codec));
    w.u8(static_cast<uint8_t>(c.rotation));
    w.u16be(0);
    w.u32be(c.width);
    w.u32be(c.height);
    w.bytes(c.parameterSets.data(), c.parameterSets.size());
    return v;
}

bool decodeVideoConfig(const std::vector<uint8_t>& p, VideoConfig& out) {
    ByteReader r(p);
    const uint8_t codec = r.u8();
    const uint8_t rot = r.u8();
    (void)r.u16be();
    out.width = r.u32be();
    out.height = r.u32be();
    if (!r.ok() || (codec != 1 && codec != 2) || rot > 3) return false;
    out.codec = static_cast<Codec>(codec);
    out.rotation = static_cast<Rotation>(rot);
    out.parameterSets = r.rest();
    return true;
}

std::vector<uint8_t> encodePing(uint64_t hostSendUs) {
    std::vector<uint8_t> v;
    ByteWriter(v).u64be(hostSendUs);
    return v;
}

bool decodePing(const std::vector<uint8_t>& p, uint64_t& hostSendUs) {
    ByteReader r(p);
    hostSendUs = r.u64be();
    return r.ok();
}

std::vector<uint8_t> encodePong(const Pong& p) {
    std::vector<uint8_t> v;
    ByteWriter w(v);
    w.u64be(p.hostSendUs);
    w.u64be(p.deviceRecvUs);
    w.u64be(p.deviceSendUs);
    return v;
}

bool decodePong(const std::vector<uint8_t>& p, Pong& out) {
    ByteReader r(p);
    out.hostSendUs = r.u64be();
    out.deviceRecvUs = r.u64be();
    out.deviceSendUs = r.u64be();
    return r.ok();
}

std::vector<uint8_t> encodeStats(const DeviceStats& s) {
    std::vector<uint8_t> v;
    ByteWriter w(v);
    w.u32be(s.encodedFrames);
    w.u32be(s.droppedFrames);
    w.u32be(s.avgEncodeUs);
    w.u32be(s.queuedBytes);
    w.u32be(s.memoryKB);
    return v;
}

bool decodeStats(const std::vector<uint8_t>& p, DeviceStats& out) {
    ByteReader r(p);
    out.encodedFrames = r.u32be();
    out.droppedFrames = r.u32be();
    out.avgEncodeUs = r.u32be();
    out.queuedBytes = r.u32be();
    out.memoryKB = r.u32be();
    return r.ok();
}

const char* toString(MsgType t) {
    switch (t) {
        case MsgType::Hello: return "Hello";
        case MsgType::Config: return "Config";
        case MsgType::VideoConfig: return "VideoConfig";
        case MsgType::VideoFrame: return "VideoFrame";
        case MsgType::Ping: return "Ping";
        case MsgType::Pong: return "Pong";
        case MsgType::RequestKeyframe: return "RequestKeyframe";
        case MsgType::Stats: return "Stats";
        case MsgType::TextPaste: return "TextPaste";
        case MsgType::TextPasteAck: return "TextPasteAck";
        case MsgType::Bye: return "Bye";
    }
    return "Unknown";
}

const char* toString(Codec c) {
    switch (c) {
        case Codec::H264: return "H.264";
        case Codec::HEVC: return "HEVC";
    }
    return "?";
}

}  // namespace pcm::proto
