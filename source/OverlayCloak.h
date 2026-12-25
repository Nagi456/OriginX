#pragma once
// The HUD's window lies over the whole game, see-through. While the game itself draws the HUD (HudFrameChannel.h) that window
// shows nothing, yet Windows still had it over the game's picture all the time (test346: with OBS recording, the game stopped
// for half a second whenever the taskbar's clock went to the next minute, every time something on the desktop made Windows
// arrange the screen again; a client without such a window does not stop). So it is taken off the screen then ("cloaked":
// it stays where it is and keeps its messages, but Windows does not show it). Pure rules: tests/overlay_cloak.cpp.

namespace OverlayCloak {
// inGame: the last picture went into the game's frame. usesWindow: the menu is on it for the mouse, or it has the focus.
constexpr bool Hide(bool inGame, bool usesWindow) { return inGame && !usesWindow; }
// A window that is not on the screen may get no WM_PAINT for what was asked: the picture is then drawn without it.
constexpr bool PaintAnyway(bool hidden, bool asked, unsigned paintsBefore, unsigned paintsNow)
{
    return hidden && asked && paintsBefore == paintsNow;
}
}  // namespace OverlayCloak
