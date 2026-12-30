// The cape on the Closet's turning player: where it hangs and which part of the cape's picture is seen.
#include "../CapeModel.h"
#include <cassert>
#include <cmath>
#include <cstdio>

using namespace CapeModel;
static bool Near(float a, float b) { return std::fabs(a - b) < 0.02f; }

int main()
{
    // It hangs from the shoulders (24 up) behind the back, the jacket layer (2.25) included, and swings out at the bottom.
    float top[3], bottom[3], q[3] = {0, 0, 0}, w[3] = {0, -16, 0};
    FromCape(q, top); FromCape(w, bottom);
    assert(Near(top[1], 24) && top[2] < -2.25f);
    assert(bottom[1] > 7.5f && bottom[1] < 9 && bottom[2] < top[2] - 1.5f);
    float back[3];
    ToCape(bottom, back);
    assert(Near(back[0], 0) && Near(back[1], -16) && Near(back[2], 0));

    // A ray from behind (toward +z) meets the outside: the left of the picture is on the viewer's left (the player's left, +x).
    float u, v;
    Hit hit;
    const float dir[3] = {0, 0, 1};
    { const float o[3] = {4.9f, 23.5f, -100}; assert(Trace(o, dir, hit)); assert(hit.axis == 2 && hit.sign < 0); Spot(hit, u, v);
      assert(u > 1 && u < 1.3f && v > 1 && v < 2); }
    { const float o[3] = {-4.9f, 9.5f, -100}; assert(Trace(o, dir, hit)); Spot(hit, u, v); assert(u > 10.7f && u < 11 && v > 15 && v < 17); }
    // From the front its inside (12..22), not turned over: the viewer's left is the player's right (-x).
    { const float o[3] = {-4.9f, 12, 100}, d[3] = {0, 0, -1}; assert(Trace(o, d, hit)); assert(hit.axis == 2 && hit.sign > 0); Spot(hit, u, v); assert(u > 12 && u < 12.3f); }
    // From the side its thin edge.
    { const float o[3] = {100, 20, 0}; const float t[3] = {0, -4, -0.5f}; float side[3]; FromCape(t, side);
      const float from[3] = {100, side[1], side[2]}, d[3] = {-1, 0, 0}; (void)o; assert(Trace(from, d, hit)); assert(hit.axis == 0 && hit.sign > 0); Spot(hit, u, v); assert(u >= 0 && u <= 1 && v > 4 && v < 6); }
    { const float o[3] = {6, 12, -100}; assert(!Trace(o, dir, hit)); }
    { const float o[3] = {0, 3, -100}; assert(!Trace(o, dir, hit)); }

    // Every spot lies in the cape's own part of the picture (22 x 17 of 64 x 32).
    for (float x = -4.99f; x < 5; x += 0.37f) for (float y = 8.6f; y < 24; y += 0.41f)
        for (int side : {-1, 1}) {
            const float o[3] = {x, y, side * 100.f}, d[3] = {0, 0, (float)-side};
            if (!Trace(o, d, hit)) continue;
            Spot(hit, u, v);
            assert(u >= 0 && u < 22 && v >= 0 && v < 17);
        }

    // The colour: the picture's own pixel; see-through where the picture is.
    std::vector<uint8_t> rgba(128 * 64 * 4, 0);
    const auto put = [&](int px, int py, uint8_t r, uint8_t g, uint8_t b) { uint8_t* p = &rgba[(py * 128 + px) * 4]; p[0] = r; p[1] = g; p[2] = b; p[3] = 255; };
    for (int y = 2; y < 34; ++y) for (int x = 2; x < 12; ++x) put(x, y, 10, 20, 30);   // the outside's left half only
    uint32_t rgb = 0;
    { const float o[3] = {4, 16, -100}; assert(Trace(o, dir, hit) && Texel(rgba, 128, 64, hit, rgb) && rgb == 0x0A141E); }
    { const float o[3] = {-4, 16, -100}; assert(Trace(o, dir, hit) && !Texel(rgba, 128, 64, hit, rgb)); }
    assert(!Texel(std::vector<uint8_t>{}, 128, 64, hit, rgb));   // no picture: nothing, never a read past the end
    std::puts("cape model ok");
}
