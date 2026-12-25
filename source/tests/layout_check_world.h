#pragma once
// Unit 5c of leaving LeviLamina: MyClientData.cpp's own world types (client/game/WorldTypes.h), player list
// (client/game/LevelRead.h) and ClientInstance calls (client/ClientSlots.h) against the pinned SDK of this version.
#include "../client/ClientSlots.h"
#include "../client/GameAccess.h"
#include "../client/game/LevelRead.h"
#include "../client/game/WorldTypes.h"

#include "mc/client/game/ClientInstance.h"
#include "mc/client/multiplayer/ClientLevel.h"
#include "mc/client/player/LocalPlayer.h"
#include "mc/deps/core/math/Vec3.h"
#include "mc/platform/UUID.h"
#include "mc/world/actor/ActorType.h"
#include "mc/world/actor/player/PlayerListEntry.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/level/BlockPos.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/Level.h"
#include "mc/world/level/ShapeType.h"
#include "mc/world/phys/AABB.h"
#include "mc/world/phys/HitResult.h"

#include <cstddef>
#include <memory>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"   // offsetof on the game's classes
namespace WorldLayoutCheck {
namespace World = MyClientGame::World;
namespace LevelRead = MyClientGame::LevelRead;
constexpr auto build = MyClientGame::ClientLayout::HeaderIndex;

// Vec3, BlockPos, AABB
static_assert(sizeof(World::Vec3) == sizeof(Vec3) && alignof(World::Vec3) == alignof(Vec3));
static_assert(offsetof(Vec3, x) == offsetof(World::Vec3, x) && offsetof(Vec3, y) == offsetof(World::Vec3, y) &&
              offsetof(Vec3, z) == offsetof(World::Vec3, z));
static_assert(std::is_same_v<decltype(Vec3::x), float>);
static_assert(sizeof(World::BlockPos) == sizeof(BlockPos) && alignof(World::BlockPos) == alignof(BlockPos));
static_assert(offsetof(BlockPos, x) == offsetof(World::BlockPos, x) && offsetof(BlockPos, y) == offsetof(World::BlockPos, y) &&
              offsetof(BlockPos, z) == offsetof(World::BlockPos, z));
static_assert(std::is_same_v<decltype(BlockPos::x), int>);
static_assert(sizeof(World::Box) == sizeof(AABB) && alignof(World::Box) == alignof(AABB));
static_assert(offsetof(AABB, min) == offsetof(World::Box, min) && offsetof(AABB, max) == offsetof(World::Box, max));
static_assert(std::is_same_v<decltype(AABB::min), Vec3> && std::is_same_v<decltype(AABB::max), Vec3>);

// Each base is the first one, at offset 0: a member of the base sits at the same place in the derived class.
static_assert(offsetof(LocalPlayer, mEntityContext) == offsetof(Player, mEntityContext));
static_assert(offsetof(Player, mEntityContext) == offsetof(Actor, mEntityContext));
static_assert(std::is_base_of_v<Player, LocalPlayer> && std::is_base_of_v<Actor, Player>);
static_assert(offsetof(ClientLevel, mPacketSender) == offsetof(Level, mPacketSender));
static_assert(std::is_base_of_v<Level, ClientLevel>);
static_assert(offsetof(ItemStack, mItem) == offsetof(ItemStackBase, mItem));
static_assert(std::is_base_of_v<ItemStackBase, ItemStack>);
// Actor::mEntityContext holds the EntityContext itself.
static_assert(sizeof(Actor::mEntityContext) == sizeof(EntityContext));
static_assert(std::is_same_v<decltype(std::declval<Actor&>().mEntityContext.get()), EntityContext&>);

// Enum values
static_assert(static_cast<int>(ActorType::ItemEntity) == World::kItemEntity && sizeof(ActorType) == sizeof(int));
static_assert(static_cast<int>(ShapeType::Collision) == World::kCollisionShape &&
              sizeof(ShapeType) == sizeof(World::kCollisionShape));
static_assert(static_cast<int>(HitResultType::Tile) == World::kHitTile && static_cast<int>(HitResultType::Entity) == World::kHitEntity);

// BlockSource::clip's HitResult: its size, type and the WeakEntityRef that its destructor gives back.
static_assert(sizeof(HitResult) == World::Layout::ResultSize[build] && alignof(HitResult) <= 8);
static_assert(offsetof(HitResult, mType) == World::Layout::TypeOffset[build]);
static_assert(offsetof(HitResult, mEntity) == World::Layout::EntityOffset[build]);
static_assert(sizeof(WeakEntityRef) == sizeof(std::weak_ptr<void>) + 8);   // the registry's weak_ptr, then the EntityId
static_assert(offsetof(WeakStorageEntity, mRegistry) == 0);
static_assert(std::is_same_v<decltype(WeakStorageEntity::mRegistry), WeakRef<EntityRegistry>> &&
              std::is_base_of_v<std::weak_ptr<EntityRegistry>, WeakRef<EntityRegistry>> &&
              sizeof(WeakRef<EntityRegistry>) == sizeof(std::weak_ptr<EntityRegistry>));
static_assert(std::is_trivially_destructible_v<EntityId>);
// Everything else in a HitResult needs no clean-up, so giving back the weak_ptr is all its destructor does.
static_assert(std::is_trivially_destructible_v<Vec3> && std::is_trivially_destructible_v<BlockPos> &&
              std::is_trivially_destructible_v<AABB> && std::is_trivially_destructible_v<HitResultType>);
static_assert(std::is_same_v<World::BlockFilter, std::function<bool(BlockSource const&, Block const&, bool)>>);
// For the vtable dump (tools/build_client.py checks ClipSlot against IBlockSource::clip).
bool ProbeClip(const IBlockSource& region, const Vec3& a, const World::BlockFilter& filter)
{
    return bool(region.clip(a, a, false, ShapeType::Collision, 64, false, false, nullptr, filter, false));
}

// Level::getPlayerList's map, read as LevelRead::PlayerListMap.
using GameList = std::unordered_map<mce::UUID, PlayerListEntry>;
using GamePair = GameList::value_type;
using OwnPair = LevelRead::PlayerListMap::value_type;
static_assert(std::is_same_v<decltype(std::declval<const Level&>().getPlayerList()), const GameList&>);
static_assert(sizeof(LevelRead::PlayerListMap) == sizeof(GameList) && alignof(LevelRead::PlayerListMap) == alignof(GameList));
static_assert(sizeof(LevelRead::ListEntry) == sizeof(PlayerListEntry) && alignof(LevelRead::ListEntry) == alignof(PlayerListEntry));
static_assert(sizeof(LevelRead::ListUuid) == sizeof(mce::UUID) && alignof(LevelRead::ListUuid) == alignof(mce::UUID));
static_assert(offsetof(mce::UUID, a) == offsetof(LevelRead::ListUuid, a) && offsetof(mce::UUID, b) == offsetof(LevelRead::ListUuid, b));
static_assert(sizeof(OwnPair) == sizeof(GamePair) && offsetof(OwnPair, second) == offsetof(GamePair, second));
static_assert(std::is_empty_v<LevelRead::ListUuidHash> && std::is_empty_v<std::hash<mce::UUID>>);
static_assert(std::is_same_v<GameList::key_equal, std::equal_to<mce::UUID>>);
static_assert(sizeof(PlayerListEntry::mUUID) == sizeof(mce::UUID));

// Level's and ClientInstance's calls with their result types written out.
static_assert(std::is_same_v<decltype(std::declval<Level&>().getScoreboard()), Scoreboard&>);
static_assert(std::is_same_v<decltype(std::declval<Level&>().getHitResult()), HitResult&>);
static_assert(std::is_same_v<decltype(std::declval<const ClientInstance&>().getTopScreenName()), std::string>);
static_assert(std::is_same_v<decltype(std::declval<ClientInstance&>().isInRealm()), bool>);
}  // namespace WorldLayoutCheck
#pragma clang diagnostic pop
