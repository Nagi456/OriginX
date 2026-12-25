#pragma once

#include "../client/game/BlockInfo.h"
#include "mc/deps/core/string/HashedString.h"
#include "mc/world/item/Item.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include "mc/world/level/block/BrightnessPair.h"

#include <string>
#include <type_traits>
#include <vector>

namespace BlockInfoLayoutCheck {
using namespace MyClientGame::BlockInfo;
inline constexpr auto build = MyClientGame::ClientLayout::HeaderIndex;

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
#endif

static_assert(offsetof(BlockType, mDescriptionId) == TypeDescriptionId[build]);
static_assert(sizeof(BlockType::mDescriptionId) == sizeof(std::string));
static_assert(offsetof(BlockType, mTags) == TypeTags[build]);
static_assert(offsetof(Block, mTags) == BlockTags[build]);
static_assert(sizeof(BlockType::mTags) == sizeof(std::vector<HashedString>) && sizeof(Block::mTags) == sizeof(std::vector<HashedString>));
static_assert(sizeof(std::vector<HashedString>) == 3 * sizeof(void*));
static_assert(sizeof(HashedString) == HashedStringSize[build]);
static_assert(offsetof(HashedString, mStr) == 8);
// The bool bit-fields fill the bytes from mRenderLayer + 1 up to mLightBlock; the tool flag's byte is among them.
static_assert(offsetof(BlockType, mRenderLayer) == TypeRenderLayer[build]);
static_assert(offsetof(BlockType, mLightBlock) == TypeLightBlock[build]);
static_assert(TypeRenderLayer[build] + 1 + RequiresToolBit[build] / 8 < TypeLightBlock[build]);
static_assert(TypeRenderLayer[build] + 1 + OpaqueFullBlockBit[build] / 8 < TypeLightBlock[build]);
static_assert(std::is_same_v<decltype(BlockType::mIsOpaqueFullBlock), bool>);   // still there (a bit-field: no sizeof)

static_assert(sizeof(BrightnessPair) == sizeof(LightPair));
static_assert(offsetof(BrightnessPair, sky) == offsetof(LightPair, sky));
static_assert(offsetof(BrightnessPair, block) == offsetof(LightPair, block));
static_assert(sizeof(Brightness) == 1);

#ifdef __clang__
#pragma clang diagnostic pop
#endif

inline void ProbeItemSlots(const Item& item, const Block& block)
{
    (void)item.canDestroySpecial(block);
}
}
