#pragma once
// Smooth scrolling of the G menu's module list and settings pages (2026-12-22 author request). While the wheel's
// scroll runs, the rows are drawn once each into a strip and only moved after that, by fractions of a pixel: a
// whole menu frame costs tens of milliseconds, far too slow for the monitor's rate. Pure maths and pixel work,
// unit-tested on the host (tests/smooth_scroll.cpp).
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <emmintrin.h>

namespace SmoothScroll {

// A critically damped spring toward the row the wheel asked for: it starts gently, keeps its speed when another
// notch comes, does not overshoot, and is the same at any frame rate. `x` is in rows.
struct Spring {
    static constexpr double kPerSecond = 26;   // settles in about 0.3 s
    double x = 0, v = 0;                       // rows, rows per second
    double rate = kPerSecond;                  // the Cape tab's fan is slower
    bool moving = false;
    void Rest(double at) { x = at; v = 0; moving = true; }
    void Step(double target, double ms) {
        const double dt = std::max(0.0, ms) / 1000, side = x - target;
        const double j = v + rate * side, e = std::exp(-rate * dt);
        const double left = (side + j * dt) * e;
        v = (v - rate * j * dt) * e;
        x = target + left;
        moving = true;
        // Landed, or a wheel turned back carried it past the end it is going to.
        if ((std::fabs(left) < 0.002 && std::fabs(v) < 0.05) || side * left < 0) { x = target; v = 0; moving = false; }
    }
};

// Wheel messages to rows (down = +1). A notch is 120; fine wheels and touchpads send less and add up.
struct Wheel {
    int rest = 0;
    int Rows(int delta) {
        if ((delta > 0) != (rest > 0)) rest = 0;
        rest += delta;
        const int n = rest / 120;
        rest -= n * 120;
        return -n;
    }
};

// Where a fractional row index is, given each row's top.
inline double At(const std::vector<float>& tops, double index) {
    if (tops.empty()) return 0;
    const double i = std::clamp(index, 0.0, double(tops.size() - 1));
    const size_t a = size_t(i), b = std::min(a + 1, tops.size() - 1);
    return tops[a] + (tops[b] - tops[a]) * (i - double(a));
}

// The same for rows of one height, each on a whole pixel.
inline double RowPx(double index, double pitch) {
    const double a = std::floor(index);
    const double p = double(std::lround(a * pitch)), q = double(std::lround((a + 1) * pitch));
    return p + (q - p) * (index - a);
}

// a..b by f/256, per colour channel (solid pixels).
inline uint32_t Mix(uint32_t a, uint32_t b, uint32_t f) {
    const uint32_t rb = ((a & 0x00FF00FFu) * (256 - f) + (b & 0x00FF00FFu) * f) >> 8 & 0x00FF00FFu;
    const uint32_t g = ((a & 0x0000FF00u) * (256 - f) + (b & 0x0000FF00u) * f) >> 8 & 0x0000FF00u;
    return 0xFF000000u | rb | g;
}

// d = a..b by f/256 for a whole row of solid pixels, four at a time (same result as Mix).
inline void MixRow(uint32_t* d, const uint32_t* a, const uint32_t* b, int width, uint32_t f) {
    const __m128i zero = _mm_setzero_si128(), fa = _mm_set1_epi16(short(256 - f)), fb = _mm_set1_epi16(short(f)), solid = _mm_set1_epi32(int(0xFF000000u));
    int x = 0;
    for (; x + 4 <= width; x += 4) {
        const __m128i p = _mm_loadu_si128(reinterpret_cast<const __m128i*>(a + x)), q = _mm_loadu_si128(reinterpret_cast<const __m128i*>(b + x));
        const auto half = [&](__m128i u, __m128i v) { return _mm_srli_epi16(_mm_add_epi16(_mm_mullo_epi16(u, fa), _mm_mullo_epi16(v, fb)), 8); };
        const __m128i lo = half(_mm_unpacklo_epi8(p, zero), _mm_unpacklo_epi8(q, zero)), hi = half(_mm_unpackhi_epi8(p, zero), _mm_unpackhi_epi8(q, zero));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(d + x), _mm_or_si128(_mm_packus_epi16(lo, hi), solid));
    }
    for (; x < width; x++) d[x] = Mix(a[x], b[x], f);
}

// Rows [top, bottom) of `out` from column `left`: the strip from its (fractional) row `offset` on; past the strip,
// the panel. keep(y) = 0..256, how much of row y shows (the list's faded edges).
template <class Keep>
void Blit(uint32_t* out, int outWidth, int left, int top, int bottom, const uint32_t* strip, int width, int height,
          double offset, uint32_t panel, Keep keep) {
    const double floorAt = std::floor(offset);
    const int first = int(floorAt), f = int(std::lround((offset - floorAt) * 256));
    std::vector<uint32_t> blank(size_t(std::max(0, width)), panel);
    const auto row = [&](int y) { return y >= 0 && y < height ? strip + size_t(y) * width : blank.data(); };
    for (int y = top; y < bottom; y++) {
        uint32_t* d = out + size_t(y) * outWidth + left;
        const uint32_t *a = row(first + y - top), *b = row(first + y - top + 1);
        const uint32_t k = uint32_t(std::clamp(int(keep(y)), 0, 256));
        if (k == 0) { std::copy(blank.begin(), blank.end(), d); continue; }
        if (f == 0) std::copy(a, a + width, d);
        else MixRow(d, a, b, width, uint32_t(f));
        if (k < 256) MixRow(d, blank.data(), d, width, k);
    }
}

}   // namespace SmoothScroll
