// The home screen's art (HomeArt.h): layout of the four buttons, the veil, the beam, the accent colour and hover.
#include "../HomeArt.h"
#include "../HomeArtCache.h"
#include <cassert>
#include <cstdio>
using namespace HomeArt;

static void Unpack(uint32_t p, float& a, float& r, float& g, float& b)
{
    a = (p >> 24) / 255.0f;
    const float k = a > 0 ? 1 / a : 0;
    r = ((p >> 16) & 0xFF) * k;
    g = ((p >> 8) & 0xFF) * k;
    b = (p & 0xFF) * k;
}

int main()
{
    {   // 2026-12-07 author's pick "B": the light is clearly in the accent's colour, not white
        const Palette blue = PaletteOf(0x227CFF);
        const C white = Tint(0xF0F0F0, blue), cyan = Tint(0xC8FBFF, blue);
        assert(white.b > white.r + 0.25f);
        assert(cyan.b > cyan.r + 0.4f && cyan.r + cyan.g + cyan.b < 2.2f);
        const C red = Tint(0xC83020, blue);   // other colours stay
        assert(std::fabs(red.r - 200 / 255.0f) < 0.01f);
    }
    Params p{};
    p.w = 640; p.h = 360; p.s = 0.5f; p.cx = 320; p.cy = 180; p.accent = 0x00227CFFu; p.hover = -1;

    // Buttons: the left pair ends 36.8 units left of the beam, the right pair starts 36.8 units right of it.
    {
        const Box a = PlateBox(p, 0), b = PlateBox(p, 1), c = PlateBox(p, 2);
        assert(std::fabs(a.x + a.w - (320 - 36.8f * 0.5f)) < 0.01f);
        assert(std::fabs(b.x - (320 + 36.8f * 0.5f)) < 0.01f);
        assert(std::fabs(a.w - 220.8f * 0.5f) < 0.01f && std::fabs(a.h - 100.8f * 0.5f) < 0.01f);
        assert(c.y > a.y + a.h && std::fabs(c.x - a.x) < 0.01f);
        assert(PlateAt(p, a.x + 2, a.y + 2) == 0 && PlateAt(p, b.x + 2, b.y + 2) == 1);
        assert(PlateAt(p, 320, 10) == -1);
    }

    std::vector<uint32_t> art;
    Build(art, p);
    assert(art.size() == 640u * 360u);
    float a, r, g, b;
    // A top corner: only the veil (dark navy, about 88 % opaque).
    Unpack(art[2 * 640 + 2], a, r, g, b);
    assert(a > 0.84f && a < 0.92f && r < 12 && b < 30);
    // The beam's centre, a third of the way down: bright and nearly white.
    Unpack(art[120 * 640 + 320], a, r, g, b);
    assert(a > 0.97f && r > 200 && g > 200 && b > 220);
    // Its glow beside the core takes the accent's hue: blue for the blue accent...
    Unpack(art[120 * 640 + 320 + 14], a, r, g, b);
    assert(b > r + 20);
    // ...and red for a red one.
    {
        Params red = p;
        red.accent = 0x00CE4040u;
        std::vector<uint32_t> art2;
        Build(art2, red);
        Unpack(art2[120 * 640 + 320 + 14], a, r, g, b);
        assert(r > b + 20);
    }
    // Hovering Modules (slot 0) brightens its frame's bar on the beam side.
    {
        Params hov = p;
        hov.hover = 0;
        std::vector<uint32_t> art3;
        Build(art3, hov);
        const Box m = PlateBox(p, 0);
        const int x = (int)(m.x + m.w) - 1, y = (int)(m.y + m.h / 2);
        float a0, r0, g0, b0, a1, r1, g1, b1;
        Unpack(art[y * 640 + x], a0, r0, g0, b0);
        Unpack(art3[y * 640 + x], a1, r1, g1, b1);
        assert(r1 + g1 + b1 > r0 + g0 + b0 + 10);
        // ...and leaves the other buttons alone.
        const Box s = PlateBox(p, 3);
        assert(art[(int)(s.y + 5) * 640 + (int)s.x] == art3[(int)(s.y + 5) * 640 + (int)s.x]);
    }
    // A tiny window does not crash.
    {
        Params tiny = p;
        tiny.w = 3; tiny.h = 2; tiny.cx = 1; tiny.cy = 1;
        std::vector<uint32_t> art4;
        Build(art4, tiny);
        assert(art4.size() == 6);
    }
    // The animation: the beam grows from the beacon when the home screen opens, then streaks and motes move.
    {
        Layers L;
        BuildLayers(L, p);
        BuildPlates(L, p);
        std::vector<uint32_t> f0, f1, f2;
        Frame(f0, L, p, 0.0f, true);
        Unpack(f0[120 * 640 + 320], a, r, g, b);
        assert(r < 60 && b < 90);   // nothing of the beam yet a third of the way down
        Frame(f1, L, p, 2.0f, true);
        Unpack(f1[120 * 640 + 320], a, r, g, b);
        assert(a > 0.97f && r > 200 && b > 220);   // grown
        // The corner (outside the moving strip) is the static picture; the strip changes over time.
        assert(f1[2 * 640 + 2] == art[2 * 640 + 2]);
        f2 = f1;
        Frame(f2, L, p, 2.3f, false);
        assert(f2[2 * 640 + 2] == f1[2 * 640 + 2]);
        int x0 = 0, x1 = 0;
        AnimatedColumns(p, x0, x1);
        assert(x0 > 0 && x1 < 640 && x0 < 320 && x1 > 320);
        bool moved = false;
        for (int y = 0; y < 300 && !moved; y++)
            for (int x = x0; x < x1 && !moved; x++) moved = f2[y * 640 + x] != f1[y * 640 + x];
        assert(moved);
        // The buttons are still drawn over the moving strip: Modules' bar on the beam side matches the static picture.
        const Box m = PlateBox(p, 0);
        const int bx = (int)(m.x + m.w) - 1, by = (int)(m.y + m.h / 2);
        assert(f2[by * 640 + bx] >> 24 == art[by * 640 + bx] >> 24);
    }
    // Made ahead on a worker (2026-12-09 author report: the first G of a session showed the game's dark pause
    // screen while these were built): the same pixels as building them on the spot.
    {
        Layers direct;
        BuildLayers(direct, p);
        BuildPlates(direct, p);
        LayerCache cache;
        cache.Prepare(p);
        cache.Prepare(p);   // already being made: nothing new
        bool changed = false;
        Layers& got = cache.Get(p, changed);
        assert(changed);
        assert(got.under == direct.under && got.beam == direct.beam && got.plates == direct.plates);
        cache.Get(p, changed);
        assert(!changed);   // same window, same hover: kept
        Params hover = p;
        hover.hover = 1;
        Layers& hovered = cache.Get(hover, changed);
        Layers withHover;
        BuildPlates(withHover, hover);
        assert(changed && hovered.plates == withHover.plates && hovered.under == direct.under);
        cache.Prepare(hover);   // hover alone needs nothing new
        // Another window size: made for it (prepared or not).
        Params small = p;
        small.w = 320; small.h = 180; small.cx = 160; small.cy = 90;
        cache.Prepare(small);
        assert(cache.Get(small, changed).under.size() == 320u * 180u && changed);
        Params other = p;
        other.accent = 0x00FF8800u;
        Layers& fresh = cache.Get(other, changed);   // never prepared: made on the spot
        Layers direct2;
        BuildLayers(direct2, other);
        assert(changed && fresh.under == direct2.under);
        // A worker still running when the cache goes away is waited for.
        LayerCache leaving;
        leaving.Prepare(p);
    }
    // The beam grows again every time the menu opens with G, however quickly after closing it (2026-12-09 author
    // report: G twice quickly showed no animation), and after the home screen was not drawn for a while.
    {
        AnimClock clock;
        bool first = false;
        assert(clock.Seconds(1000, first) == 0.0f && first);
        assert(clock.Seconds(1100, first) > 0.099f && !first);
        clock.Restart();
        assert(clock.Seconds(1150, first) == 0.0f && first);
        assert(clock.Seconds(1200, first) > 0.049f && !first);
        assert(clock.Seconds(1600, first) == 0.0f && first);   // 400 ms not drawn: another page was open
    }
    std::puts("home art ok");
}
