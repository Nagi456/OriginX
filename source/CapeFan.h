#pragma once
// The Cape tab's fan (author 2026-12-31, look D): the chosen cape large in the middle, the others turned away to both
// sides, and all of them gliding when another one is chosen. Pure maths and pixel work, unit-tested on the host
// (tests/cape_fan.cpp). Lengths in panel units; `d` = how many capes from the middle, whole numbers at rest.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace CapeFan {
inline constexpr float Width = 138, HalfSpan = 304;
inline constexpr double SpringRate = 13;      // SmoothScroll::Spring: about half a second for one step
inline constexpr float SpreadMs = 520;        // the tab opens: the fan unfolds

inline double Wrap(double d, int n) { d = std::fmod(d, n); return d > n / 2.0 ? d - n : d <= -n / 2.0 ? d + n : d; }
inline double Toward(double x, int slot, int n) { return x + Wrap(slot - x, n); }   // where to go to reach `slot` the shorter way
inline int Slot(double x, int n) { const int s = static_cast<int>(std::lround(x)) % n; return s < 0 ? s + n : s; }
inline float Spread(double ms) { const float t = std::clamp(static_cast<float>(ms) / SpreadMs, 0.0f, 1.0f); return 1 - (1 - t) * (1 - t) * (1 - t); }

// The small capes under the fan (author 2026-12-31, look B: no frame): the one in the middle of the fan comes forward, the
// others lie back in the dark. 1 = in front; between two capes both are on their way.
inline constexpr float RaisedSize = 1.14f, RaisedUp = 5;
inline float Raised(double x, int slot, int n)
{
    const float t = std::max(0.0f, 1 - static_cast<float>(std::fabs(Wrap(slot - x, n))));
    return t * t * (3 - 2 * t);
}
// One you do not have is dark by itself (Make): it is hardly dimmed more, or its picture would be gone.
inline float SmallLight(float raised, bool locked) { const float back = locked ? 0.85f : 0.5f; return back + (1 - back) * raised; }

struct Place { float x, width, light, turn, alpha; };
inline Place At(double d)
{
    // At rest; between them a curve through these points, so nothing changes its speed suddenly.
    static constexpr float X[] = {0, 113, 190, 243, 278, 300, 312}, W[] = {Width, 104, 79, 61, 48, 40, 36};
    static constexpr float L[] = {1, 0.72f, 0.48f, 0.32f, 0.21f, 0.15f, 0.12f}, T[] = {0, 0.50f, 0.64f, 0.72f, 0.76f, 0.78f, 0.79f};
    const float a = static_cast<float>(std::min(5.0, std::fabs(d))), side = d < 0 ? -1.0f : 1.0f;
    const int i = std::min(4, static_cast<int>(a));
    const float t = a - i;
    const auto curve = [&](const float* v, bool odd) {
        const float p0 = i ? v[i - 1] : odd ? -v[1] : v[1], p1 = v[i], p2 = v[i + 1], p3 = v[i + 2];
        return p1 + 0.5f * t * (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0)));
    };
    return {side * curve(X, true), curve(W, false), curve(L, false), -side * curve(T, true),
            std::clamp(static_cast<float>(5 - std::fabs(d)) * 1.6f, 0.0f, 1.0f)};
}

struct Level { int width = 0, height = 0; std::vector<uint32_t> px; };   // 0x00RRGGBB
struct Picture { std::vector<Level> levels; uint32_t glow = 0; };

inline uint32_t Rgb(float r, float g, float b)
{
    const auto c = [](float v) { return static_cast<uint32_t>(std::clamp(v, 0.0f, 255.0f) + 0.5f); };
    return c(r) << 16 | c(g) << 8 | c(b);
}
inline uint32_t Mix(uint32_t a, uint32_t b, float t)
{
    const uint32_t f = static_cast<uint32_t>(std::clamp(t, 0.0f, 1.0f) * 256 + 0.5f);
    const uint32_t rb = (((a & 0xFF00FF) * (256 - f) + (b & 0xFF00FF) * f) >> 8) & 0xFF00FF;
    return rb | ((((a & 0x00FF00) * (256 - f) + (b & 0x00FF00) * f) >> 8) & 0x00FF00);
}
// How far (x, y) is outside a box of half sizes (hx, hy) with round corners; negative inside.
inline float RoundBox(float x, float y, float hx, float hy, float r)
{
    const float ax = std::fabs(x) - hx + r, ay = std::fabs(y) - hy + r;
    return std::hypot(std::max(ax, 0.0f), std::max(ay, 0.0f)) + std::min(std::max(ax, ay), 0.0f) - r;
}

inline void AddLevels(Picture& p)
{
    double r = 0, g = 0, b = 0, n = 1;
    for (const uint32_t v : p.levels[0].px) {   // the glow: the picture's colours, the strong ones most
        const int vr = v >> 16 & 255, vg = v >> 8 & 255, vb = v & 255, w = std::max({vr, vg, vb}) - std::min({vr, vg, vb});
        r += vr * w; g += vg * w; b += vb * w; n += w;
    }
    p.glow = Rgb(float(r / n), float(g / n), float(b / n));
    while (p.levels.back().width >= 40) {
        const Level& a = p.levels.back();
        Level half{a.width / 2, a.height / 2, {}};
        half.px.resize(static_cast<size_t>(half.width) * half.height);
        for (int y = 0; y < half.height; y++)
            for (int x = 0; x < half.width; x++) {
                const uint32_t* q = &a.px[static_cast<size_t>(y * 2) * a.width + x * 2];
                const uint32_t v[4] = {q[0], q[1], q[a.width], q[a.width + 1]};
                uint32_t rb = 0x020002, gg = 0x0200;
                for (const uint32_t c : v) { rb += c & 0xFF00FF; gg += c & 0x00FF00; }
                half.px[static_cast<size_t>(y) * half.width + x] = ((rb >> 2) & 0xFF00FF) | ((gg >> 2) & 0x00FF00);
            }
        p.levels.push_back(std::move(half));
    }
}

// A cape's outside (10 x 16, RGBA). `locked`: one you do not have, dark and nearly grey with a padlock in the corner.
inline Picture Make(const uint8_t* rgba, int width, int height, bool locked)
{
    Picture p;
    p.levels.push_back({width, height, std::vector<uint32_t>(static_cast<size_t>(width) * height)});
    const float s = width / 320.0f, lx = 262 * s, ly = 452 * s;
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++) {
            const uint8_t* q = rgba + (static_cast<size_t>(y) * width + x) * 4;
            float r = q[0], g = q[1], b = q[2];
            uint32_t v = Rgb(r, g, b);
            if (locked) {
                const float grey = r * 0.30f + g * 0.59f + b * 0.11f;
                v = Rgb((grey + (r - grey) * 0.55f) * 0.42f, (grey + (g - grey) * 0.55f) * 0.42f, (grey + (b - grey) * 0.55f) * 0.42f);
                const float ux = (x + 0.5f - lx) / s, uy = (y + 0.5f - ly) / s;
                const auto cover = [&](float d) { return std::clamp(0.5f - d * s, 0.0f, 1.0f); };
                v = Mix(v, 0x0B101E, cover(std::hypot(ux, uy) - 44));
                const float body = RoundBox(ux, uy - 10, 19, 14, 4);
                const float bow = uy < -10 ? std::fabs(std::hypot(ux, uy + 10) - 11) - 3 : uy < 0 ? std::fabs(std::fabs(ux) - 11) - 3 : 99;
                v = Mix(v, 0xE0E6F7, std::max(cover(body), cover(bow)));
            }
            p.levels[0].px[static_cast<size_t>(y) * width + x] = v;
        }
    AddLevels(p);
    return p;
}
// No cape: an empty place in a cape's shape.
inline Picture Nothing(uint32_t cloth, uint32_t ink)
{
    Picture p;
    p.levels.push_back({320, 512, std::vector<uint32_t>(320 * 512, cloth)});
    for (int y = 0; y < 512; y++)
        for (int x = 0; x < 320; x++) {
            const float px = x + 0.5f - 160, py = y + 0.5f - 256;
            const bool dash = std::fabs(px) > 140 ? (y + 12) / 24 % 2 == 0 : (x + 8) / 24 % 2 == 0;
            const float edge = dash ? std::fabs(RoundBox(px, py, 148, 244, 14)) - 4 : 99;
            const float along = std::clamp((px - py) * 0.70710678f, -56.0f, 56.0f) * 0.70710678f;
            const float slash = std::hypot(px - along, py + along) - 5;
            p.levels[0].px[static_cast<size_t>(y) * 320 + x] = Mix(cloth, ink, std::clamp(0.5f - std::min(edge, slash), 0.0f, 1.0f));
        }
    AddLevels(p);
    p.glow = cloth;
    return p;
}

struct Clip { int left, top, right, bottom; };
struct Card {
    float cx = 0, cy = 0, width = 0, height = 0, radius = 0;   // pixels, before it is turned
    float turn = 0, light = 1, alpha = 1, shadow = 0;          // turn: radians about its middle line; shadow: how far it reaches
    float rim = 0;                                             // a thin light edge, 0..1
};
// Draws a card into rows of `stride` pixels. `mask` (as big, or null) gets 1 where the picture is solid.
inline void Draw(uint32_t* px, int stride, const Clip& clip, const Card& c, const Picture& p, uint8_t* mask)
{
    if (c.alpha <= 0 || c.width < 2 || c.height < 2 || p.levels.empty()) return;
    const float sn = std::sin(c.turn), cs = std::cos(c.turn), eye = c.height * 2.2f, hx = c.width / 2, hy = c.height / 2;
    // The level whose dots are just finer than the screen's.
    size_t level = 0;
    while (level + 1 < p.levels.size() && p.levels[level + 1].width >= c.width * 0.95f) level++;
    const Level& l = p.levels[level];
    const float reach = c.shadow + 1.5f, closest = eye / (eye - hx * std::fabs(sn));
    const int x0 = std::max(clip.left, static_cast<int>(std::floor(c.cx - hx * closest - reach))), x1 = std::min(clip.right, static_cast<int>(std::ceil(c.cx + hx * closest + reach)));
    const int y0 = std::max(clip.top, static_cast<int>(std::floor(c.cy - hy * closest - reach))), y1 = std::min(clip.bottom, static_cast<int>(std::ceil(c.cy + hy * closest + reach * 1.6f)));
    const float light = c.light * (1 - 0.18f * std::fabs(sn)), drop = c.shadow * 0.45f;
    const uint32_t lit = static_cast<uint32_t>(std::clamp(light, 0.0f, 1.0f) * 256 + 0.5f);
    for (int x = x0; x < x1; x++) {
        // The point of the turned card seen in this column, and how large it looks there.
        const float sx = x + 0.5f - c.cx, along = sx * eye / (eye * cs - sx * sn), k = eye / (eye + along * sn);
        const float u = std::clamp(along, -hx - reach * 2, hx + reach * 2), size = std::clamp(k, 0.3f, 3.0f), narrow = std::max(0.2f, cs * size);
        const float fx = std::clamp((u + hx) / c.width * l.width - 0.5f, 0.0f, l.width - 1.001f);
        const int ix = static_cast<int>(fx);
        const uint32_t wx = static_cast<uint32_t>((fx - ix) * 256);
        for (int y = y0; y < y1; y++) {
            const float v = (y + 0.5f - c.cy) / size;
            const float ax = std::fabs(u) - hx + c.radius, ay = std::fabs(v) - hy + c.radius;
            float out;   // pixels outside its edge
            if (ax > 0 && ay > 0) out = (std::sqrt(ax * ax + ay * ay) - c.radius) * std::min(size, narrow);
            else out = std::max((ax - c.radius) * narrow, (ay - c.radius) * size);
            uint32_t& d = px[static_cast<size_t>(y) * stride + x];
            const float cover = std::clamp(0.5f - out, 0.0f, 1.0f) * c.alpha;
            if (cover < 0.999f && c.shadow > 0) {
                const float fall = RoundBox(u * narrow, (v * size - drop), hx * narrow, hy * size, c.radius) / c.shadow;
                if (fall < 1) { const float s = fall <= 0 ? 1 : (1 - fall) * (1 - fall); d = Mix(d & 0xFFFFFF, 0, 0.55f * s * c.alpha); }
            }
            if (cover <= 0) continue;
            const float fy = std::clamp((v + hy) / c.height * l.height - 0.5f, 0.0f, l.height - 1.001f);
            const int iy = static_cast<int>(fy);
            const uint32_t wy = static_cast<uint32_t>((fy - iy) * 256);
            const uint32_t* q = &l.px[static_cast<size_t>(iy) * l.width + ix];
            const auto mix = [](uint32_t a, uint32_t b, uint32_t f) {
                return (((a & 0xFF00FF) * (256 - f) + (b & 0xFF00FF) * f) >> 8 & 0xFF00FF) | (((a & 0x00FF00) * (256 - f) + (b & 0x00FF00) * f) >> 8 & 0x00FF00);
            };
            uint32_t t = mix(mix(q[0], q[1], wx), mix(q[l.width], q[l.width + 1], wx), wy);
            if (lit < 256) t = ((t & 0xFF00FF) * lit >> 8 & 0xFF00FF) | ((t & 0x00FF00) * lit >> 8 & 0x00FF00);
            if (c.rim > 0 && out > -1.6f) t = Mix(t, 0xFFFFFF, c.rim * std::clamp(1.6f + out, 0.0f, 1.0f));
            d = cover >= 0.999f ? t : Mix(d & 0xFFFFFF, t, cover);
            if (mask && cover >= 0.5f) mask[static_cast<size_t>(y) * stride + x] = 1;
        }
    }
}
} // namespace CapeFan
