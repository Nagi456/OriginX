// See HitboxWorld.h.
#include "HitboxWorld.h"

#include "../HitboxLook.h"
#include "Compositor.h"
#include "GameSymbols.h"
#include "Log.h"
#include "game/DrawView.h"
#include "game/PlayerToolsView.h"
#include "game/RenderFields.h"
#include "game/WorldTypes.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <mutex>
#include <type_traits>
#include <vector>

namespace MyClientHitboxWorld {
namespace {
namespace Shape = MyClientHitboxLook;
namespace GameDraw = MyClientGame::Draw;
namespace GameWorld = MyClientGame::World;
namespace View = MyClientGame::ToolsView;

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

std::mutex bodiesMutex;
std::vector<Body> bodies;                 // of the last tick
struct Placed { Body body; Shape::Vec look; };
// The thread that draws the frame:
std::vector<Placed> placed;
Look wanted{};
const LevelRendererPlayer* camera = nullptr;   // of this frame
std::vector<int> mirrored;                     // types whose yaw and pitch run the other way (Shape::FliesMirrored)
bool stopped = false;
std::atomic<std::uint64_t> drawnAt{0};

// A fault inside the game's functions is caught and ends this way of drawing for the run.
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
void Stop(const char* why)
{
    stopped = true;
    MyClientLog::Get().warn("Hitbox (test345): not drawn in the world ({}); boxes over the picture instead", why);
}

Shape::Vec LookOf(Actor& actor, const Body& body, float part)
{
    GameWorld::Motion motion;
    if (!GameWorld::MotionOf(actor, motion)) return {0, 0, 0};
    const float pitch = Shape::TurnBetween(motion.previousRotation->x, motion.rotation->x, part);
    if (body.kind == 0 || body.kind == 3) {
        if (const auto* head = MyClientGame::Own::ComponentOf<View::HeadTurn>(actor))
            return Shape::LookDirection(pitch, Shape::TurnBetween(head->before, head->now, part));
    }
    const Shape::Vec look = Shape::LookDirection(pitch, Shape::TurnBetween(motion.previousRotation->y, motion.rotation->y, part));
    if (body.kind != 2 || !body.type) return look;
    auto known = std::find(mirrored.begin(), mirrored.end(), body.type);
    const auto flight = Shape::FliesMirrored(motion.rotation->x, motion.rotation->y,
                                             {motion.position->x - motion.previous->x, motion.position->y - motion.previous->y,
                                              motion.position->z - motion.previous->z});
    if (flight == Shape::Flight::Mirrored && known == mirrored.end()) known = mirrored.insert(mirrored.end(), body.type);
    else if (flight == Shape::Flight::Plain && known != mirrored.end()) { mirrored.erase(known); known = mirrored.end(); }
    return known != mirrored.end() ? Shape::Mirror(look) : look;
}
// a * b, column-major
void Multiply(const float a[16], const float b[16], float out[16])
{
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            out[c * 4 + r] = a[r] * b[c * 4] + a[4 + r] * b[c * 4 + 1] + a[8 + r] * b[c * 4 + 2] + a[12 + r] * b[c * 4 + 3];
}
}  // namespace

void SetBodies(const Body* list, std::uint32_t count)
{
    std::lock_guard guard(bodiesMutex);
    bodies.assign(list, list + count);
}

void BeginFrame(const Look& look)
{
    placed.clear();
    camera = nullptr;
    wanted = look;
}

void Place(Actor& actor, const float shift[3], float part)
{
    if (stopped) return;
    Body body;
    {
        std::lock_guard guard(bodiesMutex);
        const auto found = std::find_if(bodies.begin(), bodies.end(), [&](const Body& b) { return b.actor == &actor; });
        if (found == bodies.end()) return;
        body = *found;
    }
    for (int k = 0; k < 3; ++k) { body.min[k] += shift[k]; body.max[k] += shift[k]; }
    placed.push_back({body, LookOf(actor, body, std::clamp(part, 0.f, 1.f))});
}

void Camera(const LevelRendererPlayer& renderer) { camera = &renderer; }

void Draw(ScreenContext& screen)
{
    if (stopped || !camera) return;
    const Functions& game = Game();
    if (!game.begin || !game.vertex || !game.render) { Stop("this game version's drawing functions are not known"); return; }
    mce::MeshContext& mesh = GameDraw::MeshOf(screen);
    if (GameDraw::DrawingUI(mesh) || GameDraw::DrawingFirstPerson(mesh)) return;
    mce::Camera& cam = GameDraw::CameraOf(mesh);
    if (GameDraw::MatricesOf(GameDraw::ViewStack(cam)).empty() || GameDraw::MatricesOf(GameDraw::WorldStack(cam)).empty() ||
        GameDraw::MatricesOf(GameDraw::ProjectionStack(cam)).empty())
        return;
    Tessellator* tessellator = GameDraw::TessellatorOf(screen);
    if (!tessellator || GameDraw::BusyOf(*tessellator) || GameDraw::VoidOf(*tessellator)) return;

    float view[16];
    Multiply(GameDraw::Top(GameDraw::ViewStack(cam)).m, GameDraw::Top(GameDraw::WorldStack(cam)).m, view);
    const unsigned height = MyClientCompositor::ScreenHeight();
    const Shape::Pen pen(view, GameDraw::Top(GameDraw::ProjectionStack(cam)).m, float(height ? height : 1080), Shape::LineWidth(height));
    if (!pen.Usable()) return;
    if (placed.empty()) {
        std::lock_guard guard(bodiesMutex);
        if (bodies.empty()) drawnAt.store(GetTickCount64());   // nothing to show; bodies that cannot be placed are not "drawn"
        return;
    }

    const GameWorld::Vec3 origin = GameDraw::CameraTarget(*camera);
    const double from[3] = {origin.x, origin.y, origin.z};
    static std::vector<Shape::Line> parts[6];   // boxes by kind, the eye lines, the look lines
    for (auto& part : parts) part.clear();
    for (const Placed& p : placed) {
        Shape::Body body;
        for (int k = 0; k < 3; ++k) { body.min[k] = p.body.min[k] - from[k]; body.max[k] = p.body.max[k] - from[k]; }
        body.eye = p.body.eye;
        body.look = p.look;
        body.hasLook = p.look.x != 0 || p.look.y != 0 || p.look.z != 0;
        if (p.body.own && Shape::EyeInside(pen, body)) continue;
        Shape::AddBody(pen, body, parts[p.body.kind & 3], Shape::LineOn(wanted.eye) ? &parts[4] : nullptr,
                       Shape::LineOn(wanted.look) ? &parts[5] : nullptr);
    }
    const std::uint32_t colors[6] = {wanted.colors[0], wanted.colors[1], wanted.colors[2], wanted.colors[3], wanted.eye & 0xFFFFFFu, wanted.look & 0xFFFFFFu};

    ShaderColor& shader = GameDraw::ShaderColorOf(mesh);
    auto& color = MyClientGame::RenderFields::Color(shader);
    const auto colorWas = color;
    auto& offset = GameDraw::OffsetOf(*tessellator);
    const GameWorld::Vec3 offsetWas = offset;
    const void* material = GameDraw::OutlineMaterial(*camera);
    const bool ok = Try([&] {
        for (int first = 0; first < 6; ++first) {
            bool done = parts[first].empty();
            for (int k = 0; k < first; ++k) done = done || (k < 4 && first < 4 && !parts[k].empty() && colors[k] == colors[first]);
            if (done) continue;   // boxes of one colour go together
            color = {((colors[first] >> 16) & 255) / 255.f, ((colors[first] >> 8) & 255) / 255.f, (colors[first] & 255) / 255.f, 1.f};
            MyClientGame::RenderFields::MarkDirty(shader);
            offset = {0, 0, 0};
            game.begin(tessellator, 0, GameDraw::kLineList, 0, false);
            for (int k = first; k < (first < 4 ? 4 : first + 1); ++k) {
                if (colors[k] != colors[first]) continue;
                for (const Shape::Line& line : parts[k])
                    for (const auto& v : line.v) game.vertex(tessellator, v[0], v[1], v[2]);
            }
            alignas(16) std::byte textures[64]{};   // the empty choice of its texture variant, as the game's outline passes
            game.render(screen, tessellator, material, textures);
        }
    });
    offset = offsetWas;
    color = colorWas;
    MyClientGame::RenderFields::MarkDirty(shader);
    if (!ok) {
        GameDraw::BusyOf(*tessellator) = false;
        char code[40];
        wsprintfA(code, "fault 0x%08X", faultCode);
        Stop(code);
        return;
    }
    drawnAt.store(GetTickCount64());
    static bool told = false;
    if (!told) {
        told = true;
        MyClientLog::Get().info("Hitbox (test345): drawn in the world as lines ({} bodies, screen height {})", placed.size(), height);
    }
}

bool Drawing()
{
    const std::uint64_t at = drawnAt.load(), now = GetTickCount64();
    return at && now >= at && now - at < 500;
}
}  // namespace MyClientHitboxWorld
