// g++ -std=c++17 -Wall -Wextra -Werror -I. tests/launcher_home_shot.cpp -o /tmp/hs && /tmp/hs
#include "launcher/HomeShot.h"
#include <cassert>
#include <vector>

using namespace MyClientLauncher::HomeShot;

namespace {
uint32_t Channel(uint32_t pixel, int shift) { return (pixel >> shift) & 0xFF; }
}

int main()
{
    // The author's 1917 x 1110 screenshot in a wider area: as wide as the source, the height cut evenly.
    {
        const Crop c = CoverCrop(1917, 1110, 846, 443);
        assert(c.x == 0 && c.w == 1917);
        assert(c.h == 1004 && c.y == 53);
    }
    // A taller area: as tall as the source, the width cut evenly.
    {
        const Crop c = CoverCrop(1917, 1110, 500, 500);
        assert(c.y == 0 && c.h == 1110);
        assert(c.w == 1110 && c.x == 403);
    }
    // Same shape: nothing cut.
    {
        const Crop c = CoverCrop(1600, 900, 800, 450);
        assert(c.x == 0 && c.y == 0 && c.w == 1600 && c.h == 900);
    }
    // Nonsense sizes give the whole source.
    {
        const Crop c = CoverCrop(1917, 1110, 0, 443);
        assert(c.x == 0 && c.y == 0 && c.w == 1917 && c.h == 1110);
    }

    // Blur: a flat picture stays flat; a bright dot spreads and keeps about its total light.
    {
        const int w = 40, h = 30;
        std::vector<uint32_t> flat(w * h, 0x00336699u);
        Blur(flat.data(), w, h, 5);
        for (uint32_t p : flat) assert(p == 0x00336699u);

        std::vector<uint32_t> dot(w * h, 0);
        dot[15 * w + 20] = 0x00FFFFFFu;
        Blur(dot.data(), w, h, 3);
        assert(Channel(dot[15 * w + 20], 16) < 255);         // the dot is softened...
        assert(Channel(dot[15 * w + 22], 16) > 0);           // ...and reaches its neighbours
        assert(Channel(dot[0], 16) == 0);                    // but not the far corner
        unsigned total = 0;
        for (uint32_t p : dot) total += Channel(p, 16);
        assert(total > 200 && total < 320);
        // Radius 0 and tiny pictures do nothing.
        std::vector<uint32_t> one{0x00123456u};
        Blur(one.data(), 1, 1, 4);
        assert(one[0] == 0x00123456u);
    }

    // Vignette: light in the middle, darkest in the corners, never fully black.
    {
        const int w = 955, h = 615;
        const double middle = Vignette(w / 2, h / 2, w, h);
        const double corner = Vignette(0, 0, w, h);
        assert(middle >= 0.25 && middle <= 0.45);
        assert(corner >= 0.7 && corner <= 0.85);
        assert(Vignette(w / 2, 0, w, h) > middle && Vignette(w / 2, 0, w, h) < corner);
        for (int y = 0; y < h; y += 13)
            for (int x = 0; x < w; x += 17)
            {
                const double v = Vignette(x, y, w, h);
                assert(v >= middle - 1e-9 && v <= corner + 1e-9);
            }
    }

    // Darkening a pixel toward the background (8, 11, 20).
    assert(Darken(0x00FFFFFFu, 0.0) == 0x00FFFFFFu);
    assert(Darken(0x00FFFFFFu, 1.0) == 0x00080B14u);
    return 0;
}
