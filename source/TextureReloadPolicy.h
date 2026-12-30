#pragma once
#include <cstdint>
#include <string_view>
namespace MyClientTexturePolicy {
// The title is a positive screen observation, not just the absence of a local player.
inline bool IsTitleForReload(bool hasPlayer, bool hasLevel, std::string_view screen) {
    return !hasPlayer && !hasLevel && screen.find("start_screen") != std::string_view::npos;
}
struct StartupTitleReload {
    uint64_t titleSince = 0;
    bool Due(uint64_t now, bool onTitle, bool queued) {
        if (!onTitle || queued) { titleSince = 0; return false; }
        if (!titleSince || now < titleSince) { titleSince = now; return false; }
        if (now - titleSince < 4000) return false;
        titleSince = now;
        return true;
    }
};
// What the DLL sees of the packs it put into the game's folders and list before the game started (EarlyPack.h).
struct PlacedPacks {
    bool placed = false;    // they are there and still what the HUD wants: a reload would only read the same again
    bool loading = false;   // the game is still reading its packs, so what it has is not known yet
    bool has = false;       // it has all of them
};
// The first reload of a game start (asked by the HUD, or StartupTitleReload).
// It is left out when the game started with the packs: 51 of the 57 stops of 0.3 to 2.9 s on the author's home screen lay inside
// this reload (30 starts, logs of test304 to 363). The game's own reading ends as the title comes, or 2 to 4 s later in half
// of the starts. The doll is built about 0.1 s after it, and test374 decided then, looking every 0.25 s: often too early.
// Otherwise it comes while the title doll is still loading its first texture. That load is then lost and the doll stays
// empty, often until a world is joined; a doll that was already built comes back within 0.1 s. So it waits for the doll, at most 3 s.
struct FirstTitleReload {
    enum class Do { Wait, Nothing, Reload };
    static constexpr uint64_t LoadingMs = 20000;
    uint64_t since = 0, asked = 0;
    bool done = false;
    Do Next(uint64_t now, bool onTitle, bool dollReady, const PlacedPacks& packs) {
        if (done) return Do::Reload;
        if (!asked) asked = now;
        if (packs.placed && !packs.loading && packs.has) return Do::Nothing;
        if (packs.placed && packs.loading && now - asked < LoadingMs) return Do::Wait;
        if (!onTitle) { since = 0; return Do::Reload; }
        if (!since || now < since) since = now;
        return !dollReady && now - since < 3000 ? Do::Wait : Do::Reload;
    }
    void Began() { done = true; }
};
// Absence of a remote address is not evidence of a local world. Loopback servers are servers too.
inline bool AllowInWorld(uint32_t locality, bool realm, bool inServer) {
    return locality == 1 && !realm && !inServer;
}
}
