#pragma once
// The G menu's motion (2026-12-20 author request, after a GIF preview: an opening like Flarial's and smooth
// scrolling, with OriginX's own timings). Pure maths, unit-tested on the host (tests/menu_motion.cpp).
#include <cmath>

namespace MenuMotion {

constexpr float kOpenMs = 260;                              // the panel: fade in, grow from 94 %, rise into place
constexpr float kOpenRise = 16;                             // design units the panel rises
constexpr float kTileDelayMs = 90, kTileRowMs = 40, kTileColMs = 14, kTileMs = 220, kTileRise = 10;
constexpr float kGlideMs = 55;                              // scroll smoothing time constant (settles in ~0.2 s)
constexpr unsigned char kDimAlpha = 64;                     // the game behind the open menu: 25 % darker

inline float EaseOut(float t)
{
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    return 1 - (1 - t) * (1 - t) * (1 - t);
}
inline float OpenT(float ms) { return EaseOut(ms / kOpenMs); }
inline float OpenScale(float e) { return 0.94f + 0.06f * e; }
// A tile at (row, col) of the visible list: 0..1 of its own fade-and-rise.
inline float TileT(float ms, int row, int col)
{
    return EaseOut((ms - (kTileDelayMs + row * kTileRowMs + col * kTileColMs)) / kTileMs);
}
// When the last tile of a rows x cols list has arrived.
inline float OpenDoneMs(int rows, int cols)
{
    return kTileDelayMs + (rows - 1) * kTileRowMs + (cols - 1) * kTileColMs + kTileMs;
}
// One frame of the scroll glide toward `target` (rows); lands exactly once it is within 0.002 of it.
inline float Glide(float shown, float target, float dtMs)
{
    const float v = shown + (target - shown) * (1 - std::exp(-dtMs / kGlideMs));
    return std::fabs(target - v) < 0.002f ? target : v;
}
// How much of a row at height y shows: 0 at the list's top/bottom edge, 1 once a band inside it.
inline float EdgeFade(float y, float top, float bottom, float topBand, float bottomBand)
{
    if (y <= top || y >= bottom) return 0;
    float f = 1;
    if (y < top + topBand) f = (y - top) / topBand;
    if (y > bottom - bottomBand) f = std::fmin(f, (bottom - y) / bottomBand);
    return f;
}

}   // namespace MenuMotion
