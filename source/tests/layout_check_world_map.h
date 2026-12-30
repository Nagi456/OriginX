#pragma once

#include "../client/game/WorldMap.h"
#include "mc/client/renderer/block/BlockTessellator.h"
#include "mc/client/renderer/texture/TextureUVCoordinateSet.h"
#include "mc/deps/core/math/Color.h"
#include "mc/deps/core/string/HashedString.h"
#include "mc/deps/vanilla_components/StateVectorComponent.h"
#include "mc/entity/components/ActorRotationComponent.h"
#include "mc/world/actor/Actor.h"
#include "mc/world/actor/BuiltInActorComponents.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/biome/Biome.h"
#include "mc/world/level/block/Block.h"
#include "mc/world/level/block/BlockType.h"
#include "mc/world/level/dimension/Dimension.h"
#include "mc/world/level/storage/LevelData.h"

namespace WorldMapLayoutCheck {
namespace Map = MyClientGame::WorldMap;
namespace Table = Map::Layout;
using MyClientGame::ClientLayout::HeaderIndex;

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
#endif

static_assert(offsetof(BlockSource, mDimension) == Table::SourceDimension[HeaderIndex]);
static_assert(offsetof(Dimension, mId) == Table::DimensionId[HeaderIndex]);
static_assert(offsetof(DimensionType, mValue) == 0 && sizeof(DimensionType) == sizeof(int));
static_assert(offsetof(LevelData, mLevelName) == Table::LevelDataName[HeaderIndex]);
static_assert(offsetof(Actor, mCategories) == Table::ActorCategories[HeaderIndex]);
static_assert(offsetof(Actor, mBuiltInComponents) == Table::ActorComponents[HeaderIndex]);
static_assert(offsetof(BuiltInActorComponents, mStateVectorComponent) == Table::StateVector[HeaderIndex]);
static_assert(offsetof(BuiltInActorComponents, mActorRotationComponent) == Table::Rotation[HeaderIndex]);
static_assert(offsetof(StateVectorComponent, mPos) == Table::StatePosition[HeaderIndex]);
static_assert(offsetof(ActorRotationComponent, mRot) == Table::RotationAngles[HeaderIndex]);
static_assert(offsetof(Block, mBlockType) == Table::BlockType[HeaderIndex]);
static_assert(offsetof(BlockType, mMapColor) == Table::BlockColor[HeaderIndex]);
static_assert(offsetof(BlockType, mNameInfo) == Table::BlockNames[HeaderIndex]);
static_assert(offsetof(BlockType::NameInfo, mFullName) == Table::BlockFullName[HeaderIndex]);
static_assert(offsetof(Biome, mHash) == Table::BiomeHash[HeaderIndex]);
static_assert(offsetof(HashedString, mStr) == Table::HashString[HeaderIndex]);
static_assert(offsetof(BlockTessellator, mRegion) == Table::TessellatorRegion[HeaderIndex]);
static_assert(offsetof(TextureUVCoordinateSet, _u0) == Table::FacePictureRect[HeaderIndex] && offsetof(TextureUVCoordinateSet, _v0) == offsetof(TextureUVCoordinateSet, _u0) + 4 &&
              offsetof(TextureUVCoordinateSet, _u1) == offsetof(TextureUVCoordinateSet, _u0) + 8 && offsetof(TextureUVCoordinateSet, _v1) == offsetof(TextureUVCoordinateSet, _u0) + 12);
static_assert(sizeof(TextureUVCoordinateSet) == 0x60);   // GlassFaces.cpp FacePictureSize
static_assert(sizeof(ActorCategory) == sizeof(std::uint32_t));
static_assert(static_cast<unsigned>(ActorCategory::Player) == Map::PlayerCategory);
static_assert(static_cast<unsigned>(ActorCategory::Mob) == Map::MobCategory);
static_assert(static_cast<unsigned>(ActorCategory::Monster) == Map::MonsterCategory);
static_assert(static_cast<unsigned>(ActorCategory::Item) == Map::ItemCategory);

static_assert(sizeof(mce::Color) == sizeof(Map::Color));
static_assert(offsetof(mce::Color, r) == offsetof(Map::Color, r));
static_assert(offsetof(mce::Color, g) == offsetof(Map::Color, g));
static_assert(offsetof(mce::Color, b) == offsetof(Map::Color, b));
static_assert(offsetof(mce::Color, a) == offsetof(Map::Color, a));
static_assert(sizeof(Vec3) == sizeof(Map::Position));
static_assert(offsetof(Vec3, x) == offsetof(Map::Position, x));
static_assert(offsetof(Vec3, y) == offsetof(Map::Position, y));
static_assert(offsetof(Vec3, z) == offsetof(Map::Position, z));
static_assert(sizeof(Vec2) == sizeof(Map::Angles));
static_assert(offsetof(Vec2, y) == offsetof(Map::Angles, y));

#ifdef __clang__
#pragma clang diagnostic pop
#endif

inline void ProbeBlockSourceSlots(const IBlockSource& source, const BlockPos& pos)
{
    (void)source.getBlock(pos);
    (void)source.getMinHeight();
    (void)source.getAboveTopSolidBlock(0, 0, true, true);
}
}
