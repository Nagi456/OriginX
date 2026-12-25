// When the HUD draws its whole menu again while a toast bar moves (RepaintPolicy.h).
#include "../RepaintPolicy.h"
#include <cassert>
#include <cstdio>

int main()
{
    using namespace RepaintPolicy;
    const unsigned mouseMove = 0x0200, leftDown = 0x0201, wheel = 0x020A, keyDown = 0x0100, input = 0x00FF, paint = 0x000F;
    const uintptr_t leftButton = 0x0001, shift = 0x0004;

    // A bare mouse move changes nothing on the Modules page: the toast bar is drawn alone.
    assert(!WantsFullFrame(mouseMove, 0));
    assert(!WantsFullFrame(mouseMove, shift));
    // A drag (a button held) moves something: the whole menu.
    assert(WantsFullFrame(mouseMove, leftButton));
    // Clicks, the wheel, keys and raw keys can change the menu.
    assert(WantsFullFrame(leftDown, leftButton));
    assert(WantsFullFrame(wheel, 0));
    assert(WantsFullFrame(keyDown, 0));
    assert(WantsFullFrame(input, 0));
    // Other messages do not.
    assert(!WantsFullFrame(paint, 0));

    // The menu's own 50 ms frame waits while a toast bar moves (2026-12-09: on Modules it made the bar stutter).
    assert(TimedMenuFrameWaits(true, true));
    assert(!TimedMenuFrameWaits(true, false));
    assert(!TimedMenuFrameWaits(false, true));

    std::puts("repaint policy tests passed");
    return 0;
}
