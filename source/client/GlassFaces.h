#pragma once
// Connected Glass in the game (author, 2026-12-26). The game asks for the picture of each face of a block while it builds a
// chunk (BlockTessellator::_getTexture); for glass the answer is cut where the same glass goes on (../GlassEdges.h).
// Glass panes are drawn by another part of the game and stay as they are.
#include <cstdint>

namespace MyClientGlass {
void Install();
bool Ready();                                                // the game's function was found and is ours to answer for
void Request(bool on, bool fresh, std::uint64_t now);        // from the HUD's channel, once a frame
bool TakeRebuild();                                          // it was switched: every chunk has to be built again
void KeepRebuild();                                          // ...and could not be yet
}
