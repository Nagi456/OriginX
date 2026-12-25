#pragma once
#include "VtableProbe.h"
// The game's small world types and class conversions for MyClientData.cpp, without the SDK's headers (unit 5c of
// leaving LeviLamina). tests/layout_check_world.h checks every size, offset and value here against the pinned SDK of
// each version.
//
// The types live in MyClientGame::World because FeatureAdapter.cpp still includes the SDK's Vec3, BlockPos and AABB.
// The shared headers (ActorRead.h, HitResultView.h, ...) hand out the SDK's names; PosOf/BoxOf read those as ours.
#include "ActorRead.h"
#include "ClientInstance.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

class AABB;
class Actor;
class Block;
class Dimension;
class BlockPos;
class BlockSource;
class ClientLevel;
class EntityContext;
class Level;
class LocalPlayer;
class Player;

namespace MyClientGame::World {
namespace Layout {
#define MYCLIENT_MAP_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#define MYCLIENT_HIT_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_HIT_LAYOUT
#undef MYCLIENT_MAP_LAYOUT
}  // namespace Layout

struct Vec3 {
    float x, y, z;
};
struct BlockPos {
    int x, y, z;
};
struct Box {   // AABB
    Vec3 min, max;
};

struct Vec2 {
    float x, y;
};

inline const Box& BoxOf(const ::AABB& box) { return reinterpret_cast<const Box&>(box); }
inline const BlockPos& PosOf(const ::BlockPos& pos) { return reinterpret_cast<const BlockPos&>(pos); }
inline const ::BlockPos& GamePos(const BlockPos& pos) { return reinterpret_cast<const ::BlockPos&>(pos); }

// LocalPlayer -> Player -> Actor and ClientLevel -> Level: each base is the first one, at offset 0 (layout_check), so
// a conversion is the same address.
inline Player& AsPlayer(LocalPlayer& player) { return reinterpret_cast<Player&>(player); }
inline const Player& AsPlayer(const LocalPlayer& player) { return reinterpret_cast<const Player&>(player); }
inline Actor& AsActor(Player& player) { return reinterpret_cast<Actor&>(player); }
inline const Actor& AsActor(const Player& player) { return reinterpret_cast<const Actor&>(player); }
inline Level& AsLevel(ClientLevel& level) { return reinterpret_cast<Level&>(level); }
// An actor known to be a player (its categories say so).
inline Player& AsPlayer(Actor& actor) { return reinterpret_cast<Player&>(actor); }

// Actor::mEntityContext (the ll::TypedStorage holds the EntityContext itself).
inline const EntityContext& ContextOf(const Actor& actor)
{
    return *reinterpret_cast<const EntityContext*>(ActorLayout::At(&actor, ActorLayout::ActorEntityContext));
}

inline constexpr int kItemEntity = 64;                // ActorType::ItemEntity
inline constexpr std::uint8_t kCollisionShape = 1;    // ShapeType::Collision
inline constexpr int kHitTile = 0, kHitEntity = 1;    // HitResultType

// A member function returning an object, called as a plain function: on x64 MSVC `this` comes first and the result's
// buffer right after it; the function returns that buffer.
template <class R, class Self, class... Args>
R CallReturning(R* (*fn)(Self*, R*, Args...), std::type_identity_t<Self>* self, std::type_identity_t<Args>... args)
{
    alignas(R) unsigned char buffer[sizeof(R)];
    R* made = fn(self, reinterpret_cast<R*>(buffer), std::forward<Args>(args)...);
    R result(std::move(*made));
    made->~R();
    return result;
}

// IBlockSource::clip (virtual) for "is anything in the way": its HitResult is made in our buffer, read for its type
// (HitResult::operator bool: a tile or an entity) and given back the way its destructor would (only its
// WeakEntityRef, a std::weak_ptr and an id, owns anything).
// The call goes to the BlockSource's own address: IBlockSource is its first, polymorphic base (offset 0), as
// WorldMap.h's other IBlockSource slots (the minimap's block reads) already rely on.
using BlockFilter = std::function<bool(const BlockSource&, const Block&, bool)>;
inline bool ClipHits(const BlockSource& region, const Vec3& from, const Vec3& to, bool liquid, std::uint8_t shape,
                     int maxDistance, bool ignoreBorder, bool fullOnly, Actor* actor, const BlockFilter& filter,
                     bool stopOnLiquid)
{
    using Fn = std::byte* (*)(const BlockSource*, std::byte*, const Vec3&, const Vec3&, bool, std::uint8_t, int, bool,
                              bool, Actor*, const BlockFilter&, bool);
    constexpr std::size_t index = ClientLayout::VersionIndex;
    void* const* table = *reinterpret_cast<void* const* const*>(&region);
    alignas(8) std::byte result[Layout::ResultSize[index]];
    std::byte* made = reinterpret_cast<Fn>(MyClientGame::SlotEntry(const_cast<void* const*>(table), Layout::ClipSlot[index]))(
        &region, result, from, to, liquid, shape, maxDistance, ignoreBorder, fullOnly, actor, filter, stopOnLiquid);
    int type;
    std::memcpy(&type, made + Layout::TypeOffset[index], sizeof type);
    std::destroy_at(reinterpret_cast<std::weak_ptr<void>*>(made + Layout::EntityOffset[index]));
    return type == kHitTile || type == kHitEntity;
}

// ---- Unit 4d-2: the actor's movement, its level and the level's particles ----
// Actor::mBuiltInComponents: the StateVectorComponent (mPos, mPosPrev, mPosDelta), ActorRotationComponent (mRot =
// pitch, yaw; mRotPrev) and AABBShapeComponent (mAABB) the actor moves with. Actor::getPosition / getRotation read
// mPos / mRot the same way.
struct Motion {
    Vec3* position = nullptr;
    Vec3* previous = nullptr;
    Vec3* delta = nullptr;
    Vec2* rotation = nullptr;
    Vec2* previousRotation = nullptr;
    Box* box = nullptr;
};
inline bool MotionOf(Actor& actor, Motion& out)
{
    constexpr std::size_t index = ClientLayout::VersionIndex;
    std::byte* parts = reinterpret_cast<std::byte*>(&actor) + Layout::ActorComponents[index];
    auto* state = *reinterpret_cast<std::byte**>(parts + Layout::StateVector[index]);
    auto* rotation = *reinterpret_cast<std::byte**>(parts + Layout::Rotation[index]);
    auto* shape = *reinterpret_cast<std::byte**>(parts + ActorLayout::BuiltInAabbShape[index]);
    if (!state || !rotation || !shape) return false;
    out.position = reinterpret_cast<Vec3*>(state + Layout::StatePosition[index]);
    out.previous = reinterpret_cast<Vec3*>(state + Layout::StatePrevious[index]);
    out.delta = reinterpret_cast<Vec3*>(state + Layout::StateDelta[index]);
    out.rotation = reinterpret_cast<Vec2*>(rotation + Layout::RotationAngles[index]);
    out.previousRotation = reinterpret_cast<Vec2*>(rotation + Layout::RotationPrevious[index]);
    out.box = reinterpret_cast<Box*>(shape + ActorLayout::AabbShapeAabb[index]);
    return true;
}
// Actor::getPosition / getRotation (false when the component is missing).
inline bool PositionOf(const Actor& actor, Vec3& out)
{
    Motion motion;
    if (!MotionOf(const_cast<Actor&>(actor), motion)) return false;
    out = *motion.position;
    return true;
}
inline bool RotationOf(const Actor& actor, Vec2& out)
{
    Motion motion;
    if (!MotionOf(const_cast<Actor&>(actor), motion)) return false;
    out = *motion.rotation;
    return true;
}

// Actor::getLevel: Actor::mLevel, an ILevel* (ILevel is Level's first base, at offset 0).
inline Level* LevelOf(const Actor& actor)
{
    Level* level;
    std::memcpy(&level, reinterpret_cast<const std::byte*>(&actor) + Layout::ActorLevel[ClientLayout::VersionIndex], sizeof level);
    return level;
}

inline constexpr int kParticleCrit = 3;   // ParticleType::Crit
// ILevel::addParticle (the returned Particle* is not used), spawnParticleEffect and addTerrainParticleEffect.
inline void AddParticle(Level& level, int type, const Vec3& position, const Vec3& direction, int data)
{
    ClientLayout::Call<void*, int, const Vec3&, const Vec3&, int, const void*, bool>(level, Layout::AddParticleSlot, type, position,
                                                                                    direction, data, nullptr, false);
}
inline void SpawnParticleEffect(Level& level, const std::string& name, const Vec3& position, Dimension* dimension)
{
    ClientLayout::Call<void, const std::string&, const Vec3&, Dimension*>(level, Layout::SpawnParticleEffectSlot, name, position,
                                                                          dimension);
}
inline void AddTerrainParticleEffect(Level& level, const BlockPos& position, const Block& block, const Vec3& emitter,
                                     float intensity, float velocityScale, float emitterRadius)
{
    ClientLayout::Call<void, const BlockPos&, const Block&, const Vec3&, float, float, float>(
        level, Layout::AddTerrainParticleSlot, position, block, emitter, intensity, velocityScale, emitterRadius);
}

}  // namespace MyClientGame::World
