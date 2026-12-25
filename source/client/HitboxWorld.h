#pragma once
// Hitbox drawn inside the game's world (test343; its look is ../HitboxLook.h): with the game's own outline material, right
// after the world, so that the game's depth buffer hides what is behind a body or a block. While this works the Compositor
// draws no boxes over the finished picture; where it does not (a function missing, a fault), it still does.
//   SetBodies              each world tick: what to show
//   BeginFrame, Place      before a frame, on the thread that draws it: where the game will draw each body
//   Camera, Draw           from the hooks on setupCamera and renderLevel of that frame
#include <cstdint>

class Actor;
class LevelRendererPlayer;
class ScreenContext;

namespace MyClientHitboxWorld {
struct Body {
    Actor* actor;
    float min[3], max[3];
    float eye;           // above min[1] (MyClientHitboxLook::EyeHeight)
    std::uint8_t kind;   // 0 player, 1 item, 2 entity, 3 mob
    int type;            // the game's ActorType, 0 when unknown
    bool own;            // the player at this PC: not drawn in first person
};
struct Look { std::uint32_t colors[4], eye, look; };   // 0xRRGGBB by kind; eye / look: Shared.hitboxEye / hitboxLook

void SetBodies(const Body* list, std::uint32_t count);
void BeginFrame(const Look& look);
void Place(Actor& actor, const float shift[3], float part);   // part: how far between the last two ticks (0..1)
void Camera(const LevelRendererPlayer& renderer);
void Draw(ScreenContext& screen);
bool Drawing();   // it drew within the last half second
}
