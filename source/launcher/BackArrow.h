// "<" with round ends, for the button from Settings back to Home. No Windows here (tests/launcher_back_arrow.cpp).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace BackArrow
{
// How much of each pixel it covers, 0..255, size x size. Drawn on a 24 x 24 field.
inline std::vector<uint8_t> Mask(int size)
{
    if (size <= 0) return {};
    std::vector<uint8_t> out(size_t(size) * size);
    const double unit = 24.0 / size, half = std::max(1.15, unit * 0.75);   // never thinner than 1.5 pixels
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
        {
            const double px = (x + 0.5) * unit, py = std::abs((y + 0.5) * unit - 12.0);   // both arms are one, mirrored
            const double ax = 8.2, bx = 14.6, by = 6.4;                                   // the tip (ax, 0), the end (bx, by)
            const double t = std::clamp(((px - ax) * (bx - ax) + py * by) / ((bx - ax) * (bx - ax) + by * by), 0.0, 1.0);
            const double away = std::hypot(px - ax - t * (bx - ax), py - t * by);
            out[size_t(y) * size + x] = static_cast<uint8_t>(std::lround(255 * std::clamp((half - away) / unit + 0.5, 0.0, 1.0)));
        }
    return out;
}
}
