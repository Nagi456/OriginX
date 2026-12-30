#pragma once
// The look of the Chunk Border module (author, 2026-12-25: "like Java"): a fine grid on the walls of the chunk you are in, red
// lines at the corners of the chunks around it, and green lines on the ground of slime chunks. Pure code: tests/chunk_look.cpp.
// client/ChunkWorld.cpp draws it inside the game's world, so the ground and trees hide what is behind them; MapHud.h colours
// the slime chunks on the maps.
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <string_view>
#include <vector>

namespace MyClientChunkLook {

// ---- Slime chunks ----
// The first number of a Mersenne Twister (MT19937) started with `seed`, without the 624 words it does not need.
inline uint32_t FirstRandom(uint32_t seed)
{
    uint32_t word = seed, second = 0;
    for (uint32_t i = 1; i <= 397; ++i) {
        word = 1812433253u * (word ^ (word >> 30)) + i;
        if (i == 1) second = word;
    }
    uint32_t y = (seed & 0x80000000u) | (second & 0x7fffffffu);
    y = word ^ (y >> 1) ^ ((y & 1) ? 0x9908b0dfu : 0u);
    y ^= y >> 11;
    y ^= (y << 7) & 0x9d2c5680u;
    y ^= (y << 15) & 0xefc60000u;
    return y ^ (y >> 18);
}
// Bedrock's rule, read in the game's own program (26.51.1, where a slime asks whether it may spawn): the chunk's place alone
// decides, the same in every world. Only in the overworld, and there slimes come below y 40.
inline bool IsSlime(int chunkX, int chunkZ)
{
    return FirstRandom((static_cast<uint32_t>(chunkX) * 0x1f1f1f1fu) ^ static_cast<uint32_t>(chunkZ)) % 10 == 0;
}
constexpr uint32_t kGreen = 0x38e04a, kDarkGreen = 0x0f9a2c;

struct Chunk { int x, z; };
// The slime chunks up to `reach` chunks away, the nearest first.
inline void SlimeAround(int chunkX, int chunkZ, int reach, std::vector<Chunk>& out)
{
    out.clear();
    for (int x = chunkX - reach; x <= chunkX + reach; ++x)
        for (int z = chunkZ - reach; z <= chunkZ + reach; ++z)
            if (IsSlime(x, z)) out.push_back({x, z});
    const auto away = [&](const Chunk& c) { return (c.x - chunkX) * (c.x - chunkX) + (c.z - chunkZ) * (c.z - chunkZ); };
    std::stable_sort(out.begin(), out.end(), [&](const Chunk& a, const Chunk& b) { return away(a) < away(b); });
}

// ---- Lines, in the world's own coordinates ----
struct Line { double v[2][3]; };
constexpr uint32_t kYellow = 0xffff00, kTeal = 0x009b9b, kBlue = 0x4040ff, kRed = 0xff2020;

struct GridLines { std::vector<Line> yellow, teal, blue, red; };
inline void AddGrid(int chunkX, int chunkZ, int low, int high, GridLines& out)
{
    if (high <= low) return;
    const double x = chunkX * 16.0, z = chunkZ * 16.0;
    const auto upright = [&](std::vector<Line>& to, double px, double pz) {
        to.push_back({{{px, double(low), pz}, {px, double(high), pz}}});
    };
    const auto ring = [&](std::vector<Line>& to, double y) {
        to.push_back({{{x, y, z}, {x + 16, y, z}}});
        to.push_back({{{x + 16, y, z}, {x + 16, y, z + 16}}});
        to.push_back({{{x + 16, y, z + 16}, {x, y, z + 16}}});
        to.push_back({{{x, y, z + 16}, {x, y, z}}});
    };
    for (int k = 2; k < 16; k += 2) {
        auto& to = k % 4 == 0 ? out.teal : out.yellow;
        for (int side = 0; side <= 16; side += 16) {
            upright(to, x + k, z + side);
            upright(to, x + side, z + k);
        }
    }
    for (int y = low + (low & 1); y <= high; y += 2) ring(y % 16 == 0 ? out.blue : y % 8 == 0 ? out.teal : out.yellow, y);
    for (int a = -16; a <= 32; a += 16)
        for (int b = -16; b <= 32; b += 16)
            upright(a >= 0 && a <= 16 && b >= 0 && b <= 16 ? out.blue : out.red, x + a, z + b);
}

// ---- The ground of a slime chunk ----
constexpr float kNoGround = -1e9f;
constexpr double kAbove = 0.025;   // over the ground, in blocks
struct GroundLines { std::vector<Line> stripes, rim; };
// top: the height of the ground's surface in each of the 16 x 16 columns ([z * 16 + x]), kNoGround where it is not known.
inline void AddGround(int chunkX, int chunkZ, const float top[256], GroundLines& out)
{
    const double x0 = chunkX * 16.0, z0 = chunkZ * 16.0;
    const auto at = [&](int x, int z) { return top[z * 16 + x]; };
    // Slanted lines x + z = sum, half a block apart. A line goes on over all columns of one height.
    for (int half = 1; half < 64; ++half) {
        const double sum = half / 2.0, step = half % 2 ? 0.5 : 1.0;
        const double from = std::max(0.0, sum - 16), to = std::min(16.0, sum);
        double start = from;
        float height = kNoGround;
        const auto finish = [&](double end) {
            if (height != kNoGround && end > start)
                out.stripes.push_back({{{x0 + start, height + kAbove, z0 + sum - start}, {x0 + end, height + kAbove, z0 + sum - end}}});
        };
        for (double x = from; x < to; x += step) {
            const double middle = x + step / 2;
            const float now = at(int(middle), int(sum - middle));
            if (now == height) continue;
            finish(x);
            start = x;
            height = now;
        }
        finish(to);
    }
    // The border follows the ground, with a short upright where it steps.
    for (int side = 0; side < 4; ++side) {
        const double fixed = side % 2 ? 16 : 0;
        const auto point = [&](int k, double y, double (&p)[3]) {
            p[0] = x0 + (side < 2 ? k : fixed);
            p[1] = y + kAbove;
            p[2] = z0 + (side < 2 ? fixed : k);
        };
        const auto edge = [&](int k) { return side < 2 ? at(k, side ? 15 : 0) : at(side == 3 ? 15 : 0, k); };
        int start = 0;
        for (int k = 0; k < 16; ++k) {
            if (k < 15 && edge(k + 1) == edge(k)) continue;
            if (edge(k) != kNoGround) {
                Line line;
                point(start, edge(k), line.v[0]);
                point(k + 1, edge(k), line.v[1]);
                out.rim.push_back(line);
                if (k < 15 && edge(k + 1) != kNoGround) {
                    point(k + 1, edge(k + 1), line.v[0]);
                    out.rim.push_back(line);
                }
            }
            start = k + 1;
        }
    }
}

// The top of the ground nearest to the height `feet`: the floor of the cave you are in, or the surface. ground(y): is there any
// at this height. Gives up after a while: kNoFloor.
constexpr int kNoFloor = INT_MIN;
template <class Ground>
int FloorNear(int feet, int low, int high, Ground&& ground)
{
    constexpr int kUp = 32, kDown = 64;
    if (feet < low || feet > high) return kNoFloor;
    if (ground(feet)) {
        for (int y = feet + 1; y <= high && y <= feet + kUp; ++y)
            if (!ground(y)) return y - 1;
        return kNoFloor;
    }
    for (int y = feet - 1; y >= low && y >= feet - kDown; --y)
        if (ground(y)) return y;
    return kNoFloor;
}

// What a block is for these lines. Not ground: what one walks through. lift: how high a thin cover (snow, a carpet) lies.
struct Kind { bool ground; float lift; };
inline Kind KindOf(std::string_view name)
{
    if (name.rfind("minecraft:", 0) == 0) name.remove_prefix(10);
    const auto ends = [&](std::string_view with) { return name.size() >= with.size() && name.substr(name.size() - with.size()) == with; };
    if (name == "snow_layer") return {false, 0.125f};
    if (ends("carpet")) return {false, 0.0625f};
    static constexpr std::string_view through[] = {
        "", "air", "cave_air", "structure_void", "barrier", "web", "fire", "soul_fire", "redstone_wire", "trip_wire", "tripwire_hook", "lever", "ladder",
        "tallgrass", "double_plant", "red_flower", "yellow_flower", "deadbush", "poppy", "dandelion", "blue_orchid", "allium", "azure_bluet",
        "oxeye_daisy", "cornflower", "lily_of_the_valley", "wither_rose", "torchflower", "sunflower", "lilac", "peony", "pitcher_plant", "bush",
        "pink_petals", "wildflowers", "leaf_litter", "cactus_flower", "nether_sprouts", "crimson_roots", "warped_roots", "hanging_roots", "glow_lichen",
        "sculk_vein", "spore_blossom", "pale_hanging_moss", "wheat", "carrots", "potatoes", "beetroot", "nether_wart", "melon_stem", "pumpkin_stem",
        "sugar_cane", "reeds", "bamboo", "big_dripleaf", "small_dripleaf_block", "lily_pad", "waterlily", "frog_spawn", "frame", "glow_frame"};
    if (std::find(std::begin(through), std::end(through), name) != std::end(through) || name.rfind("light_block", 0) == 0 ||
        name.rfind("cave_vines", 0) == 0) return {false, 0};
    for (const std::string_view with : {"_grass", "fern", "_tulip", "_sapling", "_bush", "_eyeblossom", "_mushroom", "_fungus", "_crop", "_propagule",
                                        "torch", "vine", "vines", "rail", "_button", "_sign", "_banner", "_pressure_plate"})
        if (ends(with)) return {false, 0};
    return {true, 0};
}
}  // namespace MyClientChunkLook
