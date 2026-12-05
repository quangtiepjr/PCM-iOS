#include "TestFramework.h"

#include "core/AnnexB.h"
#include "core/ClockSync.h"
#include "core/FrameQueue.h"
#include "core/PcmProtocol.h"

using namespace pcm;
using namespace pcm::proto;

TEST(protocol_header_roundtrip) {
    const std::vector<uint8_t> payload = {1, 2, 3, 4, 5};
    auto bytes = encodeMessage(MsgType::VideoFrame, frameFlags(true, Rotation::R270), 123456789ull, payload);
    CHECK_EQ(bytes.size(), kHeaderSize + payload.size());
    Header h;
    CHECK(decodeHeader(bytes.data(), h));
    CHECK(h.type == MsgType::VideoFrame);
    CHECK(isKeyframe(h.flags));
    CHECK(rotationOf(h.flags) == Rotation::R270);
    CHECK_EQ(h.length, 5u);
    CHECK_EQ(h.timestampUs, 123456789ull);
}

TEST(protocol_parser_handles_fragmentation) {
    std::vector<uint8_t> stream;
    for (int i = 0; i < 5; ++i) {
        std::vector<uint8_t> p(static_cast<size_t>(i * 1000 + 1), static_cast<uint8_t>(i));
        auto m = encodeMessage(MsgType::VideoFrame, 0, static_cast<uint64_t>(i), p);
        stream.insert(stream.end(), m.begin(), m.end());
    }
    StreamParser parser;
    int got = 0;
    // Feed in awkward 7-byte chunks.
    for (size_t off = 0; off < stream.size(); off += 7) {
        const size_t n = std::min<size_t>(7, stream.size() - off);
        parser.feed(stream.data() + off, n);
        Message msg;
        while (parser.next(msg) == StreamParser::Status::Message) {
            CHECK_EQ(msg.header.timestampUs, static_cast<uint64_t>(got));
            CHECK_EQ(msg.payload.size(), static_cast<size_t>(got * 1000 + 1));
            CHECK_EQ(msg.payload.front(), static_cast<uint8_t>(got));
            ++got;
        }
    }
    CHECK_EQ(got, 5);
    CHECK_EQ(parser.buffered(), 0u);
}

TEST(protocol_parser_rejects_bad_magic_and_oversize) {
    StreamParser p;
    std::vector<uint8_t> junk(kHeaderSize, 0xEE);
    p.feed(junk.data(), junk.size());
    Message m;
    CHECK(p.next(m) == StreamParser::Status::Error);

    StreamParser p2;
    Header h;
    h.type = MsgType::VideoFrame;
    h.length = kMaxPayload + 1;
    uint8_t hdr[kHeaderSize];
    encodeHeader(hdr, h);
    p2.feed(hdr, kHeaderSize);
    CHECK(p2.next(m) == StreamParser::Status::Error);
}

TEST(protocol_payload_roundtrips) {
    Hello h;
    h.screenWidth = 1179;
    h.screenHeight = 2556;
    h.pointWidth = 393;
    h.pointHeight = 852;
    h.maxFps = 60;
    h.codecMask = codecmask::kH264 | codecmask::kHEVC;
    h.capabilities = caps::kTextPaste;
    h.deviceName = "iPhone của Lan";
    h.appVersion = "1.0.0";
    h.osVersion = "26.1";
    Hello h2;
    CHECK(decodeHello(encodeHello(h), h2));
    CHECK_EQ(h2.screenHeight, 2556u);
    CHECK_EQ(h2.pointWidth, 393u);
    CHECK(h2.deviceName == h.deviceName);
    CHECK(h2.osVersion == "26.1");

    StreamConfig c;
    c.codec = Codec::HEVC;
    c.fps = 60;
    c.bitrate = 12'000'000;
    c.maxLongSide = 1920;
    StreamConfig c2;
    CHECK(decodeConfig(encodeConfig(c), c2));
    CHECK(c2.codec == Codec::HEVC);
    CHECK_EQ(c2.bitrate, 12'000'000u);
    CHECK_EQ(c2.maxLongSide, 1920);

    VideoConfig v;
    v.codec = Codec::H264;
    v.rotation = Rotation::R90;
    v.width = 1170;
    v.height = 2532;
    v.parameterSets = {0, 0, 0, 1, 0x67, 0x42, 0, 0, 0, 1, 0x68, 0xCE};
    VideoConfig v2;
    CHECK(decodeVideoConfig(encodeVideoConfig(v), v2));
    CHECK(v2.rotation == Rotation::R90);
    CHECK_EQ(v2.parameterSets.size(), v.parameterSets.size());

    Pong p{1, 2, 3};
    Pong p2;
    CHECK(decodePong(encodePong(p), p2));
    CHECK_EQ(p2.deviceSendUs, 3ull);

    std::vector<uint8_t> truncated = encodeHello(h);
    truncated.resize(10);
    CHECK(!decodeHello(truncated, h2));
}

TEST(annexb_h264_keyframe_detection) {
    // SPS, PPS, IDR slice with 4- and 3-byte start codes.
    std::vector<uint8_t> au = {0, 0, 0, 1, 0x67, 0x64, 0x00, 0x1F,  // SPS
                               0, 0, 1,    0x68, 0xEE, 0x3C,        // PPS
                               0, 0, 0, 1, 0x65, 0x88, 0x84, 0x21}; // IDR
    auto nals = video::splitNalUnits(au.data(), au.size(), Codec::H264);
    CHECK_EQ(nals.size(), 3u);
    CHECK_EQ(nals[0].type, 7);
    CHECK_EQ(nals[1].type, 8);
    CHECK_EQ(nals[2].type, 5);
    CHECK_EQ(nals[0].size, 4u);
    CHECK(video::containsKeyframe(au.data(), au.size(), Codec::H264));
    CHECK(video::containsParameterSets(au.data(), au.size(), Codec::H264));

    std::vector<uint8_t> pframe = {0, 0, 0, 1, 0x41, 0x9A, 0x02};
    CHECK(!video::containsKeyframe(pframe.data(), pframe.size(), Codec::H264));
}

TEST(annexb_hevc_keyframe_detection) {
    // VPS(32) SPS(33) PPS(34) IDR_W_RADL(19): header byte = type << 1
    std::vector<uint8_t> au = {0, 0, 0, 1, 0x40, 0x01, 0x0C,
                               0, 0, 0, 1, 0x42, 0x01, 0x01,
                               0, 0, 0, 1, 0x44, 0x01, 0xC1,
                               0, 0, 0, 1, 0x26, 0x01, 0xAF};
    CHECK(video::containsKeyframe(au.data(), au.size(), Codec::HEVC));
    CHECK(video::containsParameterSets(au.data(), au.size(), Codec::HEVC));
    std::vector<uint8_t> trail = {0, 0, 0, 1, 0x02, 0x01, 0xD0};  // TRAIL_R (1)
    CHECK(!video::containsKeyframe(trail.data(), trail.size(), Codec::HEVC));
}

namespace {
video::EncodedFrame mk(bool key, uint32_t seq) {
    video::EncodedFrame f;
    f.keyframe = key;
    f.seq = seq;
    f.data = {1};
    return f;
}
}  // namespace

TEST(frame_queue_keyframe_flushes_backlog) {
    video::FrameQueue q(4);
    CHECK(q.push(mk(true, 1)) == video::FrameQueue::PushResult::Queued);
    q.push(mk(false, 2));
    q.push(mk(false, 3));
    CHECK_EQ(q.size(), 3u);
    q.push(mk(true, 4));  // newer IDR makes the backlog useless
    CHECK_EQ(q.size(), 1u);
    video::EncodedFrame out;
    CHECK(q.pop(out, 0));
    CHECK_EQ(out.seq, 4u);
}

TEST(frame_queue_overflow_waits_for_keyframe) {
    video::FrameQueue q(2);
    q.push(mk(true, 1));
    q.push(mk(false, 2));
    CHECK(q.push(mk(false, 3)) == video::FrameQueue::PushResult::OverflowFlushed);
    CHECK(q.waitingForKeyframe());
    CHECK(q.push(mk(false, 4)) == video::FrameQueue::PushResult::DroppedWaitingKeyframe);
    CHECK(q.push(mk(true, 5)) == video::FrameQueue::PushResult::Queued);
    CHECK(!q.waitingForKeyframe());
    video::EncodedFrame out;
    CHECK(q.pop(out, 0));
    CHECK_EQ(out.seq, 5u);
    CHECK(!q.pop(out, 1));
}

TEST(clock_sync_prefers_min_rtt) {
    sync::ClockSync cs;
    const int64_t offset = 5'000'000;  // device clock is 5 s ahead
    // Symmetric fast sample: 400 us each way.
    cs.addSample(1000, 1000 + 400 + offset, 1000 + 450 + offset, 1000 + 850);
    // Asymmetric slow sample (queuing on the uplink): would bias the offset.
    cs.addSample(5000, 5000 + 9000 + offset, 5000 + 9050 + offset, 5000 + 9450);
    CHECK(cs.valid());
    CHECK_EQ(cs.bestRttUs(), 800);
    CHECK_NEAR(static_cast<double>(cs.offsetUs()), static_cast<double>(offset), 1.0);
    CHECK_EQ(cs.deviceToHost(offset + 20'000), 20'000);
}
