// The G menu put away behind another app, and the click that brings it back (MenuPark.h).
#include "../MenuPark.h"
#include <cassert>
#include <cstdio>

int main()
{
    using namespace MenuPark;
    const unsigned leftDown = 0x0201, leftUp = 0x0202, rightDown = 0x0204, rightUp = 0x0205, move = 0x0200;

    // Behind another app with the menu put away, the overlay takes the click (it no longer falls to the game, which
    // hid the cursor over the menu); with only the HUD showing, the click still goes to the game.
    assert(!OverlayClickThrough(true, true, true, false, false));
    assert(OverlayClickThrough(true, false, false, false, false));
    // In front: as before.
    assert(!OverlayClickThrough(false, true, false, false, false));
    assert(OverlayClickThrough(false, false, false, false, false));
    assert(!OverlayClickThrough(false, false, false, true, false));
    assert(!OverlayClickThrough(false, false, false, false, true));

    // The press on a put-away menu only brings it back: it and its release do nothing on the menu.
    bool pending = false;
    assert(TakeWakeClick(leftDown, true, pending) && pending);
    assert(!TakeWakeClick(move, false, pending) && pending);
    assert(TakeWakeClick(leftUp, false, pending) && !pending);
    assert(!TakeWakeClick(leftDown, false, pending) && !pending);   // the next press works on the menu
    assert(!TakeWakeClick(leftUp, false, pending));
    assert(TakeWakeClick(rightDown, true, pending) && pending);
    assert(TakeWakeClick(rightUp, false, pending) && !pending);
    // Not put away: nothing is taken.
    assert(!TakeWakeClick(rightUp, false, pending));
    assert(!TakeWakeClick(move, true, pending) && !pending);

    std::puts("menu_park ok");
}
