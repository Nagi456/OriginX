#pragma once
// Keystrokes (MyClient.cpp, HudLook.h): the keys it shows, and how one lights up when it is pressed. No Windows here
// (tests/keystrokes.cpp).
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Keystrokes {

struct Cell { int key, x, y, w, h; };   // key: a virtual key code
constexpr int kLeft = 1, kRight = 2;    // VK_LBUTTON, VK_RBUTTON
struct Layout { Cell keys[7]; int count, w, h; };

// W over A S D, and the space bar as wide as the three under them, two thirds of a key high (two fifths was too thin:
// author, 2026-12-27). `mouse`: the two mouse buttons under it, a little higher for their name and the clicks per second.
inline Layout Place(int size, int gap, bool mouse = false)
{
    const int step = size + gap, bar = size * 13 / 20, w = size + 2 * step, under = 2 * step + bar + gap, half = (w - gap) / 2, high = size * 6 / 5;
    return {{{'W', step, 0, size, size}, {'A', 0, step, size, size}, {'S', step, step, size, size}, {'D', 2 * step, step, size, size},
             {0x20, 0, 2 * step, w, bar}, {kLeft, 0, under, half, high}, {kRight, half + gap, under, w - half - gap, high}},
            mouse ? 7 : 5, w, mouse ? under + high : 2 * step + bar};
}

// How far a key is lit: half in the very frame it goes down, all of it 40 ms later; gone 160 ms after it is let go.
struct Light {
    float level = 0.f;
    void Step(bool down, double ms)
    {
        const float passed = static_cast<float>(std::clamp(ms, 0., 1000.));
        level = down ? std::min(1.f, std::max(level, .5f) + passed / 80.f) : std::max(0.f, level - passed / 160.f);
    }
};

inline int Fade(int from, int to, float level) { return static_cast<int>(std::lround(from + (to - from) * static_cast<double>(level))); }
inline std::uint32_t Mix(std::uint32_t from, std::uint32_t to, float level)
{
    std::uint32_t out = 0;
    for (int bit = 0; bit < 24; bit += 8) out |= static_cast<std::uint32_t>(Fade(from >> bit & 255, to >> bit & 255, level)) << bit;
    return out;
}

}   // namespace Keystrokes
