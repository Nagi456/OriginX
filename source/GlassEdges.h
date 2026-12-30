#pragma once
// Connected Glass (author, 2026-12-26: glass without the lines between the blocks, only the outline stays, like Java's
// connected textures). The game asks for one picture for each face of a block; for glass OriginX answers with the same
// picture, the player's own, cut short by one of its 16 pixels on every side where the same glass goes on.
// Pure (tests/glass_edges.cpp); the hook is in client/GlassFaces.cpp.
#include <cstdint>
#include <string_view>

namespace GlassEdges {
enum Side : unsigned { Left, Right, Top, Bottom };   // of the picture: u0, u1, v0, v1
struct Step { int x, y, z; };
// The block beside each side of a face (0 down, 1 up, 2 north, 3 south, 4 west, 5 east), from the game's own corners.
inline constexpr Step kSides[6][4] = {
    {{-1, 0, 0}, {1, 0, 0}, {0, 0, 1}, {0, 0, -1}},
    {{-1, 0, 0}, {1, 0, 0}, {0, 0, -1}, {0, 0, 1}},
    {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}},
    {{-1, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, -1, 0}},
    {{0, 0, -1}, {0, 0, 1}, {0, 1, 0}, {0, -1, 0}},
    {{0, 0, 1}, {0, 0, -1}, {0, 1, 0}, {0, -1, 0}},
};

struct Rect { float u0, v0, u1, v1; };
// joined: bit n = side n goes on.
inline constexpr Rect Cut(Rect r, unsigned joined)
{
    const float u = (r.u1 - r.u0) / 16, v = (r.v1 - r.v0) / 16;
    if (joined & 1u << Left) r.u0 += u;
    if (joined & 1u << Right) r.u1 -= u;
    if (joined & 1u << Top) r.v0 += v;
    if (joined & 1u << Bottom) r.v1 -= v;
    return r;
}

// The game's full glass blocks, by their names. Panes are drawn by another part of the game.
inline constexpr bool IsGlass(std::string_view name)
{
    constexpr std::string_view game = "minecraft:";
    if (name.substr(0, game.size()) != game) return false;
    name.remove_prefix(game.size());
    if (name.substr(0, 5) == "hard_") name.remove_prefix(5);
    constexpr std::string_view stained = "_stained_glass";
    return name == "glass" || name == "tinted_glass" ||
           (name.size() > stained.size() && name.substr(name.size() - stained.size()) == stained);
}

// Whether the glass is joined now. fresh: the HUD spoke a moment ago. True = it changed (the chunks are made again).
class Switch {
    bool on_ = false;
    std::uint64_t heard_ = 0;
public:
    static constexpr std::uint64_t KeepMs = 5000;   // a HUD that is gone for longer takes its glass with it
    bool On() const { return on_; }
    bool Next(bool fresh, bool on, std::uint64_t now)
    {
        if (fresh) heard_ = now;
        else if (now - heard_ <= KeepMs) return false;
        const bool want = fresh && on;
        if (want == on_) return false;
        on_ = want;
        return true;
    }
};
} // namespace GlassEdges
