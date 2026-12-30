// Connected Glass (GlassEdges.h): which side of a face's picture touches which neighbour, and how a joined side is cut.
#include "../GlassEdges.h"
#include <cassert>
#include <cmath>
#include <cstdio>

using namespace GlassEdges;

int main()
{
    // The corners the game's own face code makes (run on its own from the 26.51.1 game, 2026-12-26): u0/u1/v0/v1 against
    // the block's corner. A side's neighbour lies where that side's two corners are.
    struct Corner { int x, y, z; bool u1, v1; };
    const Corner corners[6][4] = {
        {{0, 0, 1, 0, 0}, {0, 0, 0, 0, 1}, {1, 0, 0, 1, 1}, {1, 0, 1, 1, 0}},
        {{1, 1, 1, 1, 1}, {1, 1, 0, 1, 0}, {0, 1, 0, 0, 0}, {0, 1, 1, 0, 1}},
        {{0, 1, 0, 1, 0}, {1, 1, 0, 0, 0}, {1, 0, 0, 0, 1}, {0, 0, 0, 1, 1}},
        {{0, 1, 1, 0, 0}, {0, 0, 1, 0, 1}, {1, 0, 1, 1, 1}, {1, 1, 1, 1, 0}},
        {{0, 1, 1, 1, 0}, {0, 1, 0, 0, 0}, {0, 0, 0, 0, 1}, {0, 0, 1, 1, 1}},
        {{1, 0, 1, 0, 1}, {1, 0, 0, 1, 1}, {1, 1, 0, 1, 0}, {1, 1, 1, 0, 0}},
    };
    for (int face = 0; face < 6; face++)
        for (int side = 0; side < 4; side++) {
            const Step& s = kSides[face][side];
            assert(std::abs(s.x) + std::abs(s.y) + std::abs(s.z) == 1);
            int on = 0;
            for (const Corner& c : corners[face]) {
                const bool mine = side == Left ? !c.u1 : side == Right ? c.u1 : side == Top ? !c.v1 : c.v1;
                if (!mine) continue;
                on++;
                assert(s.x ? c.x == (s.x > 0) : s.y ? c.y == (s.y > 0) : c.z == (s.z > 0));
            }
            assert(on == 2);
        }

    // A joined side loses one of the picture's 16 pixels; the others stay where they are.
    const auto near = [](float a, float b) { return std::fabs(a - b) < 1e-6f; };
    const Rect whole{0.25f, 0.5f, 0.5f, 0.75f};
    const Rect none = Cut(whole, 0);
    assert(none.u0 == whole.u0 && none.v0 == whole.v0 && none.u1 == whole.u1 && none.v1 == whole.v1);
    const Rect left = Cut(whole, 1u << Left);
    assert(near(left.u0, 0.265625f) && left.v0 == whole.v0 && left.u1 == whole.u1 && left.v1 == whole.v1);
    const Rect all = Cut(whole, 15);
    assert(near(all.u0, 0.265625f) && near(all.u1, 0.484375f) && near(all.v0, 0.515625f) && near(all.v1, 0.734375f));

    for (const char* name : {"minecraft:glass", "minecraft:tinted_glass", "minecraft:red_stained_glass", "minecraft:light_blue_stained_glass", "minecraft:hard_glass"}) assert(IsGlass(name));
    for (const char* name : {"minecraft:glass_pane", "minecraft:red_stained_glass_pane", "minecraft:glowstone", "minecraft:air", "", "minecraft:sea_glass_block", "addon:my_glass"}) assert(!IsGlass(name));

    // The switch: a change has every chunk made again, so a HUD that is late for a moment changes nothing.
    Switch glass;
    assert(!glass.Next(true, false, 1000) && !glass.On());
    assert(glass.Next(true, true, 1100) && glass.On());
    assert(!glass.Next(true, true, 1200));
    assert(!glass.Next(false, false, 1300) && glass.On());
    assert(!glass.Next(false, false, 1200 + Switch::KeepMs) && glass.On());
    assert(glass.Next(false, false, 1201 + Switch::KeepMs) && !glass.On());
    assert(!glass.Next(false, false, 60000));
    assert(glass.Next(true, true, 60001) && glass.Next(true, false, 60002) && !glass.On());
    std::puts("glass edges ok");
}
