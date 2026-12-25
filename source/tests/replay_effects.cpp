// Replay editor effects: colour, brightness, saturation, vignette (ReplayEffects.h).
#include "../ReplayEffects.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace MyClientReplayFx;

static bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

int main()
{
    // No effect: the picture stays as it is.
    {
        assert(!Params{}.Active());
        uint32_t px[2] = {0xFF336699u, 0x80FFFFFFu};
        Apply(px, 2, 1, 2, Params{});
        assert(px[0] == 0xFF336699u && px[1] == 0x80FFFFFFu);
    }
    // Black and white: grey by the usual weights; saturation 0 is the same.
    {
        float r = 1, g = 0, b = 0;
        Pixel(r, g, b, 0.5f, 0.5f, Params{BlackWhite, 0, 1, 0});
        assert(Near(r, 0.299f) && Near(g, 0.299f) && Near(b, 0.299f));
        float r2 = 1, g2 = 0, b2 = 0;
        Pixel(r2, g2, b2, 0.5f, 0.5f, Params{Normal, 0, 0, 0});
        assert(Near(r2, 0.299f) && Near(g2, 0.299f));
    }
    // Sepia: warm, red above green above blue.
    {
        float r = 0.5f, g = 0.5f, b = 0.5f;
        Pixel(r, g, b, 0.5f, 0.5f, Params{Sepia, 0, 1, 0});
        assert(Near(r, 0.6f) && Near(g, 0.47f) && Near(b, 0.325f));
    }
    // Brightness adds and clamps; saturation 2 pushes away from grey and clamps.
    {
        float r = 0.9f, g = 0.5f, b = 0.1f;
        Pixel(r, g, b, 0.5f, 0.5f, Params{Normal, 0.2f, 1, 0});
        assert(Near(r, 1.f) && Near(g, 0.7f) && Near(b, 0.3f));
        float r2 = 0.6f, g2 = 0.4f, b2 = 0.4f;
        Pixel(r2, g2, b2, 0.5f, 0.5f, Params{Normal, 0, 2, 0});
        const float y = 0.299f * 0.6f + 0.587f * 0.4f + 0.114f * 0.4f;
        assert(Near(r2, y + 2 * (0.6f - y)) && Near(g2, y + 2 * (0.4f - y)));
    }
    // Vignette: the middle stays, a corner gets darker.
    {
        float r = 1, g = 1, b = 1;
        Pixel(r, g, b, 0.5f, 0.5f, Params{Normal, 0, 1, 1});
        assert(Near(r, 1.f));
        float cr = 1, cg = 1, cb = 1;
        Pixel(cr, cg, cb, 0.f, 0.f, Params{Normal, 0, 1, 1});
        assert(cr < 0.2f && Near(cr, cg));
    }
    // Apply keeps alpha and writes BGRA.
    {
        uint32_t px[1] = {0x7F00FF00u};   // green, alpha 0x7F
        Apply(px, 1, 1, 1, Params{BlackWhite, 0, 1, 0});
        const uint32_t grey = static_cast<uint32_t>(0.587f * 255 + 0.5f);
        assert(px[0] == (0x7F000000u | grey << 16 | grey << 8 | grey));
    }
    // Sane keeps the editor's values only.
    {
        const Params bad = Sane(Params{7, 3.f, -1.f, 5.f});
        assert(!bad.Active());
        const Params good = Sane(Params{Sepia, -0.2f, 1.5f, 0.6f});
        assert(good.color == Sepia && Near(good.brightness, -0.2f) && Near(good.saturation, 1.5f) && Near(good.vignette, 0.6f));
    }
    std::puts("replay effects ok");
    return 0;
}
