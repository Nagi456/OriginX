// See HitboxWorld.h.
#include "HitboxWorld.h"

#include "../HitboxLook.h"
#include "Log.h"
#include "WorldLines.h"
#include "game/PlayerToolsView.h"
#include "game/WorldTypes.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <mutex>
#include <vector>

namespace MyClientHitboxWorld {
namespace {
namespace Shape = MyClientHitboxLook;
namespace GameWorld = MyClientGame::World;
namespace View = MyClientGame::ToolsView;

std::mutex bodiesMutex;
std::vector<Body> bodies;                 // of the last tick
struct Placed { Body body; Shape::Vec look; };
// The thread that draws the frame:
std::vector<Placed> placed;
Look wanted{};
std::vector<int> mirrored;                     // types whose yaw and pitch run the other way (Shape::FliesMirrored)
bool stopped = false;
std::atomic<std::uint64_t> drawnAt{0};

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
}  // namespace

void SetBodies(const Body* list, std::uint32_t count)
{
    std::lock_guard guard(bodiesMutex);
    bodies.assign(list, list + count);
}

void BeginFrame(const Look& look)
{
    placed.clear();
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

void Draw(ScreenContext& screen)
{
    if (stopped) return;
    MyClientWorldLines::Scene scene;
    const auto ready = MyClientWorldLines::Open(screen, scene);
    if (ready == MyClientWorldLines::Ready::Never) Stop("this game version's drawing functions are not known");
    if (ready != MyClientWorldLines::Ready::Yes) return;
    const Shape::Pen pen = scene.Pen(Shape::LineWidth(scene.height));
    if (placed.empty()) {
        std::lock_guard guard(bodiesMutex);
        if (bodies.empty()) drawnAt.store(GetTickCount64());   // nothing to show; bodies that cannot be placed are not "drawn"
        return;
    }

    static std::vector<Shape::Line> parts[6];   // boxes by kind, the eye lines, the look lines
    for (auto& part : parts) part.clear();
    for (const Placed& p : placed) {
        Shape::Body body;
        for (int k = 0; k < 3; ++k) { body.min[k] = p.body.min[k] - scene.origin[k]; body.max[k] = p.body.max[k] - scene.origin[k]; }
        body.eye = p.body.eye;
        body.look = p.look;
        body.hasLook = p.look.x != 0 || p.look.y != 0 || p.look.z != 0;
        if (p.body.own && Shape::EyeInside(pen, body)) continue;
        Shape::AddBody(pen, body, parts[p.body.kind & 3], Shape::LineOn(wanted.eye) ? &parts[4] : nullptr,
                       Shape::LineOn(wanted.look) ? &parts[5] : nullptr);
    }
    // Boxes of one colour go together.
    MyClientWorldLines::Batch batches[6];
    for (int k = 0; k < 4; ++k) {
        int first = 0;
        while (first < k && wanted.colors[first] != wanted.colors[k]) ++first;
        batches[first].rgb = wanted.colors[k];
        batches[first].parts[k] = &parts[k];
    }
    batches[4] = {wanted.eye & 0xFFFFFFu, {&parts[4]}};
    batches[5] = {wanted.look & 0xFFFFFFu, {&parts[5]}};
    if (const std::uint32_t fault = MyClientWorldLines::Draw(scene, batches, 6)) {
        char code[40];
        wsprintfA(code, "fault 0x%08X", fault);
        Stop(code);
        return;
    }
    drawnAt.store(GetTickCount64());
    static bool told = false;
    if (!told) {
        told = true;
        MyClientLog::Get().info("Hitbox (test345): drawn in the world as lines ({} bodies, screen height {})", placed.size(), scene.height);
    }
}

bool Drawing()
{
    const std::uint64_t at = drawnAt.load(), now = GetTickCount64();
    return at && now >= at && now - at < 500;
}
}  // namespace MyClientHitboxWorld
