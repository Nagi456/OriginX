// Chunk Border's look (ChunkLook.h, author 2026-12-25: "like Java"): which chunks are slime chunks, the grid round your own
// chunk, and the green lines on the ground of a slime chunk.
#include "../ChunkLook.h"
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
using namespace MyClientChunkLook;

namespace {
bool Near(double a, double b) { return std::fabs(a - b) < 1e-6; }
double Length(const Line& l)
{
    return std::sqrt(std::pow(l.v[1][0] - l.v[0][0], 2) + std::pow(l.v[1][1] - l.v[0][1], 2) + std::pow(l.v[1][2] - l.v[0][2], 2));
}
double Total(const std::vector<Line>& lines)
{
    double sum = 0;
    for (const Line& l : lines) sum += Length(l);
    return sum;
}

void Slime()
{
    assert(FirstRandom(5489) == 3499211612u);   // MT19937's reference value
    // Worked out apart from this code (Python), from the rule read in the game's own program (26.51.1).
    assert(IsSlime(-25, -17) && IsSlime(-25, 2) && IsSlime(-22, 8) && IsSlime(-21, -16) && IsSlime(-25, -2));
    assert(!IsSlime(-24, -2));
    int count = 0;
    for (int x = -100; x < 100; x++)
        for (int z = -100; z < 100; z++) count += IsSlime(x, z);
    assert(count > 3700 && count < 4300);   // one in ten
}

void Grid()
{
    GridLines g;
    AddGrid(-3, 2, -64, 320, g);   // the chunk from x -48 to -32, z 32 to 48
    const auto inside = [](const std::vector<Line>& lines) {
        for (const Line& l : lines)
            for (const auto& p : l.v) {
                if (p[0] < -48 || p[0] > -32 || p[2] < 32 || p[2] > 48 || p[1] < -64 || p[1] > 320) return false;
                if (!Near(p[0], -48) && !Near(p[0], -32) && !Near(p[2], 32) && !Near(p[2], 48)) return false;   // on its walls
            }
        return true;
    };
    assert(inside(g.yellow) && inside(g.teal) && inside(g.blue));
    // Walls: upright lines every 2 blocks (teal on every 4th), rings every 2 blocks of height (teal on every 8th).
    // 384 high: 193 levels, 25 of them blue (every 16), 24 teal; the rest yellow.
    assert(g.blue.size() == 4 + 25 * 4);
    assert(g.teal.size() == 3 * 4 + 24 * 4);
    assert(g.yellow.size() == 4 * 4 + 144 * 4);
    // Red: the corners of the chunks around, never your own chunk's (those are blue).
    assert(g.red.size() == 12);
    for (const Line& l : g.red) {
        assert(Near(l.v[0][0], l.v[1][0]) && Near(l.v[0][2], l.v[1][2]) && Near(std::fabs(l.v[1][1] - l.v[0][1]), 384));
        const double x = l.v[0][0], z = l.v[0][2];
        assert(x >= -64 && x <= -16 && z >= 16 && z <= 64);
        assert(!((Near(x, -48) || Near(x, -32)) && (Near(z, 32) || Near(z, 48))));
    }
    GridLines none;
    AddGrid(0, 0, 10, 10, none);
    assert(none.yellow.empty() && none.teal.empty() && none.blue.empty() && none.red.empty());
}

void Ground()
{
    float top[256];
    for (float& t : top) t = 64;
    GroundLines flat;
    AddGround(-1, 0, top, flat);   // x -16 to 0
    // Flat: slanted lines right across the chunk, half a block apart along each axis: long lines, not one per block.
    assert(flat.stripes.size() == 63);
    assert(Near(Total(flat.stripes), 512 * std::sqrt(2.0)));
    for (const Line& l : flat.stripes)
        for (const auto& p : l.v) assert(p[0] >= -16 && p[0] <= 0 && p[2] >= 0 && p[2] <= 16 && p[1] > 64 && p[1] < 64.1);
    // Its border: four lines.
    assert(flat.rim.size() == 4 && Near(Total(flat.rim), 64));

    // One block higher in the middle: the lines go up there, none runs on the old level under it.
    top[7 * 16 + 5] = 65;   // x 5, z 7
    GroundLines bump;
    AddGround(-1, 0, top, bump);
    assert(Near(Total(bump.stripes), Total(flat.stripes)) && bump.stripes.size() > flat.stripes.size() && bump.rim.size() == 4);
    int high = 0;
    for (const Line& l : bump.stripes) {
        const double x = (l.v[0][0] + l.v[1][0]) / 2 + 16, z = (l.v[0][2] + l.v[1][2]) / 2;
        const bool on = x > 5 && x < 6 && z > 7 && z < 8;
        assert(Near(l.v[0][1], l.v[1][1]) && (l.v[0][1] > 65) == on);
        high += on;
    }
    assert(high == 3);

    // At the border the line steps up and down with the ground.
    top[7 * 16 + 5] = 64;
    top[5] = 66;   // x 5, z 0
    GroundLines edge;
    AddGround(-1, 0, top, edge);
    assert(edge.rim.size() == 4 + 2 + 2 && Near(Total(edge.rim), 64 + 4));

    // Where no ground is known (not loaded, a deep hole) nothing is drawn.
    for (float& t : top) t = kNoGround;
    GroundLines empty;
    AddGround(-1, 0, top, empty);
    assert(empty.stripes.empty() && empty.rim.empty());
    top[0] = 70;
    AddGround(-1, 0, top, empty);
    assert(empty.stripes.size() == 3 && empty.rim.size() == 2);
}

void Floor()
{
    // Rock up to 10, a cave from 5 to 7, the surface above 10.
    const auto solid = [](int y) { return (y <= 10 && !(y >= 5 && y <= 7)) || y == 20; };
    int reads = 0;
    const auto look = [&](int y) { reads++; return solid(y); };
    assert(FloorNear(5, -64, 320, look) == 4);     // in the cave: its floor
    assert(FloorNear(7, -64, 320, look) == 4);
    assert(FloorNear(9, -64, 320, look) == 10);    // in the rock: up to the air above it
    assert(FloorNear(4, -64, 320, look) == 4);     // the ground is one higher there
    assert(FloorNear(15, -64, 320, look) == 10);
    reads = 0;
    assert(FloorNear(300, -64, 320, [&](int) { reads++; return false; }) == kNoFloor && reads <= 100);   // nothing below: it gives up
    assert(FloorNear(0, -64, 320, [&](int) { reads++; return true; }) == kNoFloor && reads <= 200);
    assert(FloorNear(-60, -64, 320, [&](int) { return false; }) == kNoFloor);
}

void Ground2()
{
    // What one walks through is not the ground; what lies thinly on it lifts the line.
    for (const char* name : {"minecraft:air", "minecraft:short_grass", "minecraft:tall_grass", "minecraft:fern", "minecraft:poppy", "minecraft:oak_sapling",
                             "minecraft:torch", "minecraft:vine", "minecraft:brown_mushroom", "minecraft:wheat", "minecraft:light_block_15",
                             "minecraft:redstone_wire", "minecraft:rail", "minecraft:sugar_cane", "minecraft:reeds", "minecraft:deadbush",
                             "minecraft:big_dripleaf", "minecraft:cave_vines_head_with_berries", "minecraft:white_tulip", "air", ""})
        assert(KindOf(name).ground == false);
    for (const char* name : {"minecraft:grass_block", "minecraft:stone", "minecraft:water", "minecraft:flowing_water", "minecraft:oak_leaves",
                             "minecraft:brown_mushroom_block", "minecraft:moss_block", "minecraft:seagrass", "minecraft:kelp", "minecraft:snow",
                             "minecraft:sandstone", "minecraft:mangrove_roots", "minecraft:nether_wart_block", "minecraft:crimson_stem", "minecraft:mud"})
        assert(KindOf(name).ground == true);
    assert(!KindOf("minecraft:snow_layer").ground && Near(KindOf("minecraft:snow_layer").lift, 0.125));
    assert(!KindOf("minecraft:white_carpet").ground && Near(KindOf("minecraft:white_carpet").lift, 0.0625));
    assert(!KindOf("minecraft:moss_carpet").ground && KindOf("minecraft:moss_carpet").lift > 0);
    assert(KindOf("minecraft:stone").lift == 0);
}

void Near16()
{
    // The slime chunks around you, the nearest first.
    std::vector<Chunk> around;
    SlimeAround(-24, -2, 4, around);
    int expected = 0;
    for (int x = -28; x <= -20; x++)
        for (int z = -6; z <= 2; z++) expected += IsSlime(x, z);
    assert(int(around.size()) == expected && expected > 0);
    assert(around[0].x == -25 && around[0].z == -2);
    for (size_t i = 1; i < around.size(); i++) {
        const auto far = [&](const Chunk& c) { return (c.x + 24) * (c.x + 24) + (c.z + 2) * (c.z + 2); };
        assert(IsSlime(around[i].x, around[i].z) && far(around[i - 1]) <= far(around[i]));
    }
}
}  // namespace

int main()
{
    Slime();
    Grid();
    Ground();
    Floor();
    Ground2();
    Near16();
    std::puts("chunk_look: ok");
}
