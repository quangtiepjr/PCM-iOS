// Process-wide Windows settings for a real-time viewer.
#pragma once

namespace pcm::sys {

// Opts easyMirror out of Windows power throttling (EcoQoS) and timer-resolution
// throttling, so receiving, decoding and presenting keep their pace when the
// window is behind Chrome or another app (Windows 11 throttles background
// processes, especially on laptops running on battery).
void disableBackgroundThrottling();

}  // namespace pcm::sys
