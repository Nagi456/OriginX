#pragma once
// client/game/ActorRead.h against the pinned SDK of the version being built (compiled only, never linked).

#include "../client/game/ActorRead.h"
#include "mc/client/renderer/chunks/RenderChunkCoordinator.h"
#include "mc/client/renderer/game/LevelRenderer.h"
#include "mc/deps/core/string/HashedString.h"
#include "mc/deps/nbt/CompoundTag.h"
#include "mc/deps/nbt/CompoundTagVariant.h"
#include "mc/deps/vanilla_components/AABBShapeComponent.h"
#include "mc/entity/components/ActorEquipmentComponent.h"
#include "mc/entity/components/AttributesComponent.h"
#include "mc/entity/components/UserEntityIdentifierComponent.h"
#include "mc/world/ContainerID.h"
#include "mc/world/SimpleContainer.h"
#include "mc/world/actor/Actor.h"
#include "mc/world/actor/ActorCategory.h"
#include "mc/world/actor/BuiltInActorComponents.h"
#include "mc/world/actor/player/Inventory.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/actor/player/PlayerInventory.h"
#include "mc/world/attribute/Attribute.h"
#include "mc/world/attribute/AttributeInstance.h"
#include "mc/world/item/Item.h"
#include "mc/world/item/ItemStack.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"

namespace ActorLayoutCheck {
using namespace MyClientGame::ActorLayout;
namespace Mine = MyClientGame::ActorLayout;
using MyClientGame::ClientLayout::HeaderIndex;

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
#endif
static_assert(offsetof(Actor, mEntityContext) == ActorEntityContext[HeaderIndex]);
static_assert(sizeof(EntityContext) == sizeof(EntityContextView));
static_assert(offsetof(EntityContext, mEnTTRegistry) == offsetof(EntityContextView, entt));
static_assert(offsetof(EntityContext, mEntity) == offsetof(EntityContextView, entity));
static_assert(offsetof(Actor, mCategories) == ActorCategories[HeaderIndex]);
static_assert(sizeof(ActorCategory) == sizeof(std::uint32_t) && static_cast<std::uint32_t>(ActorCategory::Player) == kPlayerCategory);
static_assert(offsetof(Actor, mBuiltInComponents) == ActorBuiltInComponents[HeaderIndex]);
static_assert(offsetof(BuiltInActorComponents, mAABBShapeComponent) == BuiltInAabbShape[HeaderIndex]);
static_assert(sizeof(::AttributesComponent) == sizeof(Mine::AttributesComponent) && offsetof(Attribute, mIDValue) == AttributeId);
// 26.45 steps 0x80 bytes in its own code (0x38f1613: shl r8, 5); its SDK header is that of the later games.
static_assert((HeaderIndex == 0 || sizeof(AttributeInstance) == AttributeInstanceSize[HeaderIndex]) && offsetof(AttributeInstance, mAttribute) == InstanceAttribute &&
              offsetof(AttributeInstance, mCurrentValues) + 4 == InstanceMost);
static_assert(sizeof(BuiltInActorComponents::mAABBShapeComponent) == sizeof(void*));
static_assert(offsetof(AABBShapeComponent, mAABB) == AabbShapeAabb[HeaderIndex]);
static_assert(offsetof(Player, mInventory) == PlayerInventoryPtr[HeaderIndex]);
static_assert(sizeof(Player::mInventory) == sizeof(void*));
static_assert(offsetof(PlayerInventory, mSelected) == PlayerInventorySelected[HeaderIndex]);
static_assert(offsetof(PlayerInventory, mSelectedContainerId) == PlayerInventorySelectedContainer[HeaderIndex]);
static_assert(sizeof(ContainerID) == 1 && static_cast<int>(ContainerID::Inventory) == 0);
static_assert(offsetof(PlayerInventory, mInventory) == PlayerInventoryInventory[HeaderIndex]);
static_assert(offsetof(Item, mFullName) == ItemFullName[HeaderIndex]);
static_assert(offsetof(HashedString, mStr) == kHashedStringText);
static_assert(offsetof(BlockType, mNameInfo) == BlockTypeNameInfo[HeaderIndex]);
static_assert(offsetof(BlockType::NameInfo, mFullName) == NameInfoFullName[HeaderIndex]);
static_assert(offsetof(Block, mBlockType) == BlockBlockType[HeaderIndex]);
static_assert(sizeof(Block::mBlockType) == sizeof(void*));
static_assert(offsetof(LevelRenderer, mRenderChunkCoordinators) == RendererChunkCoordinators[HeaderIndex]);
using SdkCoordinators = std::remove_cvref_t<decltype(std::declval<LevelRenderer&>().mRenderChunkCoordinators.get())>;
static_assert(sizeof(SdkCoordinators) == sizeof(MyClientGame::Own::CoordinatorMap));
static_assert(sizeof(SdkCoordinators::key_type) == sizeof(int) && alignof(SdkCoordinators::key_type) == alignof(int));
static_assert(sizeof(SdkCoordinators::mapped_type) == sizeof(std::shared_ptr<int>));
static_assert(std::is_base_of_v<std::shared_ptr<RenderChunkCoordinator>, SdkCoordinators::mapped_type>);
static_assert(offsetof(CompoundTag, mTags) == CompoundTagTags[HeaderIndex]);
static_assert(sizeof(CompoundTag::TagMap) == sizeof(MyClientGame::Own::TagMap));
static_assert(sizeof(CompoundTagVariant) == sizeof(MyClientGame::Own::TagValue));
static_assert(alignof(CompoundTagVariant) == alignof(MyClientGame::Own::TagValue));
static_assert(std::is_same_v<CompoundTag::TagMap::key_type, std::string>);

// The components: the stand-ins have the game types' size and alignment, the same EnTT pool id and storage.
static_assert(sizeof(ActorEquipmentComponent) == sizeof(EquipmentComponent));
static_assert(alignof(ActorEquipmentComponent) == alignof(EquipmentComponent));
static_assert(offsetof(ActorEquipmentComponent, mHand) == offsetof(EquipmentComponent, hand));
static_assert(offsetof(ActorEquipmentComponent, mArmor) == offsetof(EquipmentComponent, armor));
static_assert(sizeof(UserEntityIdentifierComponent) == sizeof(UserIdentityComponent));
static_assert(alignof(UserEntityIdentifierComponent) == alignof(UserIdentityComponent));
static_assert(offsetof(UserEntityIdentifierComponent, mClientUUID) == IdentityClientUuid[HeaderIndex]);
static_assert(sizeof(mce::UUID) == sizeof(MyClientGame::Own::Uuid));
static_assert(entt::type_hash<ActorEquipmentComponent>::value() == entt::type_hash<EquipmentComponent>::value());
static_assert(entt::type_hash<UserEntityIdentifierComponent>::value() == entt::type_hash<UserIdentityComponent>::value());
static_assert(sizeof(entt::basic_registry<::EntityId>) == sizeof(Registry));
static_assert(sizeof(entt::storage_for_t<ActorEquipmentComponent, ::EntityId>) == sizeof(entt::storage_for_t<EquipmentComponent, Mine::EntityId>));
static_assert(sizeof(entt::storage_for_t<UserEntityIdentifierComponent, ::EntityId>) ==
              sizeof(entt::storage_for_t<UserIdentityComponent, Mine::EntityId>));
static_assert(entt::component_traits<ActorEquipmentComponent, ::EntityId>::page_size ==
              entt::component_traits<EquipmentComponent, Mine::EntityId>::page_size);
static_assert(entt::component_traits<UserEntityIdentifierComponent, ::EntityId>::page_size ==
              entt::component_traits<UserIdentityComponent, Mine::EntityId>::page_size);
static_assert(entt::component_traits<ActorEquipmentComponent, ::EntityId>::in_place_delete ==
              entt::component_traits<EquipmentComponent, Mine::EntityId>::in_place_delete);
static_assert(entt::component_traits<UserEntityIdentifierComponent, ::EntityId>::in_place_delete ==
              entt::component_traits<UserIdentityComponent, Mine::EntityId>::in_place_delete);
static_assert(Mine::EntityIdTraits::entity_mask == ::EntityIdTraits::entity_mask);
static_assert(Mine::EntityIdTraits::version_mask == ::EntityIdTraits::version_mask);
static_assert(sizeof(Mine::EntityIdTraits::version_type) == sizeof(::EntityIdTraits::version_type));
static_assert(sizeof(Mine::EntityId) == sizeof(::EntityId));
#ifdef __clang__
#pragma clang diagnostic pop
#endif

// The containers' getItem is Container::getItem (the slot InventoryLayout::InventoryItem names).
const ItemStack& ReadSimple(const SimpleContainer& container) { return container.getItem(0); }
}  // namespace ActorLayoutCheck
