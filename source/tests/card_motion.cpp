// 2026-12-30 author request: a star in the module list moved every card in one frame, and the switches looked switched.
#undef NDEBUG
#include "../CardMotion.h"
#include <cassert>
#include <cmath>
#include <cstdio>
int main()
{
    CardMotion m;
    const CardMotion::Place a{0, 300}, b{200, 0}, c{100, 100};
    assert(!m.Moving(0) && m.At(7, b, 0) == b && m.Lifted(0) == -1);
    m.Start(1000, 7, {{7, a}, {8, b}});
    // first only the star, in its place
    assert(m.At(7, b, 1000) == a && m.At(7, b, 1000 + CardMotion::kHoldMs) == a && m.At(8, c, 1050) == b);
    assert(m.Star(7, 1000 + CardMotion::kHoldMs) > 0.5f && m.Star(8, 1050) == 0);
    assert(m.Moving(1000) && m.Lifted(1050) == 7);
    // then about 0.2 s, without a jump, there and not past it
    assert(CardMotion::kMoveMs >= 180 && CardMotion::kMoveMs <= 220 && CardMotion::kHoldMs <= 120);
    float last = 300, most = 0;
    for (int t = 1000; t <= 1400; t += 5) { const auto p = m.At(7, b, t); assert(p.y <= last && p.y >= 0 && p.x >= 0 && p.x <= 200); most = std::fmax(most, last - p.y); last = p.y; }
    assert(last == 0 && most < 300 * 0.06f);
    const double end = 1000 + CardMotion::kHoldMs + CardMotion::kMoveMs;
    assert(m.Moving(end - 1) && !m.Moving(end) && m.At(7, b, end) == b && m.Star(7, end) == 0 && m.Lifted(end) == -1);
    // a card that was not there before is simply where it belongs
    assert(m.At(9, c, 1050) == c && !m.Known(9) && m.Known(8));
    // pressed again on the way: on from where it is
    m.Start(1000, 7, {{7, a}});
    const auto mid = m.At(7, b, 1200);
    m.Start(1200, 7, {{7, mid}});
    assert(m.At(7, a, 1200) == mid && m.At(7, a, 1600) == a);
    m.Clear(); assert(!m.Moving(1201) && m.At(7, a, 1201) == a);
    std::puts("card motion ok");
}
