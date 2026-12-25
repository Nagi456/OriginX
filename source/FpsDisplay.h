#pragma once
#include "FeatureData.h"
#include <cmath>
#include <cstdint>
// With Frame Generation on, the FPS HUD shows the game's own FPS plus what FG could add on this PC (addedFps, worked out by
// the DLL and fixed while the game runs: FrameGenPacing.h AddedFps; author 2026-12-24). A menu does not change it.
// "Real FPS" (moderators only) shows what is really there: the pictures shown while FG fills up to the display, else the
// game's own count.
namespace MyClientFpsDisplay {
inline long Shown(float gameFps, float addedFps, uint32_t realFps, bool fgEnabled, uint32_t state, bool real) {
    const bool running = fgEnabled && state == MyClientFeatures::FrameGenRunning;
    if (real) return running && realFps > 0 ? static_cast<long>(realFps) : std::lround(gameFps);
    const bool counts = running || (fgEnabled && state == MyClientFeatures::FrameGenPaused);
    return std::lround(gameFps + (counts && addedFps > 0 ? addedFps : 0.f));
}
}
