// See WorldLines.h.
#include "WorldLines.h"

#include "Compositor.h"
#include "GameSymbols.h"
#include "game/DrawView.h"
#include "game/RenderFields.h"
#include "game/WorldTypes.h"

#include <windows.h>

#include <cstring>
#include <type_traits>

namespace MyClientWorldLines {
namespace {
namespace GameDraw = MyClientGame::Draw;

using BeginFn = void (*)(Tessellator*, std::uintptr_t context, int mode, int reserve, bool faces);
using VertexFn = void (*)(Tessellator*, float, float, float);
using RenderFn = void (*)(ScreenContext&, Tessellator*, const void* material, void* textures);
struct Functions {
    BeginFn begin;
    VertexFn vertex;
    RenderFn render;   // MeshHelpers::renderMeshImmediately: ends the mesh, draws it, resets the tessellator
};
const Functions& Game()
{
    static const Functions found{MyClientGame::ResolveFunction<BeginFn>("?begin@Tessellator@@QEAAXUDebugContextCallback@1@W4PrimitiveMode@mce@@H_N@Z"),
                                 MyClientGame::ResolveFunction<VertexFn>("?vertex@Tessellator@@QEAAXMMM@Z"),
                                 MyClientGame::ResolveFunction<RenderFn>("MyClient::OutlineDraw(MeshHelpers::renderMeshImmediately)")};
    return found;
}
const LevelRendererPlayer* camera = nullptr;   // of this frame; the thread that draws it

DWORD faultCode = 0;
int NoteFault(DWORD code) { faultCode = code; return EXCEPTION_EXECUTE_HANDLER; }
__declspec(noinline) bool Guarded(void (*fn)(void*), void* arg)
{
    void (*volatile call)(void*) = fn;
    __try {
        call(arg);
        return true;
    } __except (NoteFault(GetExceptionCode())) {
        return false;
    }
}
template <class Fn>
bool Try(Fn&& fn)
{
    return Guarded([](void* p) { (*static_cast<std::remove_reference_t<Fn>*>(p))(); }, &fn);
}
// a * b, column-major
void Multiply(const float a[16], const float b[16], float out[16])
{
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            out[c * 4 + r] = a[r] * b[c * 4] + a[4 + r] * b[c * 4 + 1] + a[8 + r] * b[c * 4 + 2] + a[12 + r] * b[c * 4 + 3];
}
}  // namespace

void BeginFrame() { camera = nullptr; }
void Camera(const LevelRendererPlayer& renderer) { camera = &renderer; }

Ready Open(ScreenContext& screen, Scene& scene)
{
    if (!camera) return Ready::NotNow;
    const Functions& game = Game();
    if (!game.begin || !game.vertex || !game.render) return Ready::Never;
    mce::MeshContext& mesh = GameDraw::MeshOf(screen);
    if (GameDraw::DrawingUI(mesh) || GameDraw::DrawingFirstPerson(mesh)) return Ready::NotNow;
    mce::Camera& cam = GameDraw::CameraOf(mesh);
    if (GameDraw::MatricesOf(GameDraw::ViewStack(cam)).empty() || GameDraw::MatricesOf(GameDraw::WorldStack(cam)).empty() ||
        GameDraw::MatricesOf(GameDraw::ProjectionStack(cam)).empty())
        return Ready::NotNow;
    Tessellator* tessellator = GameDraw::TessellatorOf(screen);
    if (!tessellator || GameDraw::BusyOf(*tessellator) || GameDraw::VoidOf(*tessellator)) return Ready::NotNow;
    scene.screen = &screen;
    scene.mesh = &mesh;
    scene.tessellator = tessellator;
    Multiply(GameDraw::Top(GameDraw::ViewStack(cam)).m, GameDraw::Top(GameDraw::WorldStack(cam)).m, scene.view);
    std::memcpy(scene.projection, GameDraw::Top(GameDraw::ProjectionStack(cam)).m, sizeof scene.projection);
    scene.height = MyClientCompositor::ScreenHeight();
    const MyClientGame::World::Vec3 origin = GameDraw::CameraTarget(*camera);
    scene.origin[0] = origin.x;
    scene.origin[1] = origin.y;
    scene.origin[2] = origin.z;
    return scene.Pen(1).Usable() ? Ready::Yes : Ready::NotNow;
}

std::uint32_t Draw(const Scene& scene, const Batch* batches, std::size_t count)
{
    const Functions& game = Game();
    ShaderColor& shader = GameDraw::ShaderColorOf(*scene.mesh);
    auto& color = MyClientGame::RenderFields::Color(shader);
    const auto colorWas = color;
    auto& offset = GameDraw::OffsetOf(*scene.tessellator);
    const MyClientGame::World::Vec3 offsetWas = offset;
    const void* material = GameDraw::OutlineMaterial(*camera);
    const bool ok = Try([&] {
        for (std::size_t n = 0; n < count; ++n) {
            const Batch& batch = batches[n];
            bool any = false;
            for (const Lines* part : batch.parts) any = any || (part && !part->empty());
            if (!any) continue;
            color = {((batch.rgb >> 16) & 255) / 255.f, ((batch.rgb >> 8) & 255) / 255.f, (batch.rgb & 255) / 255.f, 1.f};
            MyClientGame::RenderFields::MarkDirty(shader);
            offset = {0, 0, 0};
            game.begin(scene.tessellator, 0, GameDraw::kLineList, 0, false);
            for (const Lines* part : batch.parts) {
                if (!part) continue;
                for (const MyClientHitboxLook::Line& line : *part)
                    for (const auto& v : line.v) game.vertex(scene.tessellator, v[0], v[1], v[2]);
            }
            alignas(16) std::byte textures[64]{};   // the empty choice of its texture variant, as the game's outline passes
            game.render(*scene.screen, scene.tessellator, material, textures);
        }
    });
    offset = offsetWas;
    color = colorWas;
    MyClientGame::RenderFields::MarkDirty(shader);
    if (ok) return 0;
    GameDraw::BusyOf(*scene.tessellator) = false;
    return faultCode ? faultCode : 1;
}
}  // namespace MyClientWorldLines
