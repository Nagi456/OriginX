// LoadingClock: the launcher's loading screen renders, the arc follows the percent, and it is fast enough to animate.
#include "launcher/LoadingClock.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static uint32_t At(const std::vector<uint32_t>& px, int w, int x, int y) { return px[static_cast<size_t>(y) * w + x]; }
static int Blue(uint32_t p) { return p & 255; }
static int Red(uint32_t p) { return (p >> 16) & 255; }

int main(int argc, char** argv)
{
    const int w = 955, h = 615;
    LoadingClock::Canvas c;
    std::vector<uint32_t> px(static_cast<size_t>(w) * h);
    const auto L = LoadingClock::LayoutFor(w, h);
    // 25%: the arc is lit at 3 o'clock's side (just before it), dark at 9 o'clock.
    LoadingClock::Render(c, w, h, LoadingClock::Frame{1.0, 0.25});
    LoadingClock::Pack(c, px.data());
    const double arcAngle = 0.5 * LoadingClock::kPi - 0.2;   // a little before 3 o'clock
    const int ax = static_cast<int>(L.cx + std::sin(arcAngle) * 202 * L.s);
    const int ay = static_cast<int>(L.cy - std::cos(arcAngle) * 202 * L.s);
    const uint32_t lit = At(px, w, ax, ay);
    // The same spot at 10%: the arc has not reached it, so it is dimmer and less blue.
    LoadingClock::Render(c, w, h, LoadingClock::Frame{1.0, 0.10});
    LoadingClock::Pack(c, px.data());
    const uint32_t before = At(px, w, ax, ay);
    CHECK(Blue(lit) > 150);
    CHECK(Red(before) + 20 < Red(lit) || Blue(before) + 20 < Blue(lit));
    // The centre sparkle is bright white.
    const uint32_t centre = At(px, w, static_cast<int>(L.cx), static_cast<int>(L.cy));
    CHECK(Red(centre) > 240 && Blue(centre) > 240);
    // A corner is the dark sky.
    CHECK(Blue(At(px, w, 2, 2)) < 80);
    // Speed: one frame at 955x615.
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 5; ++i) LoadingClock::Render(c, w, h, LoadingClock::Frame{i * 0.1, -1});
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 5;
    std::printf("frame %.1f ms\n", ms);
    CHECK(ms < 60);
    if (argc > 1)
    {
        LoadingClock::Render(c, w, h, LoadingClock::Frame{1.0, 0.62});
        LoadingClock::Pack(c, px.data());
        FILE* f = std::fopen(argv[1], "wb");
        std::fprintf(f, "P6 %d %d 255\n", w, h);
        for (uint32_t p : px) { const unsigned char rgb[3] = {static_cast<unsigned char>(p >> 16), static_cast<unsigned char>(p >> 8), static_cast<unsigned char>(p)}; std::fwrite(rgb, 1, 3, f); }
        std::fclose(f);
    }
    std::printf(failures ? "launcher_loading_clock: %d failures\n" : "launcher_loading_clock: ok\n", failures);
    return failures ? 1 : 0;
}
