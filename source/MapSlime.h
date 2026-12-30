#pragma once
// Slime chunks on the minimap and the world map (author, 2026-12-25): a green sheet over the chunk and a border one pixel wide.
// Pure code: tests/map_slime.cpp. Which chunks: ChunkLook.h.
#include "ChunkLook.h"
#include "MapView.h"

#include <cmath>
#include <cstdint>
#include <vector>

namespace MyClientMap {
// Remembers what it worked out: the world map shows thousands of chunks at once.
class SlimeTable {
    static constexpr int kSide = 512;
    struct Entry { int32_t x; int32_t zAndSlime; };   // z * 2 + (1 = slime)
    std::vector<Entry> entries_;
public:
    bool At(int x, int z)
    {
        if (entries_.empty()) entries_.assign(size_t(kSide) * kSide, Entry{INT32_MIN, 0});
        Entry& e = entries_[size_t(z & (kSide - 1)) * kSide + size_t(x & (kSide - 1))];
        if (e.x != x || (e.zAndSlime >> 1) != z) e = {x, z * 2 + (MyClientChunkLook::IsSlime(x, z) ? 1 : 0)};
        return (e.zAndSlime & 1) != 0;
    }
};
// pixels: width * height, 0xAARRGGBB, the map with its middle at (view.x, view.z) as MapLook.h's Sheet draws it.
inline void TintSlime(const View& view, int width, int height, std::vector<uint32_t>& pixels)
{
    if (!(view.zoom * 16 >= 6) || !std::isfinite(view.angle) || !(std::fabs(view.x) < 3.1e7) || !(std::fabs(view.z) < 3.1e7) ||
        pixels.size() < size_t(width) * height)
        return;
    static SlimeTable table;
    View from = view;
    int power = 0;
    if (view.angle == 0 && std::frexp(view.zoom, &power) == 0.5) {   // the sheet draws whole pixels there
        from.x = std::floor(view.x * view.zoom) / view.zoom;
        from.z = std::floor(view.z * view.zoom) / view.zoom;
    }
    const double c = std::cos(view.angle) / view.zoom, s = std::sin(view.angle) / view.zoom, edge = 1 / view.zoom;
    const uint32_t border = 0xff000000u | MyClientChunkLook::kGreen;
    const auto sheet = [](uint32_t p) {
        const auto mix = [p](int shift, uint32_t green) { return ((((p >> shift) & 255) * 175 + green * 80) / 255) << shift; };
        return 0xff000000u | mix(16, 60) | mix(8, 240) | mix(0, 90);
    };
    if (view.angle == 0) {
        // North up: a column of pixels and a row each lie in one line of chunks.
        struct Run { int from, to, chunk; };
        std::vector<Run> runs;
        std::vector<uint8_t> rim(size_t(width), 0);
        for (int x = 0; x < width; ++x) {
            const double u = from.x + (x - width / 2 + .5) * c, a = u - std::floor(u / 16) * 16;
            const int chunk = int(std::floor(u / 16));
            if (runs.empty() || runs.back().chunk != chunk) runs.push_back({x, x, chunk});
            runs.back().to = x + 1;
            rim[size_t(x)] = a < edge || a >= 16 - edge;
        }
        for (int y = 0; y < height; ++y) {
            const double v = from.z + (y - height / 2 + .5) * c, b = v - std::floor(v / 16) * 16;
            const int chunk = int(std::floor(v / 16));
            const bool all = b < edge || b >= 16 - edge;
            uint32_t* row = pixels.data() + size_t(y) * width;
            for (const Run& run : runs) {
                if (!table.At(run.chunk, chunk)) continue;
                for (int x = run.from; x < run.to; ++x) row[x] = all || rim[size_t(x)] ? border : sheet(row[x]);
            }
        }
        return;
    }
    int lastX = 0, lastZ = 0;
    bool known = false, slime = false;
    for (int y = 0; y < height; ++y) {
        const double dy = y - height / 2 + .5;
        for (int x = 0; x < width; ++x) {
            const double dx = x - width / 2 + .5, u = from.x + dx * c - dy * s, v = from.z + dx * s + dy * c;
            const int cx = int(std::floor(u / 16)), cz = int(std::floor(v / 16));
            if (!known || cx != lastX || cz != lastZ) {
                known = true;
                lastX = cx;
                lastZ = cz;
                slime = table.At(cx, cz);
            }
            if (!slime) continue;
            uint32_t& p = pixels[size_t(y) * width + x];
            const double a = u - cx * 16.0, b = v - cz * 16.0;
            p = a < edge || b < edge || a >= 16 - edge || b >= 16 - edge ? border : sheet(p);
        }
    }
}
}  // namespace MyClientMap
