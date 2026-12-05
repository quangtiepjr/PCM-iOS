// pcm_probe — command-line PCM protocol client (no Qt, no FFmpeg).
//
//   pcm_probe <host> <port> [seconds] [dump.h264]
//
// Connects like easyMirror does, prints Hello/VideoConfig, measures frame rate,
// bitrate and clock-sync RTT, validates every access unit (Annex-B parse,
// keyframe flag vs. actual IDR) and optionally dumps the elementary stream so
// it can be checked with `ffprobe dump.h264`. Used in CI against
// tools/fake_device.py and handy for debugging the companion over iproxy.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

#include "core/AnnexB.h"
#include "core/ClockSync.h"
#include "core/PcmProtocol.h"
#include "core/Time.h"
#include "transport/Transport.h"

using namespace pcm;

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: %s <host> <port> [seconds=5] [dump.h264]\n", argv[0]);
        return 2;
    }
    const std::string host = argv[1];
    const auto port = static_cast<uint16_t>(std::atoi(argv[2]));
    const int seconds = argc > 3 ? std::atoi(argv[3]) : 5;
    std::ofstream dump;
    if (argc > 4) dump.open(argv[4], std::ios::binary);

    auto t = makeTcpTransport(host, port);
    std::string err;
    if (!t->open(&err)) {
        std::fprintf(stderr, "connect failed: %s\n", err.c_str());
        return 1;
    }
    proto::StreamParser parser;
    sync::ClockSync clock;
    std::vector<uint8_t> buf(256 * 1024);
    proto::Codec codec = proto::Codec::H264;
    uint64_t frames = 0, keyframes = 0, bytes = 0, badFrames = 0, flagMismatch = 0;
    bool configured = false, sawVideoConfig = false;
    const int64_t start = nowUs();
    int64_t lastPing = 0;
    int pongs = 0;

    auto send = [&](proto::MsgType type, const std::vector<uint8_t>& p) {
        const auto m = proto::encodeMessage(type, 0, static_cast<uint64_t>(nowUs()), p);
        return t->writeAll(m.data(), m.size());
    };

    while (nowUs() - start < static_cast<int64_t>(seconds) * 1'000'000) {
        const int n = t->read(buf.data(), buf.size(), 20);
        if (n < 0) {
            std::printf("connection closed by device\n");
            break;
        }
        if (n > 0) {
            bytes += static_cast<uint64_t>(n);
            parser.feed(buf.data(), static_cast<size_t>(n));
        }
        proto::Message m;
        for (;;) {
            const auto st = parser.next(m);
            if (st == proto::StreamParser::Status::NeedMore) break;
            if (st == proto::StreamParser::Status::Error) {
                std::fprintf(stderr, "PROTOCOL ERROR: %s\n", parser.error().c_str());
                return 1;
            }
            switch (m.header.type) {
                case proto::MsgType::Hello: {
                    proto::Hello h;
                    if (!proto::decodeHello(m.payload, h)) {
                        std::fprintf(stderr, "bad Hello\n");
                        return 1;
                    }
                    std::printf("Hello: \"%s\" iOS %s, %ux%u px, %ux%u pt, max %u fps, codecs 0x%x, caps 0x%x, companion %s\n",
                                h.deviceName.c_str(), h.osVersion.c_str(), h.screenWidth, h.screenHeight, h.pointWidth,
                                h.pointHeight, h.maxFps, h.codecMask, h.capabilities, h.appVersion.c_str());
                    proto::StreamConfig cfg;
                    cfg.fps = 60;
                    send(proto::MsgType::Config, proto::encodeConfig(cfg));
                    configured = true;
                    break;
                }
                case proto::MsgType::VideoConfig: {
                    proto::VideoConfig vc;
                    if (!proto::decodeVideoConfig(m.payload, vc)) {
                        std::fprintf(stderr, "bad VideoConfig\n");
                        return 1;
                    }
                    codec = vc.codec;
                    sawVideoConfig = true;
                    std::printf("VideoConfig: %s %ux%u rotation %d, parameter sets %zu bytes (valid: %s)\n",
                                proto::toString(vc.codec), vc.width, vc.height, static_cast<int>(vc.rotation),
                                vc.parameterSets.size(),
                                video::containsParameterSets(vc.parameterSets.data(), vc.parameterSets.size(), vc.codec)
                                    ? "yes"
                                    : "no");
                    break;
                }
                case proto::MsgType::VideoFrame: {
                    ++frames;
                    const bool flagged = proto::isKeyframe(m.header.flags);
                    const bool actual = video::containsKeyframe(m.payload.data(), m.payload.size(), codec);
                    if (video::splitNalUnits(m.payload.data(), m.payload.size(), codec).empty()) ++badFrames;
                    if (flagged != actual) ++flagMismatch;
                    keyframes += flagged;
                    if (dump) dump.write(reinterpret_cast<const char*>(m.payload.data()),
                                         static_cast<std::streamsize>(m.payload.size()));
                    break;
                }
                case proto::MsgType::Pong: {
                    proto::Pong p;
                    if (proto::decodePong(m.payload, p)) {
                        clock.addSample(static_cast<int64_t>(p.hostSendUs), static_cast<int64_t>(p.deviceRecvUs),
                                        static_cast<int64_t>(p.deviceSendUs), nowUs());
                        ++pongs;
                    }
                    break;
                }
                case proto::MsgType::Bye: std::printf("Bye\n"); break;
                default: break;
            }
        }
        if (configured && nowUs() - lastPing > 500'000) {
            lastPing = nowUs();
            send(proto::MsgType::Ping, proto::encodePing(static_cast<uint64_t>(nowUs())));
        }
    }
    const double secs = static_cast<double>(nowUs() - start) / 1e6;
    std::printf("\n%llu frames (%llu keyframes) in %.1f s = %.1f fps, %.2f Mb/s\n",
                static_cast<unsigned long long>(frames), static_cast<unsigned long long>(keyframes), secs,
                static_cast<double>(frames) / secs, static_cast<double>(bytes) * 8 / secs / 1e6);
    std::printf("clock sync: %d pongs, best RTT %.3f ms, offset %lld us\n", pongs,
                static_cast<double>(clock.bestRttUs()) / 1000.0, static_cast<long long>(clock.offsetUs()));
    std::printf("unparseable frames: %llu, keyframe flag mismatches: %llu\n",
                static_cast<unsigned long long>(badFrames), static_cast<unsigned long long>(flagMismatch));
    const bool ok = sawVideoConfig && frames > 0 && badFrames == 0 && flagMismatch == 0 && pongs > 0;
    std::printf("%s\n", ok ? "PROBE OK" : "PROBE FAILED");
    return ok ? 0 : 1;
}
