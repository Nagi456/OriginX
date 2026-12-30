// Home Screen: the blurred background made from the six panorama pictures of the player's own pack.
#include "../HomeBackdrop.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iostream>

using HomeBackdrop::Faces;

static int R(uint32_t c) { return static_cast<int>(c >> 16 & 255); }

static Faces Solid(uint32_t c)
{
    Faces f;
    for (auto& face : f) face.assign(HomeBackdrop::kWork * HomeBackdrop::kWork, c);
    return f;
}

int main()
{
    constexpr int W = HomeBackdrop::kWork, N = HomeBackdrop::kSide;
    // How the game's pictures join (measured on Mojang's own six, 2026-12-27): 0-3 go round to the right, 4 is the
    // sky above 0, 5 the ground below it. {face, edge, other face, its edge, reversed}; edges: 0 top 1 bottom 2 left 3 right.
    const int joins[12][5] = {{0, 3, 1, 2, 0}, {1, 3, 2, 2, 0}, {2, 3, 3, 2, 0}, {3, 3, 0, 2, 0}, {0, 0, 4, 1, 0}, {1, 0, 4, 3, 1},
                              {2, 0, 4, 0, 1}, {3, 0, 4, 2, 0}, {0, 1, 5, 0, 0}, {1, 1, 5, 3, 0}, {2, 1, 5, 1, 1}, {3, 1, 5, 2, 1}};
    const auto at = [](int edge, double t) { return edge == 0 ? std::pair{t, -1.0} : edge == 1 ? std::pair{t, 1.0} : edge == 2 ? std::pair{-1.0, t} : std::pair{1.0, t}; };
    for (const auto& j : joins)
        for (const double t : {-0.9, -0.2, 0.6}) {
            const auto [u, v] = at(j[1], t);
            const auto [p, q] = at(j[3], j[4] ? -t : t);
            const auto a = HomeBackdrop::Direction(j[0], u, v), b = HomeBackdrop::Direction(j[2], p, q);
            for (int i = 0; i < 3; ++i) assert(std::fabs(a[static_cast<size_t>(i)] - b[static_cast<size_t>(i)]) < 1e-9);
        }

    // One colour stays that colour on average, and is solid; no pixel is further off than the grain.
    const int grain = static_cast<int>(std::ceil(HomeBackdrop::kGrain));
    for (const auto& face : HomeBackdrop::Blur(Solid(0xFF405060))) {
        assert(face.size() == static_cast<size_t>(N) * N);
        double sum = 0;
        for (const uint32_t c : face) {
            assert(c >> 24 == 0xFF && std::abs(R(c) - 0x40) <= grain && std::abs(static_cast<int>(c & 255) - 0x60) <= grain);
            sum += R(c);
        }
        assert(std::fabs(sum / static_cast<double>(face.size()) - 0x40) < 0.05);
    }

    // A gentle slope is not a staircase: its steps, each a line over the whole picture, jumped a pixel at a time while the
    // background turned (author, 2026-12-27). 26 levels over the picture were steps of 20 pixels.
    Faces s = Solid(0xFF000000);
    for (auto& face : s)
        for (int i = 0; i < W * W; ++i) face[static_cast<size_t>(i)] = 0xFF000000u | static_cast<uint32_t>(60 + i % W / 10) * 0x010101u;
    const Faces sloped = HomeBackdrop::Blur(s);
    int longest = 0;
    for (int y = N / 4; y < N / 4 + 16; ++y)
        for (int x = N / 4, run = 1; x < 3 * N / 4; ++x) {
            const size_t i = static_cast<size_t>(y * N + x);
            run = sloped[0][i] == sloped[0][i - 1] ? run + 1 : 1;
            longest = std::max(longest, run);
        }
    assert(longest <= 10);

    // A white block touching the right edge of picture 0 runs over into picture 1, and nowhere far away.
    Faces f = Solid(0xFF000000);
    for (int y = W / 2 - 12; y < W / 2 + 12; ++y)
        for (int x = W - 12; x < W; ++x) f[0][static_cast<size_t>(y * W + x)] = 0xFFFFFFFF;
    const Faces out = HomeBackdrop::Blur(f);
    const auto px = [&](int face, int x, int y) { return R(out[static_cast<size_t>(face)][static_cast<size_t>(y * N + x)]); };
    const int here = px(0, N - 1, N / 2), there = px(1, 0, N / 2);
    // The edge itself is half white, and the step across it is no bigger than between any two pixels of such a slope
    // (steepest 255 / (sigma * sqrt(2 pi)) per working pixel, half of that per written one).
    const double slope = 255 / (HomeBackdrop::kSigma * std::sqrt(2 * 3.14159265)) * W / N;
    assert(std::abs((here + there) / 2 - 127) <= 3 + grain && std::abs(here - there) <= slope + 2 + 2 * grain);
    assert(px(0, N - 1 - N / 40, N / 2) > here && px(1, N / 40, N / 2) < there);
    assert(px(1, N / 4, N / 2) <= grain && px(2, N / 2, N / 2) <= grain && px(4, N / 2, N / 2) <= grain);
    // Half of the picture, half of the home screen's indigo (8, 13, 30), solid.
    const auto dark = HomeBackdrop::Darken({HomeBackdrop::Face{0xFF6480C8}, {}, {}, {}, {}, {}});
    assert(dark[0].size() == 1 && dark[0][0] == 0xFF364773 && dark[1].empty());
    std::cout << "home_backdrop ok\n";
}
