// LoadingClock: the launcher's loading screen (look B, chosen by the author on 2026-12-28): the sky turns round the clock and
// the stars' trails grow with the percent. Also what is shown of the percent, and that a frame is quick enough to animate.
#include "launcher/LoadingClock.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

using namespace LoadingClock;
namespace {
int Red(uint32_t p) { return (p >> 16) & 255; }
int Blue(uint32_t p) { return p & 255; }
int Light(uint32_t p) { return Red(p) + ((p >> 8) & 255) + Blue(p); }
struct Picture
{
    int w, h;
    std::vector<uint32_t> px;
    uint32_t At(double x, double y) const { return px[static_cast<size_t>(static_cast<int>(y)) * w + static_cast<int>(x)]; }
    // The place at `turn` of the circle (0 = 12 o'clock, clockwise), `radius` in parts of the dial's radius.
    uint32_t On(const Layout& l, double turn, double radius) const { return At(l.cx + std::sin(turn * 2 * kPi) * radius * l.R, l.cy - std::cos(turn * 2 * kPi) * radius * l.R); }
    long long Sky(const Layout& l) const   // the light outside the clock
    {
        long long sum = 0;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                if (std::hypot(x - l.cx, y - l.cy) > l.R * 1.15) sum += Light(px[static_cast<size_t>(y) * w + x]);
        return sum;
    }
};
Picture Draw(Scene& scene, int w, int h, const Frame& frame) { Picture p{w, h, {}}; scene.Render(w, h, frame, p.px); return p; }
}

int main(int argc, char** argv)
{
    const int w = 955, h = 615;
    Scene scene;
    const auto l = LayoutFor(w, h);
    CHECK(std::abs(l.cx - w / 2.0) < 1 && l.cy - l.R > 0 && l.cy + l.R < h);

    // The ring's light reaches as far as the percent: a little before 3 o'clock it is there at 25 %, not at 10 %.
    const auto quarter = Draw(scene, w, h, {1.0, .25, .25}), tenth = Draw(scene, w, h, {1.0, .10, .10});
    CHECK(quarter.px.size() == static_cast<size_t>(w) * h);
    CHECK(Blue(quarter.On(l, .20, .978)) > 180 && Blue(tenth.On(l, .20, .978)) < 120);
    CHECK(Blue(quarter.On(l, .60, .978)) < 120);
    const auto full = Draw(scene, w, h, {1.0, 1.0, 1.0});
    for (double turn : {.02, .3, .55, .8, .98}) CHECK(Blue(full.On(l, turn, .978)) > 150);
    // The long hand stands at the percent: half way along it at 6 o'clock for 50 %, and not there for 25 %.
    const auto half = Draw(scene, w, h, {1.0, .5, .5});
    CHECK(Light(half.On(l, .5, .45)) > 550 && Light(quarter.On(l, .5, .45)) < 300);
    // A bright star in the middle; the corners are the night.
    CHECK(Light(quarter.At(l.cx, l.cy)) > 720);
    CHECK(Light(quarter.At(2, 2)) < 150 && Light(quarter.At(w - 3, h - 3)) < 150);

    // The stars' trails grow with the percent, and the sky turns while the clock's face stays.
    long long last = 0;
    for (double trail : {0.0, .2, .4, .6, .8, 1.0})
    {
        const auto sky = Draw(scene, w, h, {1.0, .5, trail}).Sky(l);
        CHECK(sky > last + last / 200);
        last = sky;
    }
    const auto later = Draw(scene, w, h, {6.0, .5, .5});
    int moved = 0, face = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            const double r = std::hypot(x - l.cx, y - l.cy) / l.R;
            const bool other = std::abs(Light(later.At(x, y)) - Light(half.At(x, y))) > 60;
            if (r > 1.3) moved += other;
            if (r > .60 && r < .78) face += other && !(std::abs(x - l.cx) < l.R * .2 && y > l.cy) ;
        }
    CHECK(moved > 2000);
    CHECK(face == 0);
    // Twelve numerals, all there, and none of them the thick black box a wrong outline makes.
    for (int i = 0; i < 12; ++i)
    {
        int bright = 0, all = 0;
        const double x = l.cx + std::sin(i * kPi / 6) * l.R * .6875, y = l.cy - std::cos(i * kPi / 6) * l.R * .6875, reach = l.R * .07;
        for (int dy = static_cast<int>(-reach); dy <= reach; ++dy)
            for (int dx = static_cast<int>(-reach); dx <= reach; ++dx, ++all) bright += Light(tenth.At(x + dx, y + dy)) > 380;
        CHECK(bright > all / 12 && bright < all * 2 / 3);
    }
    // Nothing known of the percent: a short light goes round.
    const auto a = Draw(scene, w, h, {.5, -1, .12}), b = Draw(scene, w, h, {3.0, -1, .12});
    CHECK(Blue(a.On(l, .5 * 1.2 / (2 * kPi) - .01, .978)) > 150 && Blue(b.On(l, .5 * 1.2 / (2 * kPi) - .01, .978)) < 120);

    // What is shown of the percent: it moves there smoothly, never past it and never past the ends.
    Motion m;
    m.Step(-1, .033);
    CHECK(m.shown < 0 && m.trail > .1 && m.trail < .13);
    m.Step(0, .033);
    CHECK(m.shown == 0);
    double before = 0;
    for (int i = 0; i < 200; ++i) { m.Step(.5, .033); CHECK(m.shown >= before && m.shown <= .5); before = m.shown; }
    CHECK(m.shown > .499 && m.trail > .499);
    m.Step(1, .033);
    CHECK(m.shown > .5 && m.shown < .9);
    m.Step(1, 100);
    CHECK(m.shown > .999 && m.shown <= 1);
    m.Step(.2, .033);   // tried again from the start
    CHECK(m.shown < 1 && m.shown > .2);
    m.Step(5, 100);
    CHECK(m.shown <= 1);
    m.Step(-1, .033);
    CHECK(m.shown < 0);

    // Any size of window, there and back.
    for (const auto& size : {std::pair<int, int>{1, 1}, {40, 700}, {700, 40}, {320, 200}, {1432, 922}, {w, h}})
        for (double p : {-1.0, 0.0, .37, 1.0}) CHECK(Draw(scene, size.first, size.second, {2.0, p, p < 0 ? .12 : p}).px.size() == static_cast<size_t>(size.first) * size.second);
    CHECK(Draw(scene, w, h, {1.0, .5, .5}).px == half.px);

    // Speed: one frame at the window's size, the sky already made (the best of some: other tests run beside this one).
    double best = 1e9;
    std::vector<uint32_t> px;
    for (int i = 0; i < 12; ++i)
    {
        const auto t0 = std::chrono::steady_clock::now();
        scene.Render(w, h, {i * .1, .95, .95}, px);
        best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    }
    std::printf("frame %.1f ms\n", best);
    CHECK(best < 60);
    if (argc > 5)   // <file.ppm> <width> <height> <time> <percent>
    {
        const int W = std::atoi(argv[2]), H = std::atoi(argv[3]);
        const double p = std::atof(argv[5]);
        const auto t0 = std::chrono::steady_clock::now();
        Scene own;
        const auto picture = Draw(own, W, H, {std::atof(argv[4]), p, p < 0 ? .12 : p});
        std::printf("first %.0f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        FILE* f = std::fopen(argv[1], "wb");
        std::fprintf(f, "P6 %d %d 255\n", W, H);
        for (uint32_t c : picture.px) { const unsigned char rgb[3] = {static_cast<unsigned char>(c >> 16), static_cast<unsigned char>(c >> 8), static_cast<unsigned char>(c)}; std::fwrite(rgb, 1, 3, f); }
        std::fclose(f);
    }
    std::printf(failures ? "launcher_loading_clock: %d failures\n" : "launcher_loading_clock: ok\n", failures);
    return failures ? 1 : 0;
}
