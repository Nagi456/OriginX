#pragma once
// What Schematic (client/Schematic.cpp) reads and changes in the game's objects: the screen's Tessellator and its mesh
// data, a BlockTessellator and a BlockSource of our own, the item renderer of a draw context, the level renderer's block
// atlas and the entity colour constants. No SDK header.
// Schematic runs on 26.51.1 only (its draw goes through the game's ItemRenderCall, whose layout is known for that build
// alone), so these are 26.51.1's offsets; tests/layout_check_schem.h checks each one against the 26.51.1 SDK.
#include "ClientInstance.h"
#include "DrawView.h"
#include "WorldTypes.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

class BaseActorRenderContext;
class ItemInHandRenderer;
class LevelRenderer;
class ScreenContext;
namespace mce {
class MeshContext;
}  // namespace mce

namespace MyClientGame::Schem {

inline constexpr bool kKnown = ClientLayout::VersionIndex == 1;   // 26.51.1

// ScreenContext::tessellator (a Tessellator&)
inline constexpr std::size_t kScreenTessellator = 184;
// BaseActorRenderContext::mItemInHandRenderer (an ItemInHandRenderer&)
inline constexpr std::size_t kContextItems = 80;
// ItemInHandRenderer::mBlockTessellator (a BlockTessellator&)
inline constexpr std::size_t kItemsBlockTessellator = 400;
// mce::MeshContext::constantBuffers (an mce::GlobalConstantBuffers&)
inline constexpr std::size_t kMeshConstantBuffers = 16;
// LevelRenderer::mAtlasTexture: an mce::TexturePtr, std::shared_ptr<BedrockTextureData const> mClientTexture then
// std::shared_ptr<ResourceLocation> mResourceLocationPtr.
inline constexpr std::size_t kRendererAtlas = 448;
inline constexpr std::size_t kTexturePtrSize = 32;
inline constexpr std::size_t kTextureClient = 0;
inline constexpr std::size_t kTextureLocation = 16;
// Tessellator: its mce::MeshData (held by value), mApplyTransform, mVoidBeginEnd, mCount.
inline constexpr std::size_t kTessMeshData = 8;
inline constexpr std::size_t kTessApplyTransform = 528;
inline constexpr std::size_t kTessVoidBeginEnd = 597;
inline constexpr std::size_t kTessCount = 664;
// mIsFormatFixed (set by the first vertex), mNextNormal, mNextUV[0] and mNextColor (each a std::optional: the value, then
// its flag), mPostTransformOffset and mPostTransformScale (a Vec3 each), mTessellating.
inline constexpr std::size_t kTessFormatFixed = 0;
inline constexpr std::size_t kTessNextNormal = 0x178;
inline constexpr std::size_t kTessNextUv = 0x18C;
inline constexpr std::size_t kTessNextColor = 0x1B0;
inline constexpr std::size_t kTessOffset = 0x1CC;
inline constexpr std::size_t kTessScale = 0x1D8;
inline constexpr std::size_t kTessTessellating = 0x2A0;
// mce::MeshData: mPositions (std::vector<glm::vec3>), mNormals (std::vector<glm::vec4>), mColors (std::vector<uint>),
// mTextureUVs[0] (std::vector<glm::vec2>), mAABB and mUVAABB (lowest, highest), mFieldEnabled (std::array<bool, 15>).
inline constexpr std::size_t kDataPositions = 8;
inline constexpr std::size_t kDataNormals = 32;
inline constexpr std::size_t kDataUv0 = 152;
inline constexpr std::size_t kDataBox = 296;
inline constexpr std::size_t kDataUvBox = 320;
inline constexpr std::size_t kDataColors = 104;
inline constexpr std::size_t kDataFieldEnabled = 336;
inline constexpr std::size_t kFieldCount = 15;
// mce::Mesh: its size.
inline constexpr std::size_t kMeshSize = 632;
// mce::GlobalConstantBuffers::entityConstantBuffer (mce::ActorConstants, held by value) and its CHANGE_COLOR,
// OVERLAY_COLOR and TILE_LIGHT_COLOR (each an mce::ShaderConstantFloat4*), from the start of GlobalConstantBuffers.
inline constexpr std::size_t kBuffersActor = 192;
inline constexpr std::size_t kActorChangeColor = 48;
inline constexpr std::size_t kActorOverlay = 16;
inline constexpr std::size_t kActorTileLight = 24;
// mce::ShaderConstantFloat4: its four values, behind the pointer at +0x40 (26.51.1 0x5E9DDFE, the command builder).
inline constexpr std::size_t kConstantValues = 0x40;
// dragon::RenderMetadata: its size (renderObject takes one by reference; ours is empty).
inline constexpr std::size_t kRenderMetadataSize = 64;
// IntTag: vtable, then the int.
inline constexpr std::size_t kIntTagValue = 8;
inline constexpr std::size_t kBlockSerializationId = 0xF0;   // Block: its name and states as a CompoundTag
inline constexpr std::size_t kIntTagSize = 16;

// BlockTessellator (ours, made with the game's constructor): its size, mUseNormals, mLightingModelCapabilities up to
// mTextureOverride's end (what a fault may leave half changed), mUseOccluder, _tmpUseRegion, mRenderingLayer,
// mApplyAmbientOcclusion, mBakedLighting, mItemMat, mCurrentShapeBB, mBlockMeshes, mBlockCache's mPos, mBiomeWeights,
// mForceOpaque.
inline constexpr std::size_t kBuilderSize = 0x479E0;
inline constexpr std::size_t kBuilderNormals = 1;
inline constexpr std::size_t kBuilderOccluder = 0x7A;
inline constexpr std::size_t kBuilderUseRegion = 0x7B;
inline constexpr std::size_t kBuilderLayer = 0x80;
inline constexpr std::size_t kBuilderOcclusion = 0xE8;
inline constexpr std::size_t kBuilderBakedLight = 0xEC;
inline constexpr std::size_t kBuilderMaterial = 0x5E8;
inline constexpr std::size_t kBuilderShape = 0x5F8;
inline constexpr std::size_t kBuilderMeshes = 0x630;
inline constexpr std::size_t kBuilderCache = 0x6B0;
inline constexpr std::size_t kBuilderCachePos = 0x6B8;
inline constexpr std::size_t kBuilderTint = 0x42D90;
inline constexpr std::size_t kBuilderTintFilled = kBuilderTint + 0x4B1C;   // BiomeTintCache: its colours are worked out
inline constexpr std::size_t kBuilderForceOpaque = 0x478FC;
// mce::Color -> the first field after mFixedTexture (a TextureUVCoordinateSet at 0x18, left alone): mSupportsNewVertexFormat.
inline constexpr std::size_t kBuilderFlags = 0x78;

// BlockSource (ours, a copy of the client's own region's first members): its size, how much is copied, mMaxHeight,
// mLastChunkPos, mLastChunkWeakPtr, mDefaultBrightness.
inline constexpr std::size_t kRegionSize = 0x178;
inline constexpr std::size_t kRegionLevel = 0x20;
inline constexpr std::size_t kRegionDimension = 0x30;
inline constexpr std::size_t kRegionCopied = 0x40;
inline constexpr std::size_t kRegionLastChunkPos = 0xB8;
inline constexpr std::size_t kRegionLastChunk = 0xC0;
inline constexpr std::size_t kRegionBrightness = 0xE8;
// Its vtable in the game (26.51.1), the number of entries, and the ones ours answers itself or asks for: getBlock(pos),
// getBlockEntity(pos), getExtraBlock(pos), getChunkAt(pos).
inline constexpr std::uint32_t kRegionTableRva = 0xE8554E0;
inline constexpr std::size_t kRegionSlots = 73;
inline constexpr std::size_t kSlotGetBlock = 2;
inline constexpr std::size_t kSlotGetBlockEntity = 3;
inline constexpr std::size_t kSlotGetExtraBlock = 4;
inline constexpr std::size_t kSlotGetChunkAt = 40;

template <class T>
T& At(void* object, std::size_t offset)
{
    return *reinterpret_cast<T*>(static_cast<std::byte*>(object) + offset);
}

// The objects the draw context and the screen refer to.
inline void* TessellatorOf(ScreenContext& screen) { return At<void*>(&screen, kScreenTessellator); }
inline ItemInHandRenderer& ItemsOf(BaseActorRenderContext& context) { return *At<ItemInHandRenderer*>(&context, kContextItems); }

inline void* BlockTessellatorOf(ItemInHandRenderer& items) { return At<void*>(&items, kItemsBlockTessellator); }

struct Vec4 {
    float x, y, z, w;
};

// The Tessellator's fields.
inline bool& ApplyTransform(void* tessellator) { return At<bool>(tessellator, kTessApplyTransform); }
inline std::uint8_t& VoidBeginEnd(void* tessellator) { return At<std::uint8_t>(tessellator, kTessVoidBeginEnd); }
inline std::uint8_t& Tessellating(void* tessellator) { return At<std::uint8_t>(tessellator, kTessTessellating); }
inline std::uint32_t& Count(void* tessellator) { return At<std::uint32_t>(tessellator, kTessCount); }
inline World::Vec3& Offset(void* tessellator) { return At<World::Vec3>(tessellator, kTessOffset); }
inline World::Vec3& Scale(void* tessellator) { return At<World::Vec3>(tessellator, kTessScale); }
inline std::vector<World::Vec3>& Positions(void* tessellator)
{
    return At<std::vector<World::Vec3>>(tessellator, kTessMeshData + kDataPositions);
}
inline std::vector<Vec4>& Normals(void* tessellator)
{
    return At<std::vector<Vec4>>(tessellator, kTessMeshData + kDataNormals);
}
inline std::vector<std::uint32_t>& Colors(void* tessellator)
{
    return At<std::vector<std::uint32_t>>(tessellator, kTessMeshData + kDataColors);
}
inline std::vector<World::Vec2>& Uvs(void* tessellator)
{
    return At<std::vector<World::Vec2>>(tessellator, kTessMeshData + kDataUv0);
}
inline std::array<bool, kFieldCount>& FieldEnabled(void* tessellator)
{
    return At<std::array<bool, kFieldCount>>(tessellator, kTessMeshData + kDataFieldEnabled);
}

// The level renderer's block atlas: the two shared_ptrs of its TexturePtr.
inline const std::shared_ptr<const void>& AtlasClientTexture(LevelRenderer& renderer)
{
    return At<const std::shared_ptr<const void>>(&renderer, kRendererAtlas + kTextureClient);
}
inline const std::shared_ptr<const void>& AtlasLocation(LevelRenderer& renderer)
{
    return At<const std::shared_ptr<const void>>(&renderer, kRendererAtlas + kTextureLocation);
}

// The four values of an entity colour constant (CHANGE_COLOR etc.), nullptr when the constant is not there.
inline float* ConstantValues(mce::MeshContext& mesh, std::size_t field)
{
    void* buffers = At<void*>(&mesh, kMeshConstantBuffers);
    void* constant = buffers ? At<void*>(buffers, kBuffersActor + field) : nullptr;
    return constant ? At<float*>(constant, kConstantValues) : nullptr;
}

// Moved by (x, y, z) from the camera and drawn `scale` as large about it: the same picture, a little nearer (below 1) or
// farther (above 1) (column-major).
inline Draw::Matrix Moved(float x, float y, float z, float scale)
{
    return {{scale, 0.f, 0.f, 0.f, 0.f, scale, 0.f, 0.f, 0.f, 0.f, scale, 0.f, x * scale, y * scale, z * scale, 1.f}};
}

}  // namespace MyClientGame::Schem
