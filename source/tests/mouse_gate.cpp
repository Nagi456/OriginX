// g++ -std=c++17 -Wall -Wextra -Werror -I. tests/mouse_gate.cpp -o /tmp/mg && /tmp/mg
#include "MouseGate.h"
#include <cassert>
#include <iostream>

int main()
{
    using MyClientMouse::ButtonGate;
    ButtonGate g;
    // Closed: everything passes.
    assert(g.Pass(1, 1, false) && g.Pass(1, 0, false));
    // Open: a press and its release are both kept from the game (2026-12-01: world-map clicks reached 26.45 / 26.62).
    assert(!g.Pass(1, 1, true));
    assert(!g.Pass(1, 0, true));
    // Pressed before opening: its release still reaches the game, so nothing stays held.
    assert(g.Pass(2, 1, false));
    assert(g.Pass(2, 0, true));
    // Pressed while open, released after closing: the release is kept too (the game never saw the press).
    assert(!g.Pass(3, 1, true));
    assert(!g.Pass(3, 0, false));
    assert(g.Pass(3, 1, false) && g.Pass(3, 0, false));
    // Wheel: kept while open, passes when closed.
    assert(!g.Pass(ButtonGate::kWheel, 120, true));
    assert(g.Pass(ButtonGate::kWheel, -120, false));
    // Zoom held (author 2026-12-26: the wheel sets the zoom, so the hotbar must not scroll with it): only the wheel is kept.
    assert(!g.Pass(ButtonGate::kWheel, 120, false, true) && !g.Pass(ButtonGate::kWheel, -120, false, true));
    assert(g.Pass(0, 0, false, true) && g.Pass(ButtonGate::kMoveRelative, 0, false, true));
    assert(g.Pass(1, 1, false, true) && g.Pass(1, 0, false, true));
    // It counts as held while the zoomed view was drawn a moment ago; never drawn, or the world left: the wheel is free again.
    assert(MyClientMouse::Zooming(5000, 5000) && MyClientMouse::Zooming(5100, 5000) && MyClientMouse::Zooming(5000, 5010));
    assert(!MyClientMouse::Zooming(5200, 5000) && !MyClientMouse::Zooming(5000, 0) && !MyClientMouse::Zooming(50, 0));
    // Movement (absolute and relative) is kept while open, so the camera stays still.
    assert(!g.Pass(0, 0, true) && !g.Pass(ButtonGate::kMoveRelative, 0, true));
    assert(g.Pass(0, 0, false) && g.Pass(ButtonGate::kMoveRelative, 0, false));
    // Unknown ids are safe.
    assert(!g.Pass(40, 1, true) && g.Pass(40, 0, false));
    std::cout << "mouse_gate: ok\n";
}
