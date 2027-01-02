#pragma once
// The size of a HUD part in HUD Edit. The game's letters are squares of 2 x size screen pixels, so only at 50, 100, 150,
// 200 and 250 % is every square equally wide: the wheel (5 % a notch) stays at those until it is turned on, and a pulled
// corner rests on them.
#include <algorithm>
#include <cmath>

namespace HudScale {
constexpr int Notches = 3;   // arrived at an even size, this many more the same way leave it
constexpr int Reach = 12;    // how far from a corner it can still be taken, in pixels

struct Hold { int left = 0, way = 0; };   // empty = the wheel starts anew: the first notch always moves

inline float Wheel(float scale, int direction, float most, Hold& hold)
{
    const int now = (int)std::lround(scale * 100), way = direction > 0 ? 1 : -1;
    if (hold.left > 0 && hold.way == way) { hold.left--; return now / 100.0f; }
    int next = now + 5 * way;
    const int stop = way > 0 ? (now / 50 + 1) * 50 : (now + 49) / 50 * 50 - 50;   // the next even size that way
    if ((next - stop) * way > 0) next = stop;
    next = std::clamp(next, 50, (int)std::lround(most * 100));
    hold = {next % 50 ? 0 : Notches - 1, way};
    return next / 100.0f;
}

struct Box { int x = 0, y = 0, w = 0, h = 0; };

// Corners: 0 top left, 1 top right, 2 bottom left, 3 bottom right; -1 = none there. Inside a small part only its very
// corners count, so its middle still picks it up.
inline int CornerAt(const Box& b, int mx, int my)
{
    const int inX = std::min(Reach, b.w / 4), inY = std::min(Reach, b.h / 4);
    const auto near1 = [](int d, int in) { return d <= in && d >= -Reach; };   // d: from the edge into the part
    const bool l = near1(mx - b.x, inX), r = near1(b.x + b.w - mx, inX), t = near1(my - b.y, inY), d = near1(b.y + b.h - my, inY);
    return (l || r) && (t || d) ? (r ? 1 : 0) + (d ? 2 : 0) : -1;
}

// The size when corner `c` of the part (box `b`, size `scale` when taken at gx, gy) is pulled to mx, my.
inline float Pull(const Box& b, int c, int gx, int gy, int mx, int my, float scale, float most)
{
    const double w = std::max(1, b.w), h = std::max(1, b.h);
    const double dx = (c & 1 ? 1 : -1) * (mx - gx), dy = (c & 2 ? 1 : -1) * (my - gy);
    int pct = (int)std::lround(scale * (1 + (dx * w + dy * h) / (w * w + h * h)) * 100);
    const int even = (int)std::lround(pct / 50.0) * 50;
    if (std::abs(pct - even) <= 3) pct = even;
    return std::clamp(pct, 50, (int)std::lround(most * 100)) / 100.0f;
}

// The part at its new size: the corner opposite the pulled one stays where it is.
inline Box Resized(const Box& b, int c, int w, int h)
{
    return {c & 1 ? b.x : b.x + b.w - w, c & 2 ? b.y : b.y + b.h - h, w, h};
}
}  // namespace HudScale
