// Turns a key-mapping profile into the key hints drawn over the video, the way
// emulators show their game controls (key caps on the buttons, a ring with
// W A S D around the joystick, a ring for the camera area).
#pragma once

#include <vector>

#include "core/KeyMap.h"
#include "render/D3D11Renderer.h"

namespace pcm {

std::vector<OverlayItem> buildOverlay(const mapping::Profile& p);

}  // namespace pcm
