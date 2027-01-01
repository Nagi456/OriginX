#pragma once
#include <cstdint>
namespace HudSession {
struct Identity {
    uint32_t pid = 0;
    bool Observe(uint32_t next) {
        const bool changed = pid != 0 && pid != next;
        pid = next;
        return changed;
    }
};

// OriginX's packs are written once for each game, when it draws its first picture. A game that then draws nothing for a
// while (a long load, minimized) still reads its pictures from them: until test373 it was taken for closed after 3 s, and
// their folders were deleted under it.
struct PacksForGame {
    uint32_t written = 0;
    bool First(uint32_t pid, bool drawing) {
        if (!pid || !drawing || pid == written) return false;
        written = pid;
        return true;
    }
};

// A starting game first looks which packs there are, and reads its list of the ones in use later. A pack whose version
// changes in between is not found any more (its number follows its content, HomeLook.h), falls out of the list, and each
// picture only it has is drawn in pink. So the HUD leaves the packs alone until the game has read them: it then shows the
// title screen or a world. The DLL has put them in place before (EarlyPack.h).
struct StartHold {
    static constexpr uint64_t LimitMs = 60000;   // a DLL that never tells the screen: not for ever
    uint32_t game = 0;
    uint64_t since = 0;
    bool over = false;
    bool Holding(uint32_t pid, bool packsRead, uint64_t now) {
        if (!pid) return false;
        if (pid != game) { game = pid; since = now; over = false; }
        if (packsRead || now - since >= LimitMs) over = true;
        return !over;
    }
};

// Home Screen's background is made from the game's own pictures, which the DLL copies out on the very first start (and after
// an update of the game) some seconds after the title screen. Written without them first, the packs were read twice, and
// each time the game's own look came back in between. So the first write waits for them, for a while.
struct SkyHold {
    static constexpr uint64_t LimitMs = 20000;
    uint32_t game = 0;
    uint64_t since = 0;
    bool over = false;
    bool Holding(uint32_t pid, bool picturesThere, uint64_t now) {
        if (!pid) return false;
        if (pid != game) { game = pid; since = now; over = false; }
        if (picturesThere || now - since >= LimitMs) over = true;
        return !over;
    }
};

// What is taken out when the game's window is gone: the folders only once nobody can read them any more. A game started
// with OriginX meanwhile has its own packs in the same folders already (EarlyPack.h); another client's game does not count.
enum class CleanUp { Nothing, ListOnly, All };
inline CleanUp CleanUpFor(bool processEnded, bool anotherOfOurs) {
    return anotherOfOurs ? CleanUp::Nothing : processEnded ? CleanUp::All : CleanUp::ListOnly;
}
}
