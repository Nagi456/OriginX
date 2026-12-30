// Paints one of the modules' line icons (ModuleIcons.h) as coverage, without Windows: tests can run it too.
#pragma once
#include "ModuleIcons.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace ModuleIcons
{
// Coverage (0..255) of the strokes of one tone in a size x size picture. The strokes of a tone are painted as
// one shape, so where they cross there is no darker or lighter spot.
inline std::vector<uint8_t> Raster(const Icon& icon, int size, int tone)
{
    std::vector<uint8_t> out((size_t)size * size);
    if (size < 4) return out;
    const float k = size / 24.0f, r = std::max(0.75f, k);   // 2 of the drawing's units wide, never thinner than 1.5 px
    constexpr int kSub = 4;
    std::vector<uint16_t> hit(out.size());
    for (int l = icon.firstLine; l < icon.firstLine + icon.lines; l++)
    {
        const Line& line = kLines[l];
        if (line.tone != tone) continue;
        for (int i = 0; i + 1 < line.count; i++)
        {
            const float x0 = kPoints[line.first + i][0] / 64.0f * k, y0 = kPoints[line.first + i][1] / 64.0f * k;
            const float x1 = kPoints[line.first + i + 1][0] / 64.0f * k, y1 = kPoints[line.first + i + 1][1] / 64.0f * k;
            const float dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy;
            const int left = std::max(0, (int)std::floor(std::min(x0, x1) - r)), right = std::min(size, (int)std::ceil(std::max(x0, x1) + r));
            const int top = std::max(0, (int)std::floor(std::min(y0, y1) - r)), bottom = std::min(size, (int)std::ceil(std::max(y0, y1) + r));
            for (int y = top; y < bottom; y++)
                for (int x = left; x < right; x++)
                {
                    uint16_t& h = hit[(size_t)y * size + x];
                    if (h == 0xFFFF) continue;
                    for (int s = 0; s < kSub * kSub; s++)
                    {
                        if (h & (1u << s)) continue;
                        const float qx = x + (s % kSub + 0.5f) / kSub, qy = y + (s / kSub + 0.5f) / kSub;
                        const float t = len2 > 0 ? std::clamp(((qx - x0) * dx + (qy - y0) * dy) / len2, 0.0f, 1.0f) : 0.0f;
                        const float ex = qx - (x0 + t * dx), ey = qy - (y0 + t * dy);
                        if (ex * ex + ey * ey <= r * r) h = (uint16_t)(h | (1u << s));
                    }
                }
        }
    }
    for (size_t i = 0; i < out.size(); i++)
    {
        int n = 0;
        for (uint16_t h = hit[i]; h; h = (uint16_t)(h & (h - 1))) n++;
        out[i] = (uint8_t)(n * 255 / (kSub * kSub));
    }
    return out;
}
}
