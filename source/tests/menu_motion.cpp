// The G menu's motion (2026-12-20 author request: Flarial-like opening and smooth scrolling, own timings).
#include "../MenuMotion.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace MenuMotion;

static bool Near(float a, float b, float e = 0.001f) { return std::fabs(a - b) <= e; }

int main()
{
    // Opening: 0.26 s ease-out; the panel grows from 94 % and rises 16 units into place.
    assert(Near(OpenT(0), 0) && Near(OpenT(260), 1) && Near(OpenT(1000), 1) && Near(OpenT(-5), 0));
    assert(OpenT(130) > 0.85f && OpenT(130) < 0.9f);   // 1 - 0.5^3
    assert(Near(OpenScale(0), 0.94f) && Near(OpenScale(1), 1));

    // Tiles come in one after another: 90 ms + 40 ms per row + 14 ms per column, each over 0.22 s.
    assert(Near(TileT(89, 0, 0), 0) && TileT(91, 0, 0) > 0 && Near(TileT(310, 0, 0), 1));
    assert(Near(TileT(130 + 28, 1, 2), 0) && Near(TileT(130 + 28 + 220, 1, 2), 1));
    assert(TileT(200, 0, 0) > TileT(200, 0, 1) && TileT(200, 0, 1) > TileT(200, 1, 0));
    assert(Near(TileT(OpenDoneMs(7, 3), 6, 2), 1));   // the last visible tile is in place when the opening is done

    // Scrolling glides to the target row (settles in about 0.2 s), and lands exactly on it.
    float s = 0;
    s = Glide(s, 1, 16);
    assert(s > 0.2f && s < 0.35f);
    for (int i = 0; i < 12; i++) s = Glide(s, 1, 16);
    assert(s > 0.97f);
    for (int i = 0; i < 20; i++) s = Glide(s, 1, 16);
    assert(s == 1.0f);
    assert(Glide(3, 3, 16) == 3.0f && Glide(2, 0, 0) == 2.0f);
    assert(Glide(0, 2, 100000) == 2.0f);   // a long frame (the menu was idle) lands on the target

    // Rows cut by the list's top and bottom fade out over a band; inside the list nothing changes.
    assert(Near(EdgeFade(300, 124, 684, 12, 12), 1));
    assert(Near(EdgeFade(124, 124, 684, 12, 12), 0) && Near(EdgeFade(130, 124, 684, 12, 12), 0.5f));
    assert(Near(EdgeFade(136, 124, 684, 12, 12), 1) && Near(EdgeFade(678, 124, 684, 12, 12), 0.5f));
    assert(Near(EdgeFade(684, 124, 684, 12, 12), 0) && Near(EdgeFade(100, 124, 684, 12, 12), 0));
    std::puts("menu motion ok");
}
