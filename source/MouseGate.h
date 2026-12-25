#pragma once
// Which game mouse events (MouseDevice::feed) pass while the HUD menu or the world map is open (2026-12-01: clicks
// on the world map reached the game on 26.45 / 26.62). Movement and the wheel are kept from the game while open.
// A button press made while open is kept, and so is its release, even after closing: the game never saw the press.
// A button pressed before opening still gets its release, so nothing stays held. Tested by tests/mouse_gate.cpp.
#include <cstdint>

namespace MyClientMouse {

struct ButtonGate {
    static constexpr int kMove = 0, kWheel = 4, kMoveRelative = 7, kButtons = 16;
    bool kept[kButtons] = {};

    bool Pass(int action, int data, bool open)
    {
        if (action == kMove || action == kMoveRelative || action == kWheel) return !open;
        if (action < 0 || action >= kButtons) return !open;
        if (data != 0) {   // down
            kept[action] = open;
            return !open;
        }
        if (kept[action]) { kept[action] = false; return false; }
        return true;
    }
};

} // namespace MyClientMouse
