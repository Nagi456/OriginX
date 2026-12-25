// MyClient without LeviLamina (2026-11-10, the last step of leaving it): built with MYCLIENT_STANDALONE=1
// (tools/build_client.py --standalone), the DLL does not import LeviLamina.dll at all.
//
// What LeviLamina did, and what stands in for it here:
//   * loading the DLL: the launcher starts the game suspended and loads this DLL into it (launcher/StandaloneWin.h);
//   * ll_mod_load / ll_mod_enable: DllMain starts one thread; it runs MyClientStart::Load at once (the game's own
//     start-up has not run yet, so the swap chain's creation is hooked in time) and MyClientStart::Enable when
//     the game's window is up (LeviLamina enabled its mods about 8 s after load, after the window);
//   * operator new / delete: MemoryOperators.cpp uses ucrt, or the game's MallocRedirect.dll when present;
//   * versions: the start-up self check (GameSigs.cpp, from tools/sigs.json) decides; it refuses another build.
#if MYCLIENT_STANDALONE
#include "ReleaseTag.h"
#include <windows.h>

#include <atomic>
#include <cwchar>


#include "Log.h"
#include "GameAllocator.h"
#include "OptionsSync.h"
#include <algorithm>
#include <filesystem>

#ifndef MYCLIENT_GAME_VERSION
#error "MYCLIENT_GAME_VERSION is set by tools/build_client.py"
#endif

namespace MyClientStart {
bool Load();
bool Enable();
}

namespace {
// A top-level visible window of this process: the game is past its start-up.
bool GameWindowUp()
{
    struct Find { DWORD pid; bool found; } find{GetCurrentProcessId(), false};
    EnumWindows([](HWND window, LPARAM param) -> BOOL {
        auto& state = *reinterpret_cast<Find*>(param);
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        if (pid == state.pid && IsWindowVisible(window) && !GetWindow(window, GW_OWNER)) { state.found = true; return FALSE; }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&find));
    return find.found;
}

std::atomic<bool> started{false};

// Before the game reads its options (it is still suspended): the key lines of the newest options.txt go to the
// other numbered user folders (OptionsSync.h).
void SyncKeyOptions(MyClientLog::Logger& log)
{
    try {
        const wchar_t* appData = _wgetenv(L"APPDATA");
        if (!appData) return;
        const auto r = MyClientOptionsSync::SyncFolders(std::filesystem::path(appData) / L"Minecraft Bedrock" / L"Users");
        if (r.folders < 2) return;
        log.info("Key settings: newest options.txt in user folder ...{} ({} key lines, {} folders); copied into {} file(s), {} line(s) changed.",
                 r.newest.substr(r.newest.size() - std::min<size_t>(4, r.newest.size())), r.keys, r.folders, r.files, r.lines);
    } catch (...) { log.warn("Key settings: could not sync options.txt"); }
}

void SignalLoadComplete()
{
    wchar_t name[64];
    std::swprintf(name, 64, L"Local\\MyClientStandaloneLoaded-%lu", static_cast<unsigned long>(GetCurrentProcessId()));
    if (HANDLE event = CreateEventW(nullptr, TRUE, FALSE, name)) SetEvent(event);   // kept open for the process' life
}

ULONGLONG attachedAt = 0;   // test318: when DllMain started the thread

DWORD WINAPI Run(LPVOID)
{
    auto& log = MyClientLog::Get();
    try
    {
        log.info("OriginX {} (standalone, without LeviLamina) for Minecraft {}: loading.", MyClientRelease::Tag(), MYCLIENT_GAME_VERSION);
        log.info("Start timing (test318): the start thread ran {} ms after the DLL was attached.", GetTickCount64() - attachedAt);
        // The version and signature check is the first thing Load does (logs/startup.log, logs/sigcheck.log).
        // A late load (the launcher loaded the DLL into a running game, 2026-12-19): the game read its options already.
        const bool late = GameWindowUp();
        if (late) log.info("OriginX (standalone): loaded into a running game (late load); options.txt is left as it is.");
        else SyncKeyOptions(log);
        const bool loadedOk = MyClientStart::Load();
        // Tell the launcher the load step is over, done or refused: it resumes the game's start-up only then
        // (launcher/StandaloneWin.h). A refused load hooked nothing, so the game simply runs without MyClient.
        SignalLoadComplete();
        log.info("Start timing (test318): load step done, launcher told ({} ms after the DLL was attached).", GetTickCount64() - attachedAt);
        if (!loadedOk) { log.error("OriginX (standalone): not started (see logs/startup.log)."); return 0; }
        // Enable when the window is up (and has been for a moment), or after two minutes whatever happened.
        const ULONGLONG begin = GetTickCount64();
        ULONGLONG seen = 0;
        for (;;)
        {
            Sleep(250);
            const ULONGLONG now = GetTickCount64();
            if (!seen && GameWindowUp()) seen = now;
            if ((seen && now - seen >= 3000) || now - begin >= 120000) break;
        }
        bool complete = false;
        const bool redirected = MyClientGame::AllocatorRedirected(complete);
        log.info("Audit: initial allocator={} extendedExportsComplete={}",
                 redirected ? "MallocRedirect.dll" : "ucrt", redirected && complete);
        log.info("OriginX (standalone): allocator {}", redirected ? (complete ? "the game's MallocRedirect.dll"
            : "the game's MallocRedirect.dll (realloc / _msize from ucrt)") : "ucrt (the game has no MallocRedirect.dll)");
        log.info("OriginX (standalone): enabling ({} ms after load, window {}).", GetTickCount64() - begin, seen ? "up" : "not seen");
        if (!MyClientStart::Enable()) log.error("OriginX (standalone): the enable step failed.");
    }
    catch (...) { SignalLoadComplete(); log.error("OriginX (standalone): an exception stopped the start."); }
    return 0;
}

} // namespace

namespace MyClientStandalone {
// From DllMain (MyClientBridge.cpp): only starts the thread, nothing runs under the loader lock.
void Attach()
{
    if (started.exchange(true)) return;
    attachedAt = GetTickCount64();
    if (HANDLE thread = CreateThread(nullptr, 0, Run, nullptr, 0, nullptr)) CloseHandle(thread);
    else SignalLoadComplete();
}
} // namespace MyClientStandalone

#endif
