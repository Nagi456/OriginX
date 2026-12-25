#pragma once
#include <cmath>
#include <cstdint>
#include <string_view>

namespace MyClientPresentation {
// Sync interval zero is the game's V-Sync OFF request. In a window Windows still holds such presents to the
// display's rate unless they ask for tearing, which OriginX adds only while Optimization is ON (2026-12-09
// author: with Optimization OFF the game must run as without OriginX). The caller validates windowed mode and the
// swap chain's ALLOW_TEARING capability; V-Sync ON and unsupported chains stay native.
// Optimization ON also uncaps the game's V-Sync ON (author 2026-12-15): with V-Sync OFF the game itself stalls
// with OBS's game capture (vanilla 26.70 too), with V-Sync ON it does not but stayed at 144 FPS, so the game keeps
// V-Sync ON and OriginX removes the cap at present time.
constexpr bool AllowNativeTearing(bool swapAllowsTearing, bool uncapWanted) {
    return swapAllowsTearing && uncapWanted;
}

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
// test255: the chain no longer gets ALLOW_TEARING (see AddTearingToChain), so "uncapped" (Optimization ON, game in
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
constexpr Handover ToScreen(uint32_t syncInterval, uint32_t flags, bool captured, bool gated) {
    if (!captured) return {syncInterval, flags};
    return {gated && syncInterval == 0 ? 1u : syncInterval, flags & ~PresentRestart};
}

// OriginX no longer adds ALLOW_TEARING to the game's swap chain. With it the window skipped Windows' compositor,
// and with OBS capturing, Minecraft and every other app stalled about 0.5 s every few seconds; Oderso makes the
// chain without it (OBS log: Flags 0x42) and does not stall (author 2026-12-15, test254 log). A chain the game
// itself makes with the flag keeps it.
// test275: added again. The stalls blamed on it came from OriginX's own present queue (test272/273), and Frame
// Generation needs it to show more frames than the display's rate. Only Frame Generation's presenter presents with
// the tearing flag; the game's own presents stay without it (no tearing outside Frame Generation).
constexpr bool AddTearingToChain() { return false; }   // test276: off again (test275: with it, OBS stalled ~0.5 s)

// test256 mailbox: without the tearing flag (above) test255 stayed at the display's rate, because the game waits on
// the swap chain's frame-latency object before each frame and Windows signals it once per refresh. With Optimization
// ON and the game in front, the game's Present now only hands its frame over and returns, and the game waits on
// OriginX's own object instead; a presenter thread shows the newest frame at each refresh (sync 1, no tearing) and
// leaves out the older ones, like NVIDIA's Fast Sync. The game runs above the display's rate, OBS sees an ordinary
// V-Sync chain (author 2026-12-15: "両立させないと意味がない"). Not with Frame Generation (its own presenter), not
// without proxies (the game draws into the real buffers), and not when the game already holds the chain's own
// latency object (OriginX's hooks came after it was taken): that game would still wait for each refresh.
// test264: not while OBS's graphics-hook64.dll is loaded. Its D3D12 capture (11on12 wrap, copy, Flush) runs inside
// Present and expects that Present on the game's thread; from the presenter thread, beside the game's own submits,
// the GPU stalled ~500 ms every few seconds (test256-263 logs, author 2026-12-16). Then the game presents itself
// with sync 0 and does not wait for each refresh, so Optimization still runs it above the display's rate.
constexpr bool UseMailbox(bool uncapWanted, bool proxies, bool frameGenOn, bool latencyOurs, bool captureHooked = false) {
    return uncapWanted && proxies && !frameGenOn && latencyOurs && !captureHooked;
}

// The mailbox's three textures: the game copies its frame into `write`, the newest unshown frame waits in `latest`,
// the presenter shows `read`. Indices only; the caller holds the lock. Each side swaps only with `latest`, so the
// game never writes the texture being shown, and a frame the presenter has not taken yet is replaced by a newer one.
struct MailboxSlots {
    uint8_t write = 0, latest = 1, read = 2;
    bool fresh = false;   // `latest` holds a frame not shown yet
    // The game's frame in `write` becomes the newest. True when it replaced one that was never shown.
    bool Publish() {
        const bool replaced = fresh;
        const uint8_t t = write; write = latest; latest = t;
        fresh = true;
        return replaced;
    }
    // The presenter takes the newest frame into `read`. False when there is none newer than the one it showed.
    bool Take() {
        if (!fresh) return false;
        const uint8_t t = read; read = latest; latest = t;
        fresh = false;
        return true;
    }
};

// The game's Present (mailbox) waits until the GPU finished the frame before this one: one frame ahead at most, like
// the frame latency Windows keeps for a waiting game. `submitted` is the fence value just signalled.
constexpr uint64_t MailboxWaitValue(uint64_t submitted) { return submitted > 1 ? submitted - 1 : 0; }

// test257: the game's swap chain presents on OriginX's own queue, so a Present that waits for the display holds that
// queue and never the game's (test256: on the game's queue the game stayed at the display's rate, 139 FPS). Each
// Present signals a fence there; the game's queue then waits for that present, keeping the order of one queue, except
// behind the mailbox presenter: there it waits only for the present two back, which has long gone through.
struct PresentSignals {
    uint64_t recent[3] = {};   // the latest presents' fence values, newest first
    void Push(uint64_t value) { recent[2] = recent[1]; recent[1] = recent[0]; recent[0] = value; }
    uint64_t GameWaits(bool mailbox) const { return mailbox ? recent[2] : recent[0]; }
};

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
}
