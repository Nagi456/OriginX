// See PackList.h.
#include "PackList.h"

#include "../GameList.h"
#include "GameRva.h"
#include "GameSymbols.h"
#include "Log.h"
#include "OwnHook.h"
#include "game/GameCalls.h"

#include <windows.h>

#include <atomic>
#include <mutex>

namespace MyClientPackList {
namespace {
namespace fs = std::filesystem;
constexpr const char* PlaceSymbol =
    "?getGlobalResourcePacksPath@ResourcePackPaths@@YA?AV?$PathBuffer@V?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@@Core@@XZ";
using MyClientGame::Calls::GamePath;

std::atomic<bool> installed{false}, told{false};
std::mutex making;

// The own list beside the one the game named, made when it is not there yet. Empty = the game keeps to the shared one: its
// folder does not exist yet, or the file cannot be written.
std::string OwnFor(const std::string& place)
{
    if (MyClientGameFolder::RootOf(place).empty()) return {};
    const fs::path players = MyClientGameFolder::FromUtf8(place), own = GameList::Own(players, GetCurrentProcessId());
    std::error_code ec;
    const std::lock_guard lock(making);
    if (!fs::is_regular_file(own, ec) && !GameList::Begin(players, GetCurrentProcessId(), ProcessRuns)) return {};
    if (!told.exchange(true)) MyClientLog::Get().info("Texture packs: this game reads a pack list of its own ({}).", own.filename().string());
    return place.substr(0, place.find_last_of("/\\") + 1) + own.filename().string();   // as the game writes its paths
}

MYCLIENT_STATIC_HOOK(PackListHook, MyClientHook::Priority::Normal, MyClientGame::Target(PlaceSymbol), GamePath)
{
    GamePath place = origin();
    try {
        const std::string own = OwnFor(place.value);
        if (!own.empty()) place.value = own;
    } catch (...) {}
    return place;
}
} // namespace

bool ProcessRuns(uint32_t pid)
{
    if (pid == GetCurrentProcessId()) return true;
    const HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!process) return GetLastError() != ERROR_INVALID_PARAMETER;   // no access: there is one
    const bool runs = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
    CloseHandle(process);
    return runs;
}

bool Install()
{
    const int result = PackListHook::hook();
    installed.store(result == 0);
    if (result != 0) MyClientLog::Get().warn("Texture packs: the game uses the pack list all clients share (hook failed: {}).", result);
    return result == 0;
}

bool Installed() { return installed.load(); }

std::string Players()
{
    if (installed.load()) return PackListHook::origin().value;
    static const auto placeOf = MyClientGame::ResolveFunction<GamePath (*)()>(PlaceSymbol);
    return placeOf ? placeOf().value : std::string();
}

void Make() { if (installed.load()) (void)OwnFor(Players()); }

fs::path InUse()
{
    const std::string place = Players();
    const std::string own = installed.load() ? OwnFor(place) : std::string();
    return MyClientGameFolder::FromUtf8(own.empty() ? place : own);
}

bool HasOwn() { return told.load(); }

void Follow()
{
    static GameList::Follow follow;
    static std::string followed;
    if (!HasOwn()) return;
    const std::string place = Players();
    if (MyClientGameFolder::RootOf(place).empty()) return;
    if (place != followed) { follow = {}; followed = place; }   // another account's folder
    const fs::path players = MyClientGameFolder::FromUtf8(place);
    if (follow.Tick(GameList::Own(players, GetCurrentProcessId()), players))
        MyClientLog::Get().info("Texture packs: the packs chosen in the game were written to the player's own list.");
}
} // namespace MyClientPackList
