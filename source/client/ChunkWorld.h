#pragma once
// Chunk Border drawn inside the game's world (author, 2026-12-25; its look is ../ChunkLook.h, the drawing WorldLines.h).
//   Tick   each world tick: where the player is, and the ground of the slime chunks near them
//   Draw   from the hook on renderLevel, after the world
#include <cstdint>

class BlockSource;
class Level;
class ScreenContext;

namespace MyClientChunkWorld {
// look: Shared.chunkLook, not 0. region: the player's; feet: where they stand.
void Tick(std::uint32_t look, const Level& level, const BlockSource& region, const float feet[3]);
void Clear();   // off, or not in a world
void Draw(ScreenContext& screen);
}
