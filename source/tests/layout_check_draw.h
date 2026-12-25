#pragma once
// Unit 4d-2 of leaving LeviLamina: client/game/DrawView.h and the actor movement, level and particle parts of
// client/game/WorldTypes.h against the pinned SDK of this version.
#include "../client/game/DrawView.h"
#include "../client/game/RenderFields.h"
#include "../client/game/WorldTypes.h"

#include "mc/client/game/ClientInstance.h"
#include "mc/client/gui/screens/ScreenContext.h"
#include "mc/client/renderer/BaseActorRenderContext.h"
#include "mc/client/renderer/Tessellator.h"
#include "mc/client/renderer/chunks/RenderChunkInstanced.h"
#include "mc/client/renderer/game/GameRenderer.h"
#include "mc/client/renderer/game/LevelRendererCamera.h"
#include "mc/client/renderer/game/LevelRendererPlayer.h"
#include "mc/common/Brightness.h"
#include "mc/comprehensive/ParticleType.h"
#include "mc/deps/core/math/Color.h"
#include "mc/deps/core/math/Matrix.h"
#include "mc/deps/core/math/Vec2.h"
#include "mc/deps/core/math/Vec3.h"
#include "mc/deps/core/utility/optional_ref.h"
#include "mc/deps/minecraft_renderer/game/ItemContextFlags.h"
#include "mc/deps/minecraft_renderer/renderer/MeshContext.h"
#include "mc/deps/renderer/Camera.h"
#include "mc/deps/renderer/MatrixStack.h"
#include "mc/deps/renderer/ShaderColor.h"
#include "mc/deps/vanilla_components/StateVectorComponent.h"
#include "mc/entity/components/ActorRotationComponent.h"
#include "mc/world/actor/Actor.h"
#include "mc/world/item/HandSlot.h"
#include "mc/world/level/ILevel.h"
#include "mc/world/level/Level.h"

#include <cstddef>
#include <deque>
#include <memory>
#include <type_traits>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"   // offsetof on the game's classes
namespace DrawLayoutCheck {
namespace Draw = MyClientGame::Draw;
namespace World = MyClientGame::World;
namespace Map = MyClientGame::World::Layout;
constexpr auto build = MyClientGame::ClientLayout::HeaderIndex;
template <class Own, class Game>
constexpr bool SameShape = sizeof(Own) == sizeof(Game) && alignof(Own) == alignof(Game);
// The same passing as the game's type: by value in a register only when both are trivially copyable.
template <class Own, class Game>
constexpr bool SamePassing = SameShape<Own, Game> && std::is_trivially_copyable_v<Own> == std::is_trivially_copyable_v<Game> &&
                             std::is_trivially_destructible_v<Own> == std::is_trivially_destructible_v<Game> &&
                             std::is_trivially_copy_constructible_v<Own> == std::is_trivially_copy_constructible_v<Game>;

// ---- The frame's client ----
static_assert(offsetof(GameRenderer, mPrimaryClient) == Draw::RendererPrimaryClient[build]);
static_assert(SameShape<MyClientGame::Borrowed<ClientInstance>, Bedrock::NotNullNonOwnerPtr<IClientInstance>> &&
              offsetof(Bedrock::NonOwnerPointer<IClientInstance>, mPointer) == offsetof(MyClientGame::Borrowed<ClientInstance>, pointer));
// References are held as pointers; sizeof would measure the object referred to, so only their offsets are checked.
static_assert(offsetof(LevelRendererPlayer, mClientInstance) == Draw::PlayerRendererClient[build]);   // an IClientInstance&
static_assert(offsetof(LevelRendererPlayer, mRenderingParameters) == Draw::PlayerRendererView[build]);
static_assert(offsetof(LevelRendererCamera, mCameraPos) == Draw::CameraRendererPosition[build] &&
              sizeof(LevelRendererCamera::mCameraPos) == sizeof(World::Vec3));
static_assert(offsetof(LevelRendererPlayer, mCameraTargetPos) == Draw::CameraRendererTarget[build] &&
              offsetof(LevelRendererPlayer, mCameraPos) == Draw::CameraRendererPosition[build] &&
              sizeof(LevelRendererCamera::mCameraTargetPos) == sizeof(World::Vec3));
static_assert(offsetof(LevelRendererPlayer, mOutlineSelectionMaterial) == Draw::PlayerRendererOutline[build]);
static_assert(offsetof(RenderChunkInstanced, mRenderChunkShared) == Draw::InstancedShared[build] &&
              sizeof(RenderChunkInstanced::mRenderChunkShared) == sizeof(std::shared_ptr<void>));

// ---- Matrices ----
static_assert(SameShape<Draw::Matrix, Matrix> && offsetof(Matrix, _m) == 0 && sizeof(glm::mat4x4) == sizeof(Draw::Matrix));
static_assert(offsetof(MatrixStack, stack) == Draw::StackMatrices[build] && SameShape<std::deque<Draw::Matrix>, std::deque<Matrix>>);
static_assert(offsetof(MatrixStack, _isDirty) == Draw::StackDirty[build] && sizeof(MatrixStack::_isDirty) == sizeof(bool));
static_assert(offsetof(mce::Camera, viewMatrixStack) == Draw::CameraView[build] && offsetof(mce::Camera, worldMatrixStack) == Draw::CameraWorld[build] &&
              offsetof(mce::Camera, projectionMatrixStack) == Draw::CameraProjection[build] &&
              sizeof(mce::Camera::viewMatrixStack) == sizeof(MatrixStack));   // the stacks are held by value

// ---- Draw contexts ----
static_assert(offsetof(mce::MeshContext, camera) == Draw::MeshCamera[build]);                    // an mce::Camera&
static_assert(offsetof(mce::MeshContext, currentShaderColor) == Draw::MeshShaderColor[build]);    // a ShaderColor&
static_assert(offsetof(mce::MeshContext, isDrawingUI) == Draw::MeshDrawingUI[build] && sizeof(mce::MeshContext::isDrawingUI) == sizeof(bool));
static_assert(offsetof(mce::MeshContext, isDrawingFirstPersonObjects) == Draw::MeshDrawingFirstPerson[build] &&
              sizeof(mce::MeshContext::isDrawingFirstPersonObjects) == sizeof(bool));
static_assert(std::is_base_of_v<mce::MeshContext, ScreenContext>);   // at ScreenMesh: tools/build_client.py
static_assert(offsetof(ScreenContext, tessellator) == Draw::ScreenTessellator[build]);   // a Tessellator&
// The 26.45.1 SDK's mce::MeshData is 16 bytes larger than the game's (its begin, vertex and outline use the table's offsets).
constexpr unsigned meshDataTooLarge = build == 0 ? 16 : 0;
static_assert(offsetof(Tessellator, mPostTransformOffset) == Draw::TessellatorOffset[build] + meshDataTooLarge &&
              sizeof(Tessellator::mPostTransformOffset) == sizeof(World::Vec3));
static_assert(offsetof(Tessellator, mVoidBeginEnd) == Draw::TessellatorVoid[build] + meshDataTooLarge && sizeof(Tessellator::mVoidBeginEnd) == sizeof(bool));
static_assert(offsetof(Tessellator, mTessellating) == Draw::TessellatorBusy[build] + meshDataTooLarge && sizeof(Tessellator::mTessellating) == sizeof(bool));
static_assert(static_cast<int>(mce::PrimitiveMode::LineList) == Draw::kLineList);
static_assert(offsetof(BaseActorRenderContext, mScreenContext) == Draw::ContextScreen[build]);   // a ScreenContext&
static_assert(offsetof(BaseActorRenderContext, mImpl) == Draw::ContextImpl[build] &&
              sizeof(BaseActorRenderContext::mImpl) == sizeof(void*));   // a std::unique_ptr<Impl>
static_assert(offsetof(BaseActorRenderContext::Impl, mCameraPosition) == Draw::ImplCameraPosition[build] &&
              sizeof(BaseActorRenderContext::Impl::mCameraPosition) == sizeof(World::Vec3));
static_assert(SameShape<MyClientGame::RenderFields::Rgba, mce::Color> && offsetof(mce::Color, r) == 0 && offsetof(mce::Color, g) == 4 &&
              offsetof(mce::Color, b) == 8 && offsetof(mce::Color, a) == 12 && sizeof(ShaderColor::color) == sizeof(mce::Color));

// ---- Values passed to hooked functions ----
static_assert(static_cast<int>(ItemContextFlags::FirstPersonPass) == Draw::kFirstPersonPass && sizeof(ItemContextFlags) == sizeof(std::uint8_t));
static_assert(sizeof(HandSlot) == sizeof(std::uint8_t));
static_assert(SamePassing<Draw::Brightness, Brightness> && offsetof(Brightness, mValue) == offsetof(Draw::Brightness, value));
static_assert(SamePassing<Draw::OptionalRef, optional_ref<TerrainMaterialVariationManager const>>);
static_assert(SameShape<World::Vec2, Vec2> && offsetof(Vec2, x) == offsetof(World::Vec2, x) && offsetof(Vec2, y) == offsetof(World::Vec2, y));

// ---- Actor movement, level, particles (WorldTypes.h) ----
static_assert(offsetof(StateVectorComponent, mPos) == Map::StatePosition[build]);
static_assert(offsetof(StateVectorComponent, mPosPrev) == Map::StatePrevious[build]);
static_assert(offsetof(StateVectorComponent, mPosDelta) == Map::StateDelta[build]);
static_assert(offsetof(ActorRotationComponent, mRot) == Map::RotationAngles[build]);
static_assert(offsetof(ActorRotationComponent, mRotPrev) == Map::RotationPrevious[build] &&
              sizeof(ActorRotationComponent::mRotPrev) == sizeof(World::Vec2));
static_assert(offsetof(Actor, mLevel) == Map::ActorLevel[build] && sizeof(Actor::mLevel) == sizeof(void*));
static_assert(static_cast<int>(ParticleType::Crit) == World::kParticleCrit && sizeof(ParticleType) == sizeof(int));

// For the vtable dump (tools/build_client.py checks each particle slot).
void ProbeParticles(ILevel& level, const Block& block)
{
    (void)level.addParticle(ParticleType::Crit, Vec3{}, Vec3{}, 0, nullptr, false);
    level.spawnParticleEffect(std::string{}, Vec3{}, nullptr);
    level.addTerrainParticleEffect(BlockPos{}, block, Vec3{}, 0.f, 0.f, 0.f);
}
}  // namespace DrawLayoutCheck
#pragma clang diagnostic pop
