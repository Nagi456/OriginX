// Host test for WallCulling.h: the ray through block cells and the per-actor cache.
#include "../WallCulling.h"
#include <cassert>
#include <cstdio>

using namespace WallCulling;

int main()
{
    const float from[3] = {0.5f, 1.5f, 0.5f}, to[3] = {10.5f, 1.5f, 0.5f};
    // Same cell: nothing between
    assert(!RayBlocked(from, from, [](int, int, int) { return true; }));
    // OpenAirNotBlocked
    assert(!RayBlocked(from, to, [](int, int, int) { return false; }));
    // WallBlocks
    assert(RayBlocked(from, to, [](int x, int, int) { return x == 5; }));
    // StartCellIgnored / EndCellIgnored
    assert(!RayBlocked(from, to, [](int x, int y, int z) { return x == 0 && y == 1 && z == 0; }));
    assert(!RayBlocked(from, to, [](int x, int y, int z) { return x == 10 && y == 1 && z == 0; }));
    // A wall behind the target does not count
    assert(!RayBlocked(from, to, [](int x, int, int) { return x == 12; }));
    // DiagonalNoCornerLeak: the ray through a block's corner line is stopped by that block
    {
        const float a[3] = {0.5f, 1.5f, 0.5f}, b[3] = {6.5f, 1.5f, 6.5f};
        assert(RayBlocked(a, b, [](int x, int y, int z) { return x == 3 && y == 1 && z == 3; }));
    }
    // Negative directions work the same
    assert(RayBlocked(to, from, [](int x, int, int) { return x == 5; }));
    {
        const float a[3] = {-3.5f, 70.2f, -8.5f}, b[3] = {-3.5f, 60.2f, -8.5f};
        assert(RayBlocked(a, b, [](int, int y, int) { return y == 65; }));
        assert(!RayBlocked(a, b, [](int, int y, int) { return y == 59; }));
    }
    // LongRayDrawn: more cells than MaxCells is never "hidden"
    {
        const float a[3] = {0.5f, 1.5f, 0.5f}, b[3] = {300.5f, 1.5f, 0.5f};
        assert(!RayBlocked(a, b, [](int x, int, int) { return x != 0 && x != 300; }));
    }
    // HiddenNeedsAllPoints: a wall up to y 1 leaves the top of the box visible; up to y 2 hides it all
    {
        const float camera[3] = {0.5f, 1.6f, 0.5f}, lo[3] = {9.7f, 1.0f, 0.2f}, hi[3] = {10.3f, 2.8f, 0.8f};
        assert(!Hidden(camera, lo, hi, [](int x, int y, int) { return x == 5 && y <= 1; }));
        assert(Hidden(camera, lo, hi, [](int x, int y, int) { return x == 5 && y <= 2; }));
        assert(!Hidden(camera, lo, hi, [](int, int, int) { return false; }));
    }
    // CacheFreshThenExpires / CacheExpires
    {
        static Cache cache;
        int actor = 0, other = 0;
        bool hidden = false;
        assert(!cache.Lookup(&actor, 10, hidden));
        cache.Store(&actor, 10, true);
        assert(cache.Lookup(&actor, 13, hidden) && hidden);
        assert(!cache.Lookup(&actor, 14, hidden));
        assert(!cache.Lookup(&other, 11, hidden));
        cache.Store(&actor, 20, false);
        assert(cache.Lookup(&actor, 21, hidden) && !hidden);
        // the frame counter wrapping round does not keep an entry alive
        cache.Store(&actor, 0xFFFFFFFEu, true);
        assert(cache.Lookup(&actor, 1u, hidden) && hidden);
        assert(!cache.Lookup(&actor, 3u, hidden));
    }
    std::puts("wall culling ok");
    return 0;
}
