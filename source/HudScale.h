#pragma once
// The size of a HUD part under HUD Edit's wheel: 5 % a notch. The game's letters are squares of 2 x size screen pixels, so
// only at 50, 100, 150, 200 and 250 % is every square equally wide; the wheel stays at those until it is turned on.
#include <algorithm>
#include <cmath>

namespace HudScale {
constexpr int Notches = 3;   // this many more in one direction leave an even size

struct Hold { int notches = 0; };   // at an even size: turned on so far, below 0 = smaller

inline float Wheel(float scale, int direction, float most, Hold& hold)
{
    const int now = (int)std::lround(scale * 100), way = direction > 0 ? 1 : -1;
    if (now % 50 == 0) {
        hold.notches = hold.notches * way > 0 ? hold.notches + way : way;
        if (hold.notches * way < Notches) return now / 100.0f;
    }
    hold.notches = 0;
    int next = now + 5 * way;
    const int stop = way > 0 ? (now / 50 + 1) * 50 : (now + 49) / 50 * 50 - 50;   // the next even size that way
    if ((next - stop) * way > 0) next = stop;
    return std::clamp(next, 50, (int)std::lround(most * 100)) / 100.0f;
}
}  // namespace HudScale
