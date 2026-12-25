#pragma once

#include "../client/game/Inventory.h"
#include "mc/client/gui/GuiData.h"
#include "mc/client/gui/screens/controllers/ContainerScreenController.h"
#include "mc/world/Container.h"
#include "mc/world/actor/player/Inventory.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/containers/managers/models/ContainerManagerModel.h"
#include "mc/world/containers/models/ContainerModel.h"
#include "mc/world/item/Item.h"
#include "mc/world/item/ItemStack.h"

namespace InventoryLayoutCheck {
using namespace MyClientGame::InventoryLayout;
using MyClientGame::ClientLayout::HeaderIndex;

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
#endif
static_assert(offsetof(ItemStackBase, mCount) == StackCount[HeaderIndex]);
static_assert(sizeof(ItemStackBase::mCount) == sizeof(std::uint8_t));
static_assert(offsetof(ItemStackBase, mAuxValue) == StackAux[HeaderIndex]);
static_assert(sizeof(ItemStackBase::mAuxValue) == sizeof(short));
static_assert(offsetof(ItemStackBase, mUserData) == StackUserData[HeaderIndex]);
static_assert(sizeof(ItemStackBase::mUserData) == sizeof(std::unique_ptr<CompoundTag>));
static_assert(offsetof(ItemStackBase, mItem) == StackItem[HeaderIndex]);
static_assert(offsetof(WeakPtr<Item>, counter) == 0);
static_assert(sizeof(WeakPtr<Item>) == sizeof(void*));
static_assert(sizeof(SharedCounter<Item>) == sizeof(void*) + 2 * sizeof(std::atomic_int));
static_assert(offsetof(Item, mMaxStackSize) == ItemMaxStackSize[HeaderIndex]);
static_assert(sizeof(Item::mMaxStackSize) == sizeof(std::uint8_t));
static_assert(offsetof(Player, mContainerManager) == Manager[HeaderIndex]);
static_assert(sizeof(Player::mContainerManager) == sizeof(std::shared_ptr<ContainerManagerModel>));
static_assert(offsetof(ContainerManagerModel, mContainers) == Models[HeaderIndex]);
static_assert(sizeof(ContainerManagerModel::mContainers) == sizeof(ModelMap));
static_assert(std::is_same_v<decltype(std::declval<const ContainerManagerModel&>().mContainers.get()), const ModelMap&>);
static_assert(offsetof(ContainerScreenController, mShowHoverText) == ShowHoverText[HeaderIndex]);
static_assert(sizeof(ContainerScreenController::mShowHoverText) == sizeof(bool));
static_assert(offsetof(GuiData, mGuiScale) == GuiScale[HeaderIndex]);
static_assert(sizeof(GuiData::mGuiScale) == sizeof(float));
static_assert(sizeof(ui::ViewRequest) == sizeof(unsigned));
static_assert(sizeof(ui::DirtyFlag) == sizeof(unsigned));
#ifdef __clang__
#pragma clang diagnostic pop
#endif

// Calls force the SDK's actual MSVC virtual slot index listing for these types.
int Size(const Container& container) { return container.getContainerSize(); }
const ItemStack& ReadStack(const Container& container) { return container.getItem(0); }
int ModelSlotCount(const ContainerModel& model) { return model.getContainerSize(); }
const ItemStack& ReadModelStack(const ContainerModel& model) { return model.getItemStack(0); }
std::string ReadDescription(const Item& item, const ItemStack& stack) { return item.buildDescriptionName(stack); }
}
