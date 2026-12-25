#pragma once
#include "VtableProbe.h"
// Block Details and the Debug Menu: what a block and its type say about themselves, read from the 4-version table
// (Layouts.inc, MYCLIENT_LOOK_LAYOUT; checked against the SDK in tests/layout_check_block_info.h).

#include "ClientInstance.h"
#include "ItemName.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

class Block;
class BlockType;
class Item;

namespace MyClientGame::BlockInfo {

#define MYCLIENT_LOOK_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_LOOK_LAYOUT

inline const std::byte* At(const void* object, const unsigned (&offsets)[5])
{
    return static_cast<const std::byte*>(object) + offsets[ClientLayout::VersionIndex];
}

// The name key the game's .lang files use ("tile.stone"). Empty when the bytes there are not a sane string (a moved
// field on a new game version must not become a crash: 2026-12-11).
inline std::string DescriptionId(const BlockType& type)
{
    return std::string(ItemName::StringAt(At(&type, TypeDescriptionId), ReadableMemory));
}

// A std::vector<HashedString>: each element's text is its std::string at +8. The vector's begin and end pointers are
// read as bytes, so no vector of a type other than the game's is touched. Each tag is checked against its own hash;
// the walk stops at the first one that does not check out.
template <class Each>
void ForEachTag(const std::byte* vector, Each&& each)
{
    if (!ReadableMemory(vector, 2 * sizeof(void*))) return;
    const std::byte* bounds[2];
    std::memcpy(bounds, vector, sizeof bounds);
    const std::size_t stride = HashedStringSize[ClientLayout::VersionIndex];
    if (!bounds[0] || bounds[1] < bounds[0] || (bounds[1] - bounds[0]) % stride || std::size_t(bounds[1] - bounds[0]) > 64 * stride) return;
    for (const std::byte* tag = bounds[0]; tag != bounds[1]; tag += stride)
    {
        const std::string_view text = ItemName::HashedAt(tag, ReadableMemory);
        if (text.empty()) return;
        each(std::string(text));
    }
}
template <class Each> void ForEachTag(const BlockType& type, Each&& each) { ForEachTag(At(&type, TypeTags), each); }
template <class Each> void ForEachTag(const Block& block, Each&& each) { ForEachTag(At(&block, BlockTags), each); }

// BlockType::mRequiresCorrectToolForDrops, a bool bit-field: MSVC packs the run of bool : 1 fields into bytes from
// the lowest bit, starting right after mRenderLayer.
inline bool RequiresCorrectTool(const BlockType& type)
{
    const unsigned bit = RequiresToolBit[ClientLayout::VersionIndex];
    const auto byte = static_cast<std::uint8_t>(At(&type, TypeRenderLayer)[1 + bit / 8]);
    return (byte >> (bit % 8)) & 1u;
}

// BlockType::mIsOpaqueFullBlock, the same run of bit-fields: a full cube nothing can be seen through (stone, dirt);
// glass, leaves, water, slabs and stairs are not. Wall culling counts only these as walls.
inline bool IsOpaqueFullBlock(const BlockType& type)
{
    const unsigned bit = OpaqueFullBlockBit[ClientLayout::VersionIndex];
    const auto byte = static_cast<std::uint8_t>(At(&type, TypeRenderLayer)[1 + bit / 8]);
    return (byte >> (bit % 8)) & 1u;
}

// Item::canDestroySpecial (virtual).
inline bool CanDestroySpecial(const Item& item, const Block& block)
{
    const auto table = *reinterpret_cast<void* const* const*>(&item);
    using Fn = bool (*)(const Item*, const Block*);
    return reinterpret_cast<Fn>(MyClientGame::SlotEntry(const_cast<void* const*>(table), CanDestroySpecialSlot[ClientLayout::VersionIndex]))(&item, &block);
}

// BrightnessPair: the sky light and the block light, one byte each.
struct LightPair {
    std::uint8_t sky;
    std::uint8_t block;
};

}  // namespace MyClientGame::BlockInfo
