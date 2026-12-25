#pragma once
#include "VtableProbe.h"
// Reading the game's NBT (an item's user data: a shulker box's "Items", an entry's "Name"/"Count"/"Slot"/"Damage",
// the "tag" compound's "ench" list) without the SDK's headers (unit 5c of leaving LeviLamina). Read only: nothing here
// builds, copies or frees a tag.
//
// The shapes are the game's (tests/layout_check_nbt.h checks each size against the pinned SDK of every version):
//   CompoundTag        vtable, std::map<std::string, CompoundTagVariant, std::less<>>
//   CompoundTagVariant std::variant of the 12 tag classes, in Tag::Type order (so the variant's index is the type)
//   ListTag            vtable, std::vector<UniqueTagPtr> (one Tag* each), the elements' Tag::Type
//   StringTag          vtable, std::string        ByteTag / ShortTag   vtable, the number
#include "ClientInstance.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <variant>
#include <vector>

class CompoundTag;

namespace MyClientGame::Nbt {
#define MYCLIENT_NBT_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_NBT_LAYOUT

enum class Type : std::uint8_t { End = 0, Byte, Short, Int, Int64, Float, Double, ByteArray, String, List, Compound, IntArray };

// A tag class the reads never look into: only its size (and so the variant's) matters.
template <Type, std::size_t Size>
struct Opaque {
    alignas(8) std::byte raw[Size];
};

struct Tag;   // a tag on its own (a list element): its vtable gives its type
struct ByteTag {
    const void* vtable;
    std::int8_t data;
};
struct ShortTag {
    const void* vtable;
    std::int16_t data;
};
struct StringTag {
    const void* vtable;
    std::string data;
};
struct ListTag {
    const void* vtable;
    std::vector<const Tag*> items;   // UniqueTagPtr: the one Tag* it owns
    Type type;
};
struct Value;
using TagMap = std::map<std::string, Value, std::less<>>;
struct CompoundTag {
    const void* vtable;
    TagMap tags;
};
using Variant = std::variant<Opaque<Type::End, 8>, ByteTag, ShortTag, Opaque<Type::Int, 16>, Opaque<Type::Int64, 16>,
                             Opaque<Type::Float, 16>, Opaque<Type::Double, 16>, Opaque<Type::ByteArray, 32>, StringTag,
                             ListTag, CompoundTag, Opaque<Type::IntArray, 32>>;
// CompoundTagVariant
struct Value {
    Variant storage;
    bool Holds(Type type) const { return storage.index() == static_cast<std::size_t>(type); }
    template <class T>
    const T& Get() const { return std::get<T>(storage); }
};

// Tag::getId (virtual): what UniqueTagPtr::hold asks of a list element.
inline Type TypeOf(const Tag& tag)
{
    void* const* table = *reinterpret_cast<void* const* const*>(&tag);
    return reinterpret_cast<Type (*)(const Tag*)>(MyClientGame::SlotEntry(const_cast<void* const*>(table), TagIdSlot[ClientLayout::VersionIndex]))(&tag);
}
// UniqueTagPtr::hold(type): there is an element and it is of that type.
inline bool Holds(const Tag* tag, Type type) { return tag && TypeOf(*tag) == type; }
inline const CompoundTag& AsCompound(const Tag& tag) { return reinterpret_cast<const CompoundTag&>(tag); }

// An item's user data (InventoryLayout::UserData) as a compound.
inline const CompoundTag* Of(const ::CompoundTag* tag) { return reinterpret_cast<const CompoundTag*>(tag); }

}  // namespace MyClientGame::Nbt
