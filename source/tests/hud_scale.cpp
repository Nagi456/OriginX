// HUD Edit's sizes: the wheel (5 % a notch, held for a moment at the sizes where the game's letters are even; author,
// 2027-01-01: "きれいな大きさで自動で止まるやつで") and pulling a corner. One dot of the letters is 2 x the size in pixels.
#include "HudScale.h"
#include <cassert>
#include <cmath>
#include <cstdio>
static int Pct(float s) { return (int)std::lround(s * 100); }
int main()
{
    using namespace HudScale;
    Hold hold;
    // the first notch always moves, also from an even size (JAVA Chat starts at 100 %)
    assert(Pct(Wheel(1.0f, 1, 2.5f, hold)) == 105);
    hold = {}; assert(Pct(Wheel(1.0f, -1, 2.5f, hold)) == 95);
    // arriving at an even size holds it, turning on leaves it
    hold = {}; float s = 1.40f;
    s = Wheel(s, 1, 2.5f, hold); s = Wheel(s, 1, 2.5f, hold); assert(Pct(s) == 150);
    for (int i = 1; i < Notches; i++) { s = Wheel(s, 1, 2.5f, hold); assert(Pct(s) == 150); }
    s = Wheel(s, 1, 2.5f, hold); assert(Pct(s) == 155);
    // turning back is never held
    s = Wheel(s, -1, 2.5f, hold); assert(Pct(s) == 150);
    s = Wheel(s, 1, 2.5f, hold); assert(Pct(s) == 155);
    hold = {}; assert(Pct(Wheel(1.48f, 1, 2.5f, hold)) == 150);          // a size from an older file: never jumps over a stop
    hold = {}; assert(Pct(Wheel(1.52f, -1, 2.5f, hold)) == 150);
    hold = {}; s = 0.6f; for (int i = 0; i < 9; i++) s = Wheel(s, -1, 2.5f, hold); assert(Pct(s) == 50);
    s = Wheel(s, 1, 2.5f, hold); assert(Pct(s) == 55);
    hold = {}; s = 2.4f; for (int i = 0; i < 9; i++) s = Wheel(s, 1, 2.5f, hold); assert(Pct(s) == 250);
    hold = {}; assert(Pct(Wheel(2.5f, 1, 3.0f, hold)) == 255);            // Paper Doll goes on
    hold = {}; s = 0.5f; int seen = 1, last = 50;                          // every step between the ends is reached
    for (int i = 0; i < 200; i++) { s = Wheel(s, 1, 2.5f, hold); if (Pct(s) != last) { last = Pct(s); seen++; } }
    assert(seen == 41);

    // the corners: 0 top left, 1 top right, 2 bottom left, 3 bottom right
    const Box big{100, 200, 320, 108};
    assert(CornerAt(big, 100, 200) == 0 && CornerAt(big, 420, 200) == 1 && CornerAt(big, 100, 308) == 2 && CornerAt(big, 420, 308) == 3);
    assert(CornerAt(big, 428, 316) == 3);      // a little outside still takes it
    assert(CornerAt(big, 260, 250) == -1 && CornerAt(big, 260, 200) == -1 && CornerAt(big, 450, 330) == -1);
    const Box thin{10, 10, 60, 16};            // a small part can still be picked up in its middle
    assert(CornerAt(thin, 40, 18) == -1 && CornerAt(thin, 20 + 8, 18) == -1 && CornerAt(thin, 70, 26) == 3);

    // pulled by its top right corner the bottom left stays, and the size follows the cursor
    for (int c = 0; c < 4; c++) {
        const int gx = c & 1 ? 420 : 100, gy = c & 2 ? 308 : 200, dx = c & 1 ? 96 : -96, dy = c & 2 ? 32 : -32;
        assert(std::abs(Pct(Pull(big, c, gx, gy, gx + dx, gy + dy, 1.0f, 2.5f)) - 130) <= 1);
        assert(Pct(Pull(big, c, gx, gy, gx, gy, 1.0f, 2.5f)) == 100);
        const Box now = Resized(big, c, 416, 140);
        assert((c & 1 ? now.x == big.x : now.x + now.w == big.x + big.w) && (c & 2 ? now.y == big.y : now.y + now.h == big.y + big.h));
        assert(now.w == 416 && now.h == 140);
    }
    assert(Pct(Pull(big, 3, 420, 308, 9000, 9000, 1.0f, 2.5f)) == 250 && Pct(Pull(big, 3, 420, 308, -500, -500, 1.0f, 2.5f)) == 50);
    assert(Pct(Pull(big, 3, 420, 308, 420 + 154, 308 + 52, 1.0f, 2.5f)) == 150);   // 148 % rests on 150
    std::puts("hud scale ok");
}
