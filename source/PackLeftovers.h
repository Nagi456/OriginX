#pragma once
// For a game without a pack list of its own (GameList.h; since test382 only when the DLL could not give it one).
// OriginX's packs are in the game's list only while OriginX runs: the HUD writes them and takes them out when the game closes.
// Was the HUD gone first, they stayed, and the next start without OriginX still had them (Home Screen: another title screen).
// So the game's side (the DLL) looks whether its HUD is still there and takes them out itself; when Windows shuts down with
// the game open, the HUD does it on Windows' word (WM_ENDSESSION). A power cut leaves them until the next OriginX start.
#include "FloatPack.h"
#include "HomeBrandPack.h"
#include "JavaChatPack.h"
#include "LitePack.h"
#include "MarksPack.h"
#include "TexturePacks.h"
#ifdef _WIN32
#include <windows.h>
#endif

namespace Leftovers {

inline bool IsOurs(const std::string& uuid)
{
    return uuid == LitePack::kPackUuid || uuid == HomeBrandPack::Uuid || uuid == JavaChatPack::Uuid || uuid == MarksPack::Uuid || uuid == FloatPack::Uuid;
}

// Takes OriginX's packs out of the list of the folder the game itself named (GameDataFolder.h); the player's own stay as they
// are. true = there were some. The copies in the game's pack folders stay: without the list the game does not use them, and
// the running game may still read pictures from them.
inline bool TakeOut(const std::filesystem::path& local)
{
    const auto game = MyClientGameFolder::Read(MyClientGameFolder::NoteFile(local));
    if (game.root.empty()) return false;
    TexturePacks::State state;   // the list alone: no look through every pack's folder, this runs in the game's frame
    state.found = true;
    state.root = game.root;
    state.globalFile = game.root / "minecraftpe" / "global_resource_packs.json";
    state.stack = TexturePacks::ParseEntries(TexturePacks::ReadFile(state.globalFile));
    std::vector<TexturePacks::Entry> stack;
    for (const auto& entry : state.stack) if (!IsOurs(entry.uuid)) stack.push_back(entry);
    if (stack.size() == state.stack.size()) return false;
    std::string error;
    return TexturePacks::WriteStack(state, stack, error, nullptr);
}

// Whether the HUD of this game is gone for good: seen before and away for kAway, or never seen kStart after the game's start.
class HudWatch {
public:
    static constexpr uint64_t kAway = 4000, kStart = 120000;
    explicit HudWatch(uint64_t started) : last(started) {}
    bool Gone(bool there, uint64_t now)
    {
        if (there) { seen = true; last = now; return false; }
        return now - last >= (seen ? kAway : kStart);
    }
private:
    uint64_t last;
    bool seen = false;
};

#ifdef _WIN32
// Held by the HUD for as long as it runs, one per game process.
inline std::wstring HudLockName(uint32_t gamePid) { return L"Local\\MyClient.Hud." + std::to_wstring(gamePid); }
inline bool HudThere(uint32_t gamePid)
{
    if (const HANDLE lock = OpenMutexW(SYNCHRONIZE, FALSE, HudLockName(gamePid).c_str())) { CloseHandle(lock); return true; }
    return GetLastError() != ERROR_FILE_NOT_FOUND;   // anything else (no access) says that it is there
}
#endif

}  // namespace Leftovers
