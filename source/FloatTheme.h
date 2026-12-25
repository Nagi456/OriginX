#pragma once
// Floating Panels themes: colours and the images the pack ships (panel, slot, selected slot, decoration).
// Everything is drawn here, nothing is copied from the game. Images are 4 px per UI unit; the pack's
// texture .json gives base_size and nineslice_size in UI units so the game scales them down
// (like the game's own textures/ui/cell_image: a 10×10 png with base_size [5,5]).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <tuple>
#include <vector>

namespace FloatTheme {

enum class Id : int { Classic, ClassicDark, Sakura, Ocean, Amethyst, Ember, Frost, Glass, Neon, Aurora, Count };
enum class Deco { None, Petals, Bubbles, Sparkles, Embers, Flakes };

struct Style {
    uint32_t fillTop, fillBottom, border, glow, slotFill, slotBorder, accent, text;
    int radius;   // UI units
    bool bevel;   // the game's classic light top-left / dark bottom-right edge
    Deco deco;
};

struct Image {
    int w = 0, h = 0, slice = 0;  // slice in pixels (nine-slice margin)
    std::vector<uint32_t> rgba;   // row-major 0xAARRGGBB
};

inline constexpr int kPx = 4;  // pixels per UI unit

inline const wchar_t* Name(Id t)
{
    switch (t) {
    case Id::Classic: return L"Classic";
    case Id::ClassicDark: return L"Classic Dark";
    case Id::Sakura: return L"Sakura";
    case Id::Ocean: return L"Ocean";
    case Id::Amethyst: return L"Amethyst";
    case Id::Ember: return L"Ember";
    case Id::Frost: return L"Frost";
    case Id::Glass: return L"Glass";
    case Id::Neon: return L"Neon";
    case Id::Aurora: return L"Aurora";
    default: return L"Sakura";
    }
}

inline Id Clamp(int v)
{
    return v >= 0 && v < static_cast<int>(Id::Count) ? static_cast<Id>(v) : Id::Sakura;
}

inline const Style& Of(Id t)
{
    static const Style styles[] = {
        {0xFFC6C6C6, 0xFFC6C6C6, 0xFF1E1E1E, 0x00000000, 0xFF8B8B8B, 0xFF373737, 0xFFFFFFFF, 0xFF3F3F3F, 1, true, Deco::None},
        {0xFF3A3A3E, 0xFF3A3A3E, 0xFF0E0E10, 0x00000000, 0xFF26262A, 0xFF121214, 0xFFFFFFFF, 0xFFE0E0E0, 1, true, Deco::None},
        {0xFFFDE6EE, 0xFFF6D0DE, 0xFFFFFFFF, 0x40D678A0, 0xFFF3C7D7, 0x47AA5078, 0xFFFF5F9E, 0xFF5B3A48, 6, false, Deco::Petals},
        {0xD112465C, 0xDB0A2C42, 0xFF78D8EE, 0x595AD2F0, 0x1A78D2EB, 0x4D8CE1F5, 0xFF9CF0FF, 0xFFE8FBFF, 5, false, Deco::Bubbles},
        {0xDB5C428C, 0xE63C2A62, 0xFFC9A6FF, 0x73BE8CFF, 0x8C281846, 0x59C8A0FF, 0xFFE2C6FF, 0xFFF3E8FF, 6, false, Deco::Sparkles},
        {0xE63C160E, 0xEB240C08, 0xFFFF8A3D, 0x73FF7828, 0x1AFF8C3C, 0x59FF9650, 0xFFFFB15C, 0xFFFFE2C4, 4, false, Deco::Embers},
        {0xCCE1F0FF, 0xD1BED7F5, 0xFFFFFFFF, 0x7378A0DC, 0x73FFFFFF, 0x7378A0DC, 0xFF5AA9FF, 0xFF2C4466, 6, false, Deco::Flakes},
        {0x42FFFFFF, 0x24FFFFFF, 0xBFFFFFFF, 0x00000000, 0x29FFFFFF, 0x73FFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 7, false, Deco::None},
        {0xE0080614, 0xE0080614, 0xFFFF3DF2, 0x8CFF3DF2, 0x1222E6FF, 0xA622E6FF, 0xFF22E6FF, 0xFF7FFCFF, 3, false, Deco::None},
        {0xD628786E, 0xDB6E3C96, 0xFF9FF5D8, 0x5978FFC8, 0x590A1428, 0x59AAFFE1, 0xFFB8FFE4, 0xFFEAFFF6, 7, false, Deco::Sparkles},
    };
    return styles[static_cast<int>(Clamp(static_cast<int>(t)))];
}

namespace detail {

struct Rgba { float r = 0, g = 0, b = 0, a = 0; };  // straight alpha, 0..1

inline Rgba From(uint32_t c)
{
    return {((c >> 16) & 0xFF) / 255.0f, ((c >> 8) & 0xFF) / 255.0f, (c & 0xFF) / 255.0f, ((c >> 24) & 0xFF) / 255.0f};
}

inline uint32_t To(const Rgba& p)
{
    auto q = [](float v) { return static_cast<uint32_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    return (q(p.a) << 24) | (q(p.r) << 16) | (q(p.g) << 8) | q(p.b);
}

inline Rgba Lerp(const Rgba& a, const Rgba& b, float t)
{
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

// Source-over with an extra coverage factor.
inline void Over(Rgba& dst, const Rgba& src, float coverage)
{
    const float sa = src.a * std::clamp(coverage, 0.0f, 1.0f);
    if (sa <= 0) return;
    const float oa = sa + dst.a * (1 - sa);
    if (oa <= 0) { dst = {}; return; }
    dst.r = (src.r * sa + dst.r * dst.a * (1 - sa)) / oa;
    dst.g = (src.g * sa + dst.g * dst.a * (1 - sa)) / oa;
    dst.b = (src.b * sa + dst.b * dst.a * (1 - sa)) / oa;
    dst.a = oa;
}

// Signed distance to a rounded rectangle [x0,x1)×[y0,y1) with corner radius r (negative inside).
inline float RoundRectDistance(float px, float py, float x0, float y0, float x1, float y1, float r)
{
    const float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
    const float hx = (x1 - x0) / 2 - r, hy = (y1 - y0) / 2 - r;
    const float qx = std::fabs(px - cx) - hx, qy = std::fabs(py - cy) - hy;
    const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
}

// Fraction of the pixel inside the shape, from a 4×4 sub-sample.
template <class F>
inline float Coverage(int x, int y, F inside)
{
    int n = 0;
    for (int sy = 0; sy < 4; ++sy)
        for (int sx = 0; sx < 4; ++sx)
            if (inside(x + (sx + 0.5f) / 4.0f, y + (sy + 0.5f) / 4.0f)) ++n;
    return n / 16.0f;
}

inline Image Finish(int w, int h, int slice, const std::vector<Rgba>& px)
{
    Image img;
    img.w = w; img.h = h; img.slice = slice;
    img.rgba.reserve(px.size());
    for (const Rgba& p : px) img.rgba.push_back(p.a <= 0 ? 0u : To(p));
    return img;
}

inline Rgba Lighter(const Rgba& c, float t) { Rgba w{1, 1, 1, c.a}; return Lerp(c, w, t); }
inline Rgba Darker(const Rgba& c, float t) { Rgba b{0, 0, 0, c.a}; return Lerp(c, b, t); }

// A rounded box (fill + border ring), anti-aliased. Gradient runs top→bottom over the box.
inline void Box(std::vector<Rgba>& px, int w, int h, float x0, float y0, float x1, float y1, float r, float borderW,
                const Rgba& top, const Rgba& bottom, const Rgba& border)
{
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const float inside = Coverage(x, y, [&](float fx, float fy) {
                return RoundRectDistance(fx, fy, x0, y0, x1, y1, r) <= 0; });
            if (inside <= 0) continue;
            const float inner = Coverage(x, y, [&](float fx, float fy) {
                return RoundRectDistance(fx, fy, x0, y0, x1, y1, r) <= -borderW; });
            const float t = std::clamp(((y + 0.5f) - y0) / std::max(1.0f, (y1 - y0)), 0.0f, 1.0f);
            Rgba fill = Lerp(top, bottom, t);
            Rgba& d = px[static_cast<size_t>(y) * w + x];
            Rgba pixel{};
            Over(pixel, border, 1.0f);
            if (inner > 0) {
                // Mix the fill in by inner coverage over the border colour.
                Rgba mixed = Lerp(border, fill, inner);
                pixel = mixed;
            }
            Over(d, pixel, inside);
        }
}

// The game's classic look: square box, dark outline, light top-left and dark bottom-right edge.
inline void BevelBox(std::vector<Rgba>& px, int w, int x0, int y0, int x1, int y1, int edge, const Rgba& fill,
                     const Rgba& outline, const Rgba& light, const Rgba& dark, int outlineW)
{
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            Rgba c = fill;
            const int l = x - x0, t = y - y0, r = x1 - 1 - x, b = y1 - 1 - y;
            const int m = std::min(std::min(l, t), std::min(r, b));
            if (m < outlineW) c = outline;
            else if (m < outlineW + edge) {
                if (l < outlineW + edge && t < outlineW + edge && (l + t) < (r + b)) c = light;
                else if (l < outlineW + edge || t < outlineW + edge) c = (std::min(l, t) <= std::min(r, b)) ? light : dark;
                else c = dark;
            }
            px[static_cast<size_t>(y) * w + x] = c;
        }
}

}  // namespace detail

inline Image Panel(Id t)
{
    using namespace detail;
    const Style& s = Of(t);
    const int slice = (s.radius + 3) * kPx;
    const int w = 2 * slice + 4, h = w;
    std::vector<Rgba> px(static_cast<size_t>(w) * h);
    const Rgba top = From(s.fillTop), bottom = From(s.fillBottom), border = From(s.border);
    if (s.bevel) {
        // Square, opaque to the corner (the game's dialog edge).
        BevelBox(px, w, 0, 0, w, h, 2 * kPx, top, border, Lighter(top, 0.65f), Darker(top, 0.45f), kPx);
        return Finish(w, h, slice, px);
    }
    const Rgba glow = From(s.glow);
    const float margin = glow.a > 0 ? 3.0f * kPx : 0.0f;
    const float r = static_cast<float>(s.radius * kPx);
    const float x0 = margin, y0 = margin, x1 = w - margin, y1 = h - margin;
    if (glow.a > 0) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const float d = RoundRectDistance(x + 0.5f, y + 0.5f, x0, y0, x1, y1, r);
                if (d <= 0 || d >= margin) continue;
                const float k = 1.0f - d / margin;
                Rgba g = glow;
                g.a = glow.a * k * k;
                px[static_cast<size_t>(y) * w + x] = g;
            }
    }
    // The body's gradient runs over the whole body so the stretched middle is the mid-height colour.
    Box(px, w, h, x0, y0, x1, y1, r, static_cast<float>(kPx), top, bottom, border);
    // A thin light line under the top border for depth (not on the opaque light themes, it would vanish).
    return Finish(w, h, slice, px);
}

namespace detail {
inline std::vector<Rgba> SlotPixels(const Style& s)
{
    const int w = 18 * kPx;
    std::vector<Rgba> px(static_cast<size_t>(w) * w);
    const Rgba fill = From(s.slotFill), border = From(s.slotBorder);
    if (s.bevel) {
        // The game's slot: dark top-left, light bottom-right, 1 unit each.
        for (int y = 0; y < w; ++y)
            for (int x = 0; x < w; ++x) {
                Rgba c = fill;
                const int l = x, t = y, r = w - 1 - x, b = w - 1 - y;
                if (l < kPx || t < kPx) c = (l < kPx && b < kPx) || (t < kPx && r < kPx) ? fill : border;
                else if (r < kPx || b < kPx) c = Lighter(fill, 1.0f);
                px[static_cast<size_t>(y) * w + x] = c;
            }
        return px;
    }
    const float r = static_cast<float>(std::min(s.radius, 3) * kPx);
    Box(px, w, w, 0.5f * kPx, 0.5f * kPx, w - 0.5f * kPx, w - 0.5f * kPx, r, static_cast<float>(kPx), fill, fill, border);
    return px;
}
}  // namespace detail

inline Image Slot(Id t)
{
    const int w = 18 * kPx;
    return detail::Finish(w, w, kPx * 2, detail::SlotPixels(Of(t)));
}

inline Image Selected(Id t)
{
    using namespace detail;
    const Style& s = Of(t);
    const int w = 18 * kPx;
    std::vector<Rgba> px = SlotPixels(s);
    const Rgba accent = From(s.accent);
    const float r = s.bevel ? 0.0f : static_cast<float>(std::min(s.radius, 3) * kPx);
    const float ring = 1.5f * kPx;
    for (int y = 0; y < w; ++y)
        for (int x = 0; x < w; ++x) {
            const float c = Coverage(x, y, [&](float fx, float fy) {
                const float d = RoundRectDistance(fx, fy, 0, 0, static_cast<float>(w), static_cast<float>(w), r);
                return d <= 0 && d > -ring; });
            if (c > 0) Over(px[static_cast<size_t>(y) * w + x], accent, c);
        }
    return Finish(w, w, kPx * 2, px);
}

namespace detail {
inline void Disc(std::vector<Rgba>& px, int w, float cx, float cy, float rad, const Rgba& c)
{
    for (int y = std::max(0, static_cast<int>(cy - rad - 1)); y < std::min(w, static_cast<int>(cy + rad + 2)); ++y)
        for (int x = std::max(0, static_cast<int>(cx - rad - 1)); x < std::min(w, static_cast<int>(cx + rad + 2)); ++x) {
            const float k = Coverage(x, y, [&](float fx, float fy) {
                return (fx - cx) * (fx - cx) + (fy - cy) * (fy - cy) <= rad * rad; });
            if (k > 0) Over(px[static_cast<size_t>(y) * w + x], c, k);
        }
}

inline void Ellipse(std::vector<Rgba>& px, int w, float cx, float cy, float rx, float ry, float angle, const Rgba& c)
{
    const float ca = std::cos(angle), sa = std::sin(angle);
    const float m = std::max(rx, ry) + 1;
    for (int y = std::max(0, static_cast<int>(cy - m)); y < std::min(w, static_cast<int>(cy + m + 1)); ++y)
        for (int x = std::max(0, static_cast<int>(cx - m)); x < std::min(w, static_cast<int>(cx + m + 1)); ++x) {
            const float k = Coverage(x, y, [&](float fx, float fy) {
                const float dx = fx - cx, dy = fy - cy;
                const float u = (dx * ca + dy * sa) / rx, v = (-dx * sa + dy * ca) / ry;
                return u * u + v * v <= 1; });
            if (k > 0) Over(px[static_cast<size_t>(y) * w + x], c, k);
        }
}

inline void Line(std::vector<Rgba>& px, int w, float ax, float ay, float bx, float by, float half, const Rgba& c)
{
    const float minx = std::min(ax, bx) - half - 1, maxx = std::max(ax, bx) + half + 1;
    const float miny = std::min(ay, by) - half - 1, maxy = std::max(ay, by) + half + 1;
    const float vx = bx - ax, vy = by - ay, len2 = std::max(1e-4f, vx * vx + vy * vy);
    for (int y = std::max(0, static_cast<int>(miny)); y < std::min(w, static_cast<int>(maxy) + 1); ++y)
        for (int x = std::max(0, static_cast<int>(minx)); x < std::min(w, static_cast<int>(maxx) + 1); ++x) {
            const float k = Coverage(x, y, [&](float fx, float fy) {
                const float t = std::clamp(((fx - ax) * vx + (fy - ay) * vy) / len2, 0.0f, 1.0f);
                const float dx = fx - (ax + vx * t), dy = fy - (ay + vy * t);
                return dx * dx + dy * dy <= half * half; });
            if (k > 0) Over(px[static_cast<size_t>(y) * w + x], c, k);
        }
}

inline void Star(std::vector<Rgba>& px, int w, float cx, float cy, float rad, const Rgba& c)
{
    // Four-point sparkle: two thin diamonds and a bright core.
    for (int y = 0; y < w; ++y)
        for (int x = 0; x < w; ++x) {
            const float k = Coverage(x, y, [&](float fx, float fy) {
                const float dx = std::fabs(fx - cx), dy = std::fabs(fy - cy);
                return dx / rad + dy / (rad * 0.22f) <= 1 || dy / rad + dx / (rad * 0.22f) <= 1; });
            if (k > 0) Over(px[static_cast<size_t>(y) * w + x], c, k);
        }
    Rgba core = Lighter(c, 0.6f);
    Disc(px, w, cx, cy, rad * 0.16f, core);
}
}  // namespace detail

inline Image Decoration(Id t)
{
    using namespace detail;
    const Style& s = Of(t);
    if (s.deco == Deco::None) return {};
    const int w = 16 * kPx;
    std::vector<Rgba> px(static_cast<size_t>(w) * w);
    const Rgba accent = From(s.accent);
    const float pi = 3.14159265f;
    switch (s.deco) {
    case Deco::Petals: {
        // A cherry blossom: five petals around a light centre, plus two loose petals.
        Rgba petal = Lighter(accent, 0.35f), deep = accent, centre = From(0xFFFFF2C2);
        const float cx = 26, cy = 26;
        for (int i = 0; i < 5; ++i) {
            const float a = -pi / 2 + i * 2 * pi / 5;
            Ellipse(px, w, cx + std::cos(a) * 9.5f, cy + std::sin(a) * 9.5f, 9.0f, 6.5f, a, petal);
        }
        Disc(px, w, cx, cy, 5.0f, deep);
        Disc(px, w, cx, cy, 2.6f, centre);
        Ellipse(px, w, 50, 44, 5.0f, 3.2f, 0.7f, petal);
        Ellipse(px, w, 42, 56, 3.6f, 2.4f, -0.5f, deep);
        break;
    }
    case Deco::Bubbles: {
        Rgba ring = accent, fill = accent, shine = From(0xFFFFFFFF);
        fill.a *= 0.18f;
        for (auto [x, y, r] : {std::tuple<float, float, float>{24, 30, 13}, {46, 16, 7}, {48, 46, 5}}) {
            Disc(px, w, x, y, r, ring);
            Rgba clear{}; (void)clear;
            // Hollow it: redraw the inside lighter and mostly transparent.
            for (int yy = 0; yy < w; ++yy)
                for (int xx = 0; xx < w; ++xx) {
                    const float k = Coverage(xx, yy, [&](float fx, float fy) {
                        return (fx - x) * (fx - x) + (fy - y) * (fy - y) <= (r - 2.2f) * (r - 2.2f); });
                    if (k > 0) {
                        Rgba& d = px[static_cast<size_t>(yy) * w + xx];
                        d = Lerp(d, fill, k);
                    }
                }
            Disc(px, w, x - r * 0.4f, y - r * 0.4f, std::max(1.4f, r * 0.22f), shine);
        }
        break;
    }
    case Deco::Sparkles:
        Star(px, w, 24, 26, 20, accent);
        Star(px, w, 49, 48, 10, accent);
        Star(px, w, 50, 14, 6, Lighter(accent, 0.4f));
        break;
    case Deco::Embers: {
        Rgba hot = From(0xFFFFE08A), warm = accent, glow = accent;
        glow.a *= 0.35f;
        for (auto [x, y, r] : {std::tuple<float, float, float>{22, 40, 6}, {42, 22, 4}, {50, 48, 3}, {14, 16, 2.5f}}) {
            Disc(px, w, x, y, r * 2.0f, glow);
            Disc(px, w, x, y, r, warm);
            Disc(px, w, x, y, r * 0.5f, hot);
        }
        break;
    }
    case Deco::Flakes: {
        Rgba c = accent;
        auto flake = [&](float cx, float cy, float rad, float half) {
            for (int i = 0; i < 6; ++i) {
                const float a = i * pi / 3;
                const float ex = cx + std::cos(a) * rad, ey = cy + std::sin(a) * rad;
                Line(px, w, cx, cy, ex, ey, half, c);
                const float mx = cx + std::cos(a) * rad * 0.6f, my = cy + std::sin(a) * rad * 0.6f;
                for (float side : {-1.0f, 1.0f}) {
                    const float b = a + side * pi / 4;
                    Line(px, w, mx, my, mx + std::cos(b) * rad * 0.3f, my + std::sin(b) * rad * 0.3f, half * 0.8f, c);
                }
            }
        };
        flake(26, 28, 20, 1.6f);
        flake(52, 50, 8, 1.0f);
        break;
    }
    case Deco::None: break;
    }
    return Finish(w, w, 0, px);
}

}  // namespace FloatTheme
