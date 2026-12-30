#pragma once
// Schematic in the game (test337; design 2026-11-17): the blocks of a .mcstructure, half see-through, where the HUD says.
// It only draws: nothing is placed and nothing is sent. Every supported game (2026-12-25).
//   Poll    once a frame, on the thread that reads the HUD's commands (the channel, and the hooks the first time it is on)
//   Frame   render thread, before the world is drawn: a little of the building work
#include <cstdint>
#include <map>
#include <string>

class BaseActorRenderContext;
class Block;
class ItemInHandRenderer;
class ItemRenderCall;
class ScreenContext;
namespace dragon {
struct RenderMetadata;
}

namespace MyClientSchematicView {
// The game's ItemInHandRenderer::renderObject itself, past MyClient's Left Hand hook.
using DrawObject = void (*)(ItemInHandRenderer& items, BaseActorRenderContext& context, const ItemRenderCall& call,
                            const dragon::RenderMetadata& metadata);
void Install(DrawObject draw, bool (*sceneHook)());
void Poll(unsigned long long now);
void Frame(ScreenContext& screen);
bool Wanted();            // the module is on: the player's things are to be counted (any thread)
void Carries(std::map<std::string, std::uint32_t> items);   // what the player carries, by item name (any thread)
void LeftWorld();
std::string StatesText(const Block& block);   // "growth=4,facing=north", for Block Details; empty when they cannot be read         // the world is going away: nothing of it is used any more
void TexturesChanged();   // the block pictures were laid out anew: the meshes point into the old ones
}
