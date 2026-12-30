// See ChunkWorld.h.
#include "ChunkWorld.h"

#include "../ChunkLook.h"
#include "../FeatureData.h"
#include "Log.h"
#include "WorldLines.h"
#include "game/ActorRead.h"
#include "game/WorldMap.h"
#include "game/WorldTypes.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace MyClientChunkWorld {
namespace {
namespace Shape = MyClientChunkLook;
namespace Map = MyClientGame::WorldMap;
namespace World = MyClientGame::World;

constexpr int kReach = 4;   // slime chunks this many chunks away

// What to draw, made on the world's tick and only read afterwards.
struct Shown {
    Shape::GridLines grid;
    bool green = false;   // the player's own chunk is a slime chunk
    Shape::GroundLines ground;
};
std::mutex shownMutex;
std::shared_ptr<const Shown> shown;

// The world's tick:
struct Slime {
    Shape::Chunk at{};
    bool read = false;
    float top[256]{};
    Shape::GroundLines lines;
};
std::vector<Slime> slimes;
std::size_t next = 0;   // the one to look at again
struct Place {
    const Level* level = nullptr;
    std::uint32_t look = 0;
    int dimension = -1, x = 0, z = 0;
    bool operator==(const Place& o) const { return level == o.level && look == o.look && dimension == o.dimension && x == o.x && z == o.z; }
} place;
std::unordered_map<const BlockType*, Shape::Kind> kinds;

// The thread that draws the frame:
bool stopped = false;

Shape::Kind KindAt(const BlockSource& region, int x, int y, int z)
{
    const BlockType* type = Map::BlockTypeOf(Map::BlockAt(region, World::GamePos(World::BlockPos{x, y, z})));
    if (!type) return {false, 0};
    const auto known = kinds.find(type);
    if (known != kinds.end()) return known->second;
    const std::string name = MyClientGame::Own::TypeNameOf(*type);
    if (name.empty()) return {false, 0};   // where the game keeps it is not found yet
    return kinds.emplace(type, Shape::KindOf(name)).first->second;
}

// The ground of one chunk, near the player's height. True = it is not what it was.
bool ReadGround(const BlockSource& region, Slime& slime, int feet, int low, int high)
{
    float top[256];
    for (int z = 0; z < 16; ++z)
        for (int x = 0; x < 16; ++x) {
            const int wx = slime.at.x * 16 + x, wz = slime.at.z * 16 + z;
            float& out = top[z * 16 + x];
            out = Shape::kNoGround;
            const int surface = Map::AboveTopSolidBlock(region, wx, wz) - 1;
            if (surface < low) continue;   // not loaded, or a hole to the void
            const int floor = Shape::FloorNear(std::min(feet, surface), low, high, [&](int y) { return KindAt(region, wx, y, wz).ground; });
            if (floor != Shape::kNoFloor) out = float(floor + 1) + KindAt(region, wx, floor + 1, wz).lift;
        }
    if (slime.read && !std::memcmp(top, slime.top, sizeof top)) return false;
    std::memcpy(slime.top, top, sizeof top);
    slime.read = true;
    slime.lines = {};
    Shape::AddGround(slime.at.x, slime.at.z, slime.top, slime.lines);
    return true;
}
}  // namespace

void Clear()
{
    if (place == Place{}) return;
    place = {};
    slimes.clear();
    std::lock_guard guard(shownMutex);
    shown.reset();
}

void Tick(std::uint32_t look, const Level& level, const BlockSource& region, const float feet[3])
{
    Place now;
    if (!Map::DimensionOf(region, now.dimension) || !std::isfinite(feet[0]) || !std::isfinite(feet[1]) || !std::isfinite(feet[2]) ||
        std::fabs(feet[0]) > 3e7f || std::fabs(feet[1]) > 1e6f || std::fabs(feet[2]) > 3e7f)
        return Clear();
    now.level = &level;
    now.look = look;
    now.x = int(std::floor(feet[0])) >> 4;
    now.z = int(std::floor(feet[2])) >> 4;
    if (now.level != place.level) kinds.clear();   // the game's block types belong to it
    bool changed = !(now == place);
    const int low = Map::MinimumHeight(region), high = now.dimension == 0 ? 320 : now.dimension == 1 ? 128 : 256;
    const bool slime = (look & MyClientFeatures::ChunkSlime) && now.dimension == 0;
    if (changed) {
        if (now.level != place.level || now.dimension != place.dimension || !slime) slimes.clear();
        std::vector<Shape::Chunk> around;
        if (slime) Shape::SlimeAround(now.x, now.z, kReach, around);
        std::vector<Slime> kept;
        for (const Shape::Chunk& c : around) {
            const auto old = std::find_if(slimes.begin(), slimes.end(), [&](const Slime& s) { return s.at.x == c.x && s.at.z == c.z; });
            if (old != slimes.end()) kept.push_back(std::move(*old));
            else kept.emplace_back().at = c;
        }
        slimes = std::move(kept);
        place = now;
    }
    // The ones not read yet first, the nearest of them; then one after the other, for the blocks and heights that change.
    const int stand = std::clamp(int(std::floor(feet[1] + 0.01f)), low, high);   // also over the top of the world
    int left = 2;
    for (Slime& s : slimes)
        if (left && !s.read) {
            changed = ReadGround(region, s, stand, low, high) || changed;
            --left;
        }
    if (left == 2 && !slimes.empty()) changed = ReadGround(region, slimes[next++ % slimes.size()], stand, low, high) || changed;
    if (!changed) return;

    const auto made = std::make_shared<Shown>();
    if (look & MyClientFeatures::ChunkGrid) Shape::AddGrid(now.x, now.z, low, high, made->grid);
    made->green = slime && Shape::IsSlime(now.x, now.z);
    for (const Slime& s : slimes) {
        made->ground.stripes.insert(made->ground.stripes.end(), s.lines.stripes.begin(), s.lines.stripes.end());
        made->ground.rim.insert(made->ground.rim.end(), s.lines.rim.begin(), s.lines.rim.end());
    }
    std::lock_guard guard(shownMutex);
    shown = made;
}

void Draw(ScreenContext& screen)
{
    if (stopped) return;
    std::shared_ptr<const Shown> what;
    {
        std::lock_guard guard(shownMutex);
        what = shown;
    }
    if (!what) return;
    MyClientWorldLines::Scene scene;
    const auto ready = MyClientWorldLines::Open(screen, scene);
    std::uint32_t fault = 0;
    if (ready == MyClientWorldLines::Ready::Yes) {
        const auto thin = scene.Pen(1), thick = scene.Pen(MyClientHitboxLook::LineWidth(scene.height));
        static MyClientWorldLines::Lines parts[6];
        const auto fill = [&](int part, const std::vector<Shape::Line>& lines, const MyClientHitboxLook::Pen& pen) {
            parts[part].clear();
            for (const Shape::Line& line : lines) {
                double p[2][3];
                for (int end = 0; end < 2; ++end)
                    for (int k = 0; k < 3; ++k) p[end][k] = line.v[end][k] - scene.origin[k];
                pen.Make(p[0], p[1], 0, parts[part]);
            }
        };
        fill(0, what->grid.red, thick);
        fill(1, what->grid.yellow, thin);
        fill(2, what->grid.teal, thin);
        fill(3, what->grid.blue, thick);
        fill(4, what->ground.stripes, thin);
        fill(5, what->ground.rim, thick);
        const MyClientWorldLines::Batch batches[] = {{Shape::kRed, {&parts[0]}},
                                                     {what->green ? Shape::kGreen : Shape::kYellow, {&parts[1]}},
                                                     {what->green ? Shape::kDarkGreen : Shape::kTeal, {&parts[2]}},
                                                     {Shape::kBlue, {&parts[3]}},
                                                     {Shape::kGreen, {&parts[4], &parts[5]}}};
        fault = MyClientWorldLines::Draw(scene, batches, std::size(batches));
        static bool told = false;
        if (!told && !fault) {
            told = true;
            MyClientLog::Get().info("Chunk Border: drawn in the world ({} grid lines, {} on the ground of slime chunks)",
                                    what->grid.yellow.size() + what->grid.teal.size() + what->grid.blue.size() + what->grid.red.size(),
                                    what->ground.stripes.size() + what->ground.rim.size());
        }
    }
    if (ready == MyClientWorldLines::Ready::Never || fault) {
        stopped = true;
        MyClientLog::Get().warn("Chunk Border: not drawn ({}, fault {:#x})", fault ? "the game's drawing failed" : "its drawing functions are not known", fault);
    }
}
}  // namespace MyClientChunkWorld
