#pragma once
// The renderer objects FeatureAdapter.cpp's render hooks read and change (unit 4d-2 of leaving LeviLamina): the frame's
// client, the draw contexts, their camera and its matrix stacks, the chunk being queued. No SDK header: offsets are per
// version in Layouts.inc (MYCLIENT_DRAW_LAYOUT); tests/layout_check_draw.h checks each offset, size and value against the
// pinned SDK of each version, and tools/build_client.py the ScreenContext's MeshContext base.
#include "ClientInstance.h"
#include "WorldTypes.h"
#include "../ClientSlots.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>

class BaseActorRenderContext;
class ClientInstance;
class GameRenderer;
class LevelRendererCamera;
class LevelRendererPlayer;
class MatrixStack;
class RenderChunkInstanced;
class RenderChunkShared;
class ScreenContext;
class ShaderColor;
class Tessellator;
namespace mce {
class Camera;
class MeshContext;
}  // namespace mce

namespace MyClientGame::Draw {
#define MYCLIENT_DRAW_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_DRAW_LAYOUT

constexpr std::size_t kVersion = ClientLayout::VersionIndex;

template <class T>
T& Field(void* object, const unsigned (&offsets)[5])
{
    return *reinterpret_cast<T*>(static_cast<std::byte*>(object) + offsets[kVersion]);
}
template <class T>
const T& Field(const void* object, const unsigned (&offsets)[5])
{
    return *reinterpret_cast<const T*>(static_cast<const std::byte*>(object) + offsets[kVersion]);
}

// ---- The frame's client ----
// GameRenderer::mPrimaryClient: a NotNullNonOwnerPtr<IClientInstance> (Borrowed's shape), read without the validity
// check as before. IClientInstance is ClientInstance's first base, at offset 0 (tools/build_client.py).
inline ClientInstance* PrimaryClient(const GameRenderer& renderer)
{
    return Field<Borrowed<ClientInstance>>(&renderer, RendererPrimaryClient).pointer;
}
// LevelRendererPlayer::mClientInstance (an IClientInstance&)
inline const ClientInstance* ClientOf(const LevelRendererPlayer& renderer)
{
    return Field<const ClientInstance*>(&renderer, PlayerRendererClient);
}
// LevelRendererCamera::mCameraPos
inline const World::Vec3& CameraPosition(const LevelRendererCamera& camera)
{
    return Field<World::Vec3>(&camera, CameraRendererPosition);
}
// LevelRendererPlayer is a LevelRendererCamera at offset 0. mCameraTargetPos: what the frame's vertices are relative to.
inline const World::Vec3& CameraTarget(const LevelRendererPlayer& renderer) { return Field<World::Vec3>(&renderer, CameraRendererTarget); }
// LevelRendererPlayer::mOutlineSelectionMaterial (an mce::MaterialPtr), passed on by address.
inline const void* OutlineMaterial(const LevelRendererPlayer& renderer)
{
    return reinterpret_cast<const std::byte*>(&renderer) + PlayerRendererOutline[kVersion];
}
// RenderChunkInstanced::mRenderChunkShared (a std::shared_ptr<RenderChunkShared>)
inline const RenderChunkShared* SharedOf(const RenderChunkInstanced& chunk)
{
    return static_cast<const RenderChunkShared*>(Field<std::shared_ptr<void>>(&chunk, InstancedShared).get());
}

// ---- Matrices ----
// Matrix: one glm::mat4x4 (column-major floats).
struct Matrix {
    float m[16];
};
// MatrixStack::stack (a std::deque<Matrix>) and _isDirty
inline std::deque<Matrix>& MatricesOf(MatrixStack& stack) { return Field<std::deque<Matrix>>(&stack, StackMatrices); }
inline void MarkDirty(MatrixStack& stack) { Field<bool>(&stack, StackDirty) = true; }
// The top of a stack (MatrixStack::top): its last matrix.
inline Matrix& Top(MatrixStack& stack) { return MatricesOf(stack).back(); }

// mce::Camera: its view, world and projection stacks, held by value.
inline MatrixStack& ViewStack(mce::Camera& camera) { return Field<MatrixStack>(&camera, CameraView); }
inline MatrixStack& WorldStack(mce::Camera& camera) { return Field<MatrixStack>(&camera, CameraWorld); }
inline MatrixStack& ProjectionStack(mce::Camera& camera) { return Field<MatrixStack>(&camera, CameraProjection); }
// LevelRendererPlayer::setupCamera's own copy of the view it put on the camera.
inline Matrix& ViewCopy(LevelRendererPlayer& renderer) { return Field<Matrix>(&renderer, PlayerRendererView); }

// ---- Draw contexts ----
// mce::MeshContext::camera and currentShaderColor (references), isDrawingUI, isDrawingFirstPersonObjects
inline mce::Camera& CameraOf(mce::MeshContext& mesh) { return *Field<mce::Camera*>(&mesh, MeshCamera); }
inline ShaderColor& ShaderColorOf(mce::MeshContext& mesh) { return *Field<ShaderColor*>(&mesh, MeshShaderColor); }
inline bool DrawingUI(const mce::MeshContext& mesh) { return Field<bool>(&mesh, MeshDrawingUI); }
inline bool DrawingFirstPerson(const mce::MeshContext& mesh) { return Field<bool>(&mesh, MeshDrawingFirstPerson); }
// ScreenContext's mce::MeshContext base (its second base: after UIScreenContext).
inline mce::MeshContext& MeshOf(ScreenContext& screen)
{
    return *reinterpret_cast<mce::MeshContext*>(reinterpret_cast<std::byte*>(&screen) + ScreenMesh[kVersion]);
}
// ScreenContext::tessellator (a Tessellator&), and what its begin / vertex look at.
inline Tessellator* TessellatorOf(ScreenContext& screen) { return Field<Tessellator*>(&screen, ScreenTessellator); }
inline World::Vec3& OffsetOf(Tessellator& tessellator) { return Field<World::Vec3>(&tessellator, TessellatorOffset); }
inline bool& VoidOf(Tessellator& tessellator) { return Field<bool>(&tessellator, TessellatorVoid); }
inline bool& BusyOf(Tessellator& tessellator) { return Field<bool>(&tessellator, TessellatorBusy); }
// BaseActorRenderContext::mScreenContext (a ScreenContext&)
inline ScreenContext& ScreenOf(BaseActorRenderContext& context) { return *Field<ScreenContext*>(&context, ContextScreen); }
// BaseActorRenderContext::mImpl (a std::unique_ptr<Impl>): its pointer, and Impl::mCameraPosition (the frame's camera).
inline const void* ImplOf(BaseActorRenderContext& context) { return Field<const void*>(&context, ContextImpl); }
inline const World::Vec3& CameraPositionIn(const void* impl) { return Field<World::Vec3>(impl, ImplCameraPosition); }

// ---- Values passed to hooked functions ----
// mce::PrimitiveMode::LineList. The game draws its block outline (material selection_box) this way in every version, and as
// quads only in one graphics mode (2, with a setting other than 100). Quads did not show on the author's screen (test343).
inline constexpr int kLineList = 4;
inline constexpr std::uint8_t kFirstPersonPass = 1;   // ItemContextFlags::FirstPersonPass (ItemContextFlags is a uchar)
// Brightness (a NewType<uchar>): not trivially copyable, so it is passed by address like the game's own.
struct Brightness {
    std::uint8_t value;
    Brightness() : value{} {}
    Brightness(const Brightness& other) : value(other.value) {}
    Brightness& operator=(const Brightness& other)
    {
        value = other.value;
        return *this;
    }
};
// optional_ref<T const>: one pointer, trivially copyable (passed in a register).
struct OptionalRef {
    const void* pointer;
};

}  // namespace MyClientGame::Draw
