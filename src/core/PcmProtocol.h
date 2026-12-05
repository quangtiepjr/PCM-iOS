// PCM wire protocol v1 — framing between PCM-iOS (Windows host) and the
// PCM Companion broadcast extension on the iPhone. Transported over a TCP
// stream that usbmuxd tunnels through the USB cable (see docs/PROTOCOL.md).
//
// Every message: 20-byte header (big-endian) + payload.
//   u32 magic 'PCM1' | u8 version | u8 type | u16 flags | u32 length | u64 timestampUs
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace pcm::proto {

constexpr uint32_t kMagic = 0x50434D31;  // "PCM1"
constexpr uint8_t kVersion = 1;
constexpr size_t kHeaderSize = 20;
constexpr uint32_t kMaxPayload = 16u * 1024u * 1024u;
constexpr uint16_t kDefaultDevicePort = 41720;

enum class MsgType : uint8_t {
    Hello = 0x01,            // device -> host  (Hello)
    Config = 0x02,           // host   -> device (StreamConfig)
    VideoConfig = 0x03,      // device -> host  (VideoConfig)
    VideoFrame = 0x04,       // device -> host  (Annex-B access unit)
    Ping = 0x05,             // host   -> device (u64 hostSendUs)
    Pong = 0x06,             // device -> host  (Pong)
    RequestKeyframe = 0x07,  // host   -> device (empty)
    Stats = 0x08,            // device -> host  (DeviceStats)
    TextPaste = 0x09,        // host   -> device (UTF-8 text -> UIPasteboard)
    TextPasteAck = 0x0A,     // device -> host  (u8 ok)
    Bye = 0x0F,              // either direction
};

enum class Codec : uint8_t { H264 = 1, HEVC = 2 };

// Clockwise rotation (in 90 degree steps) the host must apply to the decoded
// picture so it appears upright. ReplayKit keeps frames in the panel's native
// portrait layout and reports orientation as an attachment.
enum class Rotation : uint8_t { R0 = 0, R90 = 1, R180 = 2, R270 = 3 };

namespace flags {
constexpr uint16_t kKeyframe = 0x0001;
constexpr uint16_t kRotationShift = 8;
constexpr uint16_t kRotationMask = 0x0300;
}  // namespace flags

namespace caps {
constexpr uint32_t kTextPaste = 1u << 0;
constexpr uint32_t kLowLatencyRateControl = 1u << 1;
constexpr uint32_t kDownscale = 1u << 2;
}  // namespace caps

namespace codecmask {
constexpr uint16_t kH264 = 1u << 0;
constexpr uint16_t kHEVC = 1u << 1;
}  // namespace codecmask

struct Header {
    uint8_t version = kVersion;
    MsgType type = MsgType::Bye;
    uint16_t flags = 0;
    uint32_t length = 0;
    uint64_t timestampUs = 0;
};

struct Message {
    Header header;
    std::vector<uint8_t> payload;
};

struct Hello {
    uint16_t protocolVersion = kVersion;
    uint32_t screenWidth = 0;   // pixels, native portrait
    uint32_t screenHeight = 0;
    uint32_t pointWidth = 0;    // UIKit points (for pointer mapping)
    uint32_t pointHeight = 0;
    uint16_t maxFps = 60;
    uint16_t codecMask = codecmask::kH264;
    uint32_t capabilities = 0;
    std::string deviceName;
    std::string appVersion;
    std::string osVersion;
};

namespace cfgflags {
constexpr uint8_t kLowLatency = 1u << 0;
constexpr uint8_t kGaming = 1u << 1;
}  // namespace cfgflags

struct StreamConfig {
    Codec codec = Codec::H264;
    uint8_t flags = cfgflags::kLowLatency;
    uint16_t fps = 60;
    uint32_t bitrate = 8'000'000;     // bits per second
    uint16_t maxLongSide = 0;         // 0 = native resolution
    uint32_t keyframeIntervalMs = 2000;
};

struct VideoConfig {
    Codec codec = Codec::H264;
    Rotation rotation = Rotation::R0;
    uint32_t width = 0;   // coded size after optional downscale
    uint32_t height = 0;
    std::vector<uint8_t> parameterSets;  // Annex-B SPS/PPS (+VPS for HEVC)
};

struct Pong {
    uint64_t hostSendUs = 0;
    uint64_t deviceRecvUs = 0;
    uint64_t deviceSendUs = 0;
};

struct DeviceStats {
    uint32_t encodedFrames = 0;
    uint32_t droppedFrames = 0;
    uint32_t avgEncodeUs = 0;
    uint32_t queuedBytes = 0;
    uint32_t memoryKB = 0;
};

// --- framing ---------------------------------------------------------------
void encodeHeader(uint8_t out[kHeaderSize], const Header& h);
bool decodeHeader(const uint8_t in[kHeaderSize], Header& h, std::string* err = nullptr);
std::vector<uint8_t> encodeMessage(MsgType type, uint16_t flags, uint64_t timestampUs,
                                   const std::vector<uint8_t>& payload);

// Incremental parser for a byte stream. Feed arbitrary chunks; pull messages.
class StreamParser {
public:
    enum class Status { Message, NeedMore, Error };

    void feed(const uint8_t* data, size_t size);
    Status next(Message& out);
    const std::string& error() const { return error_; }
    size_t buffered() const { return buf_.size() - pos_; }
    void reset();

private:
    void compact();
    std::vector<uint8_t> buf_;
    size_t pos_ = 0;
    std::string error_;
    bool failed_ = false;
};

// --- payload codecs ----------------------------------------------------------
std::vector<uint8_t> encodeHello(const Hello& h);
bool decodeHello(const std::vector<uint8_t>& p, Hello& out);

std::vector<uint8_t> encodeConfig(const StreamConfig& c);
bool decodeConfig(const std::vector<uint8_t>& p, StreamConfig& out);

std::vector<uint8_t> encodeVideoConfig(const VideoConfig& c);
bool decodeVideoConfig(const std::vector<uint8_t>& p, VideoConfig& out);

std::vector<uint8_t> encodePing(uint64_t hostSendUs);
bool decodePing(const std::vector<uint8_t>& p, uint64_t& hostSendUs);

std::vector<uint8_t> encodePong(const Pong& p);
bool decodePong(const std::vector<uint8_t>& p, Pong& out);

std::vector<uint8_t> encodeStats(const DeviceStats& s);
bool decodeStats(const std::vector<uint8_t>& p, DeviceStats& out);

inline uint16_t frameFlags(bool keyframe, Rotation r) {
    return static_cast<uint16_t>((keyframe ? flags::kKeyframe : 0) |
                                 ((static_cast<uint16_t>(r) << flags::kRotationShift) & flags::kRotationMask));
}
inline bool isKeyframe(uint16_t f) { return (f & flags::kKeyframe) != 0; }
inline Rotation rotationOf(uint16_t f) {
    return static_cast<Rotation>((f & flags::kRotationMask) >> flags::kRotationShift);
}

const char* toString(MsgType t);
const char* toString(Codec c);

}  // namespace pcm::proto
