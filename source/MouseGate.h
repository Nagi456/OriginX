#pragma once
// Which game mouse events (MouseDevice::feed) pass while the HUD menu or the world map is open (2026-12-01: clicks
// on the world map reached the game on 26.45 / 26.62). Movement and the wheel are kept from the game while open.
// A button press made while open is kept, and so is its release, even after closing: the game never saw the press.
// A button pressed before opening still gets its release, so nothing stays held. Tested by tests/mouse_gate.cpp.
// While the Zoom key is held the wheel sets the zoom (the HUD reads it), so the game does not get it either: its hotbar
// scrolled along (author 2026-12-26). The HUD's own wheel hook cannot stop that, the game reads the mouse past Windows' messages.
#include <cstdint>

namespace MyClientMouse {

struct ButtonGate {
    static constexpr int kMove = 0, kWheel = 4, kMoveRelative = 7, kButtons = 16;
    bool kept[kButtons] = {};

    bool Pass(int action, int data, bool open, bool zooming = false)
    {
        if (action == kWheel && zooming) return false;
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

// Is the view zoomed now? `seenAt`: when it was last drawn zoomed (every frame), 0 = never. Times are GetTickCount64's.
inline bool Zooming(uint64_t now, uint64_t seenAt) { return seenAt && (now <= seenAt || now - seenAt <= 150); }

} // namespace MyClientMouse
