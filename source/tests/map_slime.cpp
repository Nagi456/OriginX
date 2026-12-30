// Slime chunks on the minimap and the world map (MapSlime.h, author 2026-12-25).
#include "../MapSlime.h"
#undef NDEBUG
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <vector>
using namespace MyClientMap;

namespace {
constexpr uint32_t kMap = 0xff646464u;
std::vector<uint32_t> Tinted(const View& view, int w, int h)
{
    std::vector<uint32_t> pixels(size_t(w) * h, kMap);
    TintSlime(view, w, h, pixels);
    return pixels;
}
int Changed(const std::vector<uint32_t>& pixels)
{
    int n = 0;
    for (uint32_t p : pixels) n += p != kMap;
    return n;
}
}  // namespace

int main()
{
    // Chunk (-25, -17) is a slime chunk (tests/chunk_look.cpp): blocks x -400 to -384, z -272 to -256. One block is 4 pixels.
    const int w = 200, h = 160;
    const View view{-392, -264, 4, 0};
    const auto pixels = Tinted(view, w, h);
    const auto at = [&](int x, int y) { return pixels[size_t(y) * w + x]; };
    const uint32_t inside = at(100, 80);
    assert(inside != kMap && (inside >> 24) == 255);
    assert(((inside >> 8) & 255) > 120 && ((inside >> 16) & 255) < 100);   // the map under a green sheet
    // The chunk is 64 pixels wide, with a border one pixel wide in full green.
    const uint32_t border = 0xff000000u | MyClientChunkLook::kGreen;
    for (int k = 68; k < 132; k++) assert(at(k, 48) == border && at(k, 111) == border && at(68, k - 20) == border && at(131, k - 20) == border);
    assert(at(69, 49) == inside && at(130, 110) == inside);
    // The chunks beside it are none, and stay as they were.
    for (int d = -1; d <= 1; d++)
        for (int e = -1; e <= 1; e++)
            if ((d || e) && !MyClientChunkLook::IsSlime(-25 + d, -17 + e)) assert(at(100 + d * 40, 80 + e * 40) == kMap);
    assert(!MyClientChunkLook::IsSlime(-26, -17) && at(67, 80) == kMap);

    // The minimap that turns with you: the same area, turned.
    const int turned = Changed(Tinted({-392, -264, 4, 0.7}, 90, 90)), straight = Changed(Tinted({-392, -264, 4, 0}, 90, 90));
    assert(straight == 64 * 64 && turned > straight - 200 && turned < straight + 200);

    // North up is painted chunk by chunk, turned views pixel by pixel: both give the same picture.
    for (const double zoom : {0.411, 1.37, 2.3, 5.03})   // places where no pixel's middle falls right on a chunk's edge
        for (const View v : {View{-392.137, -264.291, zoom, 0}, View{1000.771, 515.013, zoom, 0}}) {
            View other = v;
            other.angle = 1e-13;
            assert(Tinted(v, 301, 222) == Tinted(other, 301, 222));
        }

    // Zoomed far out a chunk is only a few pixels: nothing, as with the chunk grid.
    assert(Changed(Tinted({0, 0, 0.25, 0}, 400, 400)) == 0);
    // Zoomed out a little: about one chunk in ten.
    const int far = Changed(Tinted({0, 0, 0.5, 0}, 1600, 1600));
    assert(far > 1600 * 1600 / 13 && far < 1600 * 1600 / 8);
    // A wild view draws nothing.
    assert(Changed(Tinted({1e300, 0, 4, 0}, 40, 40)) == 0);

    // The table that remembers chunks gives the rule's answer, also where two chunks share a place in it.
    SlimeTable table;
    for (int round = 0; round < 2; round++)
        for (int x = -700; x < 700; x += 7)
            for (int z = -700; z < 700; z += 11) assert(table.At(x, z) == MyClientChunkLook::IsSlime(x, z));
    std::puts("map_slime: ok");
}
