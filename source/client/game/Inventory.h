#pragma once
#include "VtableProbe.h"

#include "ClientInstance.h"
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

class CompoundTag;
class ContainerManagerModel;
class ContainerModel;
class ContainerScreenController;
class GuiData;
class Inventory;
class Item;
class ItemStack;
class Player;

namespace ui {
enum class ViewRequest : unsigned;
enum class DirtyFlag : unsigned;
}

namespace MyClientGame::InventoryLayout {

#define MYCLIENT_INVENTORY_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_INVENTORY_LAYOUT

template <class T, class Object>
const T& Read(const Object& object, const unsigned (&offsets)[5])
{
    return *reinterpret_cast<const T*>(
        reinterpret_cast<const std::byte*>(&object) + offsets[ClientLayout::VersionIndex]);
}

inline std::uint8_t Count(const ItemStack& stack) { return Read<std::uint8_t>(stack, StackCount); }
// The data value: a potion's id, a bed's colour, ...
inline short Aux(const ItemStack& stack) { return Read<short>(stack, StackAux); }

inline const CompoundTag* UserData(const ItemStack& stack)
{
    return Read<std::unique_ptr<CompoundTag>>(stack, StackUserData).get();
}

inline const Item* ItemOf(const ItemStack& stack)
{
    // The SDK WeakPtr stores the counter as its only field. The counter's owned
    // pointer is the first field and can be null when the item was destroyed.
    const auto counter = Read<const std::byte*>(stack, StackItem);
    return counter ? *reinterpret_cast<const Item* const*>(counter) : nullptr;
}

inline unsigned MaxStackSize(const Item& item) { return Read<std::uint8_t>(item, ItemMaxStackSize); }
// Item::getMaxDamage (virtual)
inline short MaxDamage(const Item& item) { return ClientLayout::Call<short>(item, ItemMaxDamage); }
inline float Scale(const GuiData& gui) { return Read<float>(gui, GuiScale); }

inline void SetShowHoverText(ContainerScreenController& screen, bool show)
{
    *reinterpret_cast<bool*>(reinterpret_cast<std::byte*>(&screen) + ShowHoverText[ClientLayout::VersionIndex]) = show;
}

inline const auto& ManagerOf(const Player& player)
{
    return Read<std::shared_ptr<ContainerManagerModel>>(player, Manager);
}

using ModelMap = std::unordered_map<std::string, std::shared_ptr<ContainerModel>>;
inline const ModelMap& ModelsOf(const ContainerManagerModel& manager) { return Read<ModelMap>(manager, Models); }

inline int Size(const Inventory& inventory) { return ClientLayout::Call<int>(inventory, InventorySize); }
inline int Size(const ContainerModel& model) { return ClientLayout::Call<int>(model, ModelSize); }

template <class Object>
const ItemStack& StackAt(const Object& object, int index, const unsigned (&slots)[5])
{
    const auto table = *reinterpret_cast<void* const* const*>(&object);
    using Fn = const ItemStack& (*)(const Object*, int);
    return reinterpret_cast<Fn>(MyClientGame::SlotEntry(const_cast<void* const*>(table), slots[ClientLayout::VersionIndex]))(&object, index);
}

inline const ItemStack& StackAt(const Inventory& inventory, int index) { return StackAt(inventory, index, InventoryItem); }
inline const ItemStack& StackAt(const ContainerModel& model, int index) { return StackAt(model, index, ModelItem); }

inline std::string Description(const Item& item, const ItemStack& stack)
{
    const auto table = *reinterpret_cast<void* const* const*>(&item);
    using Fn = std::string* (*)(const Item*, std::string*, const ItemStack*);
    const auto describe = reinterpret_cast<Fn>(MyClientGame::SlotEntry(const_cast<void* const*>(table), ItemDescription[ClientLayout::VersionIndex]));
    alignas(std::string) std::byte result[sizeof(std::string)];
    auto* native = describe(&item, reinterpret_cast<std::string*>(result), &stack);
    std::string text(std::move(*native));
    std::destroy_at(native);
    return text;
}

}
