#pragma once
// When the HUD draws its whole menu again while a toast bar moves. With the menu open, the bar is drawn alone
// between the menu's own frames (WM_PAINT's toast-only path); a whole frame of the Modules page costs about
// 70 ms at 1080p measured here (the home page about 8 ms), so every whole frame in between made the bar stutter
// there (2026-12-09 author report: smooth on the G home page, not on Modules).
#include <cstdint>

namespace RepaintPolicy {
constexpr unsigned kMouseMove = 0x0200, kMouseFirst = 0x0200, kMouseLast = 0x020E;   // WM_MOUSEMOVE .. WM_MOUSEHWHEEL
constexpr unsigned kKeyFirst = 0x0100, kKeyLast = 0x0109, kRawInput = 0x00FF;         // WM_KEYFIRST .. WM_KEYLAST, WM_INPUT
constexpr uintptr_t kButtons = 0x0001 | 0x0002 | 0x0010 | 0x0020 | 0x0040;           // MK_LBUTTON MK_RBUTTON MK_MBUTTON MK_XBUTTON1/2

// A window message that can change the menu: the next frame draws it whole. A bare mouse move does not (the
// menu pages have no hover drawn from the cursor; the home page's hover asks for a whole frame itself); a drag does.
constexpr bool WantsFullFrame(unsigned msg, uintptr_t wParam)
{
    if (msg == kMouseMove) return (wParam & kButtons) != 0;
    return (msg >= kMouseFirst && msg <= kMouseLast) || (msg >= kKeyFirst && msg <= kKeyLast) || msg == kRawInput;
}

// The menu's own timed frame (every 50 ms, nothing changed) waits while a toast bar moves: only the bar is drawn
// meanwhile. Input, a sliding switch and the home page's beam still draw the whole menu at once.
constexpr bool TimedMenuFrameWaits(bool timedMenuFrame, bool toastsShown)
{
    return timedMenuFrame && toastsShown;
}
}
