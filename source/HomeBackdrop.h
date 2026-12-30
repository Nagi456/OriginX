#pragma once
// Home Screen's background: the six panorama pictures the game would show (the player's own pack's, else the game's),
// blurred on the player's PC. Blurring each picture alone leaves lines where two meet, so the margin around a picture is
// taken from its neighbours. No picture of a pack or of the game is shipped.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace HomeBackdrop {

inline constexpr int kWork = 256, kSide = 512;      // side of a picture while blurring / as written
inline constexpr double kSigma = 4.0;               // blur, in working pixels (256 = 90 degrees)
inline constexpr int kMargin = 12;
// A fine grain, in levels of 255: without it the blur's slopes are staircases of one colour, whose edges jump over the screen
// a pixel at a time while the background turns, and it looks as if it stuttered (measured, 2026-12-27: test376).
inline constexpr double kGrain = 2.5;
using Face = std::vector<uint32_t>;                 // 0xAARRGGBB, row by row
using Faces = std::array<Face, 6>;                  // panorama_0 ... panorama_5

// The direction seen at (u, v) of a picture, u to the right and v down, both -1..1: x right, y up, z into picture 0.
inline std::array<double, 3> Direction(int face, double u, double v)
{
    switch (face) {
    case 0: return {u, -v, 1};
    case 1: return {1, -v, -u};
    case 2: return {-u, -v, -1};
    case 3: return {-1, -v, u};
    case 4: return {u, 1, v};
    default: return {u, -1, -v};
    }
}

namespace detail {
struct Rgb { float r = 0, g = 0, b = 0; };

inline Rgb Mix(const Face& f, double x, double y)   // between the four pixels around (x, y), pixel centres at .5
{
    x = std::clamp(x - 0.5, 0.0, kWork - 1.0); y = std::clamp(y - 0.5, 0.0, kWork - 1.0);
    const int x0 = static_cast<int>(x), y0 = static_cast<int>(y), x1 = std::min(x0 + 1, kWork - 1), y1 = std::min(y0 + 1, kWork - 1);
    const float fx = static_cast<float>(x - x0), fy = static_cast<float>(y - y0);
    const auto part = [&](int px, int py, float w) {
        const uint32_t c = f[static_cast<size_t>(py) * kWork + static_cast<size_t>(px)];
        return Rgb{(c >> 16 & 255) * w, (c >> 8 & 255) * w, (c & 255) * w};
    };
    const Rgb a = part(x0, y0, (1 - fx) * (1 - fy)), b = part(x1, y0, fx * (1 - fy)), c = part(x0, y1, (1 - fx) * fy), d = part(x1, y1, fx * fy);
    return {a.r + b.r + c.r + d.r, a.g + b.g + c.g + d.g, a.b + b.b + c.b + d.b};
}

// The colour in a direction, whichever picture it falls on.
inline Rgb Look(const Faces& faces, const std::array<double, 3>& d)
{
    const double ax = std::fabs(d[0]), ay = std::fabs(d[1]), az = std::fabs(d[2]);
    int face; double u, v, m;
    if (az >= ax && az >= ay) { m = az; face = d[2] > 0 ? 0 : 2; u = d[2] > 0 ? d[0] : -d[0]; v = -d[1]; }
    else if (ax >= ay)        { m = ax; face = d[0] > 0 ? 1 : 3; u = d[0] > 0 ? -d[2] : d[2]; v = -d[1]; }
    else                      { m = ay; face = d[1] > 0 ? 4 : 5; u = d[0]; v = d[1] > 0 ? d[2] : -d[2]; }
    return Mix(faces[static_cast<size_t>(face)], (u / m + 1) / 2 * kWork, (v / m + 1) / 2 * kWork);
}
} // namespace detail

// A picture of any size as kWork x kWork pixels (for ones smaller than that: WIC only makes pictures smaller).
inline Face Fit(int w, int h, const std::vector<uint32_t>& px)
{
    Face out(static_cast<size_t>(kWork) * kWork, 0xFF000000u);
    if (w <= 0 || h <= 0 || px.size() < static_cast<size_t>(w) * static_cast<size_t>(h)) return out;
    for (int y = 0; y < kWork; ++y)
        for (int x = 0; x < kWork; ++x)
            out[static_cast<size_t>(y) * kWork + static_cast<size_t>(x)] = 0xFF000000u | px[static_cast<size_t>(y * h / kWork) * static_cast<size_t>(w) + static_cast<size_t>(x * w / kWork)];
    return out;
}

// Every picture must hold kWork x kWork pixels.
inline Faces Blur(const Faces& in)
{
    using detail::Rgb;
    constexpr int ring = kWork + 2, wide = ring + 2 * kMargin;   // ring: one blurred pixel past each edge, for the enlarging
    float weight[2 * kMargin + 1], sum = 0;
    for (int i = -kMargin; i <= kMargin; ++i) sum += weight[i + kMargin] = static_cast<float>(std::exp(-i * i / (2 * kSigma * kSigma)));
    for (float& w : weight) w /= sum;
    const auto index = [](int x, int y, int w) { return static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x); };

    Faces out;
    std::vector<Rgb> padded(static_cast<size_t>(wide) * wide), across(static_cast<size_t>(ring) * wide), blurred(static_cast<size_t>(ring) * ring);
    for (int face = 0; face < 6; ++face) {
        for (int y = 0; y < wide; ++y)
            for (int x = 0; x < wide; ++x) {
                const int px = x - kMargin - 1, py = y - kMargin - 1;
                if (px >= 0 && px < kWork && py >= 0 && py < kWork) {
                    const uint32_t c = in[static_cast<size_t>(face)][index(px, py, kWork)];
                    padded[index(x, y, wide)] = {static_cast<float>(c >> 16 & 255), static_cast<float>(c >> 8 & 255), static_cast<float>(c & 255)};
                } else
                    padded[index(x, y, wide)] = detail::Look(in, Direction(face, (px + 0.5) * 2 / kWork - 1, (py + 0.5) * 2 / kWork - 1));
            }
        const auto blur = [&](auto&& source) {
            Rgb t;
            for (int i = 0; i <= 2 * kMargin; ++i) { const Rgb& c = source(i); t.r += c.r * weight[i]; t.g += c.g * weight[i]; t.b += c.b * weight[i]; }
            return t;
        };
        for (int y = 0; y < wide; ++y)
            for (int x = 0; x < ring; ++x) across[index(x, y, ring)] = blur([&](int i) -> const Rgb& { return padded[index(x + i, y, wide)]; });
        for (int y = 0; y < ring; ++y)
            for (int x = 0; x < ring; ++x) blurred[index(x, y, ring)] = blur([&](int i) -> const Rgb& { return across[index(x, y + i, ring)]; });

        Face& f = out[static_cast<size_t>(face)];
        f.resize(static_cast<size_t>(kSide) * kSide);
        uint64_t seed = static_cast<uint64_t>(face) + 1;
        const auto random = [&seed] { seed = seed * 6364136223846793005u + 1442695040888963407u; return static_cast<float>(seed >> 40) / 16777216.0f; };   // 0..1
        for (int y = 0; y < kSide; ++y)
            for (int x = 0; x < kSide; ++x) {
                const double sx = (x + 0.5) * kWork / kSide + 0.5, sy = (y + 0.5) * kWork / kSide + 0.5;   // + 1 for the ring, - 0.5 to the centre
                const int x0 = static_cast<int>(sx), y0 = static_cast<int>(sy), x1 = x0 + 1, y1 = y0 + 1;
                const float fx = static_cast<float>(sx - x0), fy = static_cast<float>(sy - y0);
                const Rgb &a = blurred[index(x0, y0, ring)], &b = blurred[index(x1, y0, ring)], &c = blurred[index(x0, y1, ring)], &d = blurred[index(x1, y1, ring)];
                const float grain = (random() - random()) * static_cast<float>(kGrain) + 0.5f;
                const auto part = [&](float Rgb::*m) {
                    const float v = (a.*m * (1 - fx) + b.*m * fx) * (1 - fy) + (c.*m * (1 - fx) + d.*m * fx) * fy;
                    return static_cast<uint32_t>(std::clamp(v + grain, 0.0f, 255.0f));
                };
                f[index(x, y, kSide)] = 0xFF000000u | part(&Rgb::r) << 16 | part(&Rgb::g) << 8 | part(&Rgb::b);
            }
    }
    return out;
}

// The home screen's indigo laid over the finished pictures. In the pictures and not only on the screen: the game shows the
// background alone for a moment before a screen is drawn over it, and it was bright then (author 2026-12-30).
inline constexpr double kDark = 0.5;
inline Faces Darken(Faces faces)
{
    for (auto& face : faces)
        for (auto& p : face) {
            const auto part = [&](int shift, int indigo) { return static_cast<uint32_t>(((p >> shift) & 255) * (1 - kDark) + indigo * kDark + 0.5) << shift; };
            p = 0xFF000000u | part(16, 8) | part(8, 13) | part(0, 30);
        }
    return faces;
}

} // namespace HomeBackdrop
