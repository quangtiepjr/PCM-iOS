#include "AnnexB.h"

namespace pcm::video {
namespace {

// Returns index of the first byte after a 3- or 4-byte start code at/after `from`,
// or `size` if none. `scStart` receives the start-code position.
size_t findStartCode(const uint8_t* d, size_t size, size_t from, size_t& scStart) {
    for (size_t i = from; i + 3 <= size; ++i) {
        if (d[i] == 0 && d[i + 1] == 0) {
            if (d[i + 2] == 1) {
                scStart = (i > 0 && d[i - 1] == 0) ? i - 1 : i;
                return i + 3;
            }
            if (d[i + 2] != 0) i += 2;  // cannot start a code within the next two bytes
        }
    }
    scStart = size;
    return size;
}

uint8_t nalType(uint8_t headerByte, proto::Codec codec) {
    return codec == proto::Codec::H264 ? (headerByte & 0x1F) : ((headerByte >> 1) & 0x3F);
}

}  // namespace

std::vector<NalUnit> splitNalUnits(const uint8_t* data, size_t size, proto::Codec codec) {
    std::vector<NalUnit> out;
    size_t sc = 0;
    size_t start = findStartCode(data, size, 0, sc);
    while (start < size) {
        size_t nextSc = 0;
        const size_t nextStart = findStartCode(data, size, start, nextSc);
        size_t end = nextSc;
        // Trailing zero bytes belong to the next start code / padding.
        while (end > start && data[end - 1] == 0 && nextStart < size) --end;
        if (end > start) {
            NalUnit n;
            n.offset = start;
            n.size = end - start;
            n.type = nalType(data[start], codec);
            out.push_back(n);
        }
        start = nextStart;
    }
    return out;
}

bool containsKeyframe(const uint8_t* data, size_t size, proto::Codec codec) {
    for (const auto& n : splitNalUnits(data, size, codec)) {
        if (codec == proto::Codec::H264 && n.type == 5) return true;
        if (codec == proto::Codec::HEVC && n.type >= 16 && n.type <= 21) return true;
    }
    return false;
}

bool containsParameterSets(const uint8_t* data, size_t size, proto::Codec codec) {
    bool vps = false, sps = false, pps = false;
    for (const auto& n : splitNalUnits(data, size, codec)) {
        if (codec == proto::Codec::H264) {
            sps |= n.type == 7;
            pps |= n.type == 8;
        } else {
            vps |= n.type == 32;
            sps |= n.type == 33;
            pps |= n.type == 34;
        }
    }
    return codec == proto::Codec::H264 ? (sps && pps) : (vps && sps && pps);
}

}  // namespace pcm::video
