// Boot-protocol style keyboard state (modifier byte + 6 key slots) shared by
// the HID backends. iOS accepts standard 6-key rollover reports.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

#include "HidUsage.h"

namespace pcm::hid {

class KeyboardState {
public:
    // Returns true when the report changed.
    bool set(uint8_t usage, bool down) {
        if (usage == 0) return false;
        if (isModifier(usage)) {
            const uint8_t before = mods_;
            mods_ = down ? static_cast<uint8_t>(mods_ | modifierBit(usage))
                         : static_cast<uint8_t>(mods_ & ~modifierBit(usage));
            return before != mods_;
        }
        auto it = std::find(keys_.begin(), keys_.end(), usage);
        if (down) {
            if (it != keys_.end()) return false;
            auto slot = std::find(keys_.begin(), keys_.end(), uint8_t{0});
            if (slot == keys_.end()) return false;  // 7th key: ignored (no phantom state)
            *slot = usage;
            return true;
        }
        if (it == keys_.end()) return false;
        *it = 0;
        // Keep pressed keys packed at the front (some hosts expect it).
        std::stable_partition(keys_.begin(), keys_.end(), [](uint8_t k) { return k != 0; });
        return true;
    }

    void clear() {
        mods_ = 0;
        keys_.fill(0);
    }

    uint8_t modifiers() const { return mods_; }
    const std::array<uint8_t, 6>& keys() const { return keys_; }
    bool empty() const { return mods_ == 0 && keys_[0] == 0; }

private:
    uint8_t mods_ = 0;
    std::array<uint8_t, 6> keys_{};
};

}  // namespace pcm::hid
