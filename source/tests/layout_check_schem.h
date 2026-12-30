#pragma once
// What Schematic reads and changes in the game (client/game/SchemView.h) against the pinned SDK. The headers are exact for
// 26.51.1 and 26.60.5, and 26.62.1 is laid out as 26.60.5; the other builds borrow headers that differ here (26.45.1 has a
// smaller Tessellator and BlockSource, 26.70.3 and 26.71.1 another ItemInHandRenderer and Block), so for those only
// tests/test_schem_versions.py checks the values, which were read from the games' own code.
#include "../client/game/NbtRead.h"
#include "../client/game/SchemView.h"

#include "mc/client/gui/screens/ScreenContext.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/renderer/Tessellator.h"
#include "mc/client/renderer/block/BlockTessellator.h"
#include "mc/client/renderer/game/ItemInHandRenderer.h"
#include "mc/client/renderer/game/LevelRenderer.h"
#include "mc/deps/minecraft_renderer/constantbuffers/ActorConstants.h"
#include "mc/deps/minecraft_renderer/constantbuffers/GlobalConstantBuffers.h"
#include "mc/deps/minecraft_renderer/framebuilder/dragon/RenderMetadata.h"
#include "mc/deps/minecraft_renderer/renderer/Mesh.h"
#include "mc/deps/minecraft_renderer/renderer/MeshContext.h"
#include "mc/deps/minecraft_renderer/renderer/MeshData.h"
#include "mc/deps/minecraft_renderer/renderer/TexturePtr.h"
#include "mc/deps/nbt/IntTag.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"   // offsetof on the game's classes
namespace SchemLayoutCheck {
namespace Schem = MyClientGame::Schem;
constexpr bool known = MyClientGame::ClientLayout::VersionIndex >= 1 && MyClientGame::ClientLayout::VersionIndex <= 3;

// References are held as pointers: only their offsets are checked.
static_assert(!known || offsetof(ScreenContext, tessellator) == Schem::kScreenTessellator);
static_assert(!known || offsetof(BaseActorRenderContext, mItemInHandRenderer) == Schem::kContextItems);
static_assert(!known || offsetof(mce::MeshContext, constantBuffers) == Schem::kMeshConstantBuffers);

static_assert(!known || (offsetof(Block, mSerializationId) == Schem::kBlockSerializationId && sizeof(CompoundTag) == sizeof(MyClientGame::Nbt::CompoundTag)));
static_assert(!known || offsetof(LevelRenderer, mAtlasTexture) == Schem::kRendererAtlas);
static_assert(!known || sizeof(mce::TexturePtr) == Schem::kTexturePtrSize);
static_assert(!known || (offsetof(mce::TexturePtr, mClientTexture) == Schem::kTextureClient &&
                         sizeof(mce::TexturePtr::mClientTexture) == sizeof(std::shared_ptr<const void>)));
static_assert(!known || (offsetof(mce::TexturePtr, mResourceLocationPtr) == Schem::kTextureLocation &&
                         sizeof(mce::TexturePtr::mResourceLocationPtr) == sizeof(std::shared_ptr<const void>)));

static_assert(!known || (offsetof(Tessellator, mMeshData) == Schem::kTessMeshData && sizeof(Tessellator::mMeshData) == sizeof(mce::MeshData)));
static_assert(!known || (offsetof(Tessellator, mApplyTransform) == Schem::kTessApplyTransform && sizeof(Tessellator::mApplyTransform) == sizeof(bool)));
static_assert(!known || offsetof(ItemInHandRenderer, mBlockTessellator) == Schem::kItemsBlockTessellator);
static_assert(!known || (offsetof(Tessellator, mVoidBeginEnd) == Schem::kTessVoidBeginEnd && sizeof(Tessellator::mVoidBeginEnd) == 1));
static_assert(!known || (offsetof(Tessellator, mCount) == Schem::kTessCount && sizeof(Tessellator::mCount) == 4));
static_assert(!known || (offsetof(Tessellator, mIsFormatFixed) == Schem::kTessFormatFixed && sizeof(Tessellator::mIsFormatFixed) == 1));
static_assert(!known || (offsetof(Tessellator, mNextNormal) == Schem::kTessNextNormal &&
                         sizeof(Tessellator::mNextNormal) == sizeof(std::optional<Schem::Vec4>)));
static_assert(!known || (offsetof(Tessellator, mNextUV) == Schem::kTessNextUv &&
                         sizeof(Tessellator::mNextUV) == 3 * sizeof(std::optional<MyClientGame::World::Vec2>)));
static_assert(!known || (offsetof(Tessellator, mNextColor) == Schem::kTessNextColor &&
                         sizeof(Tessellator::mNextColor) == sizeof(std::optional<std::uint32_t>)));
static_assert(!known || (offsetof(Tessellator, mPostTransformOffset) == Schem::kTessOffset &&
                         offsetof(Tessellator, mPostTransformScale) == Schem::kTessScale &&
                         sizeof(Tessellator::mPostTransformScale) == sizeof(MyClientGame::World::Vec3)));
static_assert(!known || (offsetof(Tessellator, mTessellating) == Schem::kTessTessellating && sizeof(Tessellator::mTessellating) == 1));

static_assert(!known || (offsetof(mce::MeshData, mPositions) == Schem::kDataPositions &&
                         sizeof(mce::MeshData::mPositions) == sizeof(std::vector<MyClientGame::World::Vec3>) &&
                         sizeof(glm::vec3) == sizeof(MyClientGame::World::Vec3)));
static_assert(!known || (offsetof(mce::MeshData, mNormals) == Schem::kDataNormals &&
                         sizeof(mce::MeshData::mNormals) == sizeof(std::vector<Schem::Vec4>) && sizeof(glm::vec4) == sizeof(Schem::Vec4)));
static_assert(!known || (offsetof(mce::MeshData, mTextureUVs) == Schem::kDataUv0 &&
                         sizeof(mce::MeshData::mTextureUVs) == 3 * sizeof(std::vector<MyClientGame::World::Vec2>) &&
                         sizeof(glm::vec2) == sizeof(MyClientGame::World::Vec2)));
static_assert(!known || (offsetof(mce::MeshData, mAABB) == Schem::kDataBox && sizeof(mce::MeshData::mAABB) == 6 * sizeof(float)));
static_assert(!known || (offsetof(mce::MeshData, mUVAABB) == Schem::kDataUvBox && sizeof(mce::MeshData::mUVAABB) == Schem::kUvBoxSize &&
                         Schem::kUvBoxSize == 4 * sizeof(float)));
static_assert(!known || (offsetof(mce::MeshData, mColors) == Schem::kDataColors &&
                         sizeof(mce::MeshData::mColors) == sizeof(std::vector<std::uint32_t>)));
static_assert(!known || (offsetof(mce::MeshData, mFieldEnabled) == Schem::kDataFieldEnabled &&
                         sizeof(mce::MeshData::mFieldEnabled) == sizeof(std::array<bool, Schem::kFieldCount>)));

static_assert(!known || sizeof(mce::Mesh) == Schem::kMeshSize);
// ItemRenderCall has no header; it holds the mesh, then a float, a TexturePtr and four bytes and a number.
static_assert(Schem::kCallMesh % 16 == 8 && Schem::kCallScale == Schem::kCallMesh + Schem::kMeshSize);
static_assert(Schem::kCallColour == Schem::kCallTexture + Schem::kTexturePtrSize + 1 && Schem::kCallBlend == Schem::kCallColour + 2 &&
              Schem::kCallSize == Schem::kCallTexture + Schem::kTexturePtrSize + 8);

static_assert(!known || offsetof(mce::GlobalConstantBuffers, entityConstantBuffer) == Schem::kBuffersActor);
static_assert(!known || (offsetof(mce::ActorConstants, CHANGE_COLOR) == Schem::kActorChangeColor &&
                         offsetof(mce::ActorConstants, OVERLAY_COLOR) == Schem::kActorOverlay &&
                         offsetof(mce::ActorConstants, TILE_LIGHT_COLOR) == Schem::kActorTileLight &&
                         sizeof(mce::ActorConstants::CHANGE_COLOR) == sizeof(void*)));   // a ShaderConstantFloat4*
// kConstantValues (+0x40 of a ShaderConstantFloat4) is read from the game's code, not from a header: the SDK does not
// show that field; the draw has used it since test186.
static_assert(Schem::kConstantValues == 0x40);

static_assert(!known || sizeof(dragon::RenderMetadata) <= Schem::kRenderMetadataSize);
static_assert(offsetof(IntTag, data) == Schem::kIntTagValue && sizeof(IntTag) == Schem::kIntTagSize);
static_assert(sizeof(MyClientGame::Nbt::Opaque<MyClientGame::Nbt::Type::Int, Schem::kIntTagSize>) == sizeof(IntTag));

static_assert(!known || sizeof(BlockTessellator) == Schem::kBuilderSize);
static_assert(!known || (offsetof(BlockTessellator, mUseNormals) == Schem::kBuilderNormals && offsetof(BlockTessellator, mUseOccluder) == Schem::kBuilderOccluder &&
                         offsetof(BlockTessellator, _tmpUseRegion) == Schem::kBuilderUseRegion &&
                         offsetof(BlockTessellator, mRenderingLayer) == Schem::kBuilderLayer &&
                         offsetof(BlockTessellator, mApplyAmbientOcclusion) == Schem::kBuilderOcclusion &&
                         offsetof(BlockTessellator, mBakedLighting) == Schem::kBuilderBakedLight &&
                         offsetof(BlockTessellator, mSupportsNewVertexFormat) == Schem::kBuilderFlags));
static_assert(!known || (offsetof(BlockTessellator, mItemMat) == Schem::kBuilderMaterial &&
                         offsetof(BlockTessellator, mCurrentShapeBB) == Schem::kBuilderShape &&
                         offsetof(BlockTessellator, mBlockMeshes) == Schem::kBuilderMeshes));
static_assert(!known || (offsetof(BlockTessellator, mBlockCache) == Schem::kBuilderCache &&
                         Schem::kBuilderCachePos == Schem::kBuilderCache + 8 &&   // BlockTessellatorCache: mLocalRegistry (8), mPos
                         offsetof(BlockTessellator, mBiomeWeights) == Schem::kBuilderTint &&
                         Schem::kBuilderTintFilled == Schem::kBuilderTint + 0x4B1C &&   // read from the game (0x1BA4050)
                         offsetof(BlockTessellator, mForceOpaque) == Schem::kBuilderForceOpaque));
static_assert(!known || sizeof(BlockSource) == Schem::kRegionSize);
static_assert(!known || (offsetof(BlockSource, mLevel) == Schem::kRegionLevel && offsetof(BlockSource, mDimension) == Schem::kRegionDimension &&
                         offsetof(BlockSource, mTempBlockFetchResult) == Schem::kRegionCopied &&   // the first member that owns memory
                         offsetof(BlockSource, mLastChunkPos) == Schem::kRegionLastChunkPos &&
                         offsetof(BlockSource, mLastChunkWeakPtr) == Schem::kRegionLastChunk &&
                         offsetof(BlockSource, mDefaultBrightness) == Schem::kRegionBrightness));
// Read from the game (2026-12-23), not from a header: BlockSource's vtable Schem::kRegionTableRva, its length
// Schem::kRegionSlots and the entries Schem::kSlotGetBlock, Schem::kSlotGetBlockEntity, Schem::kSlotGetExtraBlock and
// Schem::kSlotGetChunkAt. Schematic does nothing when the client's region has another vtable.
}  // namespace SchemLayoutCheck
#pragma clang diagnostic pop
