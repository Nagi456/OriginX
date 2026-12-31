// The Cape tab's fan (author 2026-12-31, look D: "make its scroll animation properly").
#include "../CapeFan.h"
#include "../SmoothScroll.h"
#include <cassert>
#include <cstdio>
using namespace CapeFan;

int main()
{
    // Round and round: the shorter way, also over the end of the row.
    assert(Wrap(0, 13) == 0 && Wrap(12, 13) == -1 && Wrap(-12, 13) == 1 && Wrap(6, 13) == 6 && Wrap(7, 13) == -6);
    assert(Toward(0, 12, 13) == -1 && Toward(12, 0, 13) == 13 && Toward(26.5, 1, 13) == 27);
    assert(Slot(-1, 13) == 12 && Slot(13, 13) == 0 && Slot(26.4, 13) == 0 && Slot(26.6, 13) == 1);

    // The one in the middle is the largest, unturned and lit; each further one smaller, darker, more turned and further out.
    const Place middle = At(0);
    assert(middle.x == 0 && middle.turn == 0 && middle.width == Width && middle.light == 1 && middle.alpha == 1);
    for (int side : {-1, 1})
        for (int d = 1; d <= 4; d++) {
            const Place a = At(side * (d - 1)), b = At(side * d);
            assert(b.width < a.width && b.light < a.light && b.x * side > a.x * side && b.turn * -side > a.turn * -side - 1e-6f);
            assert(std::fabs(b.x) + b.width / 2 <= HalfSpan);
        }
    // It moves without a jump, and what leaves at the edge is gone before it comes back at the other side.
    for (double d = -6.5; d < 6.5; d += 0.01) {
        const Place a = At(d), b = At(d + 0.01);
        assert(std::fabs(a.x - b.x) < 2.2f && std::fabs(a.width - b.width) < 0.6f && std::fabs(a.light - b.light) < 0.01f && std::fabs(a.alpha - b.alpha) < 0.03f);
        assert(std::fabs(a.x - (-At(-d).x)) < 1e-3f);
    }
    assert(At(5.2).alpha == 0 && At(-6.5).alpha == 0);

    // The small capes: the one in the middle of the fan stands out, all others lie back, and between them it changes smoothly.
    for (int slot = 0; slot < 13; slot++) assert(Raised(4, slot, 13) == (slot == 4 ? 1.0f : 0.0f) && Raised(-1, slot, 13) == (slot == 12 ? 1.0f : 0.0f));
    for (double x = 0; x < 13; x += 0.01) {
        float all = 0;
        for (int slot = 0; slot < 13; slot++) {
            const float a = Raised(x, slot, 13);
            assert(a >= 0 && a <= 1 && std::fabs(a - Raised(x + 0.01, slot, 13)) < 0.02f);
            all += a;
        }
        assert(std::fabs(all - 1) < 0.001f);
    }
    assert(SmallLight(1, false) == 1 && SmallLight(1, true) == 1 && SmallLight(0, false) < 0.6f && SmallLight(0, true) > SmallLight(0, false));

    // A picture: light where it is light, its own colour as the glow; a locked one is dark with a padlock.
    std::vector<uint8_t> red(320 * 512 * 4);
    for (size_t i = 0; i < red.size(); i += 4) { red[i] = 220; red[i + 1] = 30; red[i + 2] = 40; red[i + 3] = 255; }
    const Picture open = Make(red.data(), 320, 512, false), locked = Make(red.data(), 320, 512, true);
    assert(open.levels.size() >= 4 && open.levels[1].width == 160 && open.levels[1].height == 256);
    assert(open.levels[0].px[1000] == 0xDC1E28u && (open.glow >> 16) > 150);
    assert((locked.levels[0].px[1000] >> 16) < 110);
    int bright = 0;
    for (uint32_t v : locked.levels[0].px) bright += (v & 0xFF) > 180;
    assert(bright > 300);   // the padlock

    // Drawn flat: solid inside, the background outside, soft round corners between; a mask of what is solid.
    const int W = 300, H = 300;
    std::vector<uint32_t> px(W * H, 0x204060);
    std::vector<uint8_t> mask(W * H, 0);
    const Clip all{0, 0, W, H};
    Card card; card.cx = 150.5f; card.cy = 150; card.width = 100; card.height = 160; card.radius = 8;
    Draw(px.data(), W, all, card, open, mask.data());
    assert(px[150 * W + 150] == 0xDC1E28u && mask[150 * W + 150] && px[150 * W + 90] == 0x204060u && !mask[150 * W + 90]);
    assert(px[71 * W + 101] != 0xDC1E28u && !mask[70 * W + 101]);
    // Its place is not rounded to whole pixels: half a pixel further moves the soft edge.
    const uint32_t left = px[150 * W + 100];
    assert(left != 0x204060u && left != 0xDC1E28u);

    // Turned: narrower, and the side away from us is shorter.
    std::fill(px.begin(), px.end(), 0x204060u); std::fill(mask.begin(), mask.end(), uint8_t(0));
    card.cx = 150; card.turn = 0.7f;
    Draw(px.data(), W, all, card, open, mask.data());
    int first = W, last = 0;
    for (int x = 0; x < W; x++) if (mask[150 * W + x]) { first = std::min(first, x); last = std::max(last, x); }
    const auto tall = [&](int x) { int n = 0; for (int y = 0; y < H; y++) n += mask[y * W + x]; return n; };
    assert(last - first < 86 && last - first > 60 && std::abs(tall(first + 6) - tall(last - 6)) > 15);

    // Nothing is written outside the clip.
    std::fill(px.begin(), px.end(), 7u);
    card.shadow = 20;
    Draw(px.data(), W, Clip{120, 100, 180, 200}, card, open, mask.data());
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (x < 120 || x >= 180 || y < 100 || y >= 200) assert(px[y * W + x] == 7u);

    // The spring of the fan is slower than a list's and lands exactly; a second notch keeps the speed.
    SmoothScroll::Spring s; s.rate = SpringRate; s.Rest(0);
    double ms = 0;
    while (s.moving && ms < 3000) { s.Step(1, 7); ms += 7; assert(s.x <= 1.0001); }
    assert(s.x == 1 && ms > 350 && ms < 900);
    s.Rest(0); for (int i = 0; i < 15; i++) s.Step(1, 7);
    const double v = s.v; s.Step(2, 7); assert(s.v > v);
    // Opening: together in the middle first, then spread.
    assert(Spread(0) == 0 && Spread(SpreadMs) == 1 && Spread(SpreadMs / 2) > 0.5f);
    std::puts("cape fan ok");
}
