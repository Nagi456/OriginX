// Smooth scrolling of the G menu's lists (2026-12-22 author request: smoother than test322's glide).
#include "../SmoothScroll.h"
#include "../MenuPlace.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
using namespace SmoothScroll;

static bool Near(double a, double b, double e = 0.001) { return std::fabs(a - b) <= e; }

int main()
{
    // The spring starts gently, never overshoots one notch, and lands exactly on the target in about 0.3 s.
    {
        Spring s; s.Rest(0);
        double last = 0, first = 0; int frames = 0;
        for (; frames < 200 && s.moving; frames++) {
            s.Step(1, 1000.0 / 144);
            if (frames == 0) first = s.x;
            assert(s.x >= last && s.x <= 1.0);
            last = s.x;
        }
        assert(first > 0 && first < 0.03);          // no jump in the first frame
        assert(!s.moving && s.x == 1.0);
        assert(frames * 1000.0 / 144 > 150 && frames * 1000.0 / 144 < 400);
    }
    // The same place whatever the frame rate.
    {
        Spring a, b; a.Rest(0); b.Rest(0);
        for (int i = 0; i < 12; i++) a.Step(3, 10);
        for (int i = 0; i < 4; i++) b.Step(3, 30);
        assert(Near(a.x, b.x, 1e-6) && Near(a.v, b.v, 1e-6));
    }
    // Another notch on the way keeps the speed (no stop and start again).
    {
        Spring s; s.Rest(0);
        for (int i = 0; i < 10; i++) s.Step(1, 7);
        const double v = s.v; s.Step(2, 0.01);
        assert(v > 0 && Near(s.v, v, v * 0.2));
    }
    // Turning the wheel back: the far side is never passed.
    {
        Spring s; s.Rest(0);
        for (int i = 0; i < 8; i++) s.Step(4, 7);
        for (int i = 0; i < 300 && s.moving; i++) { s.Step(0, 7); assert(s.x >= 0); }
        assert(s.x == 0 && !s.moving);
    }
    // A long stall lands on the target.
    { Spring s; s.Rest(0); s.Step(5, 100000); assert(s.x == 5 && !s.moving); }

    // The wheel: 120 = one row; finer wheels add up; turning round drops what was left over.
    {
        Wheel w;
        assert(w.Rows(-120) == 1 && w.Rows(120) == -1 && w.Rows(-360) == 3);
        assert(w.Rows(-30) == 0 && w.Rows(-30) == 0 && w.Rows(-30) == 0 && w.Rows(-30) == 1);
        assert(w.Rows(-90) == 0 && w.Rows(60) == 0 && w.Rows(60) == -1);
    }

    // Rows of different heights: where a fractional row index is.
    {
        const std::vector<float> tops{0, 38, 88, 138, 188};
        assert(Near(At(tops, 0), 0) && Near(At(tops, 0.5), 19) && Near(At(tops, 1), 38) && Near(At(tops, 2.5), 113));
        assert(Near(At(tops, -1), 0) && Near(At(tops, 9), 188) && At({}, 1) == 0);
        assert(RowPx(2, 10.4) == 21 && RowPx(3, 10.4) == 31 && Near(RowPx(2.5, 10.4), 26));
    }

    // Drawing the strip into the picture: whole-pixel and half-pixel offsets, the edges, and nothing outside.
    {
        const uint32_t panel = 0xFF000000;
        std::vector<uint32_t> strip(2 * 6);
        for (int y = 0; y < 6; y++) strip[y * 2] = strip[y * 2 + 1] = 0xFF000000u | uint32_t(y * 40) << 8;
        std::vector<uint32_t> out(4 * 6, 0x12345678u);
        const auto full = [](int) { return 256; };
        Blit(out.data(), 4, 1, 1, 5, strip.data(), 2, 6, 1.0, panel, full);
        assert(out[0] == 0x12345678u && out[4 * 5 + 1] == 0x12345678u);   // rows above and below
        assert(out[4 + 0] == 0x12345678u && out[4 + 3] == 0x12345678u);   // columns beside
        assert(out[4 + 1] == strip[2] && out[4 * 4 + 2] == strip[4 * 2]);
        Blit(out.data(), 4, 1, 1, 5, strip.data(), 2, 6, 1.5, panel, full);
        assert(out[4 + 1] == 0xFF003C00u);                                // between 40 and 80
        Blit(out.data(), 4, 1, 1, 5, strip.data(), 2, 6, 4.0, panel, full);
        assert(out[4 * 3 + 1] == panel);                                  // past the strip: the panel
        Blit(out.data(), 4, 1, 1, 5, strip.data(), 2, 6, -2.0, panel, full);
        assert(out[4 + 1] == panel && out[4 * 3 + 1] == strip[0]);
        Blit(out.data(), 4, 1, 1, 5, strip.data(), 2, 6, 1.0, panel, [](int y) { return y == 1 ? 0 : 128; });
        assert(out[4 + 1] == panel && out[4 * 2 + 1] == 0xFF002800u);     // faded edge rows
    }

    // Four pixels at a time gives what one at a time gives.
    {
        std::vector<uint32_t> a, b;
        uint32_t seed = 7;
        for (int i = 0; i < 4099; i++) { seed = seed * 1664525u + 1013904223u; a.push_back(0xFF000000u | seed >> 8); seed = seed * 1664525u + 1013904223u; b.push_back(0xFF000000u | seed >> 8); }
        a[0] = 0xFFFFFFFFu; b[0] = 0xFFFFFFFFu;
        for (uint32_t f : {0u, 1u, 77u, 128u, 255u, 256u}) {
            std::vector<uint32_t> d(a.size());
            MixRow(d.data(), a.data(), b.data(), int(a.size()), f);
            for (size_t i = 0; i < a.size(); i++) assert(d[i] == Mix(a[i], b[i], f));
        }
    }

    // Opening the menu again shows what was open when it closed; the HUD editor and Replays are not pages.
    {
        MenuPlace::Last<int> last{0, 0};
        last.Note(true, false, false, 2, 7);
        assert(last.category == 2 && last.detail == 7);
        last.Note(true, true, false, 1, 0);    // closed from the HUD editor
        last.Note(true, false, true, 0, 0);    // from Replays
        last.Note(false, false, false, 0, 0);  // was not open
        assert(last.category == 2 && last.detail == 7);
    }
    std::puts("smooth scroll ok");
}
