#pragma once
// The launcher's loading screen (author, 2026-12-15: "読み込みいいね", animation approved): a navy night sky, a thin
// glowing clock face, twinkling stars and dotted rays. Drawn in software into an opaque 0x00RRGGBB buffer so it
// does not need Direct2D; the text (numerals aside) is drawn on top by the launcher with GDI.
//
// progress: 0..1 for a known percent, or < 0 when nothing reports one (a short arc then circles the face).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace LoadingClock
{
constexpr double kPi = 3.14159265358979323846;

struct Canvas
{
    int w = 0, h = 0;
    std::vector<float> r, g, b;   // linear-ish 0..1 colour, clamped when packed
    void Reset(int width, int height)
    {
        w = width;
        h = height;
        r.assign(static_cast<size_t>(w) * h, 0.f);
        g = r;
        b = r;
    }
    void Add(int x, int y, float a, float cr, float cg, float cb)
    {
        if (x < 0 || y < 0 || x >= w || y >= h || a <= 0.f) return;
        const size_t i = static_cast<size_t>(y) * w + x;
        r[i] += a * cr;
        g[i] += a * cg;
        b[i] += a * cb;
    }
};

// Light along a shape: a sharp core of `width` plus a soft glow `glow` pixels wide, added onto the canvas.
inline float Light(float distance, float width, float glow, float glowAmount)
{
    const float core = std::clamp(width * 0.5f + 0.5f - distance, 0.f, 1.f);
    const float soft = glow > 0 ? glowAmount * std::exp(-(distance * distance) / (glow * glow)) : 0.f;
    return core + soft;
}

struct Color { float r, g, b; };
constexpr Color kWhite{1.f, 1.f, 1.f};
constexpr Color kCyan{0.50f, 0.83f, 1.f};

inline void Line(Canvas& c, double x1, double y1, double x2, double y2, float width, float alpha, Color col,
                 float glow = 0, float glowAmount = 0, double dash = 0, double gap = 0)
{
    const float pad = width + glow * 2 + 2;
    const int x0 = std::max(0, static_cast<int>(std::floor(std::min(x1, x2) - pad)));
    const int xN = std::min(c.w - 1, static_cast<int>(std::ceil(std::max(x1, x2) + pad)));
    const int y0 = std::max(0, static_cast<int>(std::floor(std::min(y1, y2) - pad)));
    const int yN = std::min(c.h - 1, static_cast<int>(std::ceil(std::max(y1, y2) + pad)));
    const double dx = x2 - x1, dy = y2 - y1, len2 = dx * dx + dy * dy, len = std::sqrt(len2);
    if (len2 <= 0) return;
    for (int y = y0; y <= yN; ++y)
        for (int x = x0; x <= xN; ++x)
        {
            const double px = x + 0.5 - x1, py = y + 0.5 - y1;
            double t = (px * dx + py * dy) / len2;
            t = std::clamp(t, 0.0, 1.0);
            if (dash > 0)
            {
                const double along = std::fmod(t * len, dash + gap);
                if (along > dash) continue;
            }
            const double ex = px - t * dx, ey = py - t * dy;
            const float a = Light(static_cast<float>(std::sqrt(ex * ex + ey * ey)), width, glow, glowAmount) * alpha;
            c.Add(x, y, a, col.r, col.g, col.b);
        }
}

// A ring (or, with from/to, an arc measured clockwise from 12 o'clock in radians).
inline void Ring(Canvas& c, double cx, double cy, double radius, float width, float alpha, Color col, float glow = 0,
                 float glowAmount = 0, double from = 0, double to = 2 * kPi)
{
    const float pad = width + glow * 2 + 2;
    const int x0 = std::max(0, static_cast<int>(cx - radius - pad)), xN = std::min(c.w - 1, static_cast<int>(cx + radius + pad));
    const int y0 = std::max(0, static_cast<int>(cy - radius - pad)), yN = std::min(c.h - 1, static_cast<int>(cy + radius + pad));
    const bool full = to - from >= 2 * kPi - 1e-6;
    for (int y = y0; y <= yN; ++y)
        for (int x = x0; x <= xN; ++x)
        {
            const double px = x + 0.5 - cx, py = y + 0.5 - cy;
            const double d = std::sqrt(px * px + py * py);
            if (std::fabs(d - radius) > pad) continue;
            if (!full)
            {
                double a = std::atan2(px, -py);   // 0 at 12 o'clock, clockwise
                if (a < 0) a += 2 * kPi;
                double f = std::fmod(from, 2 * kPi);
                if (f < 0) f += 2 * kPi;
                double rel = a - f;
                if (rel < 0) rel += 2 * kPi;
                if (rel > to - from) continue;
            }
            c.Add(x, y, Light(static_cast<float>(std::fabs(d - radius)), width, glow, glowAmount) * alpha, col.r, col.g, col.b);
        }
}

inline void Dot(Canvas& c, double cx, double cy, double radius, float alpha, Color col, float glow = 0, float glowAmount = 0)
{
    const float pad = static_cast<float>(radius) + glow * 2 + 2;
    for (int y = std::max(0, static_cast<int>(cy - pad)); y <= std::min(c.h - 1, static_cast<int>(cy + pad)); ++y)
        for (int x = std::max(0, static_cast<int>(cx - pad)); x <= std::min(c.w - 1, static_cast<int>(cx + pad)); ++x)
        {
            const double px = x + 0.5 - cx, py = y + 0.5 - cy;
            const float d = static_cast<float>(std::max(0.0, std::sqrt(px * px + py * py) - radius));
            c.Add(x, y, Light(d, 1.f, glow, glowAmount) * alpha, col.r, col.g, col.b);
        }
}

// A four-pointed sparkle: two thin tapering diamonds and a glow.
inline void Sparkle(Canvas& c, double cx, double cy, double size, float alpha)
{
    const int pad = static_cast<int>(size * 1.6) + 2;
    for (int y = std::max(0, static_cast<int>(cy) - pad); y <= std::min(c.h - 1, static_cast<int>(cy) + pad); ++y)
        for (int x = std::max(0, static_cast<int>(cx) - pad); x <= std::min(c.w - 1, static_cast<int>(cx) + pad); ++x)
        {
            const double px = std::fabs(x + 0.5 - cx) / size, py = std::fabs(y + 0.5 - cy) / size;
            // inside the star when px*py small and px+py within the arms
            const double arm = std::min(px * 5.5 + py, py * 5.5 + px);
            float a = static_cast<float>(std::clamp((1.0 - arm) * size * 0.9, 0.0, 1.0));
            const double rr = px * px + py * py;
            a += static_cast<float>(0.35 * std::exp(-rr * 9.0));
            c.Add(x, y, a * alpha, 1.f, 1.f, 1.f);
        }
}

struct Frame
{
    double t = 0;          // seconds since the screen appeared
    double progress = -1;  // 0..1, or < 0 for "no percent"
};

// The clock's centre and scale for a canvas: authored at 960x600 like the mock-up.
struct Layout
{
    double s, cx, cy;
};
inline Layout LayoutFor(int w, int h)
{
    const double s = std::min(w / 960.0, h / 600.0);
    return Layout{s, w / 2.0, h * 0.45};
}

// Where the numerals go (the launcher draws them with GDI): angle measured clockwise from 12.
inline void NumeralPoint(int w, int h, int index, double& x, double& y)
{
    const Layout L = LayoutFor(w, h);
    const double a = index * kPi / 6;
    x = L.cx + std::sin(a) * 150 * L.s;
    y = L.cy - std::cos(a) * 150 * L.s;
}

inline void Render(Canvas& c, int w, int h, const Frame& f)
{
    c.Reset(w, h);
    const Layout L = LayoutFor(w, h);
    const double s = L.s, cx = L.cx, cy = L.cy, T = f.t;
    // Sky: a radial gradient from #1b3f66 in the middle to #050b18 at the edges, plus a soft horizontal band.
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            const double nx = (x - w * 0.5) / (w * 0.5), ny = (y - h * 0.55) / (h * 0.5);
            const double d = std::min(1.0, std::sqrt(nx * nx + ny * ny));
            const double k1 = std::clamp(d / 0.45, 0.0, 1.0), k2 = std::clamp((d - 0.45) / 0.55, 0.0, 1.0);
            float r = d < 0.45 ? static_cast<float>(27 + (11 - 27) * k1) : static_cast<float>(11 + (5 - 11) * k2);
            float g = d < 0.45 ? static_cast<float>(63 + (26 - 63) * k1) : static_cast<float>(26 + (11 - 26) * k2);
            float b = d < 0.45 ? static_cast<float>(102 + (51 - 102) * k1) : static_cast<float>(51 + (24 - 51) * k2);
            const double by = (y - cy) / (70 * s), bx = (x - w * 0.5) / (w * 0.5);
            const float band = static_cast<float>((0.22 + 0.04 * std::sin(T * 0.8)) * std::exp(-by * by) * (1 - bx * bx));
            const size_t i = static_cast<size_t>(y) * w + x;
            c.r[i] = r / 255.f + band * 0.36f;
            c.g[i] = g / 255.f + band * 0.75f;
            c.b[i] = b / 255.f + band * 0.93f;
        }
    // Stars, each twinkling at its own pace (a fixed seed, so they do not jump between frames).
    unsigned seed = 7;
    auto rnd = [&seed] { seed = (seed * 9301 + 49297) % 233280; return seed / 233280.0; };
    for (int i = 0; i < 140; ++i)
    {
        const double x = rnd() * w, y = rnd() * h, r = (rnd() * 1.2 + 0.2) * s, o = rnd() * 0.7 + 0.2, ph = rnd() * 6.28, sp = rnd() * 2 + 1;
        Dot(c, x, y, r * 0.6, static_cast<float>(o * (0.55 + 0.45 * std::sin(T * sp + ph))), kWhite);
    }
    const double sparks[8][3] = {{90, 80, 9}, {880, 120, 8}, {120, 420, 7}, {850, 470, 10}, {300, 60, 5}, {700, 540, 6}, {60, 250, 5}, {920, 320, 6}};
    for (const auto& p : sparks)
    {
        const double x = cx + (p[0] - 480) * s, y = cy + (p[1] - 270) * s;
        Sparkle(c, x, y, p[2] * s, static_cast<float>(0.6 + 0.4 * std::sin(T * 1.7 + p[0] * 0.01)));
    }
    // Dotted rays, turning very slowly.
    for (int i = 0; i < 36; ++i)
    {
        const double a = i * kPi / 18 + T * 0.03;
        Line(c, cx + std::cos(a) * 260 * s, cy + std::sin(a) * 260 * s, cx + std::cos(a) * 460 * s, cy + std::sin(a) * 460 * s,
             1.f, 0.22f, Color{0.81f, 0.9f, 1.f}, 0, 0, 1 * s, 5 * s);
    }
    // Rings.
    const double rings[4][2] = {{200, 1.0}, {176, 0.65}, {120, 0.65}, {60, 0.5}};
    for (const auto& r : rings) Ring(c, cx, cy, r[0] * s, static_cast<float>(r[1] * std::max(1.0, s)), 0.75f, kWhite, 3.f * static_cast<float>(s), 0.25f);
    // Progress: the arc from 12 o'clock; without a percent a short arc circles the face.
    double head;
    if (f.progress >= 0)
    {
        const double p = std::clamp(f.progress, 0.0, 1.0);
        head = p * 2 * kPi;
        if (p > 0) Ring(c, cx, cy, 200 * s, 2.f * static_cast<float>(std::max(1.0, s)), 0.95f, kCyan, 5.f * static_cast<float>(s), 0.45f, 0, head);
    }
    else
    {
        head = std::fmod(T * 1.4, 2 * kPi);
        Ring(c, cx, cy, 200 * s, 2.f * static_cast<float>(std::max(1.0, s)), 0.95f, kCyan, 5.f * static_cast<float>(s), 0.45f, head - 1.1, head);
    }
    // Minute ticks and the short marks between the numerals.
    for (int i = 0; i < 60; ++i)
    {
        const double a = i * kPi / 30, l = (i % 5 ? 5 : 12) * s;
        Line(c, cx + std::sin(a) * 120 * s, cy - std::cos(a) * 120 * s, cx + std::sin(a) * (120 * s - l), cy - std::cos(a) * (120 * s - l),
             static_cast<float>((i % 5 ? 0.6 : 1.0) * std::max(1.0, s)), i % 5 ? 0.45f : 0.85f, kWhite);
    }
    for (int i = 0; i < 12; ++i)
    {
        const double a = i * kPi / 6 + kPi / 12;
        Line(c, cx + std::sin(a) * 176 * s, cy - std::cos(a) * 176 * s, cx + std::sin(a) * 200 * s, cy - std::cos(a) * 200 * s, 1.f, 0.7f, kWhite);
    }
    // Small orbit circles on the outer ring, and the light at the arc's head.
    Ring(c, cx + std::sin(-0.73) * 200 * s, cy - std::cos(-0.73) * 200 * s, 11 * s, 0.9f, 1.f, kWhite, 2.f, 0.3f);
    Ring(c, cx + std::sin(2.17) * 200 * s, cy - std::cos(2.17) * 200 * s, 11 * s, 0.9f, 1.f, kWhite, 2.f, 0.3f);
    Dot(c, cx + std::sin(head) * 200 * s, cy - std::cos(head) * 200 * s, 4 * s, 1.f, Color{0.75f, 0.92f, 1.f}, 6.f * static_cast<float>(s), 0.6f);
    // Hands: slender, a lance tip, a ring near the tip and a small counterweight ring.
    auto hand = [&](double ang, double len, double ring) {
        auto P = [&](double a, double r) { return std::pair<double, double>{cx + std::sin(a) * r * s, cy - std::cos(a) * r * s}; };
        const auto [bx, by] = P(ang + kPi, 22);
        const auto [rx, ry] = P(ang, len - ring);
        const auto [tx, ty] = P(ang, len + 14);
        const float wd = static_cast<float>(1.1 * std::max(1.0, s));
        Line(c, bx, by, rx, ry, wd, 1.f, kWhite, 2.5f, 0.35f);
        Ring(c, rx, ry, 7 * s, wd, 1.f, kWhite, 2.5f, 0.35f);
        Line(c, rx, ry, tx, ty, wd, 1.f, kWhite, 2.5f, 0.35f);
        // the lance: a thin diamond, drawn as a few lines narrowing to the tip
        for (int k = -2; k <= 2; ++k)
        {
            const auto [lx, ly] = P(ang + k * 0.0065, len - 14);
            Line(c, lx, ly, tx, ty, 1.f, 1.f, kWhite);
            const auto [mx, my] = P(ang, len - 22);
            Line(c, mx, my, lx, ly, 1.f, 0.8f, kWhite);
        }
        Ring(c, bx, by, 3.5 * s, 1.f, 1.f, kWhite, 2.f, 0.3f);
    };
    hand(0.35 + T * 0.12, 92, 26);
    hand(f.progress >= 0 ? std::clamp(f.progress, 0.0, 1.0) * 2 * kPi : T * 0.5, 150, 40);
    Sparkle(c, cx, cy, (16 + 3 * std::sin(T * 2)) * s, 1.f);
    Dot(c, cx, cy, 2.5 * s, 1.f, kWhite);
    // Side orbits with a light going round.
    Ring(c, cx - 410 * s, cy - 70 * s, 46 * s, 1.f, 0.6f, kWhite);
    Dot(c, cx - 410 * s + 46 * s * std::cos(T * 0.9), cy - 70 * s + 46 * s * std::sin(T * 0.9), 3 * s, 1.f, kWhite, 4.f, 0.5f);
    Ring(c, cx + 432 * s, cy + 110 * s, 60 * s, 1.f, 0.5f, kWhite);
    Dot(c, cx + 432 * s + 60 * s * std::cos(-T * 0.6 + 1), cy + 110 * s + 60 * s * std::sin(-T * 0.6 + 1), 3 * s, 1.f, kWhite, 4.f, 0.5f);
}

// Packs the canvas into 0x00RRGGBB pixels (a top-down 32-bit DIB).
inline void Pack(const Canvas& c, uint32_t* out)
{
    const size_t n = static_cast<size_t>(c.w) * c.h;
    for (size_t i = 0; i < n; ++i)
    {
        const auto q = [](float v) { return static_cast<uint32_t>(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); };
        out[i] = (q(c.r[i]) << 16) | (q(c.g[i]) << 8) | q(c.b[i]);
    }
}
}  // namespace LoadingClock
