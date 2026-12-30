// See GlassFaces.h.
#include "GlassFaces.h"

#include "../GlassEdges.h"
#include "GameRva.h"
#include "GameSymbols.h"
#include "Log.h"
#include "OwnHook.h"
#include "game/WorldMap.h"
#include "game/WorldTypes.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstring>

class BlockTessellator;
class BlockGraphics;
class TextureUVCoordinateSet;

namespace MyClientGlass {
namespace {
namespace Map = MyClientGame::WorldMap;

constexpr const char* FaceSymbol = "MyClient::BlockTessellator::_getTexture(pos, block, face, variant, graphics)";
inline constexpr std::size_t FacePictureSize = 0x60;   // TextureUVCoordinateSet, the same in every version
bool found = false, hooked = false;
std::atomic<bool> joined{false};     // read by the threads that build the chunks
std::atomic<bool> rebuild{false};
GlassEdges::Switch wanted;           // the game's thread

// The name's hash is the key: a block type of a world that was left may come back at the same address as another one.
bool GlassType(const BlockType& type)
{
    struct Known { std::uint64_t name; bool glass; };
    static thread_local std::array<Known, 64> known{};
    const std::uint64_t name = Map::MapBlockNameHash(type);
    Known& slot = known[(name ^ name >> 32) % known.size()];
    if (!name || slot.name != name) slot = {name, GlassEdges::IsGlass(Map::MapBlockName(type))};
    return slot.glass;
}

unsigned JoinedSides(const BlockSource& region, const BlockPos& at, const BlockType& type, unsigned face)
{
    const MyClientGame::World::BlockPos& p = MyClientGame::World::PosOf(at);
    unsigned sides = 0;
    for (unsigned side = 0; side < 4; ++side) {
        const GlassEdges::Step& step = GlassEdges::kSides[face][side];
        const MyClientGame::World::BlockPos beside{p.x + step.x, p.y + step.y, p.z + step.z};
        if (Map::BlockTypeOf(Map::BlockAt(region, MyClientGame::World::GamePos(beside))) == &type) sides |= 1u << side;
    }
    return sides;
}

// The game keeps the answer only while it draws the block (a few faces at a time), so each thread hands out a few in turn.
// Bytes and not an object: the picture's name inside stays the original's.
const TextureUVCoordinateSet* CutCopy(const TextureUVCoordinateSet* whole, unsigned sides)
{
    struct alignas(8) Copy { std::byte bytes[FacePictureSize]; };
    static thread_local std::array<Copy, 16> copies;
    static thread_local unsigned next = 0;
    Copy& copy = copies[next++ % copies.size()];
    std::memcpy(copy.bytes, whole, sizeof copy.bytes);
    GlassEdges::Rect rect;
    static_assert(sizeof rect == 16);   // u0, v0, u1, v1: the same order as the game's
    std::byte* where = copy.bytes + Map::Layout::FacePictureRect[MyClientGame::ClientLayout::VersionIndex];
    std::memcpy(&rect, where, sizeof rect);
    rect = GlassEdges::Cut(rect, sides);
    std::memcpy(where, &rect, sizeof rect);
    return reinterpret_cast<const TextureUVCoordinateSet*>(copy.bytes);
}

MYCLIENT_INSTANCE_HOOK(GlassFaceHook, MyClientHook::Priority::Normal, MyClientGame::Target(FaceSymbol), const TextureUVCoordinateSet*,
                       const BlockPos& at, const Block& block, unsigned char face, int variant, const BlockGraphics* graphics)
{
    // Not origin(): several threads ask for every face of every block, and its counter would have them wait for each other.
    const TextureUVCoordinateSet* whole = (this->*_OriginalFunc)(at, block, face, variant, graphics);
    if (!joined.load(std::memory_order_relaxed) || !whole || face >= 6) return whole;
    const BlockType* type = Map::BlockTypeOf(&block);
    if (!type || !GlassType(*type)) return whole;
    const auto* region = Map::Copy<const BlockSource*>(this, Map::Layout::TessellatorRegion);
    if (!region) return whole;
    const unsigned sides = JoinedSides(*region, at, *type, face);
    return sides ? CutCopy(whole, sides) : whole;
}
}  // namespace

void Install()
{
    found = MyClientGame::Target(FaceSymbol) != 0;
    if (!found) MyClientLog::Get().warn("Connected Glass: the game's face pictures were not found; glass keeps its lines.");
}
bool Ready() { return found; }

void Request(bool on, bool fresh, std::uint64_t now)
{
    if (!found || !wanted.Next(fresh, on, now)) return;
    // Ours only from the first time it is wanted: without the feature the chunks are built by the game alone.
    if (wanted.On() && !hooked) {
        hooked = GlassFaceHook::hook() == 0;
        if (!hooked) { found = false; MyClientLog::Get().warn("Connected Glass: {}", MyClientHook::LastError()); return; }
    }
    joined.store(wanted.On(), std::memory_order_relaxed);
    rebuild.store(true);
    MyClientLog::Get().info("Connected Glass: {}", wanted.On() ? "on" : "off");
}
bool TakeRebuild() { return rebuild.exchange(false); }
void KeepRebuild() { rebuild.store(true); }
}  // namespace MyClientGlass
