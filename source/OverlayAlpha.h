#pragma once
// Per-pixel alpha for the overlay (used only while a translucent HUD background is switched on).
// Everything is drawn as usual on the colour key (magenta = see-through); this turns the finished
// picture into premultiplied BGRA for UpdateLayeredWindow:
//   key colour            -> fully transparent
//   inside a translucent rect, exactly that rect's fill colour -> `alpha` (the box behind a counter;
//                            its icon and text on top keep their own colours and stay solid)
//   anything else         -> solid
// Pure pixel work, so it is unit-tested on the host.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <type_traits>
#include <vector>
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#define OVERLAY_ALPHA_SSE2 1
#endif

namespace OverlayAlpha {

struct Translucent { int left, top, right, bottom; uint32_t color; uint8_t alpha; };   // color = 0x00RRGGBB

constexpr uint32_t Key = 0x00FF00FFu;   // RGB(255,0,255) as stored in a 32-bit DIB

inline uint32_t Premultiply(uint32_t rgb, uint32_t a)
{
    const uint32_t r = ((rgb >> 16) & 0xFF) * a / 255, g = ((rgb >> 8) & 0xFF) * a / 255, b = (rgb & 0xFF) * a / 255;
    return (a << 24) | (r << 16) | (g << 8) | b;
}

inline void Convert(uint32_t* px, int width, int height, const std::vector<Translucent>& translucent)
{
    const size_t count = static_cast<size_t>(width) * height;
    size_t i = 0;
#ifdef OVERLAY_ALPHA_SSE2   // four pixels at a time, the same result (test334)
    {
        const __m128i rgb = _mm_set1_epi32(0x00FFFFFF), key = _mm_set1_epi32(static_cast<int>(Key)), solid = _mm_set1_epi32(static_cast<int>(0xFF000000u));
        for (; i + 4 <= count; i += 4) {
            const __m128i c = _mm_and_si128(_mm_loadu_si128(reinterpret_cast<const __m128i*>(px + i)), rgb);
            _mm_storeu_si128(reinterpret_cast<__m128i*>(px + i), _mm_andnot_si128(_mm_cmpeq_epi32(c, key), _mm_or_si128(c, solid)));
        }
    }
#endif
    for (; i < count; i++) {
        const uint32_t c = px[i] & 0x00FFFFFFu;
        px[i] = c == Key ? 0u : (0xFF000000u | c);
    }
    for (const Translucent& t : translucent) {
        if (t.alpha == 255) continue;   // solid already: the menu's opaque panels took most of this step
        const int left = t.left < 0 ? 0 : t.left, top = t.top < 0 ? 0 : t.top;
        const int right = t.right > width ? width : t.right, bottom = t.bottom > height ? height : t.bottom;
        const uint32_t solid = 0xFF000000u | (t.color & 0x00FFFFFFu);
        const uint32_t see = Premultiply(t.color & 0x00FFFFFFu, t.alpha);
        for (int y = top; y < bottom; y++) {
            uint32_t* const row = px + static_cast<size_t>(y) * width;
            int x = left;
#ifdef OVERLAY_ALPHA_SSE2
            const __m128i from = _mm_set1_epi32(static_cast<int>(solid)), to = _mm_set1_epi32(static_cast<int>(see));
            for (; x + 4 <= right; x += 4) {
                __m128i* const at = reinterpret_cast<__m128i*>(row + x);
                const __m128i v = _mm_loadu_si128(at), hit = _mm_cmpeq_epi32(v, from);
                if (_mm_movemask_epi8(hit)) _mm_storeu_si128(at, _mm_or_si128(_mm_and_si128(hit, to), _mm_andnot_si128(hit, v)));
            }
#endif
            for (; x < right; x++)
                if (row[x] == solid) row[x] = see;
        }
    }
}

// What is left of a box around a hole (a part a later solid box covers completely), as up to four boxes.
inline int AroundHole(const Translucent& box, int left, int top, int right, int bottom, Translucent out[4])
{
    left = std::max(left, box.left); top = std::max(top, box.top);
    right = std::min(right, box.right); bottom = std::min(bottom, box.bottom);
    int n = 0;
    const auto add = [&](int l, int t, int r, int b) { if (r > l && b > t) out[n++] = {l, t, r, b, box.color, box.alpha}; };
    if (right <= left || bottom <= top) { add(box.left, box.top, box.right, box.bottom); return n; }
    add(box.left, box.top, box.right, top);
    add(box.left, top, left, bottom);
    add(right, top, box.right, bottom);
    add(box.left, bottom, box.right, box.bottom);
    return n;
}

// Text drawn on a translucent box: its anti-aliased (greyscale) edge pixels are blends of the ink and the
// box colour, and left solid they would show the box colour as an opaque fringe around the letters. Run
// after Convert: inside each ink rect, a solid pixel on the line from the box colour to the ink becomes the
// ink at that coverage over the translucent box. Pixels off that line (icons, other drawing) stay solid.
struct Ink { int left, top, right, bottom; uint32_t color; };   // color = 0x00RRGGBB

inline void SoftenInk(uint32_t* px, int width, int height, const std::vector<Translucent>& translucent, const std::vector<Ink>& inks)
{
    for (const Ink& ink : inks) {
        const int left = ink.left < 0 ? 0 : ink.left, top = ink.top < 0 ? 0 : ink.top;
        const int right = ink.right > width ? width : ink.right, bottom = ink.bottom > height ? height : ink.bottom;
        const int ir = (ink.color >> 16) & 0xFF, ig = (ink.color >> 8) & 0xFF, ib = ink.color & 0xFF;
        for (int y = top; y < bottom; y++)
            for (int x = left; x < right; x++) {
                uint32_t& p = px[static_cast<size_t>(y) * width + x];
                if ((p >> 24) != 255) continue;
                const Translucent* box = nullptr;   // the top-most translucent box under the pixel
                for (size_t i = translucent.size(); i-- > 0;) {
                    const Translucent& t = translucent[i];
                    if (x >= t.left && x < t.right && y >= t.top && y < t.bottom) { box = &t; break; }
                }
                if (!box) continue;
                const int gr = (box->color >> 16) & 0xFF, gg = (box->color >> 8) & 0xFF, gb = box->color & 0xFF;
                const int dr = ir - gr, dg = ig - gg, db = ib - gb;
                const int length = dr * dr + dg * dg + db * db;
                if (length < 300) continue;   // ink too close to the box colour to tell apart
                const int pr = (p >> 16) & 0xFF, pg = (p >> 8) & 0xFF, pb = p & 0xFF;
                const float k = static_cast<float>((pr - gr) * dr + (pg - gg) * dg + (pb - gb) * db) / length;
                if (k >= 0.97f || k < -0.05f) continue;
                const float kk = k < 0 ? 0 : k;
                const float er = gr + kk * dr - pr, eg = gg + kk * dg - pg, eb = gb + kk * db - pb;
                if (er * er + eg * eg + eb * eb > 24 * 24) continue;   // not a blend of these two
                const float boxA = box->alpha / 255.0f, a = kk + (1 - kk) * boxA;
                const auto channel = [&](int inkC, int boxC) {
                    const float v = kk * inkC + (1 - kk) * boxA * boxC;
                    return static_cast<uint32_t>(v < 0 ? 0 : (v > 255 ? 255 : v + 0.5f));
                };
                const uint32_t alpha = static_cast<uint32_t>(a * 255 + 0.5f);
                p = (alpha << 24) | (channel(ir, gr) << 16) | (channel(ig, gg) << 8) | channel(ib, gb);
            }
    }
}

// Glass shapes: rounded boxes drawn hard-edged (a pixel is the box colour when at least half of it is
// inside), so Convert above can find them by colour. Their corners are smoothed afterwards here: a corner
// pixel that still holds exactly what the hard drawing left becomes the box blended with what lies under
// it (another glass shape or nothing). Pixels drawn over since (text, icons) are left alone.
// `corners`: the shape of each corner, 2 bits each (corner 0 top left, 1 top right, 2 bottom left, 3 bottom
// right; bits 2k..2k+1): 0 square, 1 round (radius), 2 cut off at 45 degrees (`radius` along each edge).
enum Corner : uint8_t { Square = 0, Round = 1, Cut = 2 };
constexpr uint8_t AllRound = 0x55;
constexpr uint8_t Corners(Corner topLeft, Corner topRight, Corner bottomLeft, Corner bottomRight)
{
    return static_cast<uint8_t>(topLeft | (topRight << 2) | (bottomLeft << 4) | (bottomRight << 6));
}
struct Glass { int left, top, right, bottom, radius; uint32_t color; uint8_t alpha; uint8_t corners = AllRound; };   // color = 0x00RRGGBB

// The 8x8-sample count of each pixel of a corner, by its distance from the corner's centre: ox, oy = 0 is the
// pixel next to the centre, r - 1 the outermost. Corners are mirror images of each other, so one table per radius
// and shape serves all four (2026-12-10 author log: the Modules page's 109 glass shapes took 24 ms to smooth when
// every corner pixel was sampled again for every shape over it).
inline int& CornerTableBuilds() { static int builds = 0; return builds; }
inline const uint8_t* CornerTable(int r, int shape)
{
    constexpr int kMax = 128;
    if (r <= 0 || r > kMax || (shape != Round && shape != Cut)) return nullptr;
    static std::vector<uint8_t> tables[2][kMax + 1];
    std::vector<uint8_t>& t = tables[shape == Cut][r];
    if (t.empty()) {
        CornerTableBuilds()++;
        t.resize(static_cast<size_t>(r) * r);
        for (int oy = 0; oy < r; oy++)
            for (int ox = 0; ox < r; ox++) {
                int inside = 0;
                for (int sy = 0; sy < 8; sy++)
                    for (int sx = 0; sx < 8; sx++) {
                        const float dx = ox + (sx + 0.5f) / 8, dy = oy + (sy + 0.5f) / 8;
                        if (shape == Cut ? dx + dy <= static_cast<float>(r) : dx * dx + dy * dy <= static_cast<float>(r) * r) inside++;
                    }
                t[static_cast<size_t>(oy) * r + ox] = static_cast<uint8_t>(inside);
            }
    }
    return t.data();
}

// How much of pixel (x, y) the box covers, 0..255 (8x8 samples in the corners).
inline uint32_t GlassCoverage(const Glass& g, int x, int y)
{
    if (x < g.left || y < g.top || x >= g.right || y >= g.bottom) return 0;
    const int r = g.radius;
    const int cx = x < g.left + r ? g.left + r : (x >= g.right - r ? g.right - r : x);
    const int cy = y < g.top + r ? g.top + r : (y >= g.bottom - r ? g.bottom - r : y);
    if (r <= 0 || (cx == x && cy == y)) return 255;
    const int corner = (x < g.left + r ? 0 : 1) + (y < g.top + r ? 0 : 2);
    const int shape = (g.corners >> (2 * corner)) & 3;
    if (shape == Square) return 255;
    // Distance from the centre in whole pixels; a left or top pixel is the mirror of a right or bottom one.
    const int ox = x < cx ? cx - 1 - x : x - cx, oy = y < cy ? cy - 1 - y : y - cy;
    if (const uint8_t* table = CornerTable(r, shape); table && ox < r && oy < r)
        return static_cast<uint32_t>(table[static_cast<size_t>(oy) * r + ox] * 255 / 64);
    int inside = 0;
    for (int sy = 0; sy < 8; sy++)
        for (int sx = 0; sx < 8; sx++) {
            const float dx = x + (sx + 0.5f) / 8 - cx, dy = y + (sy + 0.5f) / 8 - cy;
            if (shape == Cut ? (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy) <= static_cast<float>(r)
                             : dx * dx + dy * dy <= static_cast<float>(r) * r)
                inside++;
        }
    return static_cast<uint32_t>(inside * 255 / 64);
}

// The finished (premultiplied) pixel under shapes [0, upto): hard = what Convert makes of the hard drawing.
inline uint32_t GlassStack(const std::vector<Glass>& shapes, size_t upto, int x, int y, bool hard)
{
    for (size_t i = upto; i-- > 0;) {
        const uint32_t a = GlassCoverage(shapes[i], x, y);
        if (a == 0 || (hard && a < 128)) continue;
        const uint32_t top = Premultiply(shapes[i].color & 0x00FFFFFFu, shapes[i].alpha);
        if (hard || a == 255) return top;
        const uint32_t under = GlassStack(shapes, i, x, y, false);
        uint32_t out = 0;
        for (int shift = 0; shift < 32; shift += 8) {
            const uint32_t t = (top >> shift) & 0xFF, u = (under >> shift) & 0xFF;
            out |= ((t * a + u * (255 - a)) / 255) << shift;
        }
        return out;
    }
    return 0;
}

inline void SmoothGlass(uint32_t* px, int width, int height, const std::vector<Glass>& shapes)
{
    for (const Glass& g : shapes) {
        const int r = g.radius;
        if (r <= 0) continue;
        for (int corner = 0; corner < 4; corner++) {
            const int left = (corner & 1) ? g.right - r : g.left, top = (corner & 2) ? g.bottom - r : g.top;
            for (int y = top < 0 ? 0 : top; y < top + r && y < height; y++)
                for (int x = left < 0 ? 0 : left; x < left + r && x < width; x++) {
                    const uint32_t a = GlassCoverage(g, x, y);
                    if (a == 0 || a == 255) continue;
                    uint32_t& p = px[static_cast<size_t>(y) * width + x];
                    if (p == GlassStack(shapes, shapes.size(), x, y, true))
                        p = GlassStack(shapes, shapes.size(), x, y, false);
                }
        }
    }
}

// Convert, SoftenInk and SmoothGlass on rows [top, bottom) only: those rows come out exactly as if the whole picture had been
// done, the others are left as drawn (test334: a switch changes one row of a menu, not the whole picture).
inline void Finish(uint32_t* px, int width, int height, int top, int bottom, const std::vector<Translucent>& translucent,
                   const std::vector<Ink>& inks, const std::vector<Glass>& shapes)
{
    top = std::max(top, 0); bottom = std::min(bottom, height);
    if (bottom <= top) return;
    const auto rows = [&](const auto& all) {
        std::remove_const_t<std::remove_reference_t<decltype(all)>> some;
        some.reserve(all.size());
        for (auto b : all)
            if (b.top < bottom && b.bottom > top) { b.top -= top; b.bottom -= top; some.push_back(b); }
        return some;
    };
    uint32_t* const at = px + static_cast<size_t>(top) * width;
    const std::vector<Translucent> t = rows(translucent);
    Convert(at, width, bottom - top, t);
    SoftenInk(at, width, bottom - top, t, rows(inks));
    SmoothGlass(at, width, bottom - top, rows(shapes));
}

// How see-through a box is does not show in the picture's colours before Finish, so a box that only fades (the Replays button,
// 2026-12-30) looks unchanged there. Compares the shapes of the picture on the screen with this frame's and widens
// [top, bottom) by the rows of those that differ. top = height, bottom = 0 means no rows yet. True if there were any.
inline bool Same(const Translucent& a, const Translucent& b)
{
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom && a.color == b.color && a.alpha == b.alpha;
}
inline bool Same(const Ink& a, const Ink& b)
{
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom && a.color == b.color;
}
inline bool Same(const Glass& a, const Glass& b)
{
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom && a.radius == b.radius && a.color == b.color &&
           a.alpha == b.alpha && a.corners == b.corners;
}
template <class T>
bool ChangedRows(const std::vector<T>& was, const std::vector<T>& now, int height, int& top, int& bottom)
{
    size_t from = 0, wasEnd = was.size(), nowEnd = now.size();
    while (from < wasEnd && from < nowEnd && Same(was[from], now[from])) ++from;
    while (wasEnd > from && nowEnd > from && Same(was[wasEnd - 1], now[nowEnd - 1])) { --wasEnd; --nowEnd; }
    bool any = false;
    const auto add = [&](const T& t) {
        const int a = std::max(t.top, 0), b = std::min(t.bottom, height);
        if (b <= a) return;
        top = std::min(top, a); bottom = std::max(bottom, b); any = true;
    };
    for (size_t i = from; i < wasEnd; ++i) if (i >= nowEnd || !Same(was[i], now[i])) add(was[i]);
    for (size_t i = from; i < nowEnd; ++i) if (i >= wasEnd || !Same(was[i], now[i])) add(now[i]);
    return any;
}

// The see-through G menu (test335, Settings: Menu opacity). The menu is drawn and blended solid as ever; this runs last, on
// finished rows: a solid pixel in the panel with one of the menu's own surface colours gets that surface's alpha, one far
// from all of them (text, icons, pictures) stays solid, and those between (soft edges) lie between. `dim` as in Backdrop,
// which must have run already (it has nothing to do on solid pixels). `kept`: pictures (skins, colour swatches, a module's
// preview) whose dark pixels are no surface: they stay solid.
struct Kept { int left, top, right, bottom, radius = 0; };   // radius: its round corners are left out
constexpr uint32_t KeptMark = 0xFE000000u;                   // while Veil runs; a solid pixel is 0xFF......
struct Surface { uint32_t color; uint8_t alpha; };   // color = 0x00RRGGBB
constexpr int VeilReach = 110;                       // this far from every surface (largest channel difference) = solid
inline uint32_t VeilPixel(uint32_t v, const std::vector<Surface>& surfaces, uint8_t dim)
{
    int best = VeilReach;
    const Surface* closest = nullptr;
    for (const Surface& s : surfaces) {
        int d = 0;
        for (int sh = 0; sh < 24; sh += 8) d = std::max(d, std::abs(static_cast<int>((v >> sh) & 0xFF) - static_cast<int>((s.color >> sh) & 0xFF)));
        if (d < best) { best = d; closest = &s; }
    }
    if (!closest) return v;
    const int through = (VeilReach - best) * (255 - closest->alpha) / VeilReach;   // 0..255: how much of the game shows
    uint32_t out = 0;
    int alpha = 255 - through;
    for (int sh = 0; sh < 24; sh += 8) {
        const int c = static_cast<int>((v >> sh) & 0xFF) - through * static_cast<int>((closest->color >> sh) & 0xFF) / 255;
        out |= static_cast<uint32_t>(std::clamp(c, 0, alpha)) << sh;
    }
    alpha += dim * (255 - alpha) / 255;
    return static_cast<uint32_t>(alpha) << 24 | out;
}
inline void Veil(uint32_t* px, int width, int height, int left, int top, int right, int bottom, const std::vector<Surface>& surfaces, uint8_t dim,
                 const std::vector<Kept>& kept = {})
{
    left = std::max(left, 0); top = std::max(top, 0); right = std::min(right, width); bottom = std::min(bottom, height);
    if (surfaces.empty() || right <= left || bottom <= top) return;
    for (const Kept& k : kept)
        for (int y = std::max(top, k.top); y < std::min(bottom, k.bottom); y++) {
            const int edge = std::min(y - k.top, k.bottom - 1 - y);
            const float up = k.radius - edge - 0.5f;
            const int in = up > 0 ? k.radius - static_cast<int>(std::sqrt(std::max(0.0f, k.radius * k.radius - up * up))) : 0;
            uint32_t* const row = px + static_cast<size_t>(y) * width;
            for (int x = std::max(left, k.left + in); x < std::min(right, k.right - in); x++)
                if (row[x] >= 0xFF000000u) row[x] = KeptMark | (row[x] & 0x00FFFFFFu);
        }
    // A menu has few colours: each is worked out once (a small table by colour).
    struct Known { uint32_t from = 0, to = 0; };   // from 0 = empty (a solid pixel is never 0)
    static thread_local std::vector<Known> known;
    known.assign(4096, {});
    uint32_t last = 0, lastTo = 0;
    for (int y = top; y < bottom; y++) {
        uint32_t* const row = px + static_cast<size_t>(y) * width;
        for (int x = left; x < right; x++) {
#ifdef OVERLAY_ALPHA_SSE2   // most of a menu is long runs of one colour: four at a time
            if (last) {
                const __m128i same = _mm_set1_epi32(static_cast<int>(last)), to = _mm_set1_epi32(static_cast<int>(lastTo));
                while (x + 4 <= right) {
                    __m128i* const at = reinterpret_cast<__m128i*>(row + x);
                    if (_mm_movemask_epi8(_mm_cmpeq_epi32(_mm_loadu_si128(at), same)) != 0xFFFF) break;
                    _mm_storeu_si128(at, to);
                    x += 4;
                }
                if (x >= right) break;
            }
#endif
            const uint32_t v = row[x];
            if (v < 0xFF000000u) {
                if (v >= KeptMark && !kept.empty()) row[x] = v | 0xFF000000u;
                continue;
            }
            if (v != last) {
                Known& k = known[(v * 2654435761u) >> 20];
                if (k.from != v) k = {v, VeilPixel(v, surfaces, dim)};
                last = v; lastTo = k.to;
            }
            row[x] = lastTo;
        }
    }
}

// The open G menu (2026-12-20): `dim` = the black put under the picture (the game behind the menu darkened;
// it shows only where the picture is not solid), then every pixel scaled by fade/255 (the opening's fade-in).
// Run on the finished (premultiplied) picture.
inline void Backdrop(uint32_t* px, int width, int height, uint8_t dim, uint8_t fade)
{
    if (dim == 0 && fade == 255) return;
    const size_t count = static_cast<size_t>(width) * height;
    size_t i = 0;
#ifdef OVERLAY_ALPHA_SSE2   // nearly all of the picture is solid or clear: whole groups of either at once (test334)
    if (fade == 255) {
        const __m128i ones = _mm_set1_epi32(-1), alphaBits = _mm_set1_epi32(static_cast<int>(0xFF000000u)), dark = _mm_set1_epi32(static_cast<int>(static_cast<uint32_t>(dim) << 24));
        for (; i + 4 <= count; i += 4) {
            __m128i* const at = reinterpret_cast<__m128i*>(px + i);
            const __m128i v = _mm_loadu_si128(at);
            if (_mm_movemask_epi8(_mm_cmpeq_epi32(_mm_and_si128(v, alphaBits), alphaBits)) == 0xFFFF) continue;
            if (_mm_movemask_epi8(_mm_cmpeq_epi32(v, _mm_andnot_si128(ones, ones))) == 0xFFFF) { _mm_storeu_si128(at, dark); continue; }
            for (size_t k = i; k < i + 4; k++) {
                const uint32_t p = px[k], a = p >> 24;
                if (a < 255) px[k] = (p & 0x00FFFFFFu) | ((a + dim * (255 - a) / 255) << 24);
            }
        }
    }
#endif
    for (; i < count; i++) {
        uint32_t p = px[i];
        const uint32_t a = p >> 24;
        if (dim && a < 255) p = (p & 0x00FFFFFFu) | ((a + dim * (255 - a) / 255) << 24);
        if (fade != 255) {
            uint32_t out = 0;
            for (int shift = 0; shift < 32; shift += 8) out |= (((p >> shift) & 0xFF) * fade / 255) << shift;
            p = out;
        }
        px[i] = p;
    }
}

// Health Warning: a coloured glow along the screen edges, put under the finished (premultiplied) picture so
// the HUD stays on top. `alpha` is the glow at the very edge; it fades out over `band` pixels inwards
// (the corners, near two edges, are the strongest). Run after Convert / SmoothGlass.
inline uint32_t VignetteFade(int distance, int band)
{
    if (distance >= band) return 0;
    const uint32_t t = static_cast<uint32_t>((band - distance) * 255 / band);   // 255 at the edge
    return t * t / 255;   // eased: most of it hugs the edge
}

inline void Vignette(uint32_t* px, int width, int height, uint32_t rgb, uint8_t alpha, int band)
{
    if (!px || width <= 0 || height <= 0 || alpha == 0 || band <= 0) return;
    std::vector<uint32_t> fx(width), fy(height);
    for (int x = 0; x < width; x++) fx[x] = VignetteFade(x < width - 1 - x ? x : width - 1 - x, band);
    for (int y = 0; y < height; y++) fy[y] = VignetteFade(y < height - 1 - y ? y : height - 1 - y, band);
    for (int y = 0; y < height; y++) {
        const bool edgeRow = fy[y] != 0;
        for (int x = 0; x < width; x++) {
            if (!edgeRow && fx[x] == 0) {
                if (x < band || x >= width - band) continue;
                x = width - band - 1;   // the middle of a row has no glow (never moves backwards: x < width - band)
                continue;
            }
            // 1 - (1 - fx)(1 - fy): either edge lights it, both more
            const uint32_t f = 255 - (255 - fx[x]) * (255 - fy[y]) / 255;
            const uint32_t a = f * alpha / 255;
            if (a == 0) continue;
            uint32_t& p = px[static_cast<size_t>(y) * width + x];
            const uint32_t over = p >> 24, glow = Premultiply(rgb & 0x00FFFFFFu, a);
            uint32_t out = 0;
            for (int shift = 0; shift < 32; shift += 8)
                out |= (((p >> shift) & 0xFF) + ((glow >> shift) & 0xFF) * (255 - over) / 255) << shift;
            p = out;
        }
    }
}

// The home screen's art (veil, beacon, beam; premultiplied, one pixel per picture pixel) put under the finished
// picture: out = picture + art * (1 - picture alpha). Clear pixels show the art, solid ones hide it, and a
// see-through text edge shows it through its uncovered part. Run after Convert / SoftenInk / SmoothGlass.
inline void Underlay(uint32_t* px, int width, int height, const uint32_t* art)
{
    if (!px || !art || width <= 0 || height <= 0) return;
    const size_t count = static_cast<size_t>(width) * height;
    for (size_t i = 0; i < count; i++) {
        const uint32_t a = art[i];
        if (a == 0) continue;
        uint32_t& p = px[i];
        const uint32_t over = p >> 24;
        if (over == 255) continue;
        uint32_t out = 0;
        for (int shift = 0; shift < 32; shift += 8) {
            const uint32_t v = ((p >> shift) & 0xFF) + ((a >> shift) & 0xFF) * (255 - over) / 255;
            out |= (v > 255 ? 255 : v) << shift;
        }
        p = out;
    }
}

}  // namespace OverlayAlpha
