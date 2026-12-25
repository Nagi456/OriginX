#pragma once
// Optimization > "Skip entities behind walls": is an actor hidden from the camera by blocks?
// No game types: the caller passes `opaque(x, y, z)`, true only for a block that fills its whole cell and cannot be
// seen through (BlockType::mIsOpaqueFullBlock). Anything uncertain answers "not hidden", so the actor is drawn.
#include <cmath>
#include <cstdint>
#include <limits>

namespace WallCulling {

inline constexpr int MaxCells = 192;            // a longer ray is never "hidden" (far actors cost nothing to keep)
inline constexpr uint32_t RecheckFrames = 4;    // each actor's answer is reused for this many frames

// Walks the block cells between `from` and `to` (Amanatides & Woo). The cells holding the two ends are not tested:
// the camera may sit inside a block (third person against a wall) and the target's own cell is not a wall.
// A ray that passes exactly through the edge shared by two diagonal neighbours is blocked only when both are opaque.
template <class Opaque>
bool RayBlocked(const float from[3], const float to[3], Opaque&& opaque)
{
    int cell[3], end[3], step[3];
    float tMax[3], tDelta[3];
    const float inf = std::numeric_limits<float>::infinity();
    for (int i = 0; i < 3; ++i) {
        cell[i] = static_cast<int>(std::floor(from[i]));
        end[i] = static_cast<int>(std::floor(to[i]));
        const float d = to[i] - from[i];
        if (d > 0) {
            step[i] = 1;
            tDelta[i] = 1.0f / d;
            tMax[i] = (static_cast<float>(cell[i]) + 1.0f - from[i]) / d;
        } else if (d < 0) {
            step[i] = -1;
            tDelta[i] = -1.0f / d;
            tMax[i] = (from[i] - static_cast<float>(cell[i])) / -d;
        } else {
            step[i] = 0;
            tDelta[i] = inf;
            tMax[i] = inf;
        }
    }
    // Cells the ray crosses (one per boundary): too many means a far actor, which is always drawn.
    int cells = 0;
    for (int i = 0; i < 3; ++i) cells += end[i] > cell[i] ? end[i] - cell[i] : cell[i] - end[i];
    if (cells > MaxCells) return false;
    for (int visited = 0; visited <= MaxCells; ++visited) {
        if (cell[0] == end[0] && cell[1] == end[1] && cell[2] == end[2]) return false;
        const float t = std::fmin(tMax[0], std::fmin(tMax[1], tMax[2]));
        if (t > 1.0f) return false;   // rounding: past the target without meeting its cell
        bool moves[3];
        int moving = 0;
        for (int i = 0; i < 3; ++i) moving += (moves[i] = tMax[i] == t) ? 1 : 0;
        if (moving > 1) {
            // Through an edge or a corner: blocked only when every side cell the ray grazes is opaque.
            bool allSides = true;
            for (int i = 0; i < 3 && allSides; ++i) {
                if (!moves[i]) continue;
                int side[3] = {cell[0], cell[1], cell[2]};
                side[i] += step[i];
                if (side[0] == end[0] && side[1] == end[1] && side[2] == end[2]) { allSides = false; break; }
                allSides = opaque(side[0], side[1], side[2]);
            }
            if (allSides) return true;
        }
        for (int i = 0; i < 3; ++i) {
            if (!moves[i]) continue;
            cell[i] += step[i];
            tMax[i] += tDelta[i];
        }
        if (cell[0] == end[0] && cell[1] == end[1] && cell[2] == end[2]) return false;
        if (opaque(cell[0], cell[1], cell[2])) return true;
    }
    return false;
}

// Hidden only when the rays to the box's bottom, middle and top (at its x/z centre) are all blocked.
template <class Opaque>
bool Hidden(const float camera[3], const float boxMin[3], const float boxMax[3], Opaque&& opaque)
{
    const float x = (boxMin[0] + boxMax[0]) * 0.5f, z = (boxMin[2] + boxMax[2]) * 0.5f;
    const float ys[3] = {boxMin[1] + 0.1f, (boxMin[1] + boxMax[1]) * 0.5f, boxMax[1] - 0.1f};
    for (const float y : ys) {
        const float point[3] = {x, y, z};
        if (!RayBlocked(camera, point, opaque)) return false;
    }
    return true;
}

// The last answer per actor, keyed by its address. A slot holds one actor; another actor in the same slot replaces it.
struct Cache {
    static constexpr int Slots = 512;
    struct Entry { const void* actor = nullptr; uint32_t frame = 0; bool hidden = false; };
    Entry entries[Slots];

    static int SlotOf(const void* actor)
    {
        const auto key = reinterpret_cast<std::uintptr_t>(actor);
        return static_cast<int>(((key >> 4) ^ (key >> 13)) % Slots);
    }
    bool Lookup(const void* actor, uint32_t frame, bool& hidden) const
    {
        const Entry& e = entries[SlotOf(actor)];
        if (!actor || e.actor != actor || frame - e.frame >= RecheckFrames) return false;
        hidden = e.hidden;
        return true;
    }
    void Store(const void* actor, uint32_t frame, bool hidden)
    {
        if (!actor) return;
        entries[SlotOf(actor)] = Entry{actor, frame, hidden};
    }
};

}  // namespace WallCulling
