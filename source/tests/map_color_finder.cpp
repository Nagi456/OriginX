// client/game/MapColorFinder.h: finding BlockType::mMapColor by known block colours (26.70.3 moved it).
#include "../client/game/MapColorFinder.h"

#include <cassert>
#include <cstdio>
#include <vector>

using namespace MyClientGame::MapColorFinder;

namespace {
std::vector<std::byte> Type() { return std::vector<std::byte>(kTo, std::byte{0}); }
void Put(std::vector<std::byte>& type, unsigned at, float r, float g, float b, float a)
{
    const float c[4] = {r, g, b, a};
    std::memcpy(type.data() + at, c, sizeof c);
}
void PutRgb(std::vector<std::byte>& type, unsigned at, int r, int g, int b) { Put(type, at, r / 255.f, g / 255.f, b / 255.f, 1.f); }
}  // namespace

int main()
{
    // Stone, then dirt, with the colour at 0x178: found after the second colour.
    {
        Finder finder;
        auto stone = Type(), dirt = Type();
        PutRgb(stone, 0x178, 112, 112, 112);
        PutRgb(stone, 0x40, 112, 112, 112);   // a second place that happens to hold stone's colour
        PutRgb(dirt, 0x178, 151, 109, 77);
        assert(finder.Feed("minecraft:stone", stone.data()) == -1 && finder.Candidates() == 2);
        assert(finder.Feed("minecraft:dirt", dirt.data()) == 0x178);
        assert(finder.Found() == 0x178);
    }
    // Two blocks of the same colour do not settle it, even when only one offset is left.
    {
        Finder finder;
        auto stone = Type(), cobble = Type();
        PutRgb(stone, 0x168, 112, 112, 112);
        PutRgb(cobble, 0x168, 112, 112, 112);
        assert(finder.Feed("minecraft:stone", stone.data()) == -1);
        assert(finder.Feed("minecraft:cobblestone", cobble.data()) == -1);
        auto sand = Type();
        PutRgb(sand, 0x168, 247, 233, 163);
        assert(finder.Feed("minecraft:sand", sand.data()) == 0x168);
    }
    // Blocks that are not references, repeats and alpha 0 change nothing.
    {
        Finder finder;
        auto grass = Type(), stone = Type(), dirt = Type();
        PutRgb(grass, 0x100, 112, 112, 112);
        assert(finder.Feed("minecraft:grass_block", grass.data()) == -1 && finder.Candidates() == 0);
        PutRgb(stone, 0x100, 112, 112, 112);
        assert(finder.Feed("minecraft:stone", stone.data()) == -1 && finder.Candidates() == 1);
        assert(finder.Feed("minecraft:stone", stone.data()) == -1);   // already counted
        Put(dirt, 0x100, 151 / 255.f, 109 / 255.f, 77 / 255.f, 0.f);  // alpha 0: not a match
        assert(finder.Feed("minecraft:dirt", dirt.data()) == -1);
        assert(finder.Feed("minecraft:dirt", nullptr) == -1);
    }
    // A reference whose colour sits elsewhere starts the search again instead of finding nothing for ever.
    {
        Finder finder;
        auto stone = Type(), dirt = Type(), sand = Type();
        PutRgb(stone, 0x40, 112, 112, 112);   // a stray match only
        PutRgb(dirt, 0x190, 151, 109, 77);
        PutRgb(sand, 0x190, 247, 233, 163);
        assert(finder.Feed("minecraft:stone", stone.data()) == -1);
        assert(finder.Feed("minecraft:dirt", dirt.data()) == -1 && finder.Candidates() == 1);
        assert(finder.Feed("minecraft:sand", sand.data()) == 0x190);
    }
    // Nothing that looks like a colour: never found.
    {
        Finder finder;
        auto stone = Type(), dirt = Type();
        assert(finder.Feed("minecraft:stone", stone.data()) == -1);
        assert(finder.Feed("minecraft:dirt", dirt.data()) == -1);
        assert(finder.Found() == -1);
    }
    std::puts("map_color_finder ok");
}
