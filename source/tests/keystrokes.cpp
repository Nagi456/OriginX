// Keystrokes.h: where the keys are, and how a key lights up when it is pressed and fades when it is let go.
#include "../Keystrokes.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace Keystrokes;

static void Places()
{
    const Layout l = Place(40, 5);                      // at 100 %
    assert(l.w == 130 && l.h == 116);                   // three keys by two, and the space bar under them
    const Cell w = l.keys[0], a = l.keys[1], s = l.keys[2], d = l.keys[3], space = l.keys[4];
    assert(w.key == 'W' && w.x == 45 && w.y == 0 && w.w == 40 && w.h == 40);
    assert(a.key == 'A' && a.x == 0 && a.y == 45 && s.x == 45 && d.key == 'D' && d.x == 90 && d.y == 45);
    assert(space.key == 0x20 && space.x == 0 && space.y == 90 && space.w == 130 && space.h == 26);
    for (const auto& [size, gap] : {std::pair{10, 2}, {20, 2}, {61, 7}, {120, 15}}) {   // nothing sticks out or overlaps at any size
        const Layout at = Place(size, gap);
        for (int i = 0; i < at.count; ++i) { const Cell& c = at.keys[i]; assert(c.x >= 0 && c.y >= 0 && c.x + c.w <= at.w && c.y + c.h <= at.h && c.h * 5 >= size * 3); }
        assert(at.keys[4].y == at.keys[1].y + size + gap && at.count == 5);
    }
}

// The mouse buttons under the space bar (author's picture, 2026-12-28): two halves, a fifth higher than a key for their two lines.
static void Mouse()
{
    const Layout l = Place(40, 5, true);
    assert(l.count == 7 && l.w == 130 && l.h == 169);
    const Cell left = l.keys[5], right = l.keys[6];
    assert(left.key == 1 && right.key == 2);            // VK_LBUTTON, VK_RBUTTON
    assert(left.x == 0 && left.y == 121 && left.h == 48 && right.y == 121 && right.h == 48);
    const Layout keys = Place(40, 5);
    for (int i = 0; i < 5; ++i) assert(l.keys[i].x == keys.keys[i].x && l.keys[i].y == keys.keys[i].y && l.keys[i].h == keys.keys[i].h);   // the keys stay
    for (const auto& [size, gap] : {std::pair{10, 2}, {20, 2}, {61, 7}, {120, 15}}) {
        const Layout at = Place(size, gap, true);
        const Cell a = at.keys[5], b = at.keys[6];
        assert(b.x == a.x + a.w + gap && b.x + b.w == at.w && b.w - a.w >= 0 && b.w - a.w <= 1 && a.y + a.h == at.h);
    }
}

static void Press()
{
    Light k;
    k.Step(false, 16); assert(k.level == 0.f);
    k.Step(true, 0); assert(k.level >= .5f);            // seen in the very frame it goes down
    k.Step(true, 16); const float up = k.level;
    k.Step(true, 40); assert(up > .5f && k.level == 1.f);
    k.Step(true, 5000); assert(k.level == 1.f);         // held
    k.Step(false, 16); assert(k.level < 1.f && k.level > .7f);
    float last = k.level; int frames = 0;
    while (k.level > 0.f) { k.Step(false, 16); assert(k.level < last || k.level == 0.f); last = k.level; ++frames; }
    assert(frames >= 8 && frames <= 14);                // about a sixth of a second
    Light tap;                                          // a tap shorter than a frame's wait still shows
    tap.Step(true, 1); tap.Step(false, 16); assert(tap.level > .3f);
    tap.Step(true, 16); assert(tap.level >= .5f);       // pressed again while it fades: up at once
    Light slow; slow.Step(true, -5); assert(slow.level <= 1.f && slow.level >= .5f);   // a clock that went back
    slow.Step(false, 1e9); assert(slow.level == 0.f);
}

static void Colours()
{
    assert(Mix(0x102030u, 0x506070u, 0.f) == 0x102030u && Mix(0x102030u, 0x506070u, 1.f) == 0x506070u);
    assert(Mix(0x000000u, 0x0000FFu, .5f) == 0x000080u && Mix(0xFF0000u, 0x000000u, .5f) == 0x800000u);
    assert(Fade(0, 255, .5f) == 128 && Fade(150, 255, 0.f) == 150 && Fade(150, 255, 1.f) == 255);
}
int main() { Places(); Mouse(); Press(); Colours(); std::puts("keystrokes ok"); }
