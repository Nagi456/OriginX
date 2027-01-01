#pragma once
#include <cmath>
#include <cstdint>
#include <string_view>

namespace MyClientPresentation {
// With Optimization OFF the game runs as without OriginX (author 2026-12-09). Optimization ON uncaps the game's V-Sync ON (author 2026-12-15): with V-Sync OFF the game itself stalls
// with OBS's game capture (vanilla 26.70 too), with V-Sync ON it does not but stayed at 144 FPS, so the game keeps
// V-Sync ON and OriginX removes the cap at present time.
// Uncapped only while the game window is in front: behind another app it took the whole GPU and made that app
// heavy (author 2026-12-15). Behind, it is held to the display's rate like with Optimization OFF.
constexpr bool UncapWanted(bool optimizationOn, bool gameInFront) {
    return optimizationOn && gameInFront;
}
// The HUD's windows (MyClient.cpp makes them with these names). The OriginX menu takes the front from the game while it is
// open, but it is no other app: the game counts as in front then (author 2026-12-24: 128 FPS whenever the menu was open).
inline constexpr wchar_t OverlayClass[] = L"MyClientOverlay", CatcherClass[] = L"MyClientInputCatcher";
constexpr bool IsOwnWindow(std::wstring_view windowClass) {
    return windowClass == OverlayClass || windowClass == CatcherClass;
}

// Who gets the proxy back buffers from GetBuffer: the game (it draws into them) and OriginX. Anyone else, such as
// OBS's game capture that asks every frame, gets the real back buffer; a proxy stalled the game (author 2026-12-15).
constexpr bool HandOutProxy(bool fromGame, bool fromOriginX) {
    return fromGame || fromOriginX;
}

// When the game draws into OriginX's proxies it no longer waits for the real back buffers, so its V-Sync OFF ran
// far above the display's rate even with Optimization OFF (26.70, 2026-12-14: 333 FPS where the game alone
// keeps 144). Without tearing such a present is held to the refresh rate, as the game is without OriginX.
// test255: the chain no longer gets ALLOW_TEARING (see below), so "uncapped" (Optimization ON, game in
// front) presents with sync interval 0 without the tearing flag; Windows shows the newest frame at each refresh.
constexpr uint32_t ProxiedSyncInterval(uint32_t syncInterval, uint32_t tearingFlag, bool uncapped = false) {
    if (tearingFlag != 0 || uncapped) return 0u;   // tearing needs sync interval 0, also when the game asked for V-Sync
    return syncInterval == 0 ? 1u : syncInterval;
}

// Without proxies the game keeps its own interval unless OriginX added tearing.
constexpr uint32_t NativeSyncInterval(uint32_t syncInterval, uint32_t tearingFlag, bool uncapped = false) {
    return (tearingFlag != 0 || uncapped) ? 0u : syncInterval;
}

// test348: how a picture is handed to Windows while OBS or Discord is hooked into the game's Present. With V-Sync off the game
// asks for sync interval 0 with DXGI_PRESENT_RESTART (every log since 2026-12-16), and that went on to Windows as it was.
// Vanilla Minecraft stalls with OBS in the same way with V-Sync off and is smooth with it on (author 2026-12-15), so the
// pictures are handed over as with V-Sync on: interval 1, without RESTART. It should cost no FPS: ScreenGate sends fewer
// pictures than the screen takes and leaves the game's other frames out; CapturePresent.h watches that. Without the gate (gated false) the interval stays,
// or the game would be held to the screen's rate.
struct Handover { uint32_t sync, flags; };
inline constexpr uint32_t PresentRestart = 0x4;
// Some PCs' games ask for interval 0 with this as well (first seen 2027-01-01, RTX 5060 Ti, 26.71, V-Sync off). Windows refuses it
// with any other interval, and OriginX often makes it 1: every picture was refused and the screen stayed black. Always taken
// off, also because nothing may tear (author).
inline constexpr uint32_t PresentAllowTearing = 0x200;
constexpr Handover ToScreen(uint32_t syncInterval, uint32_t flags, bool captured, bool gated) {
    flags &= ~PresentAllowTearing;
    if (!captured) return {syncInterval, flags};
    return {gated && syncInterval == 0 ? 1u : syncInterval, flags & ~PresentRestart};
}

// OriginX does not add ALLOW_TEARING to the game's swap chain. With it the window skipped Windows' compositor,
// and with OBS capturing, Minecraft and every other app stalled about 0.5 s every few seconds; Oderso makes the
// chain without it (OBS log: Flags 0x42) and does not stall (author 2026-12-15, test254 log; again in test275). A
// chain the game itself makes with the flag keeps it.

// test342: the author's 144 Hz screen takes 138 pictures a second (logs), which fits the NVIDIA driver's limit for variable
// refresh, rate - rate^2/3600 (138.2). 4% under that its queue stays empty. Every run of 0.5 s stops whose start could be
// read (test272-338 logs) began while the queue was full or at that limit, none in 3080 s below it.
constexpr double UnderScreenHz(double displayHz) { return (displayHz - displayHz * displayHz / 3600.0) * 0.96; }

// Behind another app Windows does not hold a hidden window's presents to V-Sync, so the game ran at 400-600 FPS
// there and showed it for a moment after switching back (author 2026-12-15). Behind, OriginX waits so the game
// keeps a little under the display's rate (60 Hz when unknown); in front nothing is held.
constexpr double BackgroundWaitMs(bool gameInFront, double sinceLastMs, unsigned displayHz) {
    if (gameInFront) return 0;
    const double interval = 1000.0 / UnderScreenHz(displayHz ? displayHz : 60u);
    return sinceLastMs < interval ? interval - sinceLastMs : 0;
}

// In front with Optimization off Windows holds the game to the screen's rate, but not for some seconds after a switch of
// windows: 400-500 FPS then (author 2026-12-25: over 144 only when coming back from another program). Only when the game
// got ahead of the screen by a few pictures does OriginX hold it, at the rate the screen really takes, and looks again after
// two seconds; while Windows holds it, nothing is waited for here. Game present thread only.
class FrontHold {
public:
    // How long this frame has to wait. `wanted`: in front and Optimization off.
    double WaitMs(bool wanted, double nowMs, unsigned displayHz) {
        if (!wanted || !displayHz) { ahead_ = 0; until_ = 0; last_ = nowMs; return 0; }
        const double hz = displayHz, screen = 1000.0 / hz, since = nowMs - last_;
        if (nowMs < until_) {
            const double interval = 1000.0 / (hz - hz * hz / 3600.0);   // what the screen takes (UnderScreenHz above)
            const double wait = since < interval ? interval - since : 0;
            last_ = nowMs + wait;
            return wait;
        }
        // A little less than one picture's time per frame, so that a game right at the screen's rate never gets ahead.
        ahead_ = (ahead_ > since ? ahead_ - since : 0) + screen * 0.95;
        last_ = nowMs;
        if (ahead_ > screen * 4) { ahead_ = 0; until_ = nowMs + 2000; }
        return 0;
    }

private:
    double last_ = 0, ahead_ = 0, until_ = 0;
};
}
