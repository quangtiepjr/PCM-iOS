#pragma once

#include <chrono>
#include <cstdint>

namespace pcm {

// Monotonic host clock in microseconds. Never compare with wall-clock time.
inline int64_t nowUs() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

}  // namespace pcm
