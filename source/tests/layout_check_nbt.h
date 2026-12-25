#pragma once
// Unit 5c of leaving LeviLamina: MyClient's NBT read types (client/game/NbtRead.h) against the pinned SDK.
#include "../client/game/Inventory.h"
#include "../client/game/NbtRead.h"

#include "mc/deps/nbt/CompoundTagVariant.h"

#include <cstddef>
#include <memory>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"   // offsetof on the game's classes
namespace NbtLayoutCheck {
namespace Nbt = MyClientGame::Nbt;

template <class Game, class Own>
constexpr bool Same = sizeof(Game) == sizeof(Own) && alignof(Game) == alignof(Own);

// The variant's alternatives, in Tag::Type order, each of the game's size.
template <std::size_t... I>
constexpr bool AlternativesMatch(std::index_sequence<I...>)
{
    return (Same<std::variant_alternative_t<I, CompoundTagVariant::Variant>, std::variant_alternative_t<I, Nbt::Variant>> && ...);
}
static_assert(std::variant_size_v<CompoundTagVariant::Variant> == std::variant_size_v<Nbt::Variant>);
static_assert(AlternativesMatch(std::make_index_sequence<std::variant_size_v<Nbt::Variant>>{}));
static_assert(Same<CompoundTagVariant::Variant, Nbt::Variant> && Same<CompoundTagVariant, Nbt::Value>);
static_assert(offsetof(CompoundTagVariant, mTagStorage) == offsetof(Nbt::Value, storage));
static_assert(CompoundTagVariant::Types::index<ByteTag> == static_cast<std::size_t>(Nbt::Type::Byte));
static_assert(CompoundTagVariant::Types::index<ShortTag> == static_cast<std::size_t>(Nbt::Type::Short));
static_assert(CompoundTagVariant::Types::index<StringTag> == static_cast<std::size_t>(Nbt::Type::String));
static_assert(CompoundTagVariant::Types::index<ListTag> == static_cast<std::size_t>(Nbt::Type::List));
static_assert(CompoundTagVariant::Types::index<CompoundTag> == static_cast<std::size_t>(Nbt::Type::Compound));
static_assert(static_cast<int>(Tag::Byte) == static_cast<int>(Nbt::Type::Byte) &&
              static_cast<int>(Tag::Short) == static_cast<int>(Nbt::Type::Short) &&
              static_cast<int>(Tag::String) == static_cast<int>(Nbt::Type::String) &&
              static_cast<int>(Tag::List) == static_cast<int>(Nbt::Type::List) &&
              static_cast<int>(Tag::Compound) == static_cast<int>(Nbt::Type::Compound) &&
              static_cast<int>(Tag::IntArray) == static_cast<int>(Nbt::Type::IntArray));
static_assert(sizeof(Tag::Type) == sizeof(Nbt::Type));

// CompoundTag: vtable, then the map of names to variants.
static_assert(Same<CompoundTag, Nbt::CompoundTag>);
static_assert(offsetof(CompoundTag, mTags) == offsetof(Nbt::CompoundTag, tags));
static_assert(offsetof(CompoundTag, mTags) == MyClientGame::ActorLayout::CompoundTagTags[MyClientGame::ClientLayout::HeaderIndex]);
static_assert(std::is_same_v<CompoundTag::TagMap, std::map<std::string, CompoundTagVariant, std::less<>>>);
static_assert(Same<CompoundTag::TagMap, Nbt::TagMap>);
// ListTag: Tag, then std::vector<UniqueTagPtr> (one Tag* each), then the elements' type.
static_assert(Same<ListTag, Nbt::ListTag>);
static_assert(offsetof(ListTag, mType) == offsetof(Nbt::ListTag, type));
static_assert(std::is_base_of_v<std::vector<UniqueTagPtr>, ListTag> && Same<std::vector<UniqueTagPtr>, std::vector<const Nbt::Tag*>>);
static_assert(sizeof(UniqueTagPtr) == sizeof(Tag*) && sizeof(Tag) == sizeof(void*));   // Tag is its vtable alone
static_assert(offsetof(Nbt::ListTag, items) == sizeof(Tag));
// StringTag: Tag, then std::string; ByteTag / ShortTag: Tag, then the number.
static_assert(Same<StringTag, Nbt::StringTag> && std::is_base_of_v<std::string, StringTag> &&
              offsetof(Nbt::StringTag, data) == sizeof(Tag) && sizeof(StringTag) == sizeof(Tag) + sizeof(std::string));
static_assert(Same<ByteTag, Nbt::ByteTag> && offsetof(ByteTag, data) == offsetof(Nbt::ByteTag, data) &&
              sizeof(ByteTag::data) == sizeof(Nbt::ByteTag::data));
static_assert(Same<ShortTag, Nbt::ShortTag> && offsetof(ShortTag, data) == offsetof(Nbt::ShortTag, data) &&
              sizeof(ShortTag::data) == sizeof(Nbt::ShortTag::data));
// An item's user data is the CompoundTag read here.
static_assert(std::is_same_v<decltype(MyClientGame::InventoryLayout::UserData(std::declval<const ItemStack&>())), const CompoundTag*>);

// For the vtable dump (tools/build_client.py checks TagIdSlot against Tag::getId).
Tag::Type ProbeTagId(const Tag& tag) { return tag.getId(); }
}  // namespace NbtLayoutCheck
#pragma clang diagnostic pop
