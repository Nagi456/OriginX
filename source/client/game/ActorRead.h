#pragma once
// MyClient's own reads behind client/GameAccess.h (2026-12-07, the last unit of step 6 of leaving LeviLamina): the
// same reads LeviLamina's headers did, from the per-version layout table (Layouts.inc, MYCLIENT_ACTOR_LAYOUT), with no
// SDK header. tests/layout_check_actor.h checks every value against the pinned SDK of each version.
//
// Components (equipment, the player's UUID) come from the actor's EnTT registry like the SDK's
// EntityContext::tryGetComponent: EnTT itself (client/vendor/entt, the same v4.0.0 the SDK pins) on stand-in types of
// the same size, named to EnTT by the game's own type names.
#include "ClientInstance.h"
#include "Inventory.h"
#include "ItemName.h"

#include <atomic>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>

#include "../vendor/entt/entt/entity/registry.hpp"

class AABB;
class Actor;
class Block;
class BlockType;
class Item;
class ItemStack;
class ItemStackBase;
class LevelRenderer;
class Player;
class RenderChunkCoordinator;

namespace MyClientGame::ActorLayout {

#define MYCLIENT_ACTOR_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_ACTOR_LAYOUT

inline const std::byte* At(const void* object, const unsigned (&offsets)[5])
{
    return reinterpret_cast<const std::byte*>(object) + offsets[ClientLayout::VersionIndex];
}
template <class T>
const T& Read(const void* object, const unsigned (&offsets)[5])
{
    return *reinterpret_cast<const T*>(At(object, offsets));
}

inline constexpr std::uint32_t kPlayerCategory = 1u << 0;   // ActorCategory::Player
inline constexpr std::size_t kHashedStringText = 8;          // HashedString: uint64 hash, then std::string

// ---- EnTT stand-ins ----
// The game's entity id (the SDK's EntityId and EntityIdTraits): 32 bits, 18 for the entity and 14 for the version.
class EntityId;
struct EntityIdTraits {
    using value_type = EntityId;
    using entity_type = std::uint32_t;
    using version_type = std::uint16_t;
    static constexpr entity_type entity_mask = 0x3FFFF;
    static constexpr entity_type version_mask = 0x3FFF;
};
}  // namespace MyClientGame::ActorLayout

namespace entt::internal {
template <>
struct entt_traits<MyClientGame::ActorLayout::EntityId> : MyClientGame::ActorLayout::EntityIdTraits {};
}  // namespace entt::internal

namespace MyClientGame::ActorLayout {
class EntityId : public entt::entt_traits<EntityId> {
public:
    entity_type mRawId{entt::null};
    constexpr EntityId() = default;
    constexpr EntityId(entity_type rawId) : mRawId(rawId) {}
    constexpr operator entity_type() const { return mRawId; }
};
struct EquipmentComponent {   // ActorEquipmentComponent: two std::unique_ptr<SimpleContainer>
    void* hand;
    void* armor;
};
struct UserIdentityComponent {   // UserEntityIdentifierComponent (read for its client UUID only)
    alignas(8) std::byte raw[592];
};
struct AttributesComponent {   // AttributesComponent: a sorted map in two vectors, the attributes' numbers and their AttributeInstance
    const std::uint32_t *idsBegin, *idsEnd, *idsRoom;
    const std::byte *begin, *end, *room;
    alignas(8) std::byte rest[32];
};
static_assert(sizeof(AttributesComponent) == 80);
inline constexpr std::size_t AttributeId = 4;                // Attribute::mIDValue
inline constexpr std::size_t InstanceAttribute = 8, InstanceMost = 0x78;   // AttributeInstance::mAttribute, mCurrentMaxValue
using Registry = entt::basic_registry<EntityId>;
// EntityContext: EntityRegistry&, entt::basic_registry<EntityId>&, EntityId.
struct EntityContextView {
    void* registry;
    Registry* entt;
    EntityId entity;
};

}  // namespace MyClientGame::ActorLayout


// EnTT finds a component's pool by the hash of its type's name; the game's are the bare class names.
template <>
struct entt::type_hash<MyClientGame::ActorLayout::EquipmentComponent> {
    [[nodiscard]] static constexpr id_type value() noexcept { return entt::hashed_string::value("ActorEquipmentComponent"); }
    [[nodiscard]] constexpr operator id_type() const noexcept { return value(); }
};
template <>
struct entt::type_hash<MyClientGame::ActorLayout::UserIdentityComponent> {
    [[nodiscard]] static constexpr id_type value() noexcept { return entt::hashed_string::value("UserEntityIdentifierComponent"); }
    [[nodiscard]] constexpr operator id_type() const noexcept { return value(); }
};
template <>
struct entt::type_hash<MyClientGame::ActorLayout::AttributesComponent> {
    [[nodiscard]] static constexpr id_type value() noexcept { return entt::hashed_string::value("AttributesComponent"); }
    [[nodiscard]] constexpr operator id_type() const noexcept { return value(); }
};

namespace MyClientGame::Own {
using namespace ActorLayout;

struct Uuid {
    std::uint64_t a = 0, b = 0;
    friend bool operator==(const Uuid&, const Uuid&) = default;
};

template <class Component>
const Component* ComponentOf(const Actor& actor)
{
    const auto& context = Read<EntityContextView>(&actor, ActorEntityContext);
    if (!context.entt) return nullptr;
    return std::as_const(*context.entt).try_get<Component>(context.entity);
}

// The number of the actor's entity
inline std::uint32_t EntityOf(const Actor& actor) { return Read<EntityContextView>(&actor, ActorEntityContext).entity.mRawId; }

// Actor::getAABB
inline const AABB* AabbOf(const Actor& actor)
{
    const std::byte* components = At(&actor, ActorBuiltInComponents);
    const auto* shape = *reinterpret_cast<const std::byte* const*>(components + BuiltInAabbShape[ClientLayout::VersionIndex]);
    return shape ? reinterpret_cast<const AABB*>(shape + AabbShapeAabb[ClientLayout::VersionIndex]) : nullptr;
}

// Actor::hasCategory(ActorCategory::Player)
inline bool IsPlayer(const Actor& actor) { return (Read<std::uint32_t>(&actor, ActorCategories) & kPlayerCategory) != 0; }

// Player::getInventory: Player::mInventory (unique_ptr<PlayerInventory>) -> PlayerInventory::mInventory
inline const std::byte* PlayerInventoryOf(const Player& player) { return Read<const std::byte*>(&player, PlayerInventoryPtr); }
inline Inventory* InventoryOf(const Player& player)
{
    const std::byte* inventory = PlayerInventoryOf(player);
    return inventory ? Read<Inventory*>(inventory, PlayerInventoryInventory) : nullptr;
}

// Player::getSelectedItem (nullptr where LeviLamina gave ItemStack::EMPTY_ITEM)
inline const ItemStack* SelectedItemOf(const Player& player)
{
    const std::byte* inventory = PlayerInventoryOf(player);
    if (!inventory) return nullptr;
    const Inventory* items = Read<Inventory*>(inventory, PlayerInventoryInventory);
    if (!items) return nullptr;
    if (Read<std::uint8_t>(inventory, PlayerInventorySelectedContainer) != 0) return nullptr;   // ContainerID::Inventory
    return &InventoryLayout::StackAt(*items, Read<int>(inventory, PlayerInventorySelected));
}

// ActorEquipmentComponent: hand container slot 1 (offhand), armor container slot n. Container::getItem is virtual.
inline const ItemStack* EquipmentItem(const Actor& actor, bool armor, int slot)
{
    const auto* equipment = ComponentOf<EquipmentComponent>(actor);
    const void* container = equipment ? (armor ? equipment->armor : equipment->hand) : nullptr;
    if (!container) return nullptr;
    return &InventoryLayout::StackAt(*static_cast<const Inventory*>(container), slot);
}
inline const ItemStack* OffhandOf(const Actor& actor) { return EquipmentItem(actor, false, 1); }
inline const ItemStack* ArmorOf(const Actor& actor, int slot) { return EquipmentItem(actor, true, slot); }

// Player::getUuid: the UserEntityIdentifierComponent's client UUID (zero when the player has none)
inline Uuid UuidOf(const Player& player)
{
    const auto* identity = ComponentOf<UserIdentityComponent>(reinterpret_cast<const Actor&>(player));
    return identity ? Read<Uuid>(identity, IdentityClientUuid) : Uuid{};
}

// Item::mFullName's offset, found once per process from the first item whose name checks out (ItemName.h): the
// table's ItemFullName first. 26.70.3 moved it, and the table's offset crashed there (2026-12-11). -1 while unknown.
inline std::atomic<int> itemNameOffset{-1};
inline std::atomic<int> itemNameTries{0};
inline int ItemNameOffset(const Item* item)
{
    const int known = itemNameOffset.load(std::memory_order_relaxed);
    if (known >= 0 || !item) return known;
    if (itemNameTries.fetch_add(1, std::memory_order_relaxed) >= 64) return -1;   // not found on 64 items: give up
    const int found = ItemName::FindOffset(reinterpret_cast<const std::byte*>(item), ItemFullName[ClientLayout::VersionIndex],
                                           0xE0, 0x1C0, ReadableMemory);
    if (found >= 0) itemNameOffset.store(found, std::memory_order_relaxed);
    return found;
}

// ItemStackBase::getTypeName ("minecraft:stone": Item::mFullName). Empty when the name is not found or does not
// check out (each read is checked: a wrong offset must never become a crash).
inline std::string TypeNameOf(const ItemStackBase& stack)
{
    const Item* item = InventoryLayout::ItemOf(reinterpret_cast<const ItemStack&>(stack));
    const int at = ItemNameOffset(item);
    return at >= 0 ? std::string(ItemName::TextAt(reinterpret_cast<const std::byte*>(item) + at, ReadableMemory)) : std::string{};
}
// BlockType::mNameInfo.mFullName, found the same way as the item's (26.62: 0x90 + 0x50). The Block Details read of
// it crashed on 26.70.3 (2026-12-11, test239).
inline std::atomic<int> blockNameOffset{-1};
inline std::atomic<int> blockNameTries{0};
inline int BlockNameOffset(const BlockType* type)
{
    const int known = blockNameOffset.load(std::memory_order_relaxed);
    if (known >= 0 || !type) return known;
    if (blockNameTries.fetch_add(1, std::memory_order_relaxed) >= 64) return -1;
    const unsigned first = BlockTypeNameInfo[ClientLayout::VersionIndex] + NameInfoFullName[ClientLayout::VersionIndex];
    const int found = ItemName::FindOffset(reinterpret_cast<const std::byte*>(type), first, 0x40, 0x200 - ItemName::kHashedSize,
                                           ReadableMemory);
    if (found >= 0) blockNameOffset.store(found, std::memory_order_relaxed);
    return found;
}
inline std::string TypeNameOf(const BlockType& type)
{
    const int at = BlockNameOffset(&type);
    return at >= 0 ? std::string(ItemName::TextAt(reinterpret_cast<const std::byte*>(&type) + at, ReadableMemory)) : std::string{};
}
inline const BlockType& TypeOf(const Block& block) { return *Read<const BlockType*>(&block, BlockBlockType); }
inline std::string TypeNameOf(const Block& block) { return TypeNameOf(TypeOf(block)); }

// ItemStackBase::isEnchanted: the item's NBT (a CompoundTag: vtable, then std::map<std::string, CompoundTagVariant>)
// has an "ench" tag. Only the keys are read; the values are opaque here.
struct TagValue {
    alignas(8) std::byte raw[48];
};
using TagMap = std::map<std::string, TagValue, std::less<>>;
inline bool IsEnchanted(const ItemStackBase& stack)
{
    const CompoundTag* tag = InventoryLayout::UserData(reinterpret_cast<const ItemStack&>(stack));
    return tag && Read<TagMap>(tag, CompoundTagTags).contains("ench");
}

// LevelRenderer::mRenderChunkCoordinators: unordered_map<DimensionType, OwnerPtr<RenderChunkCoordinator>>
// (DimensionType is one int; OwnerPtr is a std::shared_ptr).
using CoordinatorMap = std::unordered_map<int, std::shared_ptr<RenderChunkCoordinator>>;
inline const CoordinatorMap& CoordinatorsOf(const LevelRenderer& renderer) { return Read<CoordinatorMap>(&renderer, RendererChunkCoordinators); }

}  // namespace MyClientGame::Own
