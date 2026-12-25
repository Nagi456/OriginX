// Hitbox occlusion: which segments of a box's edges may be drawn (HitboxOcclusion.h).
#include "../HitboxOcclusion.h"
#include <cassert>
#include <cstdio>
using namespace MyClientHitbox;

// A wall: the block layer 5 <= x < 6, everywhere. A ray is clear when it does not cross it.
static bool Clear(const float a[3], const float b[3]) {
    const float lo = a[0] < b[0] ? a[0] : b[0], hi = a[0] < b[0] ? b[0] : a[0];
    return hi < 5.f || lo >= 6.f;
}
static int Shown(const uint8_t m[12]) { int n = 0; for (int e = 0; e < 12; e++) for (int s = 0; s < 8; s++) n += (m[e] >> s) & 1; return n; }
static MyClientTabList::Box BoxAt(float x0, float x1) { MyClientTabList::Box b{}; b.min[0] = x0; b.max[0] = x1; b.min[1] = 0; b.max[1] = 1.8f; b.min[2] = 0; b.max[2] = 0.6f; return b; }

int main()
{
    const float eye[3] = {0, 1.6f, 0.3f}, still[3] = {0, 0, 0};
    uint8_t m[12];
    // In front of the wall: everything; behind it: nothing.
    EdgeMasks(BoxAt(2, 2.6f), eye, still, still, Clear, m);
    assert(Shown(m) == 96);
    EdgeMasks(BoxAt(8, 8.6f), eye, still, still, Clear, m);
    assert(Shown(m) == 0);
    // Half in the wall: a segment is drawn only when both of its ends are clear, so nothing pokes through.
    EdgeMasks(BoxAt(4.7f, 5.3f), eye, still, still, Clear, m);
    for (int e = 0; e < 12; e++) {
        float a[3], b[3];
        MyClientTabList::Box box = BoxAt(4.7f, 5.3f);
        MyClientTabList::Corner(box, MyClientTabList::kEdges[e][0], a);
        MyClientTabList::Corner(box, MyClientTabList::kEdges[e][1], b);
        for (int s = 0; s < 8; s++) if ((m[e] >> s) & 1)
            for (int k = s; k <= s + 1; k++) assert(a[0] + (b[0] - a[0]) * k / 8.f < 5.07f);   // 0.06: a box touching a wall still shows
    }
    // Walking out from behind the wall: the game still draws it between the last two ticks, so the box where it
    // was a tick ago must be clear too (2026-12-01, user report: hitboxes sometimes seen through walls).
    const float cameFrom[3] = {6.f, 0, 0};   // a tick ago it was 6 blocks further, behind the wall
    EdgeMasks(BoxAt(2, 2.6f), eye, cameFrom, still, Clear, m);
    assert(Shown(m) == 0);
    // The viewer stepping out: their eye a tick ago counts too.
    const float eyeFrom[3] = {7.f, 0, 0};    // eye was at x = 7, the wall between
    EdgeMasks(BoxAt(2, 2.6f), eye, still, eyeFrom, Clear, m);
    assert(Shown(m) == 0);
    // Only scattered bits clear (2026-12-01 test144 photo: white fragments on a wall): the whole box is hidden.
    {
        int calls = 0;
        const auto fewClear = [&](const float*, const float*) { return (calls++ % 12) < 2; };
        EdgeMasks(BoxAt(2, 2.6f), eye, still, still, fewClear, m);
        assert(Shown(m) == 0);
    }
    // A player behind a low wall, the top showing: kept.
    {
        const auto lowWall = [](const float*, const float* b) { return b[1] > 1.2f; };
        EdgeMasks(BoxAt(2, 2.6f), eye, still, still, lowWall, m);
        assert(Shown(m) >= 24);
    }
    std::puts("hitbox occlusion ok");
    return 0;
}
