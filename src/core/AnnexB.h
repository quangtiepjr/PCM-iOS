// Annex-B elementary stream helpers (H.264 / HEVC).
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "PcmProtocol.h"

namespace pcm::video {

struct NalUnit {
    size_t offset = 0;  // offset of the NAL header byte (after the start code)
    size_t size = 0;    // bytes up to the next start code
    uint8_t type = 0;   // codec-specific nal_unit_type
};

std::vector<NalUnit> splitNalUnits(const uint8_t* data, size_t size, proto::Codec codec);

// IDR for H.264; IDR/CRA/BLA (IRAP, types 16..21) for HEVC.
bool containsKeyframe(const uint8_t* data, size_t size, proto::Codec codec);
// SPS+PPS for H.264; VPS+SPS+PPS for HEVC.
bool containsParameterSets(const uint8_t* data, size_t size, proto::Codec codec);

}  // namespace pcm::video
