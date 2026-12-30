#pragma once
// Lines drawn inside the game's world (Hitbox: HitboxWorld.cpp, Chunk Border: ChunkWorld.cpp): with the game's own outline
// material, right after the world, so that the game's depth buffer hides what is behind a body or a block.
//   BeginFrame, Camera   before a frame, and from the hook on setupCamera of that frame
//   Open, Draw           from the hook on renderLevel
#include "../HitboxLook.h"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <vector>

class LevelRendererPlayer;
class ScreenContext;
class Tessellator;
namespace mce {
class MeshContext;
}

namespace MyClientWorldLines {
using Lines = std::vector<MyClientHitboxLook::Line>;
struct Scene {
    ScreenContext* screen = nullptr;
    mce::MeshContext* mesh = nullptr;
    Tessellator* tessellator = nullptr;
    float view[16]{}, projection[16]{};
    unsigned height = 0;    // of the screen, 0 when unknown
    double origin[3]{};     // what the frame's lines are relative to
    MyClientHitboxLook::Pen Pen(int width) const { return {view, projection, float(height ? height : 1080), width}; }
};
struct Batch {
    std::uint32_t rgb = 0;
    const Lines* parts[4]{};   // nullptr: none
};

void BeginFrame();
void Camera(const LevelRendererPlayer& renderer);
enum class Ready { Yes, NotNow, Never };   // Never: this game version's drawing functions are not known
Ready Open(ScreenContext& screen, Scene& scene);
// The fault's code when the game's functions failed (the caller should not draw again), 0 when all went well.
std::uint32_t Draw(const Scene& scene, const Batch* batches, std::size_t count);
}  // namespace MyClientWorldLines
