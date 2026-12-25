#pragma once
// The G menu put away behind another app (menuParked) and the click that brings it back.
// 2026-12-09 author report: a click on the game to come back went to the game, which hid the cursor; over the menu
// the cursor stayed gone until a second click. While the menu is put away the overlay (and the invisible catcher
// around it) take that click instead, and it only brings the menu back.

namespace MenuPark {
constexpr unsigned kLeftDown = 0x0201, kLeftUp = 0x0202, kRightDown = 0x0204, kRightUp = 0x0205;
constexpr unsigned kMiddleDown = 0x0207, kMiddleUp = 0x0208, kXDown = 0x020B, kXUp = 0x020C;

constexpr bool IsPress(unsigned msg) { return msg == kLeftDown || msg == kRightDown || msg == kMiddleDown || msg == kXDown; }
constexpr bool IsRelease(unsigned msg) { return msg == kLeftUp || msg == kRightUp || msg == kMiddleUp || msg == kXUp; }

// Whether the overlay lets the mouse through to the game. Lowered behind another app it does, except while the menu
// is put away there (the click comes back to the menu, not to the game).
constexpr bool OverlayClickThrough(bool lowered, bool menuOpen, bool parked, bool replayBar, bool worldMap)
{
    if (lowered) return !(menuOpen && parked);
    return !menuOpen && !replayBar && !worldMap;
}

// True when the message is the press that brings the put-away menu back, or that press's release: the caller
// brings the menu back on the press and does nothing else with either.
inline bool TakeWakeClick(unsigned msg, bool parked, bool& pendingRelease)
{
    if (parked && IsPress(msg)) { pendingRelease = true; return true; }
    if (pendingRelease && IsRelease(msg)) { pendingRelease = false; return true; }
    return false;
}
}
