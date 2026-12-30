#include "../OverlayAlpha.h"
#include <cassert>
#include <cstdio>
using namespace OverlayAlpha;

// GlassCoverage as first written (8x8 samples per corner pixel, every time): the fast version must match it.
static uint32_t ReferenceCoverage(const Glass& g, int x, int y)
{
    if (x < g.left || y < g.top || x >= g.right || y >= g.bottom) return 0;
    const int r = g.radius;
    const int cx = x < g.left + r ? g.left + r : (x >= g.right - r ? g.right - r : x);
    const int cy = y < g.top + r ? g.top + r : (y >= g.bottom - r ? g.bottom - r : y);
    if (r <= 0 || (cx == x && cy == y)) return 255;
    const int corner = (x < g.left + r ? 0 : 1) + (y < g.top + r ? 0 : 2);
    const int shape = (g.corners >> (2 * corner)) & 3;
    if (shape == Square) return 255;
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

int main()
{
    // 4x2: key, box colour, text white, box colour | key, key, box colour outside the rect, red
    const uint32_t box = 0x000E0E12;
    std::vector<uint32_t> px = {Key, box, 0x00FFFFFF, box,
                                Key, 0xAAFF00FF, box, 0x00FF0000};   // high byte garbage from GDI is ignored
    Convert(px.data(), 4, 2, {{0, 0, 4, 1, box, 153}});
    assert(px[0] == 0 && px[4] == 0 && px[5] == 0);                         // see-through
    assert(px[1] == Premultiply(box, 153) && px[3] == px[1]);               // translucent box
    assert((px[1] >> 24) == 153 && (px[1] & 0xFF) == (0x12 * 153 / 255));
    assert(px[2] == 0xFFFFFFFFu);                                           // text on the box stays solid
    assert(px[6] == (0xFF000000u | box));                                   // same colour outside a rect: solid
    assert(px[7] == 0xFFFF0000u);
    // a rect partly off-screen is clipped
    std::vector<uint32_t> one = {box};
    Convert(one.data(), 1, 1, {{-5, -5, 10, 10, box, 100}});
    assert((one[0] >> 24) == 100);
    // Glass: a 20x10 box with radius 4 over nothing; a corner pixel half covered gets a blend, the middle is
    // the box, text drawn on a corner is kept.
    {
        const uint32_t glass = 0x00E0E4EC;
        const std::vector<Glass> shapes = {{0, 0, 20, 10, 4, glass, 120}};
        assert(GlassCoverage(shapes[0], 10, 5) == 255 && GlassCoverage(shapes[0], 0, 0) == 0);
        const uint32_t edge = GlassCoverage(shapes[0], 1, 1);
        assert(edge > 0 && edge < 255);
        std::vector<uint32_t> g(20 * 10, Key);
        for (int y = 0; y < 10; y++)
            for (int x = 0; x < 20; x++)
                if (GlassCoverage(shapes[0], x, y) >= 128) g[y * 20 + x] = glass;
        g[1 * 20 + 18] = 0x00FFFFFF;   // "text" on the top-right corner
        Convert(g.data(), 20, 10, {{0, 0, 20, 10, glass, 120}});
        SmoothGlass(g.data(), 20, 10, shapes);
        assert(g[5 * 20 + 10] == Premultiply(glass, 120));
        assert((g[1 * 20 + 1] >> 24) == 120 * edge / 255);      // smooth corner over nothing
        assert(g[1 * 20 + 18] == 0xFFFFFFFFu);                   // text kept
        // A row on top of the panel: its corner blends into the panel's glass, not into nothing.
        const uint32_t row = 0x00F4F5F8;
        const std::vector<Glass> two = {{0, 0, 20, 10, 0, glass, 100}, {2, 2, 18, 8, 3, row, 200}};
        std::vector<uint32_t> h(20 * 10, glass);
        for (int y = 0; y < 10; y++)
            for (int x = 0; x < 20; x++)
                if (GlassCoverage(two[1], x, y) >= 128) h[y * 20 + x] = row;
        Convert(h.data(), 20, 10, {{0, 0, 20, 10, glass, 100}, {2, 2, 18, 8, row, 200}});
        SmoothGlass(h.data(), 20, 10, two);
        int partial = 0;
        for (int y = 2; y < 5; y++)
            for (int x = 2; x < 5; x++) {
                const uint32_t c = GlassCoverage(two[1], x, y), a = h[y * 20 + x] >> 24;
                if (c > 0 && c < 255) { partial++; assert(a > 100 && a < 200); }
            }
        assert(partial > 0);
    }
    {
        // Corner shapes: top left cut at 45 degrees, top right square, the bottom ones round.
        const Glass g{0, 0, 20, 20, 6, 0x00101010, 200, Corners(Cut, Square, Round, Round)};
        assert(GlassCoverage(g, 0, 0) == 0 && GlassCoverage(g, 1, 1) == 0);    // cut away
        assert(GlassCoverage(g, 5, 5) == 255);                                  // inside the cut line
        const uint32_t onLine = GlassCoverage(g, 3, 2);                         // the cut runs through it
        assert(onLine > 64 && onLine < 192);
        assert(GlassCoverage(g, 19, 0) == 255);                                 // square corner
        assert(GlassCoverage(g, 0, 19) == 0 && GlassCoverage(g, 19, 19) == 0);  // round corners
        const Glass round{0, 0, 20, 20, 6, 0x00101010, 200};                    // default: all round
        assert(round.corners == AllRound && GlassCoverage(round, 19, 0) == 0);
    }
    {
        // Dark text on a light translucent box: core solid, an edge pixel half ink / half box gets
        // half coverage over the box, a pixel of another colour (an icon) stays solid.
        const uint32_t box = 0xDEE3ECu, inkC = 0x222634u;
        auto mix = [&](float k) {
            uint32_t out = 0;
            for (int sh = 0; sh < 24; sh += 8) {
                const float v = ((inkC >> sh) & 0xFF) * k + ((box >> sh) & 0xFF) * (1 - k);
                out |= static_cast<uint32_t>(v + 0.5f) << sh;
            }
            return out;
        };
        std::vector<uint32_t> t = {box, inkC, mix(0.5f), 0x10C020u, box};
        Convert(t.data(), 5, 1, {{0, 0, 5, 1, box, 96}});
        const std::vector<Translucent> boxes = {{0, 0, 5, 1, box, 96}};
        SoftenInk(t.data(), 5, 1, boxes, {{0, 0, 5, 1, inkC}});
        assert(t[0] == Premultiply(box, 96) && t[4] == t[0]);          // the box itself
        assert(t[1] == (0xFF000000u | inkC));                          // full ink: solid
        const uint32_t a = t[2] >> 24;
        assert(a > 150 && a < 185);                                    // 0.5 + 0.5 * 96/255 = 0.69
        assert(t[3] == (0xFF000000u | 0x10C020u));                     // not on the ink line: untouched
        std::vector<uint32_t> u = {mix(0.5f)};                         // outside any box: untouched
        Convert(u.data(), 1, 1, {});
        SoftenInk(u.data(), 1, 1, {}, {{0, 0, 1, 1, inkC}});
        assert(u[0] == (0xFF000000u | mix(0.5f)));
    }
    // Vignette: strongest at the edge, gone in the middle, under solid HUD pixels.
    {
        const int w = 40, h = 30;
        std::vector<uint32_t> v(w * h, 0u);
        v[15 * w + 0] = 0xFFFFFFFFu;   // solid HUD pixel on the left edge
        Vignette(v.data(), w, h, 0x00FF0000u, 200, 8);
        assert((v[15 * w + 1] >> 24) > (v[15 * w + 5] >> 24));       // fades inwards
        assert(v[15 * w + 20] == 0);                                   // the middle stays clear
        assert((v[0] >> 24) >= (v[15 * w + 1] >> 24));                 // a corner at least as strong
        assert(v[15 * w + 0] == 0xFFFFFFFFu);                          // solid stays solid
        assert(((v[15 * w + 1] >> 8) & 0xFF) == 0);                    // red only
        std::vector<uint32_t> tiny(3 * 3, 0u);
        Vignette(tiny.data(), 3, 3, 0x00FF0000u, 255, 50);             // band wider than the picture
        assert((tiny[4] >> 24) > 0);
    }
    // Underlay (the home screen's art): goes under the picture. Clear pixels become the art, solid ones stay,
    // a half see-through text edge gets the art under its uncovered part.
    {
        std::vector<uint32_t> v = {0u, 0xFFFFFFFFu, Premultiply(0x00FFFFFFu, 128), 0u};
        const std::vector<uint32_t> art = {Premultiply(0x00102030u, 200), Premultiply(0x00102030u, 200), 0xFF000000u, 0u};
        Underlay(v.data(), 4, 1, art.data());
        assert(v[0] == art[0]);                                        // clear: the art
        assert(v[1] == 0xFFFFFFFFu);                                   // solid: unchanged
        assert((v[2] >> 24) == 255 && ((v[2] >> 16) & 0xFF) == 128);   // half white over black: opaque grey
        assert(v[3] == 0u);                                            // no art: still clear
        Underlay(v.data(), 4, 1, nullptr);                             // no art at all: nothing happens
        assert(v[0] == art[0]);
    }
    {
        // The coverage table gives exactly the sampled coverage: every corner shape, radii from 1 to 40, boxes
        // narrower than two radii, off-screen positions.
        const Glass boxes[] = {{-7, 3, 90, 60, 12, 0, 255, AllRound},
                               {5, 5, 25, 15, 8, 0, 255, Corners(Round, Cut, Square, Round)},
                               {0, 0, 9, 40, 6, 0, 255, Corners(Cut, Round, Round, Cut)},
                               {100, 50, 180, 51, 3, 0, 255, AllRound},
                               {2, 2, 120, 120, 40, 0, 255, Corners(Round, Round, Cut, Cut)},
                               {0, 0, 3, 3, 1, 0, 255, AllRound}};
        for (const Glass& g : boxes)
            for (int y = g.top - 2; y < g.bottom + 2; y++)
                for (int x = g.left - 2; x < g.right + 2; x++)
                    if (GlassCoverage(g, x, y) != ReferenceCoverage(g, x, y)) {
                        std::printf("coverage differs at %d,%d (box %d,%d r%d)\n", x, y, g.left, g.top, g.radius);
                        return 1;
                    }
        assert(CornerTableBuilds() > 0);   // the table, not the 8x8 sampling, answered
    }
    {   // Backdrop: the game behind the open menu darkened under see-through pixels, then the whole picture faded
        uint32_t px[4] = {0u, 0xFF102030u, 0x80000000u, 0x80402010u};
        Backdrop(px, 4, 1, 64, 255);
        assert(px[0] == 0x40000000u);                     // see-through -> black at 64
        assert(px[1] == 0xFF102030u);                     // solid stays
        assert(px[2] == ((128u + 64u * 127u / 255u) << 24));   // a half-clear shadow gets the dim under it
        assert((px[3] & 0x00FFFFFFu) == 0x00402010u && (px[3] >> 24) == 128u + 64u * 127u / 255u);
        uint32_t q[2] = {0u, 0xFF804020u};
        Backdrop(q, 2, 1, 64, 128);                       // half way through the opening: everything at half
        assert(q[0] == (((64u * 128u) / 255u) << 24));
        assert(q[1] == ((255u * 128u / 255u) << 24 | (0x80u * 128u / 255u) << 16 | (0x40u * 128u / 255u) << 8 | (0x20u * 128u / 255u)));
        uint32_t z[1] = {0xFF112233u};
        Backdrop(z, 1, 1, 0, 255);                        // menu closed: untouched
        assert(z[0] == 0xFF112233u);
    }
    {   // Finish on some rows gives exactly what the three passes over the whole picture give there; Convert against
        // the plain reading of its rule; Backdrop on some rows; boxes with a hole as four boxes (test334).
        uint32_t seed = 7;
        const auto rnd = [&](int n) { seed = seed * 1664525u + 1013904223u; return (int)((seed >> 8) % (uint32_t)n); };
        for (int round = 0; round < 40; round++) {
            const int W = 61 + rnd(9), H = 47 + rnd(9);
            uint32_t pal[6] = {Key, 0x102030, 0x203040, 0xF0F0F0, 0x000001, 0x405060};
            std::vector<uint32_t> raw((size_t)W * H, Key);
            std::vector<Translucent> t; std::vector<Glass> g; std::vector<Ink> ink;
            for (int k = 0; k < 7; k++) {
                const int l = rnd(W) - 8, tp = rnd(H) - 8, w = 4 + rnd(40), h = 4 + rnd(30), r = std::min(rnd(9), std::min(w, h) / 2);
                const uint8_t a = k % 3 == 0 ? 255 : (uint8_t)(30 + rnd(200));
                const Glass box{l, tp, l + w, tp + h, r, pal[1 + rnd(5)], a, AllRound};
                for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (GlassCoverage(box, x, y) >= 128) raw[(size_t)y * W + x] = box.color;
                t.push_back({l, tp, l + w, tp + h, box.color, a}); g.push_back(box);
                ink.push_back({l + 1, tp + 1, l + w, tp + h / 2, 0xF0F0F0});
                for (int n = 0; n < 12; n++) { const int x = rnd(W), y = rnd(H); raw[(size_t)y * W + x] = 0x808890 + rnd(40); }
            }
            std::vector<uint32_t> want = raw;   // the rule, pixel by pixel
            for (auto& p : want) p = (p & 0xFFFFFF) == Key ? 0 : 0xFF000000u | (p & 0xFFFFFF);
            for (const auto& b : t) if (b.alpha != 255)
                for (int y = std::max(0, b.top); y < std::min(H, b.bottom); y++) for (int x = std::max(0, b.left); x < std::min(W, b.right); x++)
                    if (want[(size_t)y * W + x] == (0xFF000000u | b.color)) want[(size_t)y * W + x] = Premultiply(b.color, b.alpha);
            std::vector<uint32_t> full = raw;
            Convert(full.data(), W, H, t);
            assert(full == want);
            SoftenInk(full.data(), W, H, t, ink);
            SmoothGlass(full.data(), W, H, g);
            const int top = rnd(H), bottom = top + 1 + rnd(H - top);
            std::vector<uint32_t> part = raw;
            Finish(part.data(), W, H, top, bottom, t, ink, g);
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
                const size_t i = (size_t)y * W + x;
                assert(part[i] == (y >= top && y < bottom ? full[i] : raw[i]));
            }
            // Backdrop: 4 pixels at a time and the rest one by one, the same numbers
            std::vector<uint32_t> d = full;
            Backdrop(d.data(), W, H, 90, 255);
            for (size_t i = 0; i < d.size(); i++) {
                const uint32_t a = full[i] >> 24;
                assert(d[i] == ((full[i] & 0xFFFFFF) | ((a < 255 ? a + 90 * (255 - a) / 255 : a) << 24)));
            }
        }
        // The hole of a box (what a later solid box covers): what is left of it, without overlap, nothing lost.
        const auto check = [](const Translucent& box, int hl, int ht, int hr, int hb) {
            Translucent out[4];
            const int n = AroundHole(box, hl, ht, hr, hb, out);
            for (int y = -5; y < 60; y++) for (int x = -5; x < 60; x++) {
                const auto in = [&](const Translucent& b) { return x >= b.left && x < b.right && y >= b.top && y < b.bottom; };
                int hits = 0;
                for (int k = 0; k < n; k++) hits += in(out[k]);
                const bool hole = x >= hl && x < hr && y >= ht && y < hb;
                assert(hits == (in(box) && !hole ? 1 : 0));
            }
        };
        const Translucent box{0, 2, 50, 40, 0x112233, 90};
        check(box, 10, 12, 40, 30); check(box, -5, 12, 55, 30); check(box, 0, 2, 50, 40);
        check(box, 55, 2, 58, 9); check(box, 10, 30, 10, 35); check(box, 30, 30, 55, 58);
    }
    {   // the see-through menu: surfaces at their alpha, text solid, soft edges between, nothing outside or already see-through
        const std::vector<Surface> menu{{0x10162A, 153}, {0x2A3860, 204}};
        std::vector<uint32_t> p(8 * 2, 0xFF10162Au);
        p[1] = 0xFFE8ECF8u; p[2] = 0xFF2A3860u; p[3] = 0x40010203u; p[4] = 0xFF404659u; p[7] = 0xFF10162Au;
        Veil(p.data(), 8, 2, 0, 0, 7, 1, menu, 0);
        assert(p[0] == Premultiply(0x10162A, 153) || (p[0] >> 24) == 153);
        assert(p[1] == 0xFFE8ECF8u && (p[2] >> 24) == 204 && p[3] == 0x40010203u);
        assert((p[4] >> 24) > 204 && (p[4] >> 24) < 255);
        assert(p[7] == 0xFF10162Au && p[8] == 0xFF10162Au);
        for (const uint32_t v : p) for (int sh = 0; sh < 24; sh += 8) assert(((v >> sh) & 0xFF) <= (v >> 24));   // premultiplied
        std::vector<uint32_t> d(1, 0xFF10162Au);
        Veil(d.data(), 1, 1, 0, 0, 1, 1, menu, 64);
        assert((d[0] >> 24) == 153u + 64 * 102 / 255 && (d[0] & 0xFFFFFF) == (p[0] & 0xFFFFFF));
        std::vector<uint32_t> same(1, 0xFF10162Au);
        Veil(same.data(), 1, 1, 0, 0, 1, 1, {{0x10162A, 255}}, 64);
        assert(same[0] == 0xFF10162Au);   // fully opaque: as before
        std::vector<uint32_t> art(12 * 12, 0xFF10162Au);   // a kept picture stays solid, its round corners do not
        Veil(art.data(), 12, 12, 0, 0, 12, 12, menu, 0, {{2, 2, 10, 10, 3}});
        assert(art[6 * 12 + 6] == 0xFF10162Au && art[2 * 12 + 6] == 0xFF10162Au && art[6 * 12 + 2] == 0xFF10162Au);
        assert((art[2 * 12 + 2] >> 24) == 153 && (art[0] >> 24) == 153 && (art[10 * 12 + 6] >> 24) == 153);
    }
    {   // 2026-12-30 author report (test392): the Replays button faded in, and only the rows of its word went to the game again;
        // the box above and below them stayed faint. Its colours are the same in every frame, only its alpha grows.
        const int w = 60, h = 40;
        const auto frame = [&](uint8_t alpha, bool word, std::vector<uint32_t>& px, std::vector<Glass>& shapes) {
            px.assign(w * h, Key);
            for (int y = 5; y < 35; ++y) for (int x = 4; x < 56; ++x) px[y * w + x] = 0x0F1528;
            if (word) for (int y = 15; y < 22; ++y) for (int x = 20; x < 40; ++x) px[y * w + x] = 0xDEE8FA;
            shapes = {{4, 5, 56, 35, 0, 0x0F1528, alpha}};
        };
        std::vector<uint32_t> onScreen, shown, px; std::vector<Glass> was, now;
        bool first = true;
        for (const auto& [alpha, word] : {std::pair<uint8_t, bool>{40, false}, {110, true}, {160, true}, {204, true}, {204, true}}) {
            frame(alpha, word, px, now);
            int top = h, bottom = 0;   // the rows whose colours changed, as MyClient.cpp finds them
            for (int y = 0; y < h; ++y)
                if (first || !std::equal(px.begin() + y * w, px.begin() + (y + 1) * w, shown.begin() + y * w)) { top = std::min(top, y); bottom = y + 1; }
            const bool more = ChangedRows(was, now, h, top, bottom);
            assert(more == (first || was[0].alpha != now[0].alpha));
            shown = px; was = now;
            std::vector<uint32_t> whole = px;
            Finish(whole.data(), w, h, 0, h, {}, {}, now);
            if (first) onScreen = whole;
            else if (bottom > top) std::copy(whole.begin() + top * w, whole.begin() + bottom * w, onScreen.begin() + top * w);
            assert(onScreen == whole);
            first = false;
        }
        int top = h, bottom = 0;
        assert(!ChangedRows(was, now, h, top, bottom) && top == h && bottom == 0);   // nothing changed: nothing is sent
        // one more shape, one gone: the rows of the ones that differ, not of those they share
        const std::vector<Translucent> a{{0, 1, 5, 3, 1, 9}, {0, 30, 5, 33, 1, 9}}, b{{0, 1, 5, 3, 1, 9}, {0, 10, 5, 12, 1, 9}, {0, 30, 5, 33, 1, 9}};
        top = h; bottom = 0; assert(ChangedRows(a, b, h, top, bottom) && top == 10 && bottom == 12);
        top = h; bottom = 0; assert(ChangedRows(b, a, h, top, bottom) && top == 10 && bottom == 12);
        const std::vector<Ink> i{{0, -4, 5, 90, 7}};
        top = h; bottom = 0; assert(ChangedRows(std::vector<Ink>{}, i, h, top, bottom) && top == 0 && bottom == h);
    }
    std::puts("overlay alpha ok");
}
