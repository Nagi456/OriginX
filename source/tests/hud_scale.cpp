// HUD Edit's wheel: 5 % a notch, held for a moment at the sizes where the game's letters are even (author, 2027-01-01:
// "きれいな大きさで自動で止まるやつで"). One dot of the letters is 2 x the size in screen pixels.
#include "HudScale.h"
#include <cassert>
#include <cmath>
#include <cstdio>
static int Pct(float s) { return (int)std::lround(s * 100); }
int main()
{
    using HudScale::Wheel;
    HudScale::Hold hold;
    float s = 1.35f;
    s = Wheel(s, 1, 2.5f, hold); assert(Pct(s) == 140);
    s = Wheel(s, 1, 2.5f, hold); s = Wheel(s, 1, 2.5f, hold); assert(Pct(s) == 150);
    for (int i = 1; i < HudScale::Notches; i++) { s = Wheel(s, 1, 2.5f, hold); assert(Pct(s) == 150); }   // held
    s = Wheel(s, 1, 2.5f, hold); assert(Pct(s) == 155);                                                       // and let go
    s = Wheel(s, -1, 2.5f, hold); assert(Pct(s) == 150);
    s = Wheel(s, -1, 2.5f, hold); s = Wheel(s, 1, 2.5f, hold); assert(Pct(s) == 150);                       // turning back starts again
    for (int i = 2; i < HudScale::Notches; i++) { s = Wheel(s, 1, 2.5f, hold); assert(Pct(s) == 150); }
    s = Wheel(s, 1, 2.5f, hold); assert(Pct(s) == 155);
    hold = {}; assert(Pct(Wheel(1.48f, 1, 2.5f, hold)) == 150);          // a size from an older file: never jumps over a stop
    hold = {}; assert(Pct(Wheel(1.52f, -1, 2.5f, hold)) == 150);
    hold = {}; s = 0.5f; for (int i = 0; i < 9; i++) s = Wheel(s, -1, 2.5f, hold); assert(Pct(s) == 50);
    hold = {}; s = 2.4f; for (int i = 0; i < 9; i++) s = Wheel(s, 1, 2.5f, hold); assert(Pct(s) == 250);
    hold = {}; s = 2.5f; for (int i = 0; i < HudScale::Notches; i++) s = Wheel(s, 1, 3.0f, hold); assert(Pct(s) == 255);   // Paper Doll goes on
    // every size between the ends can still be reached, and the stops are the even ones
    hold = {}; s = 0.5f; int seen = 0, last = 0;
    for (int i = 0; i < 200; i++) { s = Wheel(s, 1, 2.5f, hold); if (Pct(s) != last) { last = Pct(s); seen++; } }
    assert(seen == 41);
    for (int p = 50; p <= 250; p += 50) { const float u = 2 * p / 100.0f; assert(u == std::floor(u)); }
    std::puts("hud scale ok");
}
