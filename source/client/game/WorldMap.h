#pragma once
#include "VtableProbe.h"

#include "ClientInstance.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>

class Actor;
class Biome;
class Block;
class BlockPos;
class BlockSource;
class BlockType;
class ClientInstance;
class IMinecraftGame;
class Level;
class LevelData;

namespace MyClientGame::WorldMap {
namespace Layout {
#define MYCLIENT_MAP_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_MAP_LAYOUT
}

inline const std::byte* At(const void* object, const unsigned (&offsets)[5])
{
    return static_cast<const std::byte*>(object) + offsets[ClientLayout::VersionIndex];
}

template <class T>
T Copy(const void* object, const unsigned (&offsets)[5])
{
    static_assert(std::is_trivially_copyable_v<T>);
    T value;
    std::memcpy(&value, At(object, offsets), sizeof value);
    return value;
}

inline BlockSource* ClientRegion(ClientInstance& client)
{
    return ClientLayout::Call<BlockSource*>(client, Layout::ClientRegionSlot);
}

inline bool InServer(const ClientInstance& client)
{
    const auto* game = ClientLayout::Call<const IMinecraftGame*>(client, Layout::ClientGameSlot);
    return !game || ClientLayout::Call<bool>(*game, Layout::InServerSlot);
}

inline std::string LevelId(const Level& level)
{
    return ClientLayout::Call<std::string>(level, Layout::LevelIdSlot);
}

inline std::string LevelName(Level& level)
{
    const auto* data = ClientLayout::Call<const LevelData*>(level, Layout::LevelDataSlot);
    return data ? *reinterpret_cast<const std::string*>(At(data, Layout::LevelDataName)) : std::string{};
}

inline bool DimensionOf(const BlockSource& source, int& dimension)
{
    const void* data = Copy<const void*>(&source, Layout::SourceDimension);
    if (!data) return false;
    dimension = Copy<int>(data, Layout::DimensionId);
    return true;
}

inline int MinimumHeight(const BlockSource& source)
{
    return ClientLayout::Call<short>(source, Layout::MinHeightSlot);
}

inline short AboveTopSolidBlock(const BlockSource& source, int x, int z)
{
    auto* const* table = *reinterpret_cast<void* const* const*>(&source);
    using Fn = short (*)(const BlockSource*, int, int, bool, bool);
    return reinterpret_cast<Fn>(MyClientGame::SlotEntry(const_cast<void* const*>(table), Layout::AboveTopSolidBlockSlot[ClientLayout::VersionIndex]))(&source, x, z, true, true);
}

inline const Block* BlockAt(const BlockSource& source, const BlockPos& position)
{
    auto* const* table = *reinterpret_cast<void* const* const*>(&source);
    using Fn = const Block* (*)(const BlockSource*, const BlockPos&);
    return reinterpret_cast<Fn>(MyClientGame::SlotEntry(const_cast<void* const*>(table), Layout::BlockSlot[ClientLayout::VersionIndex]))(&source, position);
}

inline const BlockType* BlockTypeOf(const Block* block)
{
    return block ? Copy<const BlockType*>(block, Layout::BlockType) : nullptr;
}

struct Color { float r, g, b, a; };

inline Color MapColor(const BlockType& type)
{
    return Copy<Color>(&type, Layout::BlockColor);
}

inline const std::string& MapBlockName(const BlockType& type)
{
    const auto* names = At(&type, Layout::BlockNames);
    const auto* fullName = At(names, Layout::BlockFullName);
    return *reinterpret_cast<const std::string*>(At(fullName, Layout::HashString));
}

// The hash the game keeps beside that name (HashedString: the hash, then the text).
inline std::uint64_t MapBlockNameHash(const BlockType& type)
{
    std::uint64_t hash;
    std::memcpy(&hash, At(At(&type, Layout::BlockNames), Layout::BlockFullName), sizeof hash);
    return hash;
}

inline const std::string& BiomeName(const Biome& biome)
{
    const auto* hash = At(&biome, Layout::BiomeHash);
    return *reinterpret_cast<const std::string*>(At(hash, Layout::HashString));
}

struct Position { float x, y, z; };
struct Angles { float x, y; };

inline bool ActorPosition(const Actor& actor, Position& out)
{
    const auto* components = At(&actor, Layout::ActorComponents);
    const auto* state = Copy<const void*>(components, Layout::StateVector);
    if (!state) return false;
    out = Copy<Position>(state, Layout::StatePosition);
    return true;
}

inline float ActorYaw(const Actor& actor)
{
    const auto* components = At(&actor, Layout::ActorComponents);
    const auto* rotation = Copy<const void*>(components, Layout::Rotation);
    return rotation ? Copy<Angles>(rotation, Layout::RotationAngles).y : 0.f;
}

inline std::uint32_t Categories(const Actor& actor)
{
    return Copy<std::uint32_t>(&actor, Layout::ActorCategories);
}

inline constexpr std::uint32_t PlayerCategory = 1u << 0;
inline constexpr std::uint32_t MobCategory = 1u << 1;
inline constexpr std::uint32_t MonsterCategory = 1u << 2;
inline constexpr std::uint32_t ItemCategory = 1u << 10;

// Actor::isInvisible (virtual).
inline bool Invisible(const Actor& actor)
{
    return ClientLayout::Call<bool>(actor, Layout::InvisibleSlot);
}
}
