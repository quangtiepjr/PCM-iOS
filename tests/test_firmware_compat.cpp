// Cross-checks the PC side (src/core) against the firmware's own copies so the
// two can never drift apart silently.
#include "TestFramework.h"

#include <cstring>

#include "../firmware/hid-bridge/include/BridgeProtocol.h"
#include "../firmware/hid-bridge/include/HidReportMaps.h"
#include "core/HidBridgeProtocol.h"
#include "core/HidDescriptor.h"

TEST(firmware_report_map_matches_pc) {
    CHECK_EQ(sizeof(kMapComposite), sizeof(pcm::hid::kReportMap));
    CHECK(std::memcmp(kMapComposite, pcm::hid::kReportMap, sizeof(kMapComposite)) == 0);
    CHECK(sizeof(kMapKeyboardOnly) < sizeof(kMapComposite));
}

TEST(firmware_decoder_accepts_pc_frames) {
    std::vector<uint8_t> stream;
    auto add = [&](const std::vector<uint8_t>& f) { stream.insert(stream.end(), f.begin(), f.end()); };
    stream.push_back(0xA5);  // stray sync byte
    add(pcm::bridge::mouseFrame(0x01, 1234, -5, 1, 0));
    add(pcm::bridge::keyboardFrame(0x02, {0x04, 0x05, 0, 0, 0, 0}));
    auto bad = pcm::bridge::consumerFrame(0x223);
    bad.back() ^= 0x55;
    add(bad);
    add(pcm::bridge::releaseAllFrame());
    add(pcm::bridge::pingFrame(0xDEADBEEF));
    add(pcm::bridge::setModeFrame(pcm::bridge::Mode::KeyboardOnly));

    bridge::Decoder d;
    std::vector<uint8_t> cmds;
    std::vector<std::vector<uint8_t>> payloads;
    for (uint8_t b : stream)
        if (d.push(b)) {
            cmds.push_back(d.cmd());
            payloads.emplace_back(d.payload(), d.payload() + d.len());
        }
    CHECK_EQ(cmds.size(), 5u);
    CHECK_EQ(d.crcErrors, 1u);
    CHECK_EQ(cmds[0], bridge::Mouse);
    CHECK_EQ(static_cast<int16_t>(payloads[0][1] | (payloads[0][2] << 8)), 1234);
    CHECK_EQ(static_cast<int16_t>(payloads[0][3] | (payloads[0][4] << 8)), -5);
    CHECK_EQ(cmds[1], bridge::Keyboard);
    CHECK_EQ(payloads[1][0], 0x02);
    CHECK_EQ(cmds[2], bridge::ReleaseAll);
    CHECK_EQ(payloads[2].size(), 0u);
    CHECK_EQ(cmds[3], bridge::Ping);
    CHECK_EQ(payloads[3][3], 0xDE);
    CHECK_EQ(cmds[4], bridge::SetMode);
    CHECK_EQ(payloads[4][0], bridge::KeyboardOnly);
}

TEST(pc_decoder_accepts_firmware_pong) {
    const uint8_t pong[10] = {0xEF, 0xBE, 0xAD, 0xDE, 1, 0, 1, 0, 12, 0};
    uint8_t buf[32];
    const size_t n = bridge::encode(buf, bridge::Pong, pong, sizeof(pong));
    pcm::bridge::FrameDecoder d;
    d.feed(buf, n);
    pcm::bridge::Frame f;
    CHECK(d.next(f));
    CHECK(f.cmd == pcm::bridge::Cmd::Pong);
    CHECK_EQ(f.payload.size(), 10u);
    CHECK_EQ(f.payload[8], 12);
}
