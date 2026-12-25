#pragma once
// The G menu's home screen art: a dark veil, a Minecraft beacon in line art on a 3x3 and a 5x5 layer, its
// beam, a few motes of light and the four buttons' lit frames (approved mock-up, see
// docs/superpowers/specs/2026-12-03-home-beacon-design.md). Painted in software into a premultiplied ARGB
// image the size of the window, which OverlayAlpha::Underlay puts under the HUD's picture; the text, the icons
// and the chips are drawn by the HUD on top. Pure pixel work, unit-tested on the host (tests/home_art.cpp).
//
// Units are those of a 1280 x 720 window (Params::s pixels each); the mock-up was 1600 x 900, so one mock-up
// pixel is 0.8 unit. The mock-up's colours are cyan; each is turned to the menu's accent hue (Tint).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace HomeArt {

struct Params { int w, h; float s, cx, cy; uint32_t accent; int hover; };   // accent 0x00RRGGBB; hover = button -1..3
struct Box { float x, y, w, h; };

constexpr float kMock = 0.8f;                        // units per mock-up pixel
constexpr float kU = 35.2f;                          // a block's half-width (the beacon)
constexpr float kBeamW = 15.2f;                      // the beam's core
constexpr float kTopY = 180.8f;                      // the beacon's top face centre, below the window's centre
constexpr float kLightY = 248.0f;                    // where the layers' lines are brightest
constexpr float kPlateW = 220.8f, kPlateH = 100.8f, kPlateGap = 36.8f, kRow0 = -126.4f, kRow1 = 1.6f;
constexpr float kIcon = 35.2f, kPadX = 20.8f;

// Buttons, in reading order: 0 top left, 1 top right, 2 bottom left, 3 bottom right.
inline Box PlateBox(const Params& p, int slot)
{
    const float w = kPlateW * p.s, h = kPlateH * p.s;
    const float x = slot % 2 ? p.cx + kPlateGap * p.s : p.cx - kPlateGap * p.s - w;
    return {x, p.cy + (slot / 2 ? kRow1 : kRow0) * p.s, w, h};
}
// The icon square: on the beam side of the title (right on the left buttons, left on the right ones), halfway down
// (2026-12-09, author: no caption under the title, so the icon and the title sit in the button's middle).
inline Box IconBox(const Params& p, int slot)
{
    const Box b = PlateBox(p, slot);
    const float i = kIcon * p.s;
    return {slot % 2 ? b.x + kPadX * p.s : b.x + b.w - kPadX * p.s - i, b.y + (b.h - i) / 2, i, i};
}
inline int PlateAt(const Params& p, float x, float y)
{
    for (int i = 0; i < 4; i++)
    {
        const Box b = PlateBox(p, i);
        if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) return i;
    }
    return -1;
}
// The 5x5 layer's left corner: the chips stop before it.
inline float BaseLeft(const Params& p) { return p.cx - 5.4f * kU * p.s; }

// ---- colour --------------------------------------------------------------------------------------------
struct C { float r, g, b; };   // 0..1
struct Stop { float t; C c; float a; };

inline C Hex(uint32_t v) { return {((v >> 16) & 0xFF) / 255.0f, ((v >> 8) & 0xFF) / 255.0f, (v & 0xFF) / 255.0f}; }
inline void ToHsl(C c, float& h, float& s, float& l)
{
    const float M = std::max({c.r, c.g, c.b}), m = std::min({c.r, c.g, c.b});
    l = (M + m) / 2;
    if (M - m < 1e-6f) { h = 0; s = 0; return; }
    const float d = M - m;
    s = l > 0.5f ? d / (2 - M - m) : d / (M + m);
    h = M == c.r ? (c.g - c.b) / d + (c.g < c.b ? 6 : 0) : M == c.g ? (c.b - c.r) / d + 2 : (c.r - c.g) / d + 4;
    h *= 60;
}
inline C FromHsl(float h, float s, float l)
{
    const auto f = [&](float n) {
        const float k = std::fmod(n + h / 30, 12.0f), a = s * std::min(l, 1 - l);
        return l - a * std::max(-1.0f, std::min({k - 3, 9 - k, 1.0f}));
    };
    return {f(0), f(8), f(4)};
}
// The mock-up's cyans and pale lights take the accent's hue (less saturation for a greyish accent); other colours stay.
struct Palette { float hue, sat; };
inline Palette PaletteOf(uint32_t accent)
{
    float h, s, l;
    ToHsl(Hex(accent), h, s, l);
    return {h, std::min(1.0f, s / 0.6f)};
}
inline C Tint(uint32_t mock, const Palette& pal)
{
    const C c = Hex(mock);
    float h, s, l;
    ToHsl(c, h, s, l);
    // 2026-12-07 author's pick "B" (bluer): pale and white light takes the accent too, more saturated and a little
    // darker, so the beacon reads as the accent's colour. The beam's white core is drawn without Tint and stays white.
    if (h < 160 || h > 205)
    {
        if (s >= 0.25f || l < 0.5f) return c;
        s = 0;
    }
    const float s2 = std::min(1.0f, std::max(s, 0.9f) * pal.sat * 2);
    const float l2 = l > 0.55f ? l - (l - 0.55f) * 0.55f : l;
    return FromHsl(pal.hue, s2, l2);
}
// For the HUD's GDI drawing: a mock-up colour in the accent's hue, as 0x00RRGGBB.
inline uint32_t TintRgb(uint32_t mock, uint32_t accent)
{
    const C c = Tint(mock, PaletteOf(accent));
    const auto b = [](float v) { return (uint32_t)std::lround(std::clamp(v, 0.0f, 1.0f) * 255); };
    return (b(c.r) << 16) | (b(c.g) << 8) | b(c.b);
}

inline void Eval(const Stop* s, int n, float t, C& c, float& a)
{
    t = std::clamp(t, 0.0f, 1.0f);
    if (t <= s[0].t) { c = s[0].c; a = s[0].a; return; }
    for (int i = 1; i < n; i++)
        if (t <= s[i].t)
        {
            const float k = (t - s[i - 1].t) / std::max(1e-6f, s[i].t - s[i - 1].t);
            c = {s[i - 1].c.r + (s[i].c.r - s[i - 1].c.r) * k, s[i - 1].c.g + (s[i].c.g - s[i - 1].c.g) * k,
                 s[i - 1].c.b + (s[i].c.b - s[i - 1].c.b) * k};
            a = s[i - 1].a + (s[i].a - s[i - 1].a) * k;
            return;
        }
    c = s[n - 1].c;
    a = s[n - 1].a;
}

// ---- painting ------------------------------------------------------------------------------------------
struct Canvas
{
    int w, h;
    uint32_t* px;
    int clip0 = 0, clip1 = 1 << 30;   // only columns clip0 <= x < clip1 are painted (the animated strip)
    // Source-over of colour c at opacity a onto the premultiplied pixel (x, y).
    void Over(int x, int y, C c, float a)
    {
        if (a <= 0.002f || x < 0 || y < 0 || x >= w || y >= h || x < clip0 || x >= clip1) return;
        a = std::min(a, 1.0f);
        uint32_t& d = px[(size_t)y * w + x];
        const float k = 1 - a;
        const auto ch = [&](float src, int shift) {
            const float v = src * a * 255 + ((d >> shift) & 0xFF) * k;
            return (uint32_t)std::lround(std::clamp(v, 0.0f, 255.0f)) << shift;
        };
        d = ch(1, 24) | ch(c.r, 16) | ch(c.g, 8) | ch(c.b, 0);
    }
};

inline float Clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

// A line of `thick` pixels; shade(x, y, c, a) gives its colour where it is.
template <class F> void Line(Canvas& cv, float x0, float y0, float x1, float y1, float thick, F shade)
{
    const float r = thick / 2 + 1;
    const int l = std::max(0, (int)std::floor(std::min(x0, x1) - r)), t = std::max(0, (int)std::floor(std::min(y0, y1) - r));
    const int rr = std::min(cv.w - 1, (int)std::ceil(std::max(x0, x1) + r)), b = std::min(cv.h - 1, (int)std::ceil(std::max(y0, y1) + r));
    const float dx = x1 - x0, dy = y1 - y0, len2 = std::max(1e-6f, dx * dx + dy * dy);
    for (int y = t; y <= b; y++)
        for (int x = l; x <= rr; x++)
        {
            const float px = x + 0.5f, py = y + 0.5f;
            const float k = std::clamp(((px - x0) * dx + (py - y0) * dy) / len2, 0.0f, 1.0f);
            const float ex = x0 + k * dx - px, ey = y0 + k * dy - py;
            const float cov = Clamp01(thick / 2 + 0.5f - std::sqrt(ex * ex + ey * ey));
            if (cov <= 0) continue;
            C c;
            float a;
            shade(px, py, c, a);
            cv.Over(x, y, c, a * std::min(1.0f, thick) * cov);
        }
}
template <class F> void Outline(Canvas& cv, const float* xs, const float* ys, int n, float thick, F shade)
{
    for (int i = 0; i < n; i++) Line(cv, xs[i], ys[i], xs[(i + 1) % n], ys[(i + 1) % n], thick, shade);
}
// A convex polygon, its edges anti-aliased.
template <class F> void Fill(Canvas& cv, const float* xs, const float* ys, int n, F shade)
{
    float area = 0, l = xs[0], r = xs[0], t = ys[0], b = ys[0];
    for (int i = 0; i < n; i++)
    {
        const int j = (i + 1) % n;
        area += xs[i] * ys[j] - xs[j] * ys[i];
        l = std::min(l, xs[i]); r = std::max(r, xs[i]); t = std::min(t, ys[i]); b = std::max(b, ys[i]);
    }
    const float sign = area > 0 ? 1.0f : -1.0f;
    for (int y = std::max(0, (int)std::floor(t)); y <= std::min(cv.h - 1, (int)std::ceil(b)); y++)
        for (int x = std::max(0, (int)std::floor(l)); x <= std::min(cv.w - 1, (int)std::ceil(r)); x++)
        {
            const float px = x + 0.5f, py = y + 0.5f;
            float in = 1e9f;
            for (int i = 0; i < n; i++)
            {
                const int j = (i + 1) % n;
                const float ex = xs[j] - xs[i], ey = ys[j] - ys[i], len = std::max(1e-6f, std::sqrt(ex * ex + ey * ey));
                in = std::min(in, sign * (ex * (py - ys[i]) - ey * (px - xs[i])) / len);
            }
            const float cov = Clamp01(in + 0.5f);
            if (cov <= 0) continue;
            C c;
            float a;
            shade(px, py, c, a);
            cv.Over(x, y, c, a * cov);
        }
}
// An ellipse with a radial gradient (t = 0 in the middle, 1 on the rim).
inline void Radial(Canvas& cv, float cx, float cy, float rx, float ry, const Stop* s, int n, float opacity)
{
    for (int y = std::max(0, (int)(cy - ry)); y <= std::min(cv.h - 1, (int)(cy + ry) + 1); y++)
        for (int x = std::max(0, (int)(cx - rx)); x <= std::min(cv.w - 1, (int)(cx + rx) + 1); x++)
        {
            const float dx = (x + 0.5f - cx) / rx, dy = (y + 0.5f - cy) / ry, d = std::sqrt(dx * dx + dy * dy);
            if (d >= 1) continue;
            C c;
            float a;
            Eval(s, n, d, c, a);
            cv.Over(x, y, c, a * opacity);
        }
}

// The mock-up's random numbers (Park-Miller), so the streaks and motes land where they did there.
struct Rnd
{
    int64_t seed;
    float operator()() { seed = seed * 16807 % 2147483647; return (float)((double)seed / 2147483647.0); }
};

// ---- the picture ---------------------------------------------------------------------------------------
// The beacon's isometric parts. A box: top face centre (cx, ty), half-width u, height h.
struct Iso
{
    float top[2][4], left[2][4], right[2][4];
    Iso(float cx, float ty, float u, float h)
    {
        const float v = u * 0.577f;
        const float t[2][4] = {{cx, cx + u, cx, cx - u}, {ty - v, ty, ty + v, ty}};
        const float l[2][4] = {{cx - u, cx, cx, cx - u}, {ty, ty + v, ty + v + h, ty + h}};
        const float r[2][4] = {{cx, cx + u, cx + u, cx}, {ty + v, ty, ty + h, ty + v + h}};
        std::copy(&t[0][0], &t[0][0] + 8, &top[0][0]);
        std::copy(&l[0][0], &l[0][0] + 8, &left[0][0]);
        std::copy(&r[0][0], &r[0][0] + 8, &right[0][0]);
    }
};

inline void Beacon(Canvas& cv, const Params& p, const Palette& pal)
{
    const float s = p.s, cx = p.cx, U = kU * s, H = U * 1.155f, v = U * 0.577f, ty = p.cy + kTopY * s;
    const float b1 = ty + H, b2 = b1 + H, ly = p.cy + kLightY * s;
    const C lightA = Tint(0xA8F7FF, pal), white = Tint(0xF2FEFF, pal);

    // The pool of light on the ground.
    {
        const Stop pool[] = {{0, Tint(0x9FF2FF, pal), 0.55f}, {0.5f, Tint(0x5FD0E0, pal), 0.16f}, {1, Tint(0x5FD0E0, pal), 0}};
        Radial(cv, cx, b2 + H, U * 6, U * 1.6f, pool, 3, 0.6f);
    }
    // Lines lit from the beacon: bright near it, gone 240 units away.
    const Stop lit[] = {{0, white, 1}, {0.4f, lightA, 0.8f}, {1, lightA, 0}};
    const Stop lit2[] = {{0, lightA, 0.5f}, {1, lightA, 0}};
    const Stop fillLit[] = {{0, lightA, 0.16f}, {1, lightA, 0}};
    const auto dist = [&](float x, float y) { return std::sqrt((x - cx) * (x - cx) + (y - ly) * (y - ly)); };
    const auto litShade = [&](float x, float y, C& c, float& a) { Eval(lit, 3, dist(x, y) / (240 * s), c, a); };
    const auto lit2Shade = [&](float x, float y, C& c, float& a) { Eval(lit2, 2, dist(x, y) / (240 * s), c, a); };
    const auto layer = [&](float top, float u, int n)
    {
        const Iso b(cx, top, u, H);
        const float w = 1.2f * kMock * s;
        Fill(cv, b.left[0], b.left[1], 4, [&](float, float, C& c, float& a) { c = lightA; a = 0.025f; });
        Outline(cv, b.left[0], b.left[1], 4, w, litShade);
        Fill(cv, b.right[0], b.right[1], 4, [&](float, float, C& c, float& a) { c = lightA; a = 0.01f; });
        Outline(cv, b.right[0], b.right[1], 4, w, litShade);
        Fill(cv, b.top[0], b.top[1], 4, [&](float x, float y, C& c, float& a) { Eval(fillLit, 2, dist(x, y) / (224 * s), c, a); });
        Outline(cv, b.top[0], b.top[1], 4, w, litShade);
        const float vv = u * 0.577f, sw = kMock * s;
        for (int i = 1; i < n; i++)
        {
            const float t = (float)i / n;
            Line(cv, cx - u + u * t, top + vv * t, cx - u + u * t, top + vv * t + H, sw, lit2Shade);
            Line(cv, cx + u * t, top + vv - vv * t, cx + u * t, top + vv - vv * t + H, sw, lit2Shade);
        }
    };
    layer(b2, U * 5, 5);
    layer(b1, U * 3, 3);

    // The core inside the cube: a glow and a small white diamond.
    {
        const float ccy = ty + H * 0.55f, r = U * 0.55f;
        const Stop core[] = {{0, {1, 1, 1}, 1}, {0.35f, Tint(0xD8FDFF, pal), 1}, {0.7f, Tint(0x7FE9F5, pal), 0.6f}, {1, Tint(0x7FE9F5, pal), 0}};
        Radial(cv, cx, ccy, r, r, core, 4, 1);
        const float d = 7.07f * kMock * s;
        const float xs[4] = {cx, cx + d, cx, cx - d}, ys[4] = {ccy - d, ccy, ccy + d, ccy};
        Fill(cv, xs, ys, 4, [](float, float, C& c, float& a) { c = {1, 1, 1}; a = 1; });
    }
    // The cube: side faces lit from the top, edges lighter towards the top, the top face glowing from its centre.
    const Iso cube(cx, ty, U, H);
    const float ew = 1.6f * kMock * s;
    const Stop edge[] = {{0, {1, 1, 1}, 1}, {0.45f, Tint(0xD8FDFF, pal), 1}, {1, lightA, 0.45f}};
    const auto edgeShade = [&](float, float y, C& c, float& a) { Eval(edge, 3, (y - (ty - v)) / (2 * v + H), c, a); };
    const auto side = [&](const float* xs, const float* ys, float strength)
    {
        const Stop g[] = {{0, Tint(0xBFF8FF, pal), strength}, {0.6f, lightA, strength * 0.13f}, {1, lightA, 0}};
        Fill(cv, xs, ys, 4, [&](float, float y, C& c, float& a) { Eval(g, 3, (y - ty) / (v + H), c, a); });
        Outline(cv, xs, ys, 4, ew, edgeShade);
    };
    side(cube.left[0], cube.left[1], 0.62f);
    side(cube.right[0], cube.right[1], 0.4f);
    {
        const Stop topG[] = {{0, {1, 1, 1}, 1}, {0.3f, Tint(0xE8FDFF, pal), 0.8f}, {0.65f, lightA, 0.45f}, {1, Tint(0x7FE9F5, pal), 0.16f}};
        Fill(cv, cube.top[0], cube.top[1], 4, [&](float x, float y, C& c, float& a) {
            const float dx = x - cx, dy = (y - ty) / 0.577f;
            Eval(topG, 4, std::sqrt(dx * dx + dy * dy) / (U * 1.05f), c, a);
        });
        Outline(cv, cube.top[0], cube.top[1], 4, ew, [&](float, float, C& c, float& a) { c = white; a = 1; });
    }
}

inline float Erf(float x) { return (float)std::erf((double)x); }

inline void Beam(Canvas& cv, const Params& p, const Palette& pal)
{
    const float s = p.s, cx = p.cx, w = kBeamW * s, U = kU * s, v = U * 0.577f;
    const float yb = p.cy + kTopY * s;
    if (yb <= 1) return;
    const C haze = Tint(0x7FE9F5, pal), sleeve = Tint(0xA8F7FF, pal), sleeveMid = Tint(0xC8FBFF, pal), coreEdge = Tint(0x8FF0FA, pal);
    const float sw = w * 3.4f, hazeHalf = 96 * s, glowHalf = w * 2.2f, sigma = 14.4f * s, coreSigma = 2.0f * s;
    const Stop sleeveS[] = {{0, sleeve, 0}, {0.3f, sleeve, 0.22f}, {0.5f, sleeveMid, 0.34f}, {0.7f, sleeve, 0.22f}, {1, sleeve, 0}};
    const Stop coreS[] = {{0, coreEdge, 0.55f}, {0.5f, {1, 1, 1}, 1}, {1, coreEdge, 0.55f}};
    const Stop up[] = {{0, {}, 0.25f}, {0.55f, {}, 0.85f}, {1, {}, 1}};
    const Stop upCore[] = {{0, {}, 0.25f}, {0.55f, {}, 0.85f}, {0.965f, {}, 1}, {1, {}, 0.15f}};
    const int x0 = std::max(0, (int)(cx - hazeHalf) - 1), x1 = std::min(cv.w - 1, (int)(cx + hazeHalf) + 1);
    const int y1 = std::min(cv.h, (int)std::ceil(yb));
    const float inner = w / 2 - 1.6f * s;   // the sharp core is 3.2 units narrower than the blurred one
    for (int y = 0; y < y1; y++)
    {
        const float py = y + 0.5f, t = py / yb;
        C dummy;
        float mWide, mCore;
        Eval(up, 3, t, dummy, mWide);
        Eval(upCore, 4, t, dummy, mCore);
        // The last partial row ends at the top face's centre.
        const float rowCov = Clamp01(yb - y);
        for (int x = x0; x <= x1; x++)
        {
            const float px = x + 0.5f, dx = px - cx, adx = std::fabs(dx);
            // The wide parts stop at the top face's outline.
            const bool inFace = adx / U + std::fabs(py - yb) / v <= 1;
            const float mw = (inFace ? 0 : mWide) * rowCov, mc = mCore * rowCov;
            if (mw > 0)
            {
                cv.Over(x, y, haze, 0.24f * Clamp01(1 - adx / hazeHalf) * mw);
                const float g = 0.5f * (Erf((dx + glowHalf) / (sigma * 1.41421f)) - Erf((dx - glowHalf) / (sigma * 1.41421f)));
                cv.Over(x, y, haze, 0.32f * g * mw);
                if (adx < sw / 2)
                {
                    C c;
                    float a;
                    Eval(sleeveS, 5, (dx + sw / 2) / sw, c, a);
                    cv.Over(x, y, c, a * mw);
                }
            }
            if (mc > 0 && adx < w / 2 + 3 * coreSigma)
            {
                C c;
                float a;
                Eval(coreS, 3, (dx + w / 2) / w, c, a);
                const float blur = 0.5f * (Erf((dx + w / 2) / (coreSigma * 1.41421f)) - Erf((dx - w / 2) / (coreSigma * 1.41421f)));
                cv.Over(x, y, c, a * blur * 0.9f * mc);
                const float sharp = Clamp01(inner + 0.5f - adx);
                if (sharp > 0)
                {
                    Eval(coreS, 3, (dx + inner) / (2 * inner), c, a);
                    cv.Over(x, y, c, a * sharp * mc);
                }
                const float line = Clamp01(1.2f * s + 0.5f - adx);
                if (line > 0) cv.Over(x, y, {1, 1, 1}, line * mc);
            }
        }
    }
}

// Light streaks flowing up the core. t: seconds of the animation (0 = where the mock-up put them); `top`: nothing
// above this row (the beam growing when the home screen opens).
inline void Streaks(Canvas& cv, const Params& p, float t = 0, float top = 0)
{
    const float s = p.s, cx = p.cx, w = kBeamW * s;
    const float yb = p.cy + kTopY * s;
    if (yb <= 1) return;
    const Stop upCore[] = {{0, {}, 0.25f}, {0.55f, {}, 0.85f}, {0.965f, {}, 1}, {1, {}, 0.15f}};
    const int y1 = std::min(cv.h, (int)std::ceil(yb));
    Rnd rnd{77};
    for (int i = 0; i < 9; i++)
    {
        float sy = rnd() * std::max(1.0f, yb - 96 * s);
        const float sh = (60 + rnd() * 140) * kMock * s, sdx = (rnd() - 0.5f) * w * 1.6f;
        const float op = 0.35f + rnd() * 0.4f, half = 1.2f * s;
        // Up the beam at 260..520 units a second, wrapping from the top back to the beacon.
        const float speed = (260 + 29.0f * (float)((i * 5) % 9)) * s, span = yb + sh;
        if (t > 0) sy = std::fmod(std::fmod(sy - speed * t + sh, span) + span, span) - sh;
        for (int y = std::max({0, (int)sy, (int)top}); y < std::min(y1, (int)(sy + sh) + 1); y++)
        {
            const float py = y + 0.5f, ty = py / yb, k = (py - sy) / sh;
            if (k < 0 || k > 1) continue;
            C dummy;
            float m;
            Eval(upCore, 4, ty, dummy, m);
            const float a = 0.9f * (1 - std::fabs(k - 0.5f) * 2) * op * m;
            for (int x = (int)(cx + sdx - half - 1); x <= (int)(cx + sdx + half + 1); x++)
            {
                const float cov = Clamp01(half + 0.5f - std::fabs(x + 0.5f - (cx + sdx)));
                if (cov > 0) cv.Over(x, y, {1, 1, 1}, a * cov);
            }
        }
    }
}

// The motes near the beam. t > 0: they rise (40..90 units a second), fading in at the bottom of their band and out
// at its top, then start again from the bottom. `fade` scales them all (0 while the beam is still growing).
inline void Motes(Canvas& cv, const Params& p, const Palette& pal, float t = 0, float fade = 1)
{
    Rnd rnd{5};
    const C glow = Tint(0xA8F7FF, pal), dot = Tint(0xD8FDFF, pal);
    const float s = p.s;
    const float lo = p.cy + (30 - 450) * kMock * s, band = 760 * kMock * s;
    for (int i = 0; i < 60; i++)
    {
        const float r1 = rnd(), r2 = rnd();
        const float x = p.cx + (r1 - 0.5f) * 340 * (0.3f + r2) * kMock * s;
        float k = rnd();
        const float z = (2 + std::floor(rnd() * 3)) * kMock * s;
        float op = (0.2f + rnd() * 0.7f) * fade;
        if (t > 0)
        {
            const float speed = (40 + 50 * (float)((i * 7919) % 100) / 100.0f) * s;
            k = std::fmod(std::fmod(k - speed * t / band, 1.0f) + 1.0f, 1.0f);
            op *= std::sin(3.14159265f * k) * 1.3f;
        }
        const float y = lo + k * band;
        if (op <= 0.002f) continue;
        const float gr = 6 * kMock * s + z;
        for (int yy = (int)(y - gr); yy <= (int)(y + z + gr); yy++)
            for (int xx = (int)(x - gr); xx <= (int)(x + z + gr); xx++)
            {
                const float ex = std::max({x - (xx + 0.5f), (xx + 0.5f) - (x + z), 0.0f});
                const float ey = std::max({y - (yy + 0.5f), (yy + 0.5f) - (y + z), 0.0f});
                const float d = std::sqrt(ex * ex + ey * ey);
                if (d < gr) cv.Over(xx, yy, glow, 0.35f * op * (1 - d / gr) * (1 - d / gr));
                const float cov = Clamp01(std::min(xx + 1.0f, x + z) - std::max((float)xx, x)) * Clamp01(std::min(yy + 1.0f, y + z) - std::max((float)yy, y));
                if (cov > 0) cv.Over(xx, yy, dot, op * cov);
            }
    }
}

// The four buttons ("P-1"): a frame bright on the beam side and fading away from it, a faint fill from the
// beam side, a bar on the beam side and the outline of the icon square. The one under the mouse is stronger.
inline void Plates(Canvas& cv, const Params& p, const Palette& pal)
{
    const C lightA = Tint(0xA8F7FF, pal), white = Tint(0xF2FEFF, pal);
    const float s = p.s;
    for (int i = 0; i < 4; i++)
    {
        const Box b = PlateBox(p, i);
        const bool hov = i == p.hover, right = i % 2;
        // 0 on the beam side, 1 on the far side.
        const auto away = [&](float x) { return Clamp01(right ? (x - b.x) / b.w : (b.x + b.w - x) / b.w); };
        const float fill0 = hov ? 0.22f : 0.07f;
        {
            const float xs[4] = {b.x, b.x + b.w, b.x + b.w, b.x}, ys[4] = {b.y, b.y, b.y + b.h, b.y + b.h};
            Fill(cv, xs, ys, 4, [&](float x, float, C& c, float& a) { c = lightA; a = fill0 * Clamp01(1 - away(x) / 0.75f); });
        }
        const float a0 = hov ? 1.0f : 0.7f;
        const Stop frame[] = {{0, white, a0}, {0.55f, lightA, a0 * 0.35f}, {1, lightA, hov ? 0.25f : 0.06f}};
        const auto frameShade = [&](float x, float, C& c, float& a) { Eval(frame, 3, away(x), c, a); };
        const float lw = 1.5f * kMock * s, in = lw / 2;
        const float xs[4] = {b.x + in, b.x + b.w - in, b.x + b.w - in, b.x + in}, ys[4] = {b.y + in, b.y + in, b.y + b.h - in, b.y + b.h - in};
        Outline(cv, xs, ys, 4, lw, frameShade);
        {
            const float bw = 3 * kMock * s, bx = right ? b.x : b.x + b.w - bw;
            const float bxs[4] = {bx, bx + bw, bx + bw, bx}, bys[4] = {b.y, b.y, b.y + b.h, b.y + b.h};
            Fill(cv, bxs, bys, 4, [&](float, float, C& c, float& a) { c = white; a = hov ? 1.0f : 0.75f; });
        }
        const Box ic = IconBox(p, i);
        {
            const float ixs[4] = {ic.x, ic.x + ic.w, ic.x + ic.w, ic.x}, iys[4] = {ic.y, ic.y, ic.y + ic.h, ic.y + ic.h};
            if (hov) Fill(cv, ixs, iys, 4, [&](float, float, C& c, float& a) { c = lightA; a = 0.18f; });
            const float iw = kMock * s, ii = iw / 2;
            const float oxs[4] = {ic.x + ii, ic.x + ic.w - ii, ic.x + ic.w - ii, ic.x + ii}, oys[4] = {ic.y + ii, ic.y + ii, ic.y + ic.h - ii, ic.y + ic.h - ii};
            Outline(cv, oxs, oys, 4, iw, [&](float, float, C& c, float& a) { c = lightA; a = hov ? 0.9f : 0.4f; });
        }
    }
}

// The veil: dark navy, 88 % at the top, 68 % a little below the middle, 92 % at the bottom.
inline void Veil(Canvas& cv)
{
    const Stop veil[] = {{0, Hex(0x030912), 0.88f}, {0.55f, Hex(0x040E18), 0.68f}, {1, Hex(0x030912), 0.92f}};
    for (int y = 0; y < cv.h; y++)
    {
        C c;
        float a;
        Eval(veil, 3, cv.h > 1 ? (float)y / (cv.h - 1) : 0, c, a);
        for (int x = 0; x < cv.w; x++) cv.Over(x, y, c, a);
    }
}

// Everything but the buttons (depends only on the window, the scale and the accent).
inline void BuildBase(std::vector<uint32_t>& out, const Params& p)
{
    out.assign((size_t)std::max(0, p.w) * std::max(0, p.h), 0u);
    if (p.w <= 0 || p.h <= 0) return;
    Canvas cv{p.w, p.h, out.data()};
    const Palette pal = PaletteOf(p.accent);
    Veil(cv);
    Beacon(cv, p, pal);
    Beam(cv, p, pal);
    Streaks(cv, p);
    Motes(cv, p, pal);
}

// ---- the animation (2026-12-04, author's pick "3 and 5": the beam grows when the home screen opens, its streaks
// flow up and the motes rise) --------------------------------------------------------------------------------
// Premultiplied source-over of one pixel.
inline uint32_t OverPremul(uint32_t src, uint32_t dst)
{
    const uint32_t sa = src >> 24;
    if (sa == 0) return dst;
    if (sa == 255) return src;
    const uint32_t k = 255 - sa;
    uint32_t out = 0;
    for (int sh = 0; sh < 32; sh += 8)
        out |= std::min<uint32_t>(255, ((src >> sh) & 0xFF) + (((dst >> sh) & 0xFF) * k + 127) / 255) << sh;
    return out;
}
// The columns that move: the motes' and the beam's whole width.
inline void AnimatedColumns(const Params& p, int& x0, int& x1)
{
    const float half = std::max(96.0f, 0.5f * 340 * 1.3f * kMock + 12) * p.s + 2;
    x0 = std::clamp((int)std::floor(p.cx - half), 0, std::max(0, p.w));
    x1 = std::clamp((int)std::ceil(p.cx + half), 0, std::max(0, p.w));
}
// The parts that do not move: `under` the veil and the beacon, `beam` the beam's body alone (over nothing),
// `plates` the buttons alone (over nothing).
struct Layers { std::vector<uint32_t> under, beam, plates; };
inline void BuildLayers(Layers& L, const Params& p)
{
    const size_t n = (size_t)std::max(0, p.w) * std::max(0, p.h);
    L.under.assign(n, 0u); L.beam.assign(n, 0u);
    if (!n) return;
    const Palette pal = PaletteOf(p.accent);
    Canvas u{p.w, p.h, L.under.data()};
    Veil(u);
    Beacon(u, p, pal);
    Canvas b{p.w, p.h, L.beam.data()};
    Beam(b, p, pal);
}
inline void BuildPlates(Layers& L, const Params& p)
{
    L.plates.assign((size_t)std::max(0, p.w) * std::max(0, p.h), 0u);
    if (L.plates.empty()) return;
    Canvas c{p.w, p.h, L.plates.data()};
    Plates(c, p, PaletteOf(p.accent));
}
constexpr float kGrowSeconds = 0.6f;
// One frame, `t` seconds after the home screen opened, into `out` (the window's size). Every column is written when
// `all`; otherwise only the animated ones (the rest is already there from an earlier frame of the same layers).
inline void Frame(std::vector<uint32_t>& out, const Layers& L, const Params& p, float t, bool all)
{
    const size_t n = (size_t)std::max(0, p.w) * std::max(0, p.h);
    if (!n || L.under.size() != n || L.beam.size() != n || L.plates.size() != n) return;
    if (out.size() != n) { out.assign(n, 0u); all = true; }
    int x0 = 0, x1 = p.w;
    if (!all) AnimatedColumns(p, x0, x1);
    const float grow = Clamp01(t / kGrowSeconds), ease = 1 - (1 - grow) * (1 - grow) * (1 - grow);
    const float yb = p.cy + kTopY * p.s, top = yb * (1 - ease);
    for (int y = 0; y < p.h; y++)
    {
        const size_t row = (size_t)y * p.w;
        const bool beamRow = y >= top;
        for (int x = x0; x < x1; x++)
            out[row + x] = beamRow ? OverPremul(L.beam[row + x], L.under[row + x]) : L.under[row + x];
    }
    Canvas cv{p.w, p.h, out.data()};
    cv.clip0 = x0; cv.clip1 = x1;
    const Palette pal = PaletteOf(p.accent);
    if (grow < 1)   // the growing tip
    {
        const C tip = Tint(0xC8FBFF, pal);
        const Stop glow[] = {{0, {1, 1, 1}, 0.9f}, {0.4f, tip, 0.45f}, {1, tip, 0}};
        Radial(cv, p.cx, top, 26 * p.s, 26 * p.s, glow, 3, 1 - grow * 0.5f);
    }
    Streaks(cv, p, std::max(t, 1e-3f), top);
    Motes(cv, p, pal, std::max(t, 1e-3f), Clamp01((t - kGrowSeconds * 0.5f) / kGrowSeconds));
    for (int y = 0; y < p.h; y++)
    {
        const size_t row = (size_t)y * p.w;
        for (int x = x0; x < x1; x++) out[row + x] = OverPremul(L.plates[row + x], out[row + x]);
    }
}
inline void AddPlates(std::vector<uint32_t>& art, const Params& p)
{
    if (p.w <= 0 || p.h <= 0 || art.size() != (size_t)p.w * p.h) return;
    Canvas cv{p.w, p.h, art.data()};
    Plates(cv, p, PaletteOf(p.accent));
}
inline void Build(std::vector<uint32_t>& out, const Params& p)
{
    BuildBase(out, p);
    AddPlates(out, p);
}

}  // namespace HomeArt
