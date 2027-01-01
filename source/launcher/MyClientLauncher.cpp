#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <ctime>
#include <algorithm>
#include <set>
#include "AccountWin.h"   // before <windows.h>: it brings winsock2.h
#include "BackArrow.h"
#include "SocialLinks.h"
#include <windows.h>
#include <windowsx.h>
#include "../LangWin.h"
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <tlhelp32.h>
#ifndef PSAPI_VERSION
#define PSAPI_VERSION 2   // K32EnumProcessModulesEx from kernel32, no psapi.lib
#endif
#include <psapi.h>
#include "Install.h"
#include "RuntimeWin.h"
#include "DownloadWin.h"
#include "FirstVersion.h"
#include "GameVersions.h"
#include "ClientOffer.h"
#include "UpdateCheck.h"
#include "SwitchErrors.h"
#include "SwitchScript.h"
#include "InstallBar.h"
#include "PackageCache.h"
#include "StandaloneWin.h"
#include "SelfUpdate.h"
#include "TestLauncherDiagnostics.h"
#include "GameImageCheck.h"
#include "ManifestSignature.h"
#include "RemoteStop.h"
#include "HomeShot.h"
#include "LoadingClock.h"
#include "../PcPassWin.h"
#include "PackageProgress.h"
#include "../BridgeChannel.h"
#include "../LogPrivacy.h"
#include <atomic>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <cmath>
#include <thread>
#include <vector>

namespace {
using namespace MyClientLauncher;
enum : int { Game = 100, PickGame, Apply, Guide, Logs, StatusText, Version, CheckUpdates, AutoDetect, ImportGame, HomeSettings, Caption = 200, TitleText };
// Black, very dark blue and bright blue (Flarial's black / dark red / bright red, in blue).
// Only colours/shapes; behaviour of every control is unchanged.
constexpr COLORREF ColBg = RGB(5, 6, 10), ColPanel = RGB(14, 17, 25), ColSide = RGB(8, 10, 16), ColTile = RGB(12, 30, 66),
                   ColLine = RGB(24, 30, 44), ColGreen = RGB(110, 220, 150), ColText = RGB(236, 240, 248),
                   ColMuted = RGB(128, 140, 164), ColAccent = RGB(34, 124, 255), ColAccentHi = RGB(112, 178, 255),
                   ColAccentDown = RGB(20, 86, 196), ColSecondary = RGB(24, 29, 42), ColSecondaryDown = RGB(34, 42, 60),
                   ColBorder = RGB(34, 42, 60), ColDisabled = RGB(18, 21, 30), ColDisabledText = RGB(80, 90, 110),
                   ColError = RGB(255, 112, 132);
constexpr UINT PreparedMessage = WM_APP + 1;
constexpr UINT UpdatedMessage = WM_APP + 2, PackageMessage = WM_APP + 3, CheckMessage = WM_APP + 4, VersionDbMessage = WM_APP + 5,
           SwitchedMessage = WM_APP + 6, LauncherUpdateMessage = WM_APP + 7, ApplyLauncherMessage = WM_APP + 8, LoginMessage = WM_APP + 9,
           NormalVersionMessage = WM_APP + 10, LauncherFoundMessage = WM_APP + 11, AvatarMessage = WM_APP + 12;
enum class State { Idle, Preparing, Installing, Waiting, Checking, Fetching, Attaching, Switching };
// Attach mode: the protected GDK executable is never copied or edited. The game is
// started normally and PreLoader.dll is injected into the running process.
bool attachMode = false;
fs::path attachDir;
DWORD injectedPid = 0, seenPid = 0;
ULONGLONG seenAt = 0;
int injectFails = 0;
HWND window;
HFONT font, heading, smallFont, boldFont;
HBRUSH background, panelBrush;
bool statusError = false;
int progressPercent = -1;   // -1 = no progress bar
std::atomic<unsigned long long> copyDone{0}, copyTotal{0};   // written by the game-copy thread
std::wstring progressText;
int dpi = 96;
State state = State::Idle;
bool closeAfterLaunch = false;   // the window was closed while the game started (WM_CLOSE)
HANDLE installer = nullptr;
HANDLE gameProcess = nullptr;
HANDLE hudProcess = nullptr;
DWORD hudGamePid = 0;
fs::path bundle, privateDirectory;
std::thread preparation;
struct PreparationResult { Instance instance; std::string error; };
Instance pending;
Catalog catalog, bundledCatalog;
Release selected;
// What the fetched package needs (2026-11-11): a test/early build can differ from the stable `selected` (e.g. a
// standalone test build of a LeviLamina stable release), and how the game is started follows the package.
Target launchTarget;
fs::path packageRoot;
bool packageLocal = false;   // packageRoot holds the files shipped beside the launcher
Json sources = Json::object();
struct UpdateResult { Catalog catalog; std::string error; };
struct PackageResult { fs::path root; std::optional<Target> target; bool local = false; std::string error; std::string note; Channel channel = Channel::Stable; std::optional<AccountStatus> status; unsigned epoch = 0; bool otherPc = false; long long moveAt = 0; bool wasHere = false; };   // otherPc: this account is used on another PC (PcPass.h)
// Version switching: folders the user added, what was found on this PC and the public list of released versions.
Json imports = Json::array();
std::string xboxSeen;   // the Xbox app install's version when the launcher last looked (launcher.json)
std::map<std::string, fs::path> installedGames;   // version id -> Minecraft.Windows.exe
bool versionUnchosen = true;   // nothing saved and nothing picked yet: FirstVersion.h decides
std::vector<std::string> publishedVersions;
std::map<std::string, std::vector<std::string>> versionLinks;   // version id -> Microsoft's package links
std::wstring versionDbNote = Lang::T(L"未取得", L"not fetched");
std::thread versionDbThread;
struct VersionDbResult { std::vector<std::string> versions; std::map<std::string, std::vector<std::string>> links; std::string error; };
// Changing the installed game (Flarial's way): Microsoft's package is downloaded and Windows installs it
// over the Store copy, so Gaming Services decrypts it with the user's own licence.
std::thread switchThread;
// Self-update (SelfUpdate.h): the newer launcher, downloaded and checked, waits here until nothing is running.
HANDLE singleInstance = nullptr;
fs::path launcherExe, readyLauncher;
uint64_t readyLauncherBuild = 0;
uint64_t launcherFound = 0;          // a newer launcher the lists name: offered at once, downloaded meanwhile (author, 2026-12-22)
PackageProgress packageProgress;   // OriginX's own files, while they are fetched
std::atomic<uint64_t> launcherGot{0}, launcherBytes{0};   // that download so far
uint64_t skippedLauncherBuild = 0;   // a build that was installed but did not start: not tried again (launcher.json)
DWORD afterUpdateFrom = 0;           // --after-update <pid>: the launcher that just installed this one waits for our mark
std::thread selfUpdateThread;
struct LauncherUpdateResult { fs::path file; uint64_t build = 0; std::string error; bool stopAsked = false, stopFetched = false; RemoteStop stop; };
// The remote stop in force (RemoteStop.h): the saved, signature-checked list at start, then the site's.
RemoteStop remoteStop;
std::string switchingId;
std::atomic<int> switchPhase{0};   // 0 = checking, 1 = downloading, 2 = installing, 3 = stopped because the window was closed
// Closing the window before Windows is changed stops the switch: nothing of the game was touched, so the previous
// version stays (user, 2026-11-22). The phase moves only by compare-exchange, so a close and the start of the
// install cannot both win.
constexpr int SwitchStopped = 3;
bool closeAfterSwitch = false;
std::atomic<bool> switchCancel{false};   // read by the download
struct SwitchCancelled : std::runtime_error { SwitchCancelled() : std::runtime_error("stopped: the window was closed") {} };
void SwitchPhaseFrom(int from, int to)
{
    if (!switchPhase.compare_exchange_strong(from, to)) throw SwitchCancelled();
}
std::atomic<unsigned long long> switchDone{0}, switchTotal{0};
// What the switch screen shows (design 2026-11-26): when each phase started, whether the package came from the cache,
// and the install step the script wrote to switch-progress.txt ("prepare", "install <percent>", "finish").
std::atomic<bool> switchFromCache{false};
ULONGLONG switchStartTick = 0, switchPhaseTick[4] = {}, switchPhaseEndTick[4] = {};
int switchSeenPhase = -1, switchInstallPercent = -1;
std::string switchStep;
struct SwitchResult { std::string id, error, warning; bool launchAfter = false; int need = 0; };
// Thrown on the switch thread when the UI must ask first (design 2026-11-19 section 5): consent for a folder
// registration (exit 11), or Developer Mode is off (exit 12).
struct SwitchNeeds : std::runtime_error { int need; SwitchNeeds(int what, const std::string& text) : std::runtime_error(text), need(what) {} };

void ApplyClient();
void StartAccount(bool interactive);
void ReloadAvatar();
void RefreshVersions(const std::string& preferred);
void CheckForUpdates();
void PollSwitchProgress();
RECT SwitchStepsArea();
RECT SwitchTrackArea();
constexpr UINT_PTR WorkingTimer = 5;   // (4 is CloseAfterLaunchTimer: sharing it closed the window during the install)
                                       // the moving light on the switch card while Windows reports no percent
void StartSwitch(const std::string& id, bool launchAfter = false, bool confirmed = false);
void SelectUserVersion(const std::string& id);
void SyncVersionCards();
void GoTo(int target);
LRESULT CALLBACK VersionSelectorProc(HWND handle, UINT message, WPARAM wParam, LPARAM lParam);
LRESULT CALLBACK VersionListProc(HWND handle, UINT message, WPARAM wParam, LPARAM lParam);

ULONGLONG startedAt = 0;
// Launch pressed: the update list is fetched first, then the newest DLL / HUD is taken and the game started.
// (Before, Launch used the list fetched when the launcher opened, so a release made while it stayed open was missed.)
bool launchAfterCheck = false;
bool launchHeldForCheck = false; // Launch pressed while the update check was still running: an update found then stops it
UpdateCheck updateCheck;         // the check behind Home's bar (UpdateCheck.h)
ULONGLONG launchClickAt = 0;     // launch timing in launcher.log (user, 2026-12-19: make the launch faster; measure first)
DWORD lateAttachPid = 0;         // a running Minecraft OriginX was loaded into (user, 2026-12-19: load during play)
void LaunchTime(const char* step);
// Update banner on Home (user, 2026-11-26 mock): an update is offered, not applied behind the user's back, and Launch
// waits until it is done (ClientOffer.h).
Offer offer = Offer::None;
bool offerRunning = false, offerDone = false, prefetchOnly = false;
std::wstring offerDetail;
void UpdateLaunchGate();
void UpdateAnswer(UpdateCheck::Part part, bool ok);
// Launch continues when Windows' normal-launch version could not be changed (2026-11-09): the note is shown with the launch result.
std::wstring launchNote;
// The release channel chosen for Launch (launcher.json "channel"; only stable unless the account may use another)
// and what /launcher/status last said about the logged-in account (nullopt = not logged in / not asked yet).
Channel wantedChannel = Channel::Stable;
std::optional<AccountStatus> accountStatus;
ULONGLONG accountStatusAt = 0;   // launcher 61/62: Launch reuses a status under 5 minutes old
AccountEpoch accountEpoch;   // Logout() invalidates it: results that started before are not adopted (Channels.h)
StoredAccount storedAccount;   // account.json as last read / written (the home screen draws from it)
bool accountBusy = false;      // a login or a status request is running
bool accountExpired = false;   // /launcher/status said 401 for the saved key: the login button is shown again
std::vector<HWND> editable;

// ---- Reskinned UI state (sidebar + cards). Behaviour of the controls is unchanged. ----
struct LogLine { std::wstring time, text; bool error = false, live = false; };
std::vector<LogLine> history;
int page = 0;                       // 0 = Home, 1 = the other tabs (below Home)
int settingsTab = 0;                // 0 = Settings (General), 1 = Versions, 2 = Logs, 3 = News
// 2026-11 redesign: the tab content moved left (no side panel) and down (top bar). Authored at the old place.
constexpr int kTabDx = -146, kTabDy = 104;   // 2026-12-05: below the Settings panel's header
constexpr int VersionCardsShown = 1, VersionCardControl = 300;
HWND versionCardControls[VersionCardsShown] = {};
WNDPROC nativeVersionSelectorProc = nullptr, nativeVersionListProc = nullptr;
std::vector<VersionFamilyRows> versionFamilies;
bool folderSwitchConsent = false;   // design 2026-11-19 section 5: asked once, then kept (user, 2026-11-19)
// The user already said yes to this switch (the download question): the unregister question is not asked on top
// of it (user, 2026-11-22: "二重はいらない"). Set before the switch thread starts, read only by it.
bool switchConfirmed = false;
bool syncNormal = true;       // Settings > General: Launch / Versions cards also switch Windows' normal-launch version (user, 2026-11-09)
std::string normalVersionId; // What Windows starts normally: read with switch-game.ps1 -Mode query, or the last successful switch.
// Reading it runs PowerShell on a thread at startup and after every switch (NormalVersionMessage).
enum class NormalRead { Unknown, Reading, Known, Missing };
NormalRead normalRead = NormalRead::Unknown;
std::wstring normalReadNote;          // why it could not be read
bool normalQueryAgain = false;        // asked again while a read was running
std::thread normalQueryThread;
struct NormalQueryResult { std::string id, error; };
double scroll = 0, scrollFrom = 0;  // 0 = Home in view, 1 = Settings in view
ULONGLONG scrollStart = 0;
bool scrolling = false;
HFONT heroFont = nullptr, symFont = nullptr, titleFont = nullptr, greetFont = nullptr;
HFONT versionLabelFont = nullptr;
HFONT menuNameFont = nullptr, menuNoteFont = nullptr;
HFONT iconFont = nullptr, eyebrowFont = nullptr, tabFont = nullptr;   // 2026-11 redesign: top bar and Home panel   // channel menu (2026-11-24: smaller)
HICON logoIcon = nullptr;
HBITMAP logoBitmap = nullptr;   // the logo scaled to logoBitmapSize by HomeShot::Logo
int logoBitmapSize = 0;
HFONT launchFont = nullptr, launchSubFont = nullptr;   // launcher v2: the big two-line LAUNCH
HFONT greetBigFont = nullptr, homeButtonFont = nullptr, settingsButtonFont = nullptr, newsFont = nullptr;   // 2026-12-05 Flarial-style Home
std::wstring NowText()
{
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t buffer[16];
    swprintf(buffer, 16, L"%02d:%02d", t.wHour, t.wMinute);
    return buffer;
}
void Refresh() { if (window) RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN); }   // v2: Launch shows the version
void PushLog(const std::wstring& text, bool error, bool live)
{
    if (live && !history.empty() && history.back().live)
    {
        history.back().text = text;
        history.back().time = NowText();
        return;
    }
    history.push_back({NowText(), text, error, live});
    if (history.size() > 60) history.erase(history.begin());
}

std::wstring Wide(const std::string& value)
{
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (size || value.empty())
    {
        std::wstring result(size, L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), result.data(), size);
        return result;
    }
    // Not UTF-8: text written by Windows PowerShell / the system in the ANSI code page (CP932 on Japanese Windows),
    // or a UTF-8 text cut in the middle of a character. Show it anyway (2026-11-09: the install failure's real reason
    // was replaced by "文字列の形式が不正です" and the user could not see it); invalid bytes become U+FFFD.
    const int ansi = MultiByteToWideChar(CP_ACP, 0, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (ansi > 0)
    {
        std::wstring result(ansi, L'\0');
        MultiByteToWideChar(CP_ACP, 0, value.data(), static_cast<int>(value.size()), result.data(), ansi);
        return result;
    }
    const int lax = MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (lax <= 0) return Lang::T(L"（文字を読み取れませんでした）", L"(could not read the text)");
    std::wstring result(lax, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), lax);
    return result;
}

fs::path KnownFolder(REFKNOWNFOLDERID id)
{
    PWSTR text = nullptr;
    if (FAILED(SHGetKnownFolderPath(id, 0, nullptr, &text)))
        throw std::runtime_error(Lang::T("Windowsのユーザーフォルダーを取得できません。", "Cannot get the Windows user folder."));
    const fs::path result(text);
    CoTaskMemFree(text);
    return result;
}

std::wstring Text(int id)
{
    HWND control = GetDlgItem(window, id);
    std::wstring result(GetWindowTextLengthW(control) + 1, L'\0');
    const int count = GetWindowTextW(control, result.data(), static_cast<int>(result.size()));
    result.resize(count);
    return result;
}

void Status(const std::wstring& text, bool error = false);
void ShowError(const std::wstring& text) { Status(text, true); }   // whatever its words are
void LaunchTime(const char* step)
{
    if (!launchClickAt) return;
    std::ofstream log(privateDirectory / "launcher.log", std::ios::app | std::ios::binary);
    SYSTEMTIME t{}; GetLocalTime(&t);   // launcher 62: the clock too, to line up with the DLL's log
    char clock[32]; std::snprintf(clock, sizeof clock, "%02u:%02u:%02u.%03u", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    log << "Launch timing: " << step << " at +" << (GetTickCount64() - launchClickAt) << " ms (" << clock << ")\n";
}

void Status(const std::wstring& text, bool error)
{
    statusError = false;
    for (const wchar_t* word : {L"できません", L"失敗", L"不正", L"拒否", L"Cannot", L"Could not", L"could not", L"failed", L"Failed",
                                L"nvalid", L"refused", L"denied"})
        statusError = statusError || text.find(word) != std::wstring::npos;
    statusError = statusError || error;
    SetWindowTextW(GetDlgItem(window, StatusText), text.c_str());
    PushLog(text, statusError, false);
    Refresh();
    std::ofstream log(privateDirectory / "launcher.log", std::ios::app | std::ios::binary);
    log << LogPrivacy::Redact(text) << '\n';   // the user's folders as %USERPROFILE% etc. (../LogPrivacy.h)
}

// launcher.log keeps only the last 3 runs of the launcher (2026-11-03 user request: it piled up). Each run starts with
// a "=== OriginX Launcher started ..." line (before 2026-11-05 "=== MyClient Launcher started ..."); a log from before these lines counts as one run.
void TrimLauncherLog()
{
    const auto path = privateDirectory / "launcher.log";
    std::string text;
    {
        std::ifstream in(path, std::ios::binary);
        if (in) text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    const std::string marker = "=== OriginX Launcher started ";
    std::vector<size_t> starts;
    for (const std::string& head : {marker, std::string("=== MyClient Launcher started ")})
        for (size_t at = text.find(head); at != std::string::npos; at = text.find(head, at + 1))
            if (at == 0 || text[at - 1] == '\n') starts.push_back(at);
    std::sort(starts.begin(), starts.end());
    if (starts.empty() || starts.front() != 0) starts.insert(starts.begin(), 0);
    constexpr size_t keepOld = 2;   // plus this run = 3
    if (starts.size() > keepOld) text.erase(0, starts[starts.size() - keepOld]);
    SYSTEMTIME t;
    GetLocalTime(&t);
    char stamp[64];
    std::snprintf(stamp, sizeof stamp, "%04d-%02d-%02d %02d:%02d:%02d ===\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    if (!text.empty() && text.back() != '\n') text += '\n';
    text += marker + stamp;
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (out) out << text;
}

int Px(int value);
constexpr COLORREF HomePanelFill = RGB(18, 20, 26), HomePanelEdge = RGB(35, 38, 46), HomeRowFill = RGB(26, 29, 36);
void SmoothBox(HDC dc, RECT r, int radius, COLORREF fill, COLORREF edge, bool border, int shadow = 0);
inline int Sc(int value) { return Px(static_cast<int>(value * 0.82 + 0.5)); }   // layout is authored at 1164x750

RECT ProgressBarArea()
{
    return RECT{0, 0, Sc(1164), Sc(750)};   // the whole window is repainted from one back buffer
}

// Status text without writing to launcher.log (progress updates arrive several times a second).
void StatusQuiet(const std::wstring& text)
{
    statusError = false;
    SetWindowTextW(GetDlgItem(window, StatusText), text.c_str());
    PushLog(text, false, true);
    Refresh();
}

void BeginProgress()
{
    std::error_code ignored;
    fs::remove(privateDirectory / "cache" / "progress.txt", ignored);
    progressPercent = 0;
    progressText.clear();
    const RECT area = ProgressBarArea();
    InvalidateRect(window, &area, TRUE);
}

void EndProgress()
{
    progressPercent = -1;
    const RECT area = ProgressBarArea();
    InvalidateRect(window, &area, TRUE);
}

// Reads "percent|phase|index/count|label|received/total" written by PrepareRuntime.ps1.
void PollProgress()
{
    const auto file = privateDirectory / "cache" / "progress.txt";
    HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return;
    char buffer[2048];
    DWORD read = 0;
    const BOOL ok = ReadFile(handle, buffer, sizeof buffer - 1, &read, nullptr);
    CloseHandle(handle);
    if (!ok || !read) return;
    buffer[read] = '\0';
    std::vector<std::string> field;
    std::string current;
    for (const char* c = buffer; *c; ++c)
    {
        if (*c == '|') { field.push_back(current); current.clear(); }
        else current += *c;
    }
    field.push_back(current);
    if (field.size() < 2) return;
    const int percent = std::clamp(atoi(field[0].c_str()), 0, 100);
    const std::string& phase = field[1];
    const std::wstring index = field.size() > 2 ? Wide(field[2]) : L"";
    const std::wstring label = field.size() > 3 ? Wide(field[3]) : L"";
    const std::wstring detail = field.size() > 4 ? Wide(field[4]) : L"";
    std::wstring message;
    if (phase == "download")
        message = Lang::T(L"ダウンロード中 (", L"Downloading (") + index + L")\r\n" + label + (detail.empty() ? L"" : L"   " + detail + L" MB");
    else if (phase == "cached") message = Lang::T(L"保存済みのファイルを確認しました (", L"Checked the saved file (") + index + L")\r\n" + label;
    else if (phase == "extract") message = Lang::T(L"展開中\r\n", L"Extracting\r\n") + label;
    else if (phase == "activate") message = Lang::T(L"OriginX を入れています。1分くらいかかることがあります。", L"Putting OriginX in. This can take about a minute.");
    else if (phase == "done") message = Lang::T(L"準備が完了しました。Minecraftを起動します…", L"Ready. Starting Minecraft…");
    else message = Lang::T(L"ダウンロードの準備をしています…", L"Preparing the download…");
    const std::wstring text = Lang::T(L"準備中  ", L"Getting ready  ") + std::to_wstring(percent) + L"%\r\n" + message +
                              Lang::T(L"\r\n初回のみ時間がかかります。このウィンドウは閉じないでください。", L"\r\nOnly the first time takes long. Do not close this window.");
    if (percent == progressPercent && text == progressText) return;
    progressPercent = percent;
    progressText = text;
    StatusQuiet(text);
    const RECT area = ProgressBarArea();
    InvalidateRect(window, &area, TRUE);
}

// Game-copy progress: the copy thread publishes byte counters, the timer shows them.
void PollCopyProgress()
{
    const unsigned long long done = copyDone, total = copyTotal;
    const int percent = total ? static_cast<int>(std::min<unsigned long long>(100, done * 100 / total)) : 0;
    wchar_t size[96];
    if (total >= (1ull << 30))
        swprintf(size, 96, L"%.2f / %.2f GB", done / 1073741824.0, total / 1073741824.0);
    else
        swprintf(size, 96, L"%.0f / %.0f MB", done / 1048576.0, total / 1048576.0);
    const std::wstring text = Lang::T(L"Minecraftをコピー中  ", L"Copying Minecraft  ") + std::to_wstring(percent) + L"%\r\n" + size +
                              Lang::T(L"\r\nゲーム本体を専用フォルダーへコピーしています。初回のみ時間がかかります。\r\nこのウィンドウは閉じないでください。", L"\r\nCopying the game to its own folder. Only the first time takes long.\r\nDo not close this window.");
    if (percent == progressPercent && text == progressText) return;
    progressPercent = percent;
    progressText = text;
    StatusQuiet(text);
    const RECT area = ProgressBarArea();
    InvalidateRect(window, &area, TRUE);
}

void Busy(State next)
{
    state = next;
    if (closeAfterLaunch && next == State::Idle && window) PostMessageW(window, WM_CLOSE, 0, 0);
    for (HWND control : editable) EnableWindow(control, state == State::Idle);
    for (HWND control : versionCardControls) if (control) EnableWindow(control, state == State::Idle);
    SetWindowTextW(GetDlgItem(window, Apply), state == State::Idle ? L"Launch" : L"Working\u2026");
    UpdateLaunchGate();
    Refresh();
}

// Signature checks of the lists from the site (ManifestSignature.h). Names and results only, never list contents.
void SignatureLog(const std::string& text)
{
    if (privateDirectory.empty()) return;
    std::ofstream log(privateDirectory / "launcher.log", std::ios::app | std::ios::binary);
    if (log) log << "Signature: " << text << '\n';
}
std::string FileBytes(const fs::path& path)
{
    std::ifstream input(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}
fs::path SigPath(const fs::path& list) { return fs::path(list.native() + L".sig"); }
void StopForSignature(const std::string& what, const SignatureResult& result)
{
    signatureStopped = true;
    SignatureLog(what + ": " + SignatureCheckName(result.check) + " (key " + std::to_string(result.keyId) + "); updates and switching stopped");
}
// Downloads a list and its .sig into dest and dest.sig. Returns only when the signature is good (or this launcher
// was made without keys, SignaturesRequired); otherwise both files are removed and the user's message is thrown.
void DownloadSignedList(const std::string& url, const std::string& kind, const fs::path& dest, uint64_t limit)
{
    DownloadHttps(url, dest, limit);
    const auto keys = EmbeddedSigningKeys();
    if (!SignaturesRequired(keys)) return;
    std::string sig;
    try { DownloadHttps(url + ".sig", SigPath(dest), 4096); sig = FileBytes(SigPath(dest)); }
    catch (const std::exception&) { /* no .sig (or it could not be read): checked as missing below */ }
    const auto result = VerifyManifest(kind, FileBytes(dest), sig, keys, MinKeyFor(kind));
    if (!result.ok())
    {
        std::error_code ignored;
        fs::remove(dest, ignored);
        fs::remove(SigPath(dest), ignored);
        StopForSignature(kind + " from the site", result);
        throw std::runtime_error(SignatureFailedMessage());
    }
    NoteSigningKey(result.keyId);
}
// A list saved on this PC is checked again each time it is read (a changed file is refused too). One that fails
// (also one saved by build 40 or older, which kept no .sig) is only not used: it does not stop updates, so the
// next list from the site, checked as it is downloaded, replaces it.
bool SavedListVerified(const fs::path& list, const std::string& kind)
{
    const auto keys = EmbeddedSigningKeys();
    if (!SignaturesRequired(keys)) return true;
    std::error_code ignored;
    const std::string sig = fs::is_regular_file(SigPath(list), ignored) ? FileBytes(SigPath(list)) : std::string{};
    const auto result = VerifyManifest(kind, FileBytes(list), sig, keys, MinKeyFor(kind));
    if (result.ok()) { NoteSigningKey(result.keyId); return true; }
    SignatureLog(kind + " saved on this PC: " + SignatureCheckName(result.check) + " (key " + std::to_string(result.keyId) + "); not used");
    return false;
}
// Moves a checked download (and its .sig) over the saved list.
void KeepSignedList(const fs::path& download, const fs::path& saved, const char* failure)
{
    std::error_code ignored;
    if (fs::is_regular_file(SigPath(download), ignored) &&
        !MoveFileExW(SigPath(download).c_str(), SigPath(saved).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error(failure);
    if (!MoveFileExW(download.c_str(), saved.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) throw std::runtime_error(failure);
}
// Package downloads stop while a list failed its check; a package already saved and checked is still used.
void DownloadUnlessStopped(const std::string& url, const fs::path& destination, uint64_t limit)
{
    if (signatureStopped) throw std::runtime_error(SignatureFailedMessage());
    packageProgress.File(limit, [&](std::atomic<uint64_t>& got) { DownloadHttps(url, destination, limit, &got); });
}
// A release's files by that function, counted for the loading screen from the first to the last.
fs::path DownloadPackage(const Release& release, const std::string& folder = "")
{
    std::vector<uint64_t> sizes;
    for (const auto& file : release.files.items()) sizes.push_back(file.value().at("bytes").get<uint64_t>());
    packageProgress.Start(sizes);
    struct Over { ~Over() { packageProgress.Stop(); } } over;
    return AcquirePackage(privateDirectory / "packages", release, CachedSha256File, DownloadUnlessStopped, folder);
}

// Downloads the launcher an update list named and checks its size, SHA256 and that it is an x64 program.
void DownloadNewLauncher(const LauncherInfo& info, const fs::path& folder, LauncherUpdateResult& result)
{
    fs::create_directories(folder);
    const auto file = folder / "MyClientLauncher.exe";
    launcherGot = 0;
    launcherBytes = info.bytes;
    std::error_code ec;
    // Fetched at an earlier start and not installed yet: checked below like a new download, not fetched again.
    if (!(fs::file_size(file, ec) == info.bytes && !ec && Sha256File(file) == info.sha256))
        DownloadHttps(info.url, file, info.bytes, &launcherGot);
    if (fs::file_size(file) != info.bytes || Sha256File(file) != info.sha256)
        throw std::runtime_error(Lang::T("ダウンロードした新しいランチャーの SHA256 が一致しません。", "The SHA256 of the downloaded new launcher does not match."));
    RequireX64Pe(file);
    result.file = file;
    result.build = info.build;
}


// Remote stop lines in launcher.log (no list contents beyond what is stopped and why).
void RemoteStopLog(const std::string& text)
{
    if (privateDirectory.empty()) return;
    std::ofstream log(privateDirectory / "launcher.log", std::ios::app | std::ios::binary);
    if (log) log << "INFO Remote stop: " << text << '\n';
}
// The launcher list last fetched and checked (with .sig). Not "launcher.json": that name is the settings file.
fs::path SavedLauncherList() { return privateDirectory / "launcher-list.json"; }
void NoteRemoteStop(const char* source)
{
    if (remoteStop.testKeysFrom)
    {
        NoteSigningKey(remoteStop.testKeysFrom);   // a revoked test key is refused from now on (ManifestSignature.h)
        RemoteStopLog(std::string(source) + ": test keys below " + std::to_string(remoteStop.testKeysFrom) + " revoked");
    }
    const auto cause = StopFor(remoteStop, LauncherBuild);
    RemoteStopLog(std::string(source) + ": " + StopCauseName(cause) + " (build " + std::to_string(LauncherBuild) + ")");
}
// At start: the saved list, only when its signature still checks (a changed or unsigned file is not used).
void LoadSavedRemoteStop()
{
    std::error_code ignored;
    if (!fs::is_regular_file(SavedLauncherList(), ignored)) { RemoteStopLog("no saved stop information yet"); return; }
    try
    {
        if (!SavedListVerified(SavedLauncherList(), "launcher/stable")) { RemoteStopLog("the saved stop information has no valid signature; not used"); return; }
        remoteStop = ParseRemoteStop(ReadJson(SavedLauncherList()));
        NoteRemoteStop("saved list");
    }
    catch (const std::exception& error) { remoteStop = {}; RemoteStopLog(std::string("the saved stop information could not be read; not used: ") + error.what()); }
}
// The user's text for a stop in force, empty when nothing is stopped.
std::wstring RemoteStopText()
{
    const auto cause = StopFor(remoteStop, LauncherBuild);
    return cause == StopCause::None ? std::wstring{} : Wide(StopMessage(remoteStop, cause, LauncherBuild, Lang::English()));
}

// Asks the site for the launcher list at every start (in the background): the remote stop (RemoteStop.h) and,
// when this launcher has a build number, whether a newer launcher is out (then downloads and checks it).
void CheckLauncherUpdate()
{
    if (launcherExe.empty() || signatureStopped)
    {
        if (signatureStopped) RemoteStopLog("could not get the stop information (signature checks stopped); the saved one stays");
        return;
    }
    selfUpdateThread = std::thread([skipped = skippedLauncherBuild] {
        auto result = new LauncherUpdateResult;
        result->stopAsked = true;   // this run fetches the stop information (other launcher downloads do not)
        const auto list = privateDirectory / "launcher.json.download";
        const auto folder = privateDirectory / "launcher-update";
        try
        {
            DownloadSignedList(LauncherListUrl, "launcher/stable", list, 64 * 1024);
            const auto doc = ReadJson(list);
            const auto info = ParseLauncherInfo(doc);
            result->stop = ParseRemoteStop(doc);
            result->stopFetched = true;
            KeepSignedList(list, SavedLauncherList(), Lang::T("ランチャーの一覧を保存できません。", "Cannot save the launcher list."));
            if (LauncherBuild && LauncherUpdateWanted(LauncherBuild, info, skipped))
            {
                PostMessageW(window, LauncherFoundMessage, static_cast<WPARAM>(info.build), 0);   // offered now, not after the download
                DownloadNewLauncher(info, folder, *result);
            }
        }
        catch (const std::exception& error) { result->error = error.what(); }
        std::error_code ignored; fs::remove(list, ignored); fs::remove(SigPath(list), ignored);
        if (!PostMessageW(window, LauncherUpdateMessage, 0, reinterpret_cast<LPARAM>(result))) delete result;
    });
}

// The test channel's launcher (SelfUpdate.h ParseTestLauncherInfo): only while the test channel is chosen and the
// account's status carried a list whose signature (launcher/test) and channel ("test") were checked. Never for
// stable or early, so a test build does not reach them. Runs when no other launcher download is going on.
void LauncherUpdateDiagnostic(const std::string& message)
{
    if (privateDirectory.empty()) return;
    std::ofstream log(privateDirectory / "launcher.log", std::ios::app | std::ios::binary);
    if (log) log << message << '\n';
}

void CheckTestLauncherUpdate()
{
    static std::string previousReason;
    std::optional<uint64_t> offered;
    if (accountStatus && accountStatus->testLauncher) offered = accountStatus->testLauncher->build;
    const auto reason = MyClientTestLauncher::SkipReason({
        LauncherBuild, !launcherExe.empty(), signatureStopped, wantedChannel == Channel::Test,
        accountStatus.has_value(), offered, selfUpdateThread.joinable(), !readyLauncher.empty(), skippedLauncherBuild
    });
    if (reason != previousReason) {
        previousReason = reason;
        if (!reason.empty()) LauncherUpdateDiagnostic("Test launcher: " + reason);
    }
    if (!reason.empty()) return;
    const LauncherInfo info = *accountStatus->testLauncher;
    launcherFound = info.build;
    LauncherUpdateDiagnostic("Test launcher: build " + std::to_string(info.build) + " found; offered while it downloads");
    UpdateLaunchGate();
    Refresh();
    selfUpdateThread = std::thread([info] {
        auto result = new LauncherUpdateResult;
        try { DownloadNewLauncher(info, privateDirectory / "launcher-update", *result); }
        catch (const std::exception& error) { result->error = error.what(); }
        if (!PostMessageW(window, LauncherUpdateMessage, 0, reinterpret_cast<LPARAM>(result))) delete result;
    });
}

// Puts the downloaded launcher in this one's place and starts it. Only while nothing is being prepared.
void Save();
void ApplyLauncherUpdate()
{
    if (readyLauncher.empty() || state != State::Idle) return;
    const auto file = readyLauncher;
    const auto build = readyLauncherBuild;
    readyLauncher.clear();
    const auto staged = fs::path(launcherExe.native() + L".new");
    try
    {
        std::error_code ec;
        fs::copy_file(file, staged, fs::copy_options::overwrite_existing, ec);   // the cache may be on another drive
        if (ec) throw std::runtime_error(Lang::T("新しいランチャーを置けません（フォルダーに書き込めない可能性があります）: ", "Cannot place the new launcher (the folder may not be writable): ") + ec.message());
        SwapLauncher(launcherExe, staged);
    }
    catch (const std::exception& error)
    {
        std::error_code ignored; fs::remove(staged, ignored);
        Status(Lang::T(L"ランチャーを更新できませんでした。サイトから新しいランチャーを入れてください。\r\n", L"Could not update the launcher. Get the new one from the site.\r\n") + Wide(error.what()));
        return;
    }
    Status(Lang::T(L"ランチャーを build ", L"Updated the launcher to build ") + std::to_wstring(build) + Lang::T(L" に更新しました。再起動します…", L". Restarting…"));
    // Hand-over (design 2026-11-20): this launcher keeps the single-instance lock until the new one says it is up
    // (StartedMarkPath). If it cannot be started, ends first, or gives no mark within 10 s, the previous
    // launcher is put back and this one goes on.
    const DWORD self = GetCurrentProcessId();
    const auto mark = StartedMarkPath(privateDirectory, self);
    std::error_code ignored;
    fs::remove(mark, ignored);
    std::wstring command = L"\"" + launcherExe.wstring() + L"\" --after-update " + std::to_wstring(self);
    STARTUPINFOW startup{}; startup.cb = sizeof startup;
    PROCESS_INFORMATION process{};
    HandOver outcome = HandOver::Failed;
    if (CreateProcessW(launcherExe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                       launcherExe.parent_path().c_str(), &startup, &process))
    {
        CloseHandle(process.hThread);
        const ULONGLONG started = GetTickCount64();
        for (;;)
        {
            const bool ended = WaitForSingleObject(process.hProcess, 100) == WAIT_OBJECT_0;
            outcome = HandOverState(fs::exists(mark, ignored), ended, GetTickCount64() - started);
            if (outcome != HandOver::Waiting) break;
        }
        if (outcome == HandOver::Failed && WaitForSingleObject(process.hProcess, 0) == WAIT_TIMEOUT)
        {
            TerminateProcess(process.hProcess, 1);   // it never took the lock, so nothing is half done
            WaitForSingleObject(process.hProcess, 5000);
        }
        CloseHandle(process.hProcess);
    }
    fs::remove(mark, ignored);
    if (outcome == HandOver::Ready)
    {
        if (singleInstance) { CloseHandle(singleInstance); singleInstance = nullptr; }   // the new one takes it now
        DestroyWindow(window);
        return;
    }
    skippedLauncherBuild = build;   // the next build is tried again
    try
    {
        RollbackLauncher(launcherExe);
        Save();
        Status(Lang::T(L"ランチャーの更新（build ", L"Could not apply the launcher update (build ") + std::to_wstring(build) +
               Lang::T(L"）を入れられなかったので、前の版に戻しました。このまま使えます。次の更新の時にもう一度やってみます。",
                       L"), so the previous version was put back. You can keep using this version. The next update will be tried again."));
    }
    catch (const std::exception& error)
    {
        try { Save(); } catch (...) {}
        Status(Lang::T(L"ランチャーの更新（build ", L"Could not apply the launcher update (build ") + std::to_wstring(build) +
               Lang::T(L"）を入れられず、前の版にも戻せませんでした: ", L") and could not put the previous version back: ") + Wide(error.what()));
    }
}

void Save()
{
    sources[selected.target.id] = fs::path(Text(Game)).u8string();
    Json config{{"sources", sources}, {"selectedVersion", selected.target.id}, {"imports", imports}, {"xboxSeen", xboxSeen}, {"channel", ChannelKey(wantedChannel)}, {"syncNormal", syncNormal}, {"folderSwitchConsent", folderSwitchConsent}, {"skippedLauncherBuild", skippedLauncherBuild}, {"minSigningKey", minSigningKeyId.load()}, {"minTestSigningKey", minTestSigningKeyId.load()}, {"schemaVersion", 3}};
    const auto temporary = privateDirectory / "launcher.json.tmp";
    std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
    output << config.dump(2);
    output.close();
    if (!output || !MoveFileExW(temporary.c_str(), (privateDirectory / "launcher.json").c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error(Lang::T("ランチャー設定を保存できません。", "Cannot save the launcher settings."));
}

// Remember what /launcher/status said about the account: the home screen reads accountStatus, and the renewed
// login key (the Worker renews it when under 30 days are left) and the name / icon link are kept on this PC.
void NoteAccountStatus(const AccountStatus& status)
{
    accountStatus = status;
    accountStatusAt = GetTickCount64();
    if (status.testLauncher)
        LauncherUpdateDiagnostic("Test launcher: offered build " + std::to_string(status.testLauncher->build));
    else
        LauncherUpdateDiagnostic("Test launcher: offered none (" +
            (status.testLauncherProblem.empty() ? std::string("not offered") : status.testLauncherProblem) + ")");
    accountExpired = false;
    if (!status.signatureProblem.empty())
    {
        StopForSignature("channel list (" + status.signatureProblem + ")", SignatureResult{});
        PushLog(Wide(SignatureFailedMessage()), true, false);
    }
    StoredAccount stored = LoadAccount(privateDirectory);
    stored.token = !status.token.empty() ? status.token : LoginKey(storedAccount.token, stored.token);
    if (status.verified) stored.verifiedAt = static_cast<long long>(std::time(nullptr));
    stored.name = status.name;
    stored.avatarUrl = status.avatarUrl;
    storedAccount = stored;
    try { if (!stored.token.empty()) SaveAccount(privateDirectory, stored); } catch (const std::exception& problem) { PushLog(Wide(problem.what()), true, false); }   // this run keeps the key in memory
}

// Versions only the chosen test/early channel has (e.g. 26.45 before it reaches stable, 2026-11-14) are added to the
// version list while that channel is chosen and the account may use it, so they can be picked; Launch takes them
// through PlanLaunch like any channel build. Choosing stable again takes them out.
std::set<std::string> channelOnlyIds;
std::wstring channelVersionsNote;
void VersionDiagnostic(const std::string& text)
{
    if (privateDirectory.empty()) return;
    std::ofstream log(privateDirectory / "launcher.log", std::ios::app | std::ios::binary);
    if (log) log << "Versions: " << LogPrivacy::Redact(text) << '\n'; // public ids / booleans only, never signed URLs or account payloads
}
std::vector<Release> replacedStable;   // stable rows a channel release replaced (MergeChannelVersions)
void MergeChannelVersions()
{
    channelVersionsNote.clear();
    auto& releases = catalog.releases;
    releases.erase(std::remove_if(releases.begin(), releases.end(),
                                  [](const Release& r) { return channelOnlyIds.count(r.target.id) != 0; }), releases.end());
    channelOnlyIds.clear();
    // Stable entries that were replaced by a channel's available release come back first (channel change/reload).
    // Launcher 32 bug: after a catalogue reload (fresh stable list) the old originals were added again as
    // duplicates, and the switch found the grey duplicate first. Put back only ids that are not listed.
    for (auto& original : replacedStable)
        if (std::none_of(releases.begin(), releases.end(), [&](const Release& r) { return r.target.id == original.target.id; }))
            releases.push_back(std::move(original));
    replacedStable.clear();
    VersionDiagnostic(std::string("merge channel=") + ChannelName(wantedChannel) + " account=" + (accountStatus ? "1" : "0") +
        " test=" + (accountStatus && !accountStatus->test.is_null() ? "1" : "0") +
        " early=" + (accountStatus && !accountStatus->early.is_null() ? "1" : "0"));
    if (wantedChannel == Channel::Stable || !accountStatus) {
        if (wantedChannel != Channel::Stable) channelVersionsNote = Lang::T(L"バージョンの一覧がまだ届いていません。Discord にログインしているか見てください。", L"The version list is not here yet. See if you are logged in with Discord.");
        VersionDiagnostic(wantedChannel == Channel::Stable ? "skip: stable channel" : "skip: account status not ready");
        return;
    }
    const Json& doc = wantedChannel == Channel::Early ? accountStatus->early : accountStatus->test;
    if (doc.is_null()) { channelVersionsNote = Lang::T(L"バージョンの一覧を受け取れませんでした。ネットにつながっているか、Discord のロールが付いているか見てください。", L"Did not get the version list. See if you are online and still have your Discord role."); VersionDiagnostic("skip: selected channel catalogue missing"); return; }
    Catalog extra;
    try { extra = ParseCatalog(doc, SignedFileUrl); }
    catch (const std::exception&) { channelVersionsNote = Lang::T(L"バージョンの一覧が壊れています。「更新を確認」を押してください。", L"The version list is damaged. Press \"Check for updates\"."); VersionDiagnostic("skip: selected channel catalogue parse failed"); return; }
    for (const auto& release : extra.releases) {
        if (!release.available) { VersionDiagnostic("skip id=" + release.target.id + " reason=release unavailable"); continue; }
        const auto listed = std::find_if(releases.begin(), releases.end(), [&](const Release& r) { return r.target.id == release.target.id; });
        if (listed != releases.end()) {
            // launcher 31 log: 26.45.1 is in the stable catalogue as "not supported", so the test channel's
            // supported release was skipped and the row stayed grey. An unavailable stable entry is replaced.
            if (listed->available) { VersionDiagnostic("skip id=" + release.target.id + " reason=already listed"); continue; }
            replacedStable.push_back(*listed);
            releases.erase(listed);
            VersionDiagnostic("replaced unavailable stable id=" + release.target.id);
        }
        releases.push_back(release);
        channelOnlyIds.insert(release.target.id);
        VersionDiagnostic("added id=" + release.target.id);
    }
}

void Pick(int id)
{
    std::vector<wchar_t> path(32768);
    const std::wstring existing = Text(id);
    if (existing.size() < path.size()) std::copy(existing.begin(), existing.end(), path.begin());
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof dialog;
    dialog.hwndOwner = window;
    dialog.lpstrFile = path.data();
    dialog.nMaxFile = static_cast<DWORD>(path.size());
    dialog.lpstrFilter = Lang::T(L"Windowsプログラム (*.exe)\0*.exe\0\0", L"Windows programs (*.exe)\0*.exe\0\0");
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    const auto title = L"Minecraft " + Wide(selected.target.id) + Lang::T(L"のMinecraft.Windows.exe", L" Minecraft.Windows.exe");
    dialog.lpstrTitle = title.c_str();
    if (GetOpenFileNameW(&dialog))
    {
        SetWindowTextW(GetDlgItem(window, id), path.data());
        Save();
        Status(Lang::T(L"保存しました。Launch を押すと始まります。", L"Saved. Press Launch to start."));
    }
}

HANDLE Start(const fs::path& executable, const std::vector<std::wstring>& arguments,
             const fs::path& directory, const fs::path& logPath = {})
{
    std::wstring command = QuoteArg(executable.wstring());
    for (const auto& argument : arguments) command += L" " + QuoteArg(argument);
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    HANDLE log = INVALID_HANDLE_VALUE, nullInput = INVALID_HANDLE_VALUE;
    struct LogGuard {
        HANDLE& log; HANDLE& input;
        ~LogGuard() { if (log != INVALID_HANDLE_VALUE) CloseHandle(log); if (input != INVALID_HANDLE_VALUE) CloseHandle(input); }
    } logGuard{log, nullInput};
    if (!logPath.empty())
    {
        SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        log = CreateFileW(logPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &security, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        nullInput = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &security, OPEN_EXISTING, 0, nullptr);
        if (log == INVALID_HANDLE_VALUE || nullInput == INVALID_HANDLE_VALUE)
            throw std::runtime_error(Lang::T("準備処理のログを作成できません。", "Cannot create the preparation log."));
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdOutput = startup.hStdError = log;
        startup.hStdInput = nullInput;
    }
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, !logPath.empty(),
                        logPath.empty() ? 0 : CREATE_NO_WINDOW, nullptr, directory.c_str(), &startup, &process))
        throw std::runtime_error(Lang::T("プログラムを起動できません。Windowsエラー: ", "Cannot start the program. Windows error: ") + std::to_string(GetLastError()));
    CloseHandle(process.hThread);
    return process.hProcess;
}

// Match the executable's directory, including console builds.
// Denied access to a Minecraft process blocks replacement rather than assuming
// the game is stopped. Other accessible Minecraft instances are ignored.
DWORD GamePid(const fs::path& directory)
{
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) throw std::runtime_error(Lang::T("起動中のゲームを確認できません。", "Cannot check the running game."));
    struct SnapshotGuard { HANDLE handle; ~SnapshotGuard() { CloseHandle(handle); } } guard{snapshot};
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof entry;
    DWORD found = 0;
    if (!Process32FirstW(snapshot, &entry)) throw std::runtime_error(Lang::T("起動中のゲーム一覧を取得できません。", "Cannot get the list of running games."));
    do
    {
        const auto name = Lower(fs::path(entry.szExeFile).u8string());
        if (name != "minecraft.windows.exe" && name != "minecraft.windows.console.exe") continue;
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
        if (!process)
        {
            if (GetLastError() == ERROR_INVALID_PARAMETER) continue; // Already exited.
            throw std::runtime_error(Lang::T("Minecraftの確認に失敗しました。ゲームを終了して再試行してください。", "Checking Minecraft failed. Close the game and try again."));
        }
        std::vector<wchar_t> path(32768);
        DWORD length = static_cast<DWORD>(path.size());
        const bool read = QueryFullProcessImageNameW(process, 0, path.data(), &length) != FALSE;
        DWORD exitCode = STILL_ACTIVE;
        GetExitCodeProcess(process, &exitCode);
        CloseHandle(process);
        if (!read)
        {
            if (exitCode != STILL_ACTIVE) continue;
            throw std::runtime_error(Lang::T("Minecraftの実行パスを取得できません。ゲームを終了して再試行してください。", "Cannot get Minecraft's program path. Close the game and try again."));
        }
        std::error_code error;
        if (fs::equivalent(fs::path(std::wstring(path.data(), length)).parent_path(), directory, error))
        {
            if (found) throw std::runtime_error(Lang::T("同じ環境のMinecraftが複数起動しています。1つにしてください。", "Several Minecraft instances of the same install are running. Keep only one."));
            found = entry.th32ProcessID;
        }
        else if (error) throw std::runtime_error(Lang::T("Minecraftの導入先を比較できません。", "Cannot compare Minecraft install locations."));
    } while (Process32NextW(snapshot, &entry));
    if (GetLastError() != ERROR_NO_MORE_FILES)
        throw std::runtime_error(Lang::T("ゲーム一覧の確認が途中で失敗しました。再試行してください。", "Checking the game list failed partway. Try again."));
    return found;
}

struct WindowSearch { DWORD pid; HWND found; };
BOOL CALLBACK FindGameWindow(HWND handle, LPARAM parameter)
{
    auto& search = *reinterpret_cast<WindowSearch*>(parameter);
    DWORD pid = 0;
    GetWindowThreadProcessId(handle, &pid);
    wchar_t title[256]{};
    GetWindowTextW(handle, title, 256);
    if (pid == search.pid && IsWindowVisible(handle) && std::wstring(title) == L"Minecraft")
    {
        search.found = handle;
        return FALSE;
    }
    return TRUE;
}

bool Ready(DWORD pid)
{
    if (!pid) return false;
    WindowSearch search{pid, nullptr};
    EnumWindows(FindGameWindow, reinterpret_cast<LPARAM>(&search));
    if (!search.found) return false;
    MyClientIpc::Channel channel;
    if (!channel.Open(pid, false)) return false;
    const auto locked = channel.Lock(0);
    if (locked == WAIT_ABANDONED) { channel.Unlock(); return false; }
    if (locked != WAIT_OBJECT_0) return false;
    const bool valid = MyClientIpc::HasValidHeader(*channel.Data(), pid);
    channel.Unlock();
    return valid;
}

fs::path HudExecutable()
{
    return PlaceHud(packageRoot, privateDirectory / "hud", bundle, packageLocal, Sha256File);
}

// PrepareRuntime.ps1 (fetches the loader): beside the launcher when shipped in a folder, otherwise the copy
// built into the launcher, written to the private folder.
fs::path RuntimeScript()
{
    if (fs::is_regular_file(bundle / "PrepareRuntime.ps1")) return bundle / "PrepareRuntime.ps1";
    HRSRC found = FindResourceW(nullptr, L"PREPARERUNTIME", MAKEINTRESOURCEW(10));
    HGLOBAL loaded = found ? LoadResource(nullptr, found) : nullptr;
    const char* bytes = loaded ? static_cast<const char*>(LockResource(loaded)) : nullptr;
    const DWORD size = found ? SizeofResource(nullptr, found) : 0;
    if (!bytes || !size) throw std::runtime_error(Lang::T("ローダーの準備スクリプト（PrepareRuntime.ps1）が見つかりません。", "The loader preparation script (PrepareRuntime.ps1) was not found."));
    const std::string wanted(bytes, size);
    const auto path = privateDirectory / "PrepareRuntime.ps1";
    std::string current;
    if (fs::is_regular_file(path))
    {
        std::ifstream in(path, std::ios::binary);
        current.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    if (current != wanted)
    {
        fs::create_directories(privateDirectory);
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(wanted.data(), static_cast<std::streamsize>(wanted.size()));
        if (!out) throw std::runtime_error(Lang::T("ローダーの準備スクリプトを書き込めません。", "Cannot write the loader preparation script."));
    }
    return path;
}

void StartHud(DWORD pid)
{
    if (hudProcess)
    {
        if (WaitForSingleObject(hudProcess, 0) == WAIT_TIMEOUT && hudGamePid == pid)
        {
            Status(Lang::T(L"OriginX はもう動いています。ゲームで G を押すとメニューが開きます。", L"OriginX is already running. Press G in the game to open the menu."));
            Busy(State::Idle);
            return;
        }
        CloseHandle(hudProcess);
        hudProcess = nullptr;
    }
    const auto hud = HudExecutable();
    hudProcess = Start(hud, {L"--minecraft-pid=" + std::to_wstring(pid)}, hud.parent_path());
    hudGamePid = pid;
    Busy(State::Idle);
    Status(Lang::T(L"OriginX を起動しました。", L"OriginX started.") +
           (launchNote.empty() ? std::wstring{} : L"\r\n" + launchNote));
}

// Developer diagnostics of the DLL (client/GameImageDump.cpp, SignatureDump.cpp: the game image and the real
// addresses of the functions it looks up) run only when ORIGINX_DIAGNOSTICS=1 was set before the game started and
// the folder %LOCALAPPDATA%\\MyClient\\dumps exists. Making that folder is the user's whole part: the launcher
// then sets the variable for the game it starts (a child inherits it). Without the folder nothing changes.
void DiagnosticsEnvironment()
{
    std::error_code error;
    const bool wanted = fs::is_directory(privateDirectory / "dumps", error);
    SetEnvironmentVariableW(L"ORIGINX_DIAGNOSTICS", wanted ? L"1" : nullptr);
    if (wanted) PushLog(Lang::T(L"診断モードで起動します（dumps フォルダーがあるため）。結果は ", L"Starting in diagnostic mode (there is a dumps folder). Results are written to ") + (privateDirectory / "dumps").wstring() + Lang::T(L" に書かれます。", L"."), false, false);
}

// Remote stop in force (RemoteStop.h): OriginX is not injected or loaded, Minecraft itself is still started
// (the untouched exe of the chosen standalone version, else Windows' normal install), and the reason is shown.
// Returns false when nothing is stopped.
DWORD GamePidAny();
bool LaunchWithoutOriginX(bool standalone, const fs::path& directory)
{
    const auto text = RemoteStopText();
    if (text.empty()) return false;
    RemoteStopLog(std::string("launch without OriginX: ") + StopCauseName(StopFor(remoteStop, LauncherBuild)));
    std::wstring started;
    if (!GamePidAny())
    {
        if (standalone && !directory.empty())
        {
            UseOriginalExe(directory);
            if (gameProcess) { CloseHandle(gameProcess); gameProcess = nullptr; }
            CloseHandle(Start(directory / "Minecraft.Windows.exe", {}, directory));
        }
        else
        {
            const auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(window, L"open",
                L"shell:AppsFolder\\Microsoft.MinecraftUWP_8wekyb3d8bbwe!Game", nullptr, nullptr, SW_SHOWNORMAL));
            if (result <= 32) started = Lang::T(L"\r\nMinecraftを起動できませんでした。Xboxアプリから起動してください。", L"\r\nCould not start Minecraft. Start it from the Xbox app.");
        }
    }
    Busy(State::Idle);
    std::wstring shown = text;
    for (size_t at = 0; (at = shown.find(L'\n', at)) != std::wstring::npos; at += 2)
        if (at == 0 || shown[at - 1] != L'\r') shown.insert(at, 1, L'\r');
    Status(shown + started);
    return true;
}

void LaunchGame()
{
    DiagnosticsEnvironment();
    if (LaunchWithoutOriginX(false, {})) return;
    RequireExecutableVersion(pending.directory / "Minecraft.Windows.exe", launchTarget);
    RequireRuntime(pending.directory, packageRoot / "runtime.lock.json", launchTarget);
    const DWORD pid = GamePid(pending.directory);
    if (pid)
    {
        if (!Ready(pid))
            throw std::runtime_error(Lang::T("Minecraftが起動中です。OriginXを入れるには一度ゲームを終了してください。", "Minecraft is running. Close the game once to install OriginX."));
        StartHud(pid);
        return;
    }
    const auto backup = InstallMod(packageRoot / "mods/MyClientData", pending.directory, launchTarget);
    if (!backup.empty()) Status(Lang::T(L"以前のMODをバックアップしました:\r\n", L"Backed up your previous mods:\r\n") + backup.wstring());
    if (gameProcess) { CloseHandle(gameProcess); gameProcess = nullptr; }
    // The official PeEditor/PreLoader prepare the managed executable; no
    // external launcher, protocol activation or registration lookup is used.
    gameProcess = Start(pending.directory / "Minecraft.Windows.exe", {}, pending.directory);
    startedAt = GetTickCount64();
    Busy(State::Waiting);
    Status(Lang::T(L"Minecraftを起動しました。OriginXの準備ができるまで少しお待ちください…\r\n準備ができるとHUDを自動で起動します。", L"Started Minecraft. Please wait a moment while OriginX gets ready…\r\nThe HUD starts automatically when it is ready.") +
           (launchNote.empty() ? std::wstring{} : L"\r\n" + launchNote));
}

// Any running Minecraft.Windows.exe, regardless of its install folder.
DWORD GamePidAny()
{
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) throw std::runtime_error(Lang::T("起動中のゲームを確認できません。", "Cannot check the running game."));
    struct SnapshotGuard { HANDLE handle; ~SnapshotGuard() { CloseHandle(handle); } } guard{snapshot};
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof entry;
    DWORD found = 0;
    if (!Process32FirstW(snapshot, &entry)) throw std::runtime_error(Lang::T("起動中のゲーム一覧を取得できません。", "Cannot get the list of running games."));
    do
    {
        if (_wcsicmp(entry.szExeFile, L"Minecraft.Windows.exe") != 0) continue;
        if (found) throw std::runtime_error(Lang::T("Minecraftが複数起動しています。1つにしてください。", "Several Minecraft instances are running. Keep only one."));
        found = entry.th32ProcessID;
    } while (Process32NextW(snapshot, &entry));
    return found;
}

struct InjectResult { bool ok = false; std::string message; };

// Classic LoadLibraryW remote thread. Returns ok only if LoadLibraryW returned a module.
InjectResult InjectDll(DWORD pid, const fs::path& dll)
{
    InjectResult result;
    HANDLE process = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION |
                                 PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid);
    if (!process) { result.message = Lang::T("プロセスを開けません (Windowsエラー ", "Cannot open the process (Windows error ") + std::to_string(GetLastError()) + ")"; return result; }
    struct Guard { HANDLE h; ~Guard() { CloseHandle(h); } } guard{process};
    const std::wstring path = dll.wstring();
    const SIZE_T bytes = (path.size() + 1) * sizeof(wchar_t);
    void* remote = VirtualAllocEx(process, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) { result.message = Lang::T("メモリ確保に失敗 (Windowsエラー ", "Memory allocation failed (Windows error ") + std::to_string(GetLastError()) + ")"; return result; }
    SIZE_T written = 0;
    if (!WriteProcessMemory(process, remote, path.c_str(), bytes, &written) || written != bytes)
    {
        result.message = Lang::T("パスの書き込みに失敗 (Windowsエラー ", "Writing the path failed (Windows error ") + std::to_string(GetLastError()) + ")";
        VirtualFreeEx(process, remote, 0, MEM_RELEASE);
        return result;
    }
    const auto loadLibrary = reinterpret_cast<LPTHREAD_START_ROUTINE>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW")));
    HANDLE thread = loadLibrary ? CreateRemoteThread(process, nullptr, 0, loadLibrary, remote, 0, nullptr) : nullptr;
    if (!thread)
    {
        result.message = Lang::T("スレッド作成に失敗 (Windowsエラー ", "Creating the thread failed (Windows error ") + std::to_string(GetLastError()) + ")";
        VirtualFreeEx(process, remote, 0, MEM_RELEASE);
        return result;
    }
    const DWORD wait = WaitForSingleObject(thread, 30000);
    DWORD module = 0;
    GetExitCodeThread(thread, &module);
    CloseHandle(thread);
    if (wait == WAIT_OBJECT_0) VirtualFreeEx(process, remote, 0, MEM_RELEASE);
    if (wait != WAIT_OBJECT_0) result.message = Lang::T("30秒たっても読み込みが終わりませんでした", "Loading did not finish in 30 seconds");
    else if (!module) result.message = Lang::T("OriginXのファイルを読み込めませんでした。Windowsの必要な部品の不足、またはファイルのアクセス権を確認してください", "OriginX's file could not be loaded. Check for missing Windows components or file permissions");
    else result.ok = true;
    return result;
}

// A release that runs without LeviLamina (StandaloneWin.h): the untouched exe is started suspended, the DLL of
// the package is loaded into it, then the game goes on. Nothing is installed into the game's folder.
fs::path StandaloneDll() { return packageRoot / "mods/MyClientData/MyClientData.dll"; }

enum class GameCheck { Ok, Retry, Unsupported };
GameCheck CheckRunningGame(DWORD pid, std::string& message);
void GrantAppPackageAccess(const fs::path& directory);

// A Minecraft that is already running (OriginX's copy or the normal launch): OriginX's DLL is loaded into it the
// way OderSo does (user, 2026-12-19). Only a version the package supports; a second load is never made (Ready).
// What the game sets up at its start (the swap chain flags, options read at start) applies from the next start.
void LateAttach(DWORD pid)
{
    RequireStandaloneDll(StandaloneDll());
    std::string why;
    const GameCheck check = CheckRunningGame(pid, why);
    if (check != GameCheck::Ok)
        throw std::runtime_error(Lang::T("起動中のMinecraftには読み込めません: ", "Cannot load into the running Minecraft: ") + why);
    GrantAppPackageAccess(StandaloneDll().parent_path());
    LaunchTime("late load: checks done");
    const auto result = InjectDll(pid, StandaloneDll());
    if (!result.ok) throw std::runtime_error(Lang::T("起動中のMinecraftへの読み込みに失敗しました: ", "Loading into the running Minecraft failed: ") + result.message);
    LaunchTime("late load: DLL loaded");
    if (gameProcess) { CloseHandle(gameProcess); gameProcess = nullptr; }
    gameProcess = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    lateAttachPid = pid;
    startedAt = GetTickCount64();
    Busy(State::Waiting);
    Status(Lang::T(L"起動中のMinecraftにOriginXを読み込みました。接続を待っています…\r\n（起動時に設定する一部の機能は、次にOriginXから起動したときに有効になります）",
                   L"Loaded OriginX into the running Minecraft. Waiting for it to connect…\r\n(Some features set up at the game's start take effect from the next launch through OriginX.)"));
}

void LaunchStandalone()
{
    DiagnosticsEnvironment();
    if (LaunchWithoutOriginX(true, pending.directory)) return;
    LaunchTime("start of the standalone launch");
    DWORD pid = GamePid(pending.directory);
    if (!pid) pid = GamePidAny();
    LaunchTime("running game looked for");
    if (pid && !Ready(pid)) { LateAttach(pid); return; }
    if (pid)
    {
        if (!Ready(pid))
            throw std::runtime_error(Lang::T("Minecraftが起動中です。OriginXを読み込むには一度ゲームを終了してください。", "Minecraft is running. Close the game once to load OriginX."));
        StartHud(pid);
        return;
    }
    RequireStandaloneDll(StandaloneDll());
    LaunchTime("DLL checked");
    UseOriginalExe(pending.directory);
    LaunchTime("original game file in place");
    RequireExecutableVersion(pending.directory / "Minecraft.Windows.exe", launchTarget);
    LaunchTime("game version checked");
    if (gameProcess) { CloseHandle(gameProcess); gameProcess = nullptr; }
    const auto started = StartSuspendedWithDll(pending.directory / "Minecraft.Windows.exe", pending.directory, StandaloneDll(),
        [](DWORD target, const fs::path& dll) {
            LaunchTime("game process made (suspended)");
            const auto result = InjectDll(target, dll);
            LaunchTime("DLL loaded into the game; waiting for its load step");
            return result.ok ? std::string{} : result.message; });
    gameProcess = started.process;
    lateAttachPid = 0;
    LaunchTime("game started with the DLL");
    startedAt = GetTickCount64();
    Busy(State::Waiting);
    Status(std::wstring(Lang::T(L"Minecraftを起動しました。OriginXの準備ができるまで少しお待ちください…", L"Started Minecraft. Please wait a moment while OriginX gets ready…")) +
           (started.loadedSignal ? L"" : Lang::T(L"\r\nOriginX がまだ動いていません。もう少し待っても変わらない時は、ゲームを開き直してください。", L"\r\nOriginX has not started yet. If nothing happens, restart the game.")) +
           (launchNote.empty() ? std::wstring{} : L"\r\n" + launchNote));
}

// UWP/GDK processes cannot always load DLLs from a user folder; allow app packages to read it.
void GrantAppPackageAccess(const fs::path& directory)
{
    std::vector<wchar_t> systemPath(32768);
    const UINT length = GetSystemDirectoryW(systemPath.data(), static_cast<UINT>(systemPath.size()));
    if (!length || length >= systemPath.size()) return;
    const auto icacls = fs::path(std::wstring(systemPath.data(), length)) / "icacls.exe";
    HANDLE process = Start(icacls, {directory.wstring(), L"/grant", L"*S-1-15-2-1:(OI)(CI)(RX)",
                                    L"/grant", L"*S-1-15-2-2:(OI)(CI)(RX)", L"/T", L"/C", L"/Q"},
                           directory, privateDirectory / "icacls.log");
    WaitForSingleObject(process, 60000);
    CloseHandle(process);
}

// Checked just before injecting into a running Minecraft (GameImageCheck.h): its image in memory against the
// package's supported.json. Ok: inject. Retry: the image could not be read yet (a process that has just started).
GameCheck CheckRunningGame(DWORD pid, std::string& message)
{
    const auto tablePath = packageRoot / SupportedFile;
    SupportedImages table;
    try { table = ParseSupportedImages(ReadJson(tablePath)); }
    catch (const std::exception& error)
    {
        std::error_code ignored;
        message = UnsupportedGameMessage(nullptr, launchTarget.id, fs::exists(tablePath, ignored) ? error.what() :
            Lang::T("このパッケージには対応版の表（supported.json）がありません。「更新を確認」してからもう一度起動してください",
                    "this package has no supported version table (supported.json). Check for updates, then launch again"));
        return GameCheck::Unsupported;
    }
    HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!process) { message = Lang::T("起動中のMinecraftを読めません (", "Cannot read the running Minecraft (") + std::to_string(GetLastError()) + ")"; return GameCheck::Retry; }
    struct Close { HANDLE h; ~Close() { CloseHandle(h); } } close{process};
    HMODULE first = nullptr;
    DWORD needed = 0;
    if (!K32EnumProcessModulesEx(process, &first, sizeof first, &needed, LIST_MODULES_64BIT) || !first)
    {
        message = Lang::T("起動中のMinecraftの本体を読めません (", "Cannot read the running Minecraft's image (") + std::to_string(GetLastError()) + ")";
        return GameCheck::Retry;
    }
    const auto base = reinterpret_cast<uintptr_t>(first);
    const ImageReader read = [process, base](uint32_t rva, void* out, uint32_t size) {
        SIZE_T got = 0;
        return ReadProcessMemory(process, reinterpret_cast<LPCVOID>(base + rva), out, size, &got) && got == size;
    };
    const auto image = ReadGameImage(read);
    if (!image) { message = Lang::T("起動中のMinecraftの本体の形式を読めません", "Cannot read the format of the running Minecraft's image"); return GameCheck::Retry; }
    std::string why;
    const bool supported = ImageSupported(*image, table, why);
    if (!privateDirectory.empty())
    {
        std::ofstream log(privateDirectory / "launcher.log", std::ios::app | std::ios::binary);
        if (log) log << "Attach check: package " << table.gameVersion << ", game " << (image->fileVersion.empty() ? "?" : image->fileVersion)
                     << " " << Hex32(image->timestamp) << " " << Hex32(image->sizeOfImage) << ": " << (supported ? "supported" : "not supported (" + why + ")") << '\n';
    }
    if (supported) return GameCheck::Ok;
    message = UnsupportedGameMessage(&*image, table.gameVersion, why);
    return GameCheck::Unsupported;
}

void LaunchAttach()
{
    DiagnosticsEnvironment();
    if (LaunchWithoutOriginX(false, {})) return;
    const bool standalone = launchTarget.standalone;
    if (standalone) RequireStandaloneDll(StandaloneDll());
    else RequireAttachRuntime(attachDir, packageRoot / "runtime.lock.json", launchTarget);
    const DWORD pid = GamePidAny();
    if (pid && Ready(pid)) { StartHud(pid); return; }
    if (!standalone)
    {
        const auto backup = InstallMod(packageRoot / "mods/MyClientData", attachDir, launchTarget);
        if (!backup.empty()) Status(Lang::T(L"以前のMODをバックアップしました:\r\n", L"Backed up your previous mods:\r\n") + backup.wstring());
    }
    GrantAppPackageAccess(standalone ? StandaloneDll().parent_path() : attachDir);
    injectedPid = seenPid = 0;
    seenAt = 0;
    injectFails = 0;
    startedAt = GetTickCount64();
    if (!pid)
    {
        const auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(window, L"open",
            L"shell:AppsFolder\\Microsoft.MinecraftUWP_8wekyb3d8bbwe!Game", nullptr, nullptr, SW_SHOWNORMAL));
        if (result <= 32)
            throw std::runtime_error(Lang::T("Minecraftを起動できません。Xboxアプリから一度起動できるか確認してください。(ShellExecute ", "Cannot start Minecraft. Check that it starts once from the Xbox app. (ShellExecute ") + std::to_string(result) + ")");
        Status(Lang::T(L"Minecraftを起動しました。このあとOriginXを読み込みます…\r\n準備ができるとHUDを自動で起動します。", L"Started Minecraft. OriginX is loaded next…\r\nThe HUD starts automatically when it is ready.") +
               (launchNote.empty() ? std::wstring{} : L"\r\n" + launchNote));
    }
    else Status(Lang::T(L"起動中のMinecraftにOriginXを読み込んでいます…", L"Loading OriginX into the running Minecraft…"));
    Busy(State::Attaching);
}

void ApplyAttach(const fs::path& source)
{
    // Only MicrosoftGame.config is read; the protected executable is never opened.
    pending = ResolveGame(source, launchTarget, false);
    attachMode = true;
    attachDir = privateDirectory / "attach" / fs::u8path(selected.target.id);
    fs::create_directories(attachDir);
    const auto marker = attachDir / "MyClient-game.json";
    if (!fs::exists(marker))
    {
        std::ofstream output(marker, std::ios::binary);
        output << Json{{"owner", "MyClient"}, {"schemaVersion", 1}, {"mode", "attach"}}.dump(2);
        output.close();
        if (!output) throw std::runtime_error(Lang::T("OriginXのフォルダーの情報を保存できません。", "Cannot save the information of OriginX's folder."));
    }
    if (launchTarget.standalone) { LaunchAttach(); return; }   // no loader to prepare: the DLL itself is loaded
    bool ready = false;
    try { RequireAttachRuntime(attachDir, packageRoot / "runtime.lock.json", launchTarget); ready = true; }
    catch (const std::exception&) { /* First use or interrupted preparation. */ }
    if (ready) { LaunchAttach(); return; }
    std::vector<wchar_t> systemPath(32768);
    const UINT length = GetSystemDirectoryW(systemPath.data(), static_cast<UINT>(systemPath.size()));
    if (!length || length >= systemPath.size()) throw std::runtime_error(Lang::T("Windowsのシステムフォルダーを取得できません。", "Cannot get the Windows system folder."));
    const auto powershell = fs::path(std::wstring(systemPath.data(), length)) / "WindowsPowerShell/v1.0/powershell.exe";
    installer = Start(powershell,
        {L"-NoLogo", L"-NoProfile", L"-NonInteractive", L"-ExecutionPolicy", L"Bypass", L"-File",
         RuntimeScript().wstring(), L"-ManifestPath", (packageRoot / "runtime.lock.json").wstring(),
         L"-ExpectedGameVersion", Wide(launchTarget.runtimeGame), L"-ExpectedLoaderVersion", Wide(launchTarget.loader),
         L"-GameDirectory", attachDir.wstring(), L"-CacheDirectory", (privateDirectory / "cache").wstring(), L"-Attach"},
         attachDir, privateDirectory / "runtime-setup.log");
    Busy(State::Installing);
    BeginProgress();
    Status(Lang::T(L"必要なファイルをダウンロードしています（ゲーム本体は変えません）。\r\n初めての時だけ、少し時間がかかります。", L"Downloading the files it needs (the game itself is not changed).\r\nThis takes a while only the first time."));
}

void PrepareRuntimeOrLaunch()
{
    if (launchTarget.standalone) { LaunchStandalone(); return; }   // no loader to prepare, the exe stays as it is
    RequireExecutableVersion(pending.directory / "Minecraft.Windows.exe", launchTarget);
    if (GamePid(pending.directory)) throw std::runtime_error(Lang::T("ローダーの導入前にMinecraftを終了してください。", "Close Minecraft before installing the loader."));
    bool ready = false;
    try { RequireRuntime(pending.directory, packageRoot / "runtime.lock.json", launchTarget); ready = true; }
    catch (const std::exception&) { /* First use or interrupted preparation. */ }
    if (ready) { LaunchGame(); return; }
    const auto originalImports = ImportedDlls(pending.directory / "MyClient-original.exe");
    if (originalImports.count("preloader.dll") || originalImports.count("levilauncher.dll"))
        throw std::runtime_error(Lang::T("保存した元のゲーム本体が変更されています。公式インストール元から準備し直してください。", "The saved original game has been modified. Prepare it again from the official install."));
    std::vector<wchar_t> systemPath(32768);
    const UINT length = GetSystemDirectoryW(systemPath.data(), static_cast<UINT>(systemPath.size()));
    if (!length || length >= systemPath.size()) throw std::runtime_error(Lang::T("Windowsのシステムフォルダーを取得できません。", "Cannot get the Windows system folder."));
    const auto powershell = fs::path(std::wstring(systemPath.data(), length)) / "WindowsPowerShell/v1.0/powershell.exe";
    installer = Start(powershell,
        {L"-NoLogo", L"-NoProfile", L"-NonInteractive", L"-ExecutionPolicy", L"Bypass", L"-File",
         RuntimeScript().wstring(), L"-ManifestPath", (packageRoot / "runtime.lock.json").wstring(),
         L"-ExpectedGameVersion", Wide(launchTarget.runtimeGame), L"-ExpectedLoaderVersion", Wide(launchTarget.loader),
         L"-GameDirectory", pending.directory.wstring(), L"-CacheDirectory", (privateDirectory / "cache").wstring()},
         pending.directory, privateDirectory / "runtime-setup.log");
    Busy(State::Installing);
    BeginProgress();
    Status(Lang::T(L"必要なファイルをダウンロードしています。初めての時だけ、少し時間がかかります。\r\n終わると Minecraft が始まります。", L"Downloading the files it needs. This takes a while only the first time.\r\nMinecraft starts when it is done."));
}

bool FindInstalledGame(bool quiet);

void ApplyClient()
{
    Save();
    attachMode = false;
    // GDK saves are still shared; prevent concurrent managed instances.
    const auto games = privateDirectory / "game";
    if (fs::is_directory(games))
        for (const auto& entry : fs::directory_iterator(games))
            if (entry.is_directory() && entry.path().filename() != selected.target.id && GamePid(entry.path()))
                throw std::runtime_error(Lang::T("別バージョンのMinecraftを終了してから切り替えてください。", "Close the other version of Minecraft before switching."));
    RequireMod(packageRoot / "mods/MyClientData", launchTarget);
    RequireX64Pe(HudExecutable());
    const auto destination = privateDirectory / "game" / selected.target.id;
    if (fs::exists(destination))
    {
        pending = PrepareManagedGame({}, destination, launchTarget);
        SetWindowTextW(GetDlgItem(window, Game), (destination / "Minecraft.Windows.exe").c_str());
        Save();
        const DWORD pid = GamePid(pending.directory);
        if (pid)
        {
            if (!Ready(pid)) throw std::runtime_error(Lang::T("Minecraftが起動中です。準備や更新の前にゲームを終了してください。", "Minecraft is running. Close the game before preparing or updating."));
            StartHud(pid);
            return;
        }
        PrepareRuntimeOrLaunch();
        return;
    }
    fs::path source(Text(Game));
    if (source.empty() || Lower(source.filename().u8string()) != "minecraft.windows.exe")
    {
        if (FindInstalledGame(true)) source = fs::path(Text(Game));
    }
    // Xbox-app (GDK) installs protect the executable: copying it is impossible, so attach instead.
    std::error_code existsError;
    if (!source.empty() && fs::exists(source, existsError) && ProbeRead(source) == ERROR_ACCESS_DENIED)
    {
        ApplyAttach(source);
        return;
    }
    const auto instance = ResolveGame(source, launchTarget);
    RequireExecutableVersion(source, launchTarget);
    if (GamePid(instance.directory)) throw std::runtime_error(Lang::T("ゲーム本体をコピーする前にMinecraftを終了してください。", "Close Minecraft before copying the game."));
    Busy(State::Preparing);
    copyDone = 0;
    copyTotal = 0;
    BeginProgress();
    Status(Lang::T(L"Minecraftを自作ソフト用のフォルダーへコピーしています…\r\n初回は時間とゲーム本体分の空き容量が必要です。", L"Copying Minecraft to the folder for third-party software…\r\nThe first time takes a while and needs free space for a copy of the game."));
    const auto target = launchTarget;
    preparation = std::thread([source, destination, target] {
        auto result = new PreparationResult;
        try
        {
            result->instance = PrepareManagedGame(source, destination, target,
                [](unsigned long long done, unsigned long long total) { copyDone = done; copyTotal = total; });
        }
        catch (const std::exception& error) { result->error = error.what(); }
        if (!PostMessageW(window, PreparedMessage, 0, reinterpret_cast<LPARAM>(result))) delete result;
    });
}

void LaunchIfChecked();
void Tick()
{
    if (offerRunning && offer == Offer::Launcher && readyLauncher.empty())   // Update pressed before the download was done
        progressPercent = launcherBytes ? static_cast<int>(std::min<uint64_t>(launcherGot * 100 / launcherBytes, 100)) : 0;
    LaunchIfChecked();   // the check ran out of time
    if (state == State::Installing)
    {
        const DWORD wait = WaitForSingleObject(installer, 0);
        if (wait == WAIT_TIMEOUT) { PollProgress(); return; }
        PollProgress();
        EndProgress();
        DWORD exitCode = 1;
        GetExitCodeProcess(installer, &exitCode);
        CloseHandle(installer);
        installer = nullptr;
        Busy(State::Idle);
        if (wait != WAIT_OBJECT_0 || exitCode)
            throw std::runtime_error(Lang::T("ローダーの準備に失敗しました。ログを開いて確認してください。終了コード: ", "Preparing the loader failed. Open the log to check. Exit code: ") + std::to_string(exitCode));
        if (attachMode) LaunchAttach(); else LaunchGame();
    }
    else if (state == State::Preparing)
    {
        PollCopyProgress();
    }
    else if (state == State::Switching)
    {
        PollSwitchProgress();
    }
    else if (state == State::Attaching)
    {
        const DWORD pid = GamePidAny();
        if (Ready(pid)) { StartHud(pid); return; }
        const ULONGLONG now = GetTickCount64();
        if (pid && injectedPid != pid)
        {
            if (seenPid != pid) { seenPid = pid; seenAt = now; }
            std::string checkMessage;
            const GameCheck check = now - seenAt >= 1500 ? CheckRunningGame(pid, checkMessage) : GameCheck::Retry;
            if (check == GameCheck::Unsupported)
            {
                // Nothing is injected (release-checklist 2026-11-20, item 3): the game keeps running without OriginX.
                Busy(State::Idle);
                throw std::runtime_error(checkMessage);
            }
            if (now - seenAt >= 1500 && check == GameCheck::Retry)
            {
                if (++injectFails >= 20)
                {
                    Busy(State::Idle);
                    throw std::runtime_error(Lang::T("起動中のMinecraftの版を確かめられないため、読み込みませんでした: ", "Could not check the running Minecraft's version, so nothing was loaded: ") + checkMessage);
                }
            }
            else if (now - seenAt >= 1500 && !RemoteStopText().empty())
            {
                LaunchWithoutOriginX(false, {});   // the game is running already: nothing injected, the reason shown
                return;
            }
            else if (now - seenAt >= 1500)
            {
                const auto result = InjectDll(pid, launchTarget.standalone ? StandaloneDll() : attachDir / "PreLoader.dll");
                if (result.ok)
                {
                    injectedPid = pid;
                    Status(launchTarget.standalone ? Lang::T(L"OriginXを読み込みました。準備ができるまで少しお待ちください…", L"Loaded OriginX. Please wait a moment while it gets ready…")
                                                      : Lang::T(L"OriginXを読み込みました。準備ができるまで少しお待ちください…", L"Loaded OriginX. Please wait a moment while it gets ready…"));
                }
                else if (++injectFails >= 20)
                {
                    Busy(State::Idle);
                    throw std::runtime_error(Lang::T("OriginXを読み込めませんでした: ", "Could not load OriginX: ") + result.message);
                }
                else if (injectFails == 1 || injectFails % 5 == 0)
                    Status(Lang::T(L"もう一度読み込んでいます (", L"Loading again (attempt ") + std::to_wstring(injectFails) + Lang::T(L"回目): ", L"): ") + Wide(result.message));
            }
        }
        if (now - startedAt > 180000)
        {
            Busy(State::Idle);
            Status(injectedPid ?
                Lang::T(L"OriginX が動いていないようです。\r\nゲームを閉じて、もう一度起動してください。", L"OriginX does not seem to be running.\r\nClose the game and launch again.") :
                Lang::T(L"Minecraft が見つかりませんでした。Xbox アプリから起動できるか試してください。", L"Could not find Minecraft. See if it starts from the Xbox app."));
        }
    }
    else if (state == State::Waiting)
    {
        if (lateAttachPid)
        {   // a late load: watch that process; when it ends, the launcher can load again (user, 2026-12-19)
            if (gameProcess && WaitForSingleObject(gameProcess, 0) == WAIT_OBJECT_0)
            {
                lateAttachPid = 0;
                Busy(State::Idle);
                Status(Lang::T(L"Minecraftが終了しました。もう一度起動・読み込みできます。", L"Minecraft closed. You can launch or load again."));
                return;
            }
            if (Ready(lateAttachPid)) { LaunchTime("DLL connected (late load)"); const DWORD p = lateAttachPid; lateAttachPid = 0; StartHud(p); return; }
            if (GetTickCount64() - startedAt > 60000)
            {
                lateAttachPid = 0;
                Busy(State::Idle);
                Status(Lang::T(L"OriginX が動いていないようです。ゲームを閉じて、もう一度起動してください。", L"OriginX does not seem to be running. Close the game and launch again."));
            }
            return;
        }
        const DWORD pid = GamePid(pending.directory);
        if (Ready(pid)) { LaunchTime("DLL connected"); StartHud(pid); return; }
        if (!pid && gameProcess && WaitForSingleObject(gameProcess, 0) == WAIT_OBJECT_0)
        {
            DWORD exitCode = 0;
            GetExitCodeProcess(gameProcess, &exitCode);
            Busy(State::Idle);
            throw std::runtime_error(Lang::T("Minecraftが接続前に終了しました。Windowsエラー/終了コード: ", "Minecraft exited before connecting. Windows error / exit code: ") + std::to_string(exitCode) +
                Lang::T("。Xboxアプリでの起動、Gaming Services・GameInput・VC++ランタイムを確認してください。", ". Check launching from the Xbox app, Gaming Services, GameInput and the VC++ runtime."));
        }
        if (GetTickCount64() - startedAt > 120000)
        {
            Busy(State::Idle);
            Status(Lang::T(L"OriginX が動いていないようです。\r\nゲームを開いたまま Launch を押すと、もう一度調べます。", L"OriginX does not seem to be running.\r\nWith the game open, press Launch to check again."));
        }
    }
}

int Px(int value) { return MulDiv(value, dpi, 96); }

// One owner-drawn button. Also used to draw a picture of a button while the pages slide
// (the real controls are hidden then). `under` is the colour behind its rounded corners.
void DrawButtonFace(HDC dc, RECT area, const wchar_t* label, UINT id, bool disabled, bool pressed, bool focus, COLORREF under)
{
    const bool primary = id == Apply;
    const COLORREF fill = disabled ? ColDisabled : primary ? (pressed ? ColAccentDown : ColAccent)
                                                          : (pressed ? ColSecondaryDown : ColSecondary);
    const COLORREF edge = disabled ? ColDisabled : primary ? fill : ColBorder;
    HBRUSH underBrush = CreateSolidBrush(under);
    FillRect(dc, &area, underBrush);
    DeleteObject(underBrush);
    if (primary)
    {
        // Launch: smooth rounded corners (2026-11 redesign); v2 a larger radius and a light rim.
        SmoothBox(dc, area, Sc(16), fill, disabled ? fill : RGB(120, 165, 255), !disabled);
        if (focus && !disabled) SmoothBox(dc, RECT{area.left + Px(3), area.top + Px(3), area.right - Px(3), area.bottom - Px(3)}, Px(8), fill, ColAccentHi, true);
    }
    HPEN pen = CreatePen(PS_SOLID, 1, edge);
    HBRUSH brush = CreateSolidBrush(fill);
    HGDIOBJ oldPen = SelectObject(dc, pen), oldBrush = SelectObject(dc, brush);
    if (!primary) RoundRect(dc, area.left, area.top, area.right - 1, area.bottom - 1, Px(12), Px(12));
    if (focus && !disabled && !primary)
    {
        HPEN ring = CreatePen(PS_SOLID, 1, ColAccentHi);
        SelectObject(dc, ring);
        SelectObject(dc, GetStockObject(NULL_BRUSH));
        RoundRect(dc, area.left + Px(3), area.top + Px(3), area.right - 1 - Px(3), area.bottom - 1 - Px(3), Px(8), Px(8));
        SelectObject(dc, pen);
        DeleteObject(ring);
    }
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
    DeleteObject(brush);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, disabled ? ColDisabledText : primary ? RGB(255, 255, 255) : ColText);
    HGDIOBJ oldFont = SelectObject(dc, primary ? boldFont : font);
    if (pressed) OffsetRect(&area, 0, Px(1));
    if (id == HomeSettings)
    {
        // Gear glyph before the label, like the play triangle on Launch.
        RECT measure = area;
        DrawTextW(dc, label, -1, &measure, DT_CALCRECT | DT_SINGLELINE);
        const int textWidth = measure.right - measure.left, glyph = Px(18), gap = Px(10);
        const int left = area.left + (area.right - area.left - (glyph + gap + textWidth)) / 2;
        RECT icon{left, area.top, left + glyph, area.bottom};
        HGDIOBJ previous = SelectObject(dc, symFont);
        DrawTextW(dc, L"\u2699", -1, &icon, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, previous);
        RECT text{left + glyph + gap, area.top, area.right, area.bottom};
        DrawTextW(dc, label, -1, &text, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    else if (primary && wcscmp(label, L"Launch") == 0 && launchFont)
    {
        // v2: a play triangle, then "LAUNCH" and under it the version OriginX starts.
        const std::wstring big = L"LAUNCH", sub = L"OriginX " + Wide(selected.target.id);
        SIZE bigSize{}, subSize{};
        SelectObject(dc, launchFont);
        GetTextExtentPoint32W(dc, big.c_str(), static_cast<int>(big.size()), &bigSize);
        SelectObject(dc, launchSubFont);
        GetTextExtentPoint32W(dc, sub.c_str(), static_cast<int>(sub.size()), &subSize);
        const int textWidth = std::max(bigSize.cx, subSize.cx), tri = Sc(24), gap = Sc(16);
        const int left = area.left + (area.right - area.left - (tri + gap + textWidth)) / 2;
        const int mid = (area.top + area.bottom) / 2;
        POINT points[3] = {{left, mid - tri / 2 - 1}, {left, mid + tri / 2 + 1}, {left + tri, mid}};
        HBRUSH white = CreateSolidBrush(disabled ? ColDisabledText : RGB(255, 255, 255));
        HGDIOBJ ob = SelectObject(dc, white), op = SelectObject(dc, GetStockObject(NULL_PEN));
        Polygon(dc, points, 3);
        SelectObject(dc, op);
        SelectObject(dc, ob);
        DeleteObject(white);
        const int block = bigSize.cy + subSize.cy;
        RECT top{left + tri + gap, mid - block / 2, area.right, mid - block / 2 + bigSize.cy};
        SelectObject(dc, launchFont);
        DrawTextW(dc, big.c_str(), -1, &top, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
        RECT bottom{top.left, top.bottom, area.right, top.bottom + subSize.cy};
        SelectObject(dc, launchSubFont);
        SetTextColor(dc, disabled ? ColDisabledText : RGB(219, 231, 255));
        DrawTextW(dc, sub.c_str(), -1, &bottom, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
    }
    else if (primary && wcscmp(label, L"Launch") == 0)
    {
        // Play triangle drawn by hand so it does not depend on the font having the glyph.
        RECT measure = area;
        DrawTextW(dc, label, -1, &measure, DT_CALCRECT | DT_SINGLELINE);
        const int textWidth = measure.right - measure.left, tri = Px(13), gap = Px(12);
        const int left = area.left + (area.right - area.left - (tri + gap + textWidth)) / 2;
        const int mid = (area.top + area.bottom) / 2;
        POINT points[3] = {{left, mid - tri / 2 - 1}, {left, mid + tri / 2 + 1}, {left + tri, mid}};
        HBRUSH white = CreateSolidBrush(disabled ? ColDisabledText : RGB(255, 255, 255));
        HGDIOBJ ob = SelectObject(dc, white), op = SelectObject(dc, GetStockObject(NULL_PEN));
        Polygon(dc, points, 3);
        SelectObject(dc, op);
        SelectObject(dc, ob);
        DeleteObject(white);
        RECT text{left + tri + gap, area.top, area.right, area.bottom};
        DrawTextW(dc, label, -1, &text, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    else
        DrawTextW(dc, label, -1, &area, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, oldFont);
}

// Home buttons sit on the sky, the others on a panel.
COLORREF ButtonUnder(UINT id, int middleY)
{
    (void)middleY;
    return id == Apply ? RGB(16, 17, 20) : ColPanel;
}

void DrawButton(const DRAWITEMSTRUCT& item)
{
    wchar_t label[128]{};
    GetWindowTextW(item.hwndItem, label, 127);
    POINT middle{0, (item.rcItem.top + item.rcItem.bottom) / 2};
    MapWindowPoints(item.hwndItem, window, &middle, 1);
    DrawButtonFace(item.hDC, item.rcItem, label, item.CtlID, (item.itemState & ODS_DISABLED) != 0,
                   (item.itemState & ODS_SELECTED) != 0, (item.itemState & ODS_FOCUS) != 0, ButtonUnder(item.CtlID, middle.y));
}
HWND Control(const wchar_t* type, const wchar_t* text, int x, int y, int w, int h,
             int id = 0, DWORD style = 0, bool large = false, bool visible = true)
{
    HWND handle = CreateWindowExW(0, type, text, WS_CHILD | (visible ? WS_VISIBLE : 0) | style,
        Sc(x), Sc(y), Sc(w), Sc(h), window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
    if (!handle) throw std::runtime_error(Lang::T("画面を作成できません。", "Cannot create the window."));
    SendMessageW(handle, WM_SETFONT, reinterpret_cast<WPARAM>(large ? heading : font), TRUE);
    return handle;
}

// Candidate Minecraft.Windows.exe files: the running game first, then every XboxGames
// folder on local drives. Nothing is modified; each candidate is validated by ResolveGame.
std::wstring searchReport;   // where GameCandidates() looked (shown when nothing is found)

std::vector<fs::path> GameCandidates()
{
    std::vector<fs::path> list;
    searchReport.clear();
    const auto managedRoot = Lower(privateDirectory.u8string());
    const auto add = [&](const fs::path& path) {
        // Protected (Xbox app) installs: the file exists but cannot be opened.
        const DWORD attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES && GetLastError() != ERROR_ACCESS_DENIED) return;
        if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY)) return;
        if (Lower(path.u8string()).rfind(managedRoot, 0) == 0) return; // our own private copy
        std::error_code error;
        for (const auto& known : list)
            if (Lower(known.u8string()) == Lower(path.u8string())) return;
        list.push_back(path);
    };
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot != INVALID_HANDLE_VALUE)
    {
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof entry;
        for (BOOL ok = Process32FirstW(snapshot, &entry); ok; ok = Process32NextW(snapshot, &entry))
        {
            if (_wcsicmp(entry.szExeFile, L"Minecraft.Windows.exe") != 0) continue;
            const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
            if (!process) continue;
            std::vector<wchar_t> buffer(32768);
            DWORD size = static_cast<DWORD>(buffer.size());
            if (QueryFullProcessImageNameW(process, 0, buffer.data(), &size))
                add(fs::path(std::wstring(buffer.data(), size)));
            CloseHandle(process);
        }
        CloseHandle(snapshot);
    }
    const DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; ++i)
    {
        if (!(drives & (1u << i))) continue;
        const std::wstring root = std::wstring(1, static_cast<wchar_t>(L'A' + i)) + L":\\";
        const UINT type = GetDriveTypeW(root.c_str());
        if (type != DRIVE_FIXED && type != DRIVE_REMOVABLE) continue;
        std::error_code error;
        const fs::path xbox = fs::path(root) / L"XboxGames";
        const bool exists = fs::is_directory(xbox, error);
        searchReport += root + L"XboxGames: " + (exists ? Lang::T(L"あり", L"yes") : Lang::T(L"なし", L"no")) + L"\r\n";
        error.clear();
        for (fs::directory_iterator it(xbox, error), end; !error && it != end; it.increment(error))
        {
            searchReport += L"  - " + it->path().filename().wstring() + L"\r\n";
            add(it->path() / L"Content" / L"Minecraft.Windows.exe");
        }
    }
    // Installed-package registry (current user): covers installs outside XboxGames.
    HKEY packages = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
            L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages",
            0, KEY_READ, &packages) == ERROR_SUCCESS)
    {
        wchar_t name[512];
        for (DWORD index = 0;; ++index)
        {
            DWORD length = 512;
            if (RegEnumKeyExW(packages, index, name, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
            if (_wcsnicmp(name, L"Microsoft.MinecraftUWP_", 23) != 0) continue;
            wchar_t folder[2048]{};
            DWORD size = sizeof folder;
            if (RegGetValueW(packages, name, L"PackageRootFolder", RRF_RT_REG_SZ, nullptr, folder, &size) != ERROR_SUCCESS) continue;
            searchReport += std::wstring(Lang::T(L"パッケージ: ", L"Package: ")) + folder + L"\r\n";
            add(fs::path(folder) / L"Content" / L"Minecraft.Windows.exe");
            add(fs::path(folder) / L"Minecraft.Windows.exe");
        }
        RegCloseKey(packages);
    }
    else searchReport += Lang::T(L"パッケージ情報: 読み取れません\r\n", L"Package info: unreadable\r\n");
    // Versions installed by LeviLauncher (unprotected copies, one folder per version).
    try
    {
        for (const auto& root : LeviLauncherVersionRoots(KnownFolder(FOLDERID_RoamingAppData)))
        {
            std::error_code error;
            if (!fs::is_directory(root, error)) continue;
            searchReport += L"LeviLauncher: " + root.wstring() + L"\r\n";
            for (fs::directory_iterator it(root, error), end; !error && it != end; it.increment(error))
                add(it->path() / L"Minecraft.Windows.exe");
        }
    }
    catch (const std::exception&) { searchReport += Lang::T(L"LeviLauncher: 読み取れません\r\n", L"LeviLauncher: unreadable\r\n"); }
    // Folders added with "フォルダーを追加…".
    for (const auto& folder : imports)
    {
        if (!folder.is_string()) continue;
        const auto path = fs::u8path(folder.get<std::string>());
        searchReport += Lang::T(L"追加したフォルダー: ", L"Added folder: ") + path.wstring() + L"\r\n";
        add(path / L"Minecraft.Windows.exe");
        add(path / L"Content" / L"Minecraft.Windows.exe");
    }
    return list;
}

// Which versions are on this PC: every candidate install plus MyClient's own copies.
void ScanInstalled()
{
    installedGames.clear();
    for (const auto& candidate : GameCandidates())
    {
        const auto id = InstalledVersion(candidate.parent_path());
        if (!id.empty() && !installedGames.count(id)) installedGames[id] = candidate;
    }
    std::error_code error;
    for (fs::directory_iterator it(privateDirectory / "game", error), end; !error && it != end; it.increment(error))
    {
        const auto id = InstalledVersion(it->path());
        if (!id.empty()) installedGames[id] = it->path() / "Minecraft.Windows.exe";
    }
}

bool FindInstalledGame(bool quiet)
{
    std::string lastError;
    size_t checked = 0;
    for (const auto& candidate : GameCandidates())
    {
        ++checked;
        try
        {
            ResolveGame(candidate, selected.target);
            SetWindowTextW(GetDlgItem(window, Game), candidate.c_str());
            Status(L"Minecraft " + Wide(selected.target.id) + Lang::T(L" が見つかりました。\r\nLaunch を押すと始まります。", L" found.\r\nPress Launch to start."));   // the folder is in Settings
            return true;
        }
        catch (const std::exception& error)
        {
            lastError = error.what();
            // Xbox-app (GDK) installs are protected: the exe cannot be opened, but the
            // folder's MicrosoftGame.config can. Accept it; "適用して起動" then uses attach mode.
            if (ProbeRead(candidate) == ERROR_ACCESS_DENIED)
            {
                try
                {
                    ResolveGame(candidate, selected.target, false);
                    SetWindowTextW(GetDlgItem(window, Game), candidate.c_str());
                    Status(L"Minecraft " + Wide(selected.target.id) + Lang::T(L" が見つかりました。\r\nLaunch を押すと始まります。", L" found.\r\nPress Launch to start."));   // the folder is in Settings
                    return true;
                }
                catch (const std::exception& inner) { lastError = inner.what(); }
            }
        }
    }
    if (!quiet)
    {
        std::wstring message = L"Minecraft " + Wide(selected.target.id) + Lang::T(L"が見つかりませんでした。", L": could not find the game automatically.");
        if (checked) message += Lang::T(L"\r\n見つけた物を調べた結果: ", L"\r\nResults for the games found: ") + Wide(lastError);
        else message += Lang::T(L"\r\nXboxGamesフォルダーや起動中のMinecraftが見つかりません。「選択…」で指定してください。\r\n確認した場所:\r\n", L"\r\nNo XboxGames folder or running Minecraft was found. Set it with \"Select…\".\r\nPlaces checked:\r\n") +
                        (searchReport.empty() ? std::wstring(Lang::T(L"(なし)", L"(none)")) : searchReport);
        Status(message);
    }
    return false;
}

void SelectVersion()
{
    const auto index = SendDlgItemMessageW(window, Version, CB_GETCURSEL, 0, 0);
    if (index < 0 || static_cast<size_t>(index) >= catalog.releases.size()) return;
    selected = catalog.releases[static_cast<size_t>(index)];
    launchTarget = selected.target;   // until a fetched package says otherwise (PackageMessage)
    fs::path path = fs::u8path(sources.value(selected.target.id, std::string{}));
    const auto managed = privateDirectory / "game" / selected.target.id / "Minecraft.Windows.exe";
    if (fs::is_regular_file(managed)) path = managed;
    if (!path.empty() && Lower(path.filename().u8string()) != "minecraft.windows.exe") path.clear();
    SetWindowTextW(GetDlgItem(window, Game), path.c_str());
    EnableWindow(GetDlgItem(window, Apply), selected.available);
    UpdateLaunchGate();
    EnableWindow(GetDlgItem(window, PickGame), selected.available);
    EnableWindow(GetDlgItem(window, AutoDetect), selected.available);
    // Always look for an installed game quietly, so a stale saved path (for example the
    // normal install after the version was switched with another tool) is replaced by
    // the install that matches the selected version. A found install is validated for it.
    const bool detected = selected.available && !fs::is_regular_file(managed) && FindInstalledGame(true);
    if (!detected)
        Status(selected.available ? Lang::T(L"この版で起動できます。", L"This version is ready to launch.") : Wide(selected.reason));
}

// The version to stand on when the list or Windows' answer arrives: the player's own choice, or the one a first start finds.
std::string VersionToShow()
{
    if (!versionUnchosen) return selected.target.id;
    std::vector<std::string> supported, installed;
    for (const auto& release : catalog.releases) if (release.available) supported.push_back(release.target.id);
    for (const auto& entry : installedGames) installed.push_back(entry.first);
    const auto first = FirstVersion(supported, normalVersionId, installed);
    return first.empty() ? selected.target.id : first;
}

void RefreshVersions(const std::string& preferred)
{
    SendDlgItemMessageW(window, Version, CB_RESETCONTENT, 0, 0);
    size_t chosen = 0;
    for (size_t i = 0; i < catalog.releases.size(); ++i)
    {
        const auto& release = catalog.releases[i];
        const auto label = Wide(release.target.id) + (release.available ? Lang::T(L"  — 対応済み", L"  — supported") : Lang::T(L"  — 対応待ち", L"  — waiting for support"));
        SendDlgItemMessageW(window, Version, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        if (release.target.id == preferred) chosen = i;
    }
    SendDlgItemMessageW(window, Version, CB_SETCURSEL, chosen, 0);
    SelectVersion();
    SyncVersionCards();
}

// A folder holding a game the user installed some other way (LeviLauncher, a backup copy...).
// It is remembered and searched like the XboxGames folders; nothing in it is changed.
void ImportFolder()
{
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))) || !dialog)
        throw std::runtime_error(Lang::T("フォルダー選択画面を開けません。", "Cannot open the folder picker."));
    struct ComRelease { IUnknown* p; ~ComRelease() { if (p) p->Release(); } } releaseDialog{dialog};
    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    dialog->SetTitle(Lang::T(L"Minecraftの版が入っているフォルダー（Minecraft.Windows.exeがある場所）", L"The folder that holds a Minecraft version (where Minecraft.Windows.exe is)"));
    if (dialog->Show(window) != S_OK) return;   // cancelled
    IShellItem* item = nullptr;
    if (FAILED(dialog->GetResult(&item)) || !item) throw std::runtime_error(Lang::T("選択したフォルダーを読み取れません。", "Cannot read the chosen folder."));
    ComRelease releaseItem{item};
    PWSTR text = nullptr;
    if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &text)) || !text) throw std::runtime_error(Lang::T("ローカルのフォルダーを選択してください。", "Choose a local folder."));
    const fs::path folder(text);
    CoTaskMemFree(text);
    fs::path game;
    for (const auto& candidate : {folder / L"Minecraft.Windows.exe", folder / L"Content" / L"Minecraft.Windows.exe"})
    {
        std::error_code error;
        if (fs::exists(candidate, error) || ProbeRead(candidate) == ERROR_ACCESS_DENIED) { game = candidate; break; }
    }
    if (game.empty()) throw std::runtime_error(Lang::T("このフォルダーにMinecraft.Windows.exeがありません。ゲーム本体のフォルダーを選択してください。", "This folder has no Minecraft.Windows.exe. Choose the game's folder."));
    const auto id = InstalledVersion(game.parent_path());
    if (id.empty())
        throw std::runtime_error(Lang::T("このフォルダーのMinecraftの版を読み取れません。GDKのRelease版（MicrosoftGame.configがあるもの）が必要です。Preview版には対応していません。", "Cannot read this folder's Minecraft version. A GDK Release build (with MicrosoftGame.config) is required. Preview is not supported."));
    const auto saved = folder.u8string();
    bool known = false;
    for (const auto& entry : imports) known = known || (entry.is_string() && Lower(entry.get<std::string>()) == Lower(saved));
    if (!known) imports.push_back(saved);
    Save();
    ScanInstalled();
    for (size_t i = 0; i < catalog.releases.size(); ++i)
        if (catalog.releases[i].target.id == id)
        {
            SelectUserVersion(id);
            Refresh();
            return;
        }
    Status(L"Minecraft " + Wide(id) + Lang::T(L"を追加しました:\r\n", L" added:\r\n") + game.wstring() +
           Lang::T(L"\r\nOriginX はこの版でまだ使えません。使えるようになると一覧に出ます。", L"\r\nOriginX does not support this version yet. It is added to the list once supported."));
    Refresh();
}

// The public list of released versions (the one LeviLauncher reads). The last copy is kept for offline use.
void LoadVersionDb(const fs::path& file)
{
    if (!SavedListVerified(file, "versions/stable")) throw std::runtime_error("the saved version list has no valid signature");
    const auto db = ReadJson(file);
    publishedVersions = ParseVersionDb(db);
    versionLinks = ParseVersionLinks(db);
    std::error_code error;
    const auto written = fs::last_write_time(file, error);
    if (error) { versionDbNote = Lang::T(L"保存済み", L"saved"); return; }
    const auto age = std::chrono::duration_cast<std::chrono::hours>(fs::file_time_type::clock::now() - written).count();
    versionDbNote = age < 24 ? Lang::T(L"最新", L"up to date") : Lang::T(L"保存済み（", L"saved (") + std::to_wstring(age / 24) + Lang::T(L"日前）", L" days ago)");
}

void FetchVersionDb()
{
    if (versionDbThread.joinable()) return;
    versionDbThread = std::thread([] {
        auto result = new VersionDbResult;
        const auto temporary = privateDirectory / "versions_db.download";
        try
        {
            if (signatureStopped) throw std::runtime_error(SignatureFailedMessage());
            DownloadSignedList(VersionDbUrl, "versions/stable", temporary, 1024 * 1024);
            const auto db = ReadJson(temporary);
            result->versions = ParseVersionDb(db);
            result->links = ParseVersionLinks(db);
            KeepSignedList(temporary, privateDirectory / "versions_db.json", Lang::T("公開版の一覧を保存できません。", "Cannot save the published version list."));
        }
        catch (const std::exception& error) { result->error = error.what(); }
        std::error_code ignored;
        fs::remove(temporary, ignored);
        fs::remove(SigPath(temporary), ignored);
        if (!PostMessageW(window, VersionDbMessage, 0, reinterpret_cast<LPARAM>(result))) delete result;
    });
}


// ---- Changing the installed Minecraft to another released version ----
// Checks run before the download; the install is Windows' own Add-AppxPackage.

// Text Windows PowerShell wrote to a redirected file is in the console code page (CP932 on Japanese Windows), not
// UTF-8. Everything the launcher shows and logs is UTF-8: a message that joined both was read as one or the other
// as a whole and half of it came out garbled (2026-11-11, the normal-launch switch's error). Valid UTF-8 is kept.
std::string ConsoleTextToUtf8(const std::string& text)
{
    if (text.empty() || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0) > 0)
        return text;
    for (const UINT page : {GetConsoleOutputCP(), GetOEMCP(), GetACP()})
    {
        if (!page) continue;
        const int wide = MultiByteToWideChar(page, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
        if (wide <= 0) continue;
        std::wstring buffer(wide, L'\0');
        MultiByteToWideChar(page, 0, text.data(), static_cast<int>(text.size()), buffer.data(), wide);
        const int bytes = WideCharToMultiByte(CP_UTF8, 0, buffer.data(), wide, nullptr, 0, nullptr, nullptr);
        if (bytes <= 0) continue;
        std::string utf8(bytes, '\0');
        WideCharToMultiByte(CP_UTF8, 0, buffer.data(), wide, utf8.data(), bytes, nullptr, nullptr);
        return utf8;
    }
    return text;
}

// The last lines PowerShell wrote, for error messages (always UTF-8, see ConsoleTextToUtf8).
std::string LogTail(const fs::path& log, size_t limit = 600)
{
    std::ifstream input(log, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    text = ConsoleTextToUtf8(text);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) text.pop_back();
    if (text.size() > limit)
    {
        size_t from = text.size() - limit;
        while (from < text.size() && (static_cast<unsigned char>(text[from]) & 0xC0) == 0x80) ++from;   // not inside a UTF-8 character
        text = "…" + text.substr(from);
    }
    return text + Lang::T("\n（ログ: ", "\n(log: ") + log.u8string() + "）";
}

DWORD RunSwitchScript(const fs::path& script, const std::wstring& mode, const fs::path& package, const fs::path& helper,
                      const fs::path& log, const std::string& expectedId, const fs::path& backup = {})
{
    std::vector<wchar_t> systemPath(32768);
    const UINT length = GetSystemDirectoryW(systemPath.data(), static_cast<UINT>(systemPath.size()));
    if (!length || length >= systemPath.size()) throw std::runtime_error(Lang::T("Windowsのシステムフォルダーを取得できません。", "Cannot get the Windows system folder."));
    const auto powershell = fs::path(std::wstring(systemPath.data(), length)) / "WindowsPowerShell/v1.0/powershell.exe";
    HANDLE process = Start(powershell, {L"-NoLogo", L"-NoProfile", L"-NonInteractive", L"-ExecutionPolicy", L"Bypass", L"-File",
                                        script.wstring(), L"-Mode", mode, L"-Package", package.wstring(), L"-Helper", helper.wstring(),
                                        L"-ExpectedId", Wide(expectedId), L"-Consent", folderSwitchConsent || switchConfirmed ? L"1" : L"0",
                                        L"-Backup", backup.wstring()},
                           script.parent_path(), log);
    if (!process) throw std::runtime_error(Lang::T("PowerShellを起動できません。", "Cannot start PowerShell."));
    WaitForSingleObject(process, INFINITE);
    DWORD exitCode = 1;
    GetExitCodeProcess(process, &exitCode);
    CloseHandle(process);
    return exitCode;
}

fs::path WriteSwitchScript(const fs::path& folder, const char* name)
{
    fs::create_directories(folder);
    const auto path = folder / name;
    std::ofstream script(path, std::ios::binary | std::ios::trunc);
    script << SwitchScript;
    if (!script) throw std::runtime_error(Lang::T("版の変更の準備ファイルを書き込めません。", "Cannot write the version change file."));
    return path;
}

// Which version Windows starts normally (Start menu / Xbox app). Only reads; ends in NormalVersionMessage.
void QueryNormalVersion()
{
    if (normalQueryThread.joinable()) { normalQueryAgain = true; return; }
    const auto folder = privateDirectory / "cache" / "game-switch";
    fs::path script;
    try { script = WriteSwitchScript(folder, "query-game.ps1"); }
    catch (const std::exception& error) { normalRead = NormalRead::Missing; normalReadNote = Wide(error.what()); Refresh(); return; }
    normalRead = NormalRead::Reading;
    normalQueryAgain = false;
    Refresh();
    normalQueryThread = std::thread([folder, script] {
        auto* result = new NormalQueryResult;
        try
        {
            const auto log = folder / "switch-query.log";
            const DWORD code = RunSwitchScript(script, L"query", {}, {}, log, {});
            std::ifstream input(log, std::ios::binary);
            const std::string text((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
            result->id = code == 0 ? NormalIdFromLog(text) : std::string{};
            if (code == 2) result->error = Lang::T("Gaming Servicesが入っていません", "Gaming Services is not installed");
            else if (code == 3) result->error = Lang::T("Minecraftが入っていません", "Minecraft is not installed");
            else if (result->id.empty()) result->error = Lang::T("読み取れません（", "unreadable (") + std::to_string(code) + "）: " + LogTail(log, 300);
        }
        catch (const std::exception& error) { result->error = error.what(); }
        if (!PostMessageW(window, NormalVersionMessage, 0, reinterpret_cast<LPARAM>(result))) delete result;
    });
}

// ---- msixvc cache of the version-switch engine (design 2026-11-19 §3) ----
// Runs on the switch thread, so not launcher.log (the UI thread writes that): cache/game-switch/switch-cache.log.
void CacheLog(const std::string& line)
{
    std::ofstream log(privateDirectory / "cache" / "game-switch" / "switch-cache.log", std::ios::app | std::ios::binary);
    SYSTEMTIME now{}; GetLocalTime(&now);
    char stamp[32]; snprintf(stamp, sizeof stamp, "%04u-%02u-%02u %02u:%02u:%02u ", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
    log << stamp << LogPrivacy::Redact(line) << '\n';
}
fs::path PackageCacheFolder() { return privateDirectory / "cache" / "game-packages"; }

// Deletes least recently used versions so that `room` more fit under the limits; `id` is never deleted. Leftover
// .partial files (an interrupted download) are removed too.
void TrimPackageCache(const std::string& id, size_t room)
{
    std::vector<PackageCache::Entry> entries;
    std::error_code error;
    for (fs::directory_iterator it(PackageCacheFolder(), error), end; !error && it != end; it.increment(error))
    {
        const std::string name = it->path().filename().string();
        std::error_code ignored;
        if (PackageCache::IsPartial(name)) { fs::remove(it->path(), ignored); continue; }
        const std::string cachedId = PackageCache::IdOf(name);
        if (cachedId.empty() || !it->is_regular_file(ignored)) continue;
        const auto size = it->file_size(ignored);
        const auto time = it->last_write_time(ignored);
        entries.push_back({cachedId, ignored ? 0 : static_cast<uint64_t>(size), static_cast<int64_t>(time.time_since_epoch().count())});
    }
    const size_t versions = PackageCache::DefaultMaxVersions > room ? PackageCache::DefaultMaxVersions - room : 0;
    for (const auto& old : PackageCache::ToEvict(entries, {id}, versions, PackageCache::DefaultMaxBytes))
    {
        std::error_code ignored;
        fs::remove(PackageCacheFolder() / PackageCache::FileName(old), ignored);
        CacheLog("removed Minecraft " + old + " from the package cache");
    }
}

// Downloads into <name>.partial and renames it only when complete, so a cut download is never used.
void DownloadToCache(const std::string& id, const std::vector<std::string>& urls, const fs::path& package)
{
    const auto partial = PackageCacheFolder() / PackageCache::PartialName(id);
    struct Remove { fs::path path; ~Remove() { std::error_code ignored; fs::remove(path, ignored); } } removeLater{partial};
    std::string errors;
    for (const auto& url : PackageDownloadOrder(urls))
    {
        try
        {
            CacheLog("downloading Minecraft " + id + " from " + url);
            DownloadGamePackage(url, partial, switchDone, switchTotal, [](const std::string& line) { CacheLog(line); }, &switchCancel);
            if (switchCancel) throw SwitchCancelled();
            fs::rename(partial, package);
            return;
        }
        catch (const std::exception& error)
        {
            if (switchCancel)
            {
                CacheLog("download of Minecraft " + id + " stopped: the window was closed; the partial file is deleted");
                throw SwitchCancelled();
            }
            if (!errors.empty()) errors += " / ";
            errors += error.what();
            CacheLog(std::string("download failed: ") + error.what());
            if (std::string(error.what()).find(Lang::T("空き容量", "free space")) != std::string::npos) break;
        }
    }
    throw std::runtime_error("Minecraft " + id + Lang::T(" をダウンロードできませんでした: ", " could not be downloaded: ") + errors);
}

std::string DeveloperModeMessage()
{
    return Lang::T("通常起動の版を切り替えるには、Windows の開発者モードを ON にしてください（設定 → システム → 開発者向け）。何も変更していません。",
                   "To switch the normal-launch version, turn on Windows Developer Mode (Settings > System > For developers). Nothing was changed.");
}
std::string RestoredMessage(const std::string& log)
{
    return Lang::T("選んだ版を入れられなかったため、元の登録（別のランチャーで入れた版）に戻しました。ワールドと設定の退避は cache\\game-switch に残っています。\n",
                   "The chosen version could not be installed, so the previous registration (from the other launcher) was put back. The backup of worlds and settings stays in cache\\game-switch.\n") + log;
}
std::string NotRestoredMessage(const std::string& log)
{
    return Lang::T("選んだ版を入れられず、元の登録にも戻せませんでした。Xbox アプリか Microsoft Store から Minecraft を入れ直してください。"
                   "元の登録の記録（loose-registration-*.txt）とワールド・設定の退避（backup-*）は cache\\game-switch にあります。\n",
                   "The chosen version could not be installed and the previous registration could not be put back. Reinstall Minecraft from the Xbox app or Microsoft Store. "
                   "The record of the previous registration (loose-registration-*.txt) and the backup of worlds and settings (backup-*) are in cache\\game-switch.\n") + log;
}
std::string SwitchStamp()
{
    SYSTEMTIME now{}; GetLocalTime(&now);
    char stamp[32]; snprintf(stamp, sizeof stamp, "%04u%02u%02u-%02u%02u%02u", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
    return stamp;
}

void SwitchGame(const std::string& id, const std::vector<std::string>& urls, const fs::path& folder, const fs::path& helper,
                std::string& warning)
{
    if (signatureStopped) throw std::runtime_error(SignatureFailedMessage());
    const auto script = folder / "switch-game.ps1";
    switch (const DWORD code = RunSwitchScript(script, L"check", {}, {}, folder / "switch-check.log", id))
    {
    case 0: break;
    case 10: return; // already registered: no download/install, also safe when that game is running
    case 11: throw SwitchNeeds(1, "consent");
    case 12: throw SwitchNeeds(2, DeveloperModeMessage());
    case 2: throw std::runtime_error(Lang::T("Gaming Servicesが入っていません。Microsoft Storeで「Gaming Services」を入れてから、もう一度押してください。", "Gaming Services is not installed. Install \"Gaming Services\" from the Microsoft Store, then press it again."));
    case 3: throw std::runtime_error(Lang::T("Minecraftが入っていません。先にXboxアプリかMicrosoft StoreからMinecraftを入れてください（購入済みのMinecraftを別の版に置き換える仕組みです）。", "Minecraft is not installed. Install Minecraft from the Xbox app or Microsoft Store first (this replaces your purchased Minecraft with another version)."));
    default: throw std::runtime_error(Lang::T("Minecraftの状態を確認できませんでした（", "Could not check Minecraft's state (") + std::to_string(code) + "）: " + LogTail(folder / "switch-check.log"));
    }
    if (GamePidAny()) throw std::runtime_error(Lang::T("Minecraftを終了してから版を変更してください。起動中のゲームは終了しません。", "Close Minecraft before changing the version. A running game is not closed for you."));
    if (urls.empty()) throw std::runtime_error(Lang::T("通常起動の版を変更するためのダウンロード先を取得できません。公開版の一覧を更新してから選び直してください。", "Cannot get the download for changing the normal-launch version. Refresh the published version list and choose again."));
    SwitchPhaseFrom(0, 1);
    // The msixvc stays in the cache (design 2026-11-19 §3): the next switch to this version needs no download.
    const auto cache = PackageCacheFolder();
    const auto package = cache / PackageCache::FileName(id);
    std::error_code ignored;
    fs::create_directories(cache, ignored);
    const bool cached = fs::is_regular_file(package, ignored);
    switchFromCache = cached;
    if (cached) fs::last_write_time(package, fs::file_time_type::clock::now(), ignored);   // most recently used
    else
    {
        TrimPackageCache(id, 1);   // leave room for this version
        DownloadToCache(id, urls, package);
    }
    if (!cached) CacheLog("downloaded Minecraft " + id + " into the cache");
    else CacheLog("Minecraft " + id + " from the cache, no download");
    SwitchPhaseFrom(1, 2);   // from here Windows changes the game: closing waits until it is done
    // A damaged file is never kept under its finished name, whether it came from the cache or was just
    // downloaded again (2026-11-20 report #9). A cached file is downloaded once more; a fresh one is not.
    DWORD code = 0;
    for (bool again = cached;;)
    {
        code = RunSwitchScript(script, L"install", package, helper, folder / "switch-install.log", id, folder / ("backup-" + SwitchStamp()));
        if (!code || code == 5 || (code >= 11 && code <= 13) || code == 15 || !PackageCache::PackageFileDamaged(LogTail(folder / "switch-install.log", 4000))) break;
        fs::remove(package, ignored);
        CacheLog("the package file of " + id + " was unusable and was deleted");
        if (!again) break;
        again = false;
        SwitchPhaseFrom(2, 1);
        DownloadToCache(id, urls, package);
        SwitchPhaseFrom(1, 2);
    }
    if (code == 11) throw SwitchNeeds(1, "consent");
    if (code == 12) throw SwitchNeeds(2, DeveloperModeMessage());
    if (code == 13) throw std::runtime_error(Lang::T("ワールドと設定の退避、または登録の取り外しに失敗したため、何も変更せずに止めました。\n", "Backing up worlds and settings or unregistering failed, so nothing was changed.\n") + LogTail(folder / "switch-install.log"));
    if (code == 14) throw std::runtime_error(RestoredMessage(LogTail(folder / "switch-install.log", 2400)));
    if (code == 15) throw std::runtime_error(NotRestoredMessage(LogTail(folder / "switch-install.log", 2400)));
    if (code == 0 || code == 5) TrimPackageCache(id, 0);
    if (code == 5)
        warning = Lang::T("起動を手伝う部品を差し替えられませんでした。Xboxアプリから起動すると最新版への更新を求められることがあります: ", "Could not replace the launch helper. The Xbox app may ask you to update to the latest version when launching: ") +
                  LogTail(folder / "switch-install.log");
    else if (code)
    {
        // Installed some other way than the Xbox app / Store: say so, the reason is usually there.
        const bool notStore = LogTail(folder / "switch-check.log").find("Not from the Store") != std::string::npos;
        const std::string log = LogTail(folder / "switch-install.log", 2400);
        const std::string hint = InstallErrorHint(log);
        throw std::runtime_error(Lang::T("Windowsがインストールできませんでした（", "Windows could not install it (") + std::to_string(code) + "）: " + (hint.empty() ? "" : hint + "\n") + log +
                                 (notStore ? Lang::T("\n今のMinecraftはXboxアプリ・Microsoft Store以外の方法で入っているため、Windowsが置き換えを断った可能性があります。", "\nThe current Minecraft was installed some way other than the Xbox app or Microsoft Store, so Windows may have refused to replace it.") : ""));
    }
}

void StartSwitch(const std::string& id, bool launchAfter, bool confirmed)
{
    versionUnchosen = false;
    if (state != State::Idle) return;
    const auto release = std::find_if(catalog.releases.begin(), catalog.releases.end(), [&](const Release& item) {
        return item.target.id == id;
    });
    if (release == catalog.releases.end() || !ClientVersionSelectable(id, release->available))
        throw std::runtime_error(Lang::T("この版では OriginX がまだ使えないので、選べません。対応済みの26.45以降を選んでください。", "OriginX does not work on this version yet, so it cannot be chosen. Choose a supported version, 26.45 or later."));
    const auto links = versionLinks.find(id);
    Save(); // keep the previous selection until Windows confirms the requested version
    const auto folder = privateDirectory / "cache" / "game-switch";
    WriteSwitchScript(folder, "switch-game.ps1");
    // The replacement bootstrapper built from launcher/vendor/gamelaunchhelper (absent in local builds).
    fs::path helper;
    if (HRSRC found = FindResourceW(nullptr, L"GAMELAUNCHHELPER", MAKEINTRESOURCEW(10)))
    {
        HGLOBAL loaded = LoadResource(nullptr, found);
        const void* bytes = loaded ? LockResource(loaded) : nullptr;
        const DWORD size = SizeofResource(nullptr, found);
        if (bytes && size)
        {
            helper = folder / "gamelaunchhelper.dll";
            std::ofstream out(helper, std::ios::binary | std::ios::trunc);
            out.write(static_cast<const char*>(bytes), size);
            if (!out) throw std::runtime_error(Lang::T("版の変更の準備ファイルを書き込めません。", "Cannot write the version change file."));
        }
    }
    if (switchThread.joinable()) switchThread.join();
    switchingId = id;
    switchConfirmed = confirmed;
    switchPhase = 0;
    switchCancel = false;
    switchDone = 0;
    switchTotal = 0;
    switchFromCache = false;
    switchStartTick = GetTickCount64();
    for (int i = 0; i < 4; i++) switchPhaseTick[i] = switchPhaseEndTick[i] = 0;
    switchPhaseTick[0] = switchStartTick;
    switchSeenPhase = 0;
    switchInstallPercent = -1;
    switchStep.clear();
    { std::error_code ignored; fs::remove(folder / "switch-progress.txt", ignored); }
    Busy(State::Switching);
    BeginProgress();
    Status(L"Minecraft " + Wide(id) + Lang::T(L" の通常起動を確認・変更しています…", L": checking / changing the normal launch…"));
    const auto urls = links != versionLinks.end() ? links->second : std::vector<std::string>{};
    switchThread = std::thread([id, urls, folder, helper, launchAfter] {
        auto result = new SwitchResult{id, {}, {}, launchAfter};
        try { SwitchGame(id, urls, folder, helper, result->warning); }
        catch (const SwitchNeeds& needs) { result->need = needs.need; result->error = needs.what(); }
        catch (const std::exception& error) { result->error = error.what(); }
        if (!PostMessageW(window, SwitchedMessage, 0, reinterpret_cast<LPARAM>(result))) delete result;
    });
}

// A Versions card picks the version OriginX plays. With the Settings switch on, Windows' normal-launch version
// follows (StartSwitch: no download when Windows already has it); off, Windows is not touched (user, 2026-11-09).
void SelectUserVersion(const std::string& id)
{
    versionUnchosen = false;
    if (syncNormal) { StartSwitch(id); return; }   // failures keep the OriginX choice: see SwitchedMessage
    const auto release = std::find_if(catalog.releases.begin(), catalog.releases.end(), [&](const Release& item) {
        return item.target.id == id;
    });
    if (release == catalog.releases.end() || !ClientVersionSelectable(id, release->available))
        throw std::runtime_error(Lang::T("この版はOriginX未対応のため、選べません。対応済みの26.45以降を選んでください。", "OriginX does not support this version, so it cannot be chosen. Choose a supported version, 26.45 or later."));
    RefreshVersions(id);
    Save();
    const bool here = installedGames.count(id) || !Text(Game).empty();
    Status(Lang::T(L"OriginX の版を ", L"OriginX version set to ") + Wide(id) + Lang::T(L" にしました（Windowsの通常起動の版はそのまま）。", L" (Windows' normal-launch version is unchanged).") +
           (here ? std::wstring{} : Lang::T(L"\r\nこの版はまだこの PC にありません。Launch を押すと、確認のあとダウンロードして Windows に入れます。", L"\r\nThis version is not on this PC yet. Pressing Launch downloads it and installs it in Windows after asking.")));
    GoTo(0);
}

void PollSwitchProgress()
{
    const unsigned long long done = switchDone, total = switchTotal;
    int percent = 0;
    std::wstring detail;
    if (switchPhase == 0) detail = Lang::T(L"Gaming Services と今の Minecraft を確認しています…", L"Checking Gaming Services and the current Minecraft…");
    else if (switchPhase == 1)
    {
        percent = total ? static_cast<int>(std::min<unsigned long long>(100, done * 100 / total)) : 0;
        wchar_t size[96];
        swprintf(size, 96, L"%.2f / %.2f GB", done / 1073741824.0, total / 1073741824.0);
        detail = std::wstring(Lang::T(L"Microsoft の配信サーバーからダウンロード中  ", L"Downloading from Microsoft's servers  ")) + size;
    }
    else
    {
        // the step the script is at, written beside it (SwitchScript.h Set-SwitchStep)
        std::ifstream in(privateDirectory / "cache" / "game-switch" / "switch-progress.txt");
        std::string step;
        std::getline(in, step);
        if (!step.empty()) switchStep = step;
        if (switchStep.rfind("install ", 0) == 0) switchInstallPercent = std::clamp(std::atoi(switchStep.c_str() + 8), 0, 100);
        percent = switchInstallPercent < 0 ? 0 : switchInstallPercent;
        detail = switchStep == "prepare" ? Lang::T(L"ワールドと設定を確認しています…", L"Checking worlds and settings…")
                 : switchStep == "finish" ? Lang::T(L"起動の準備をしています…", L"Getting ready to launch…")
                 : Lang::T(L"Windows がインストールしています…", L"Windows is installing…");
    }
    const int phaseNow = std::min(2, static_cast<int>(switchPhase.load())) + (switchStep == "finish" ? 1 : 0);
    if (phaseNow != switchSeenPhase && phaseNow >= 0 && phaseNow < 4)
    {
        const ULONGLONG now = GetTickCount64();
        for (int i = std::max(0, switchSeenPhase); i < phaseNow; i++) if (!switchPhaseEndTick[i]) switchPhaseEndTick[i] = now;
        if (!switchPhaseTick[phaseNow]) switchPhaseTick[phaseNow] = now;
        switchSeenPhase = phaseNow;
    }
    const RECT steps = SwitchStepsArea();
    InvalidateRect(window, &steps, FALSE);   // the elapsed time moves every second
    if (InstallBar::Working(std::clamp(switchSeenPhase, 0, 3), percent)) SetTimer(window, WorkingTimer, 30, nullptr);
    else KillTimer(window, WorkingTimer);
    const std::wstring text = Lang::T(L"Minecraft を ", L"Changing Minecraft to ") + Wide(switchingId) + Lang::T(L" に変更中  ", L"  ") + std::to_wstring(percent) + L"%\r\n" + detail +
                              Lang::T(L"\r\nこのウィンドウは閉じないでください。", L"\r\nDo not close this window.");
    if (percent == progressPercent && text == progressText) return;
    progressPercent = percent;
    progressText = text;
    StatusQuiet(text);
    const RECT area = ProgressBarArea();
    InvalidateRect(window, &area, TRUE);
}

void CheckForUpdates()
{
    Busy(State::Checking);
    Status(Lang::T(L"更新を確認しています…", L"Checking for updates…"));
    const auto previous = catalog;
    preparation = std::thread([previous] {
        auto result = new UpdateResult;
        const auto temporary = privateDirectory / "catalog.download";
        try {
            if (signatureStopped) throw std::runtime_error(SignatureFailedMessage());
            DownloadSignedList(CatalogUrl, "catalog/stable", temporary, 1024 * 1024);
            result->catalog = ParseCatalog(ReadJson(temporary));
            CheckAdvance(previous, result->catalog);
            KeepSignedList(temporary, privateDirectory / "catalog.json", Lang::T("更新一覧を保存できません。", "Cannot save the update list."));
        }
        catch (const std::exception& error) { result->error = error.what(); }
        std::error_code ignored; fs::remove(temporary, ignored); fs::remove(SigPath(temporary), ignored);
        if (!PostMessageW(window, UpdatedMessage, 0, reinterpret_cast<LPARAM>(result))) delete result;
    });
}

// Is the DLL package Launch would use already saved? Stable: <packages>/<id>/<revision>; a channel's build
// (test/early, from the account's list): its own folder (Channels.h PackageFolder).
bool ClientPackageCached()
{
    if (!selected.available || privateDirectory.empty()) return true;
    const auto cache = privateDirectory / "packages" / selected.target.id;
    std::error_code ec;
    // A test/early build is found from the account's list; until that list is in, do not call it missing
    // (the banner flashed "Update" for a moment at every start, user 2026-12-19).
    if (wantedChannel != Channel::Stable && !accountStatus) return true;
    if (wantedChannel != Channel::Stable && accountStatus)
    {
        try
        {
            const Json& doc = wantedChannel == Channel::Early ? accountStatus->early : accountStatus->test;
            if (!doc.is_null())
                for (const auto& release : ParseCatalog(doc, SignedFileUrl).releases)
                    if (release.available && release.target.id == selected.target.id)
                        return fs::exists(cache / PackageFolder(wantedChannel, release), ec);
        }
        catch (const std::exception&) {}
    }
    return fs::exists(cache / std::to_string(selected.revision), ec);
}

// Home's banner and Launch follow the offer: while an update is offered or running, Launch cannot be pressed.
void UpdateLaunchGate()
{
    if (!window) return;
    if (LauncherTakesBar(launcherFound != 0, offerRunning, offer))
    {
        offer = Offer::Launcher;   // put in place when the user presses Update (bar on Home)
        offerDone = false;
        offerDetail = Lang::T(L"ランチャー build ", L"Launcher build ") + std::to_wstring(launcherFound);
    }
    if (state == State::Idle && !offerRunning && offer != Offer::Launcher && !signatureStopped)
    {
        ClientOffer client{offer == Offer::Client, offerDone, offer == Offer::Client ? offerDetail : std::wstring{}};
        GateClientOffer(client, !ClientPackageCached(),
                        L"OriginX " + Wide(ChannelName(wantedChannel)) + L" (" + Wide(selected.target.id) + L")");
        offer = client.offered ? Offer::Client : Offer::None;
        offerDone = client.done;
        if (client.offered) offerDetail = client.detail;
    }
    const bool waiting = offer != Offer::None && !offerDone;
    const HWND launch = GetDlgItem(window, Apply);
    if (!launch) return;
    if (waiting)
    {
        EnableWindow(launch, FALSE);
        SetWindowTextW(launch, offerRunning ? Lang::T(L"更新中…", L"Updating…") : Lang::T(L"更新が必要です", L"Update required"));
    }
    else if (launchAfterCheck)
    {
        EnableWindow(launch, FALSE);
        SetWindowTextW(launch, L"Working\u2026");
    }
    else if (state == State::Idle || state == State::Checking)   // pressed during the check: it starts once the check is done
    {
        EnableWindow(launch, selected.available);
        SetWindowTextW(launch, L"Launch");
    }
}

// The launcher's list and the account's (which names the test launcher), as parts of the running updateCheck.
void AskForLauncher()
{
    if (!selfUpdateThread.joinable() && readyLauncher.empty())
    {
        if (!launcherExe.empty() && !signatureStopped) updateCheck.Start(UpdateCheck::Launcher);
        CheckLauncherUpdate();
    }
    if (!storedAccount.token.empty() && !accountBusy)
    {
        updateCheck.Start(UpdateCheck::Account);
        StartAccount(false);
    }
}

// Everything that can be newer, asked at once: the public list, the account's test/early list and the launcher's
// list. At start, with Settings > Check for updates and with the bar's Retry. (Author, 2026-12-22: the button used
// to ask only the public list, so a test build made after the launcher opened was not found.)
void CheckEverything()
{
    if (state != State::Idle || offerRunning) return;
    updateCheck.Begin(GetTickCount64());
    updateCheck.Start(UpdateCheck::List);
    AskForLauncher();
    CheckForUpdates();
}

void UpdateAnswer(UpdateCheck::Part part, bool ok)
{
    const auto now = GetTickCount64();
    if (!updateCheck.Done(part, ok, now)) return;
    const char* names[] = {"public list", "account list", "launcher list"};
    LauncherUpdateDiagnostic(std::string("Update check: ") + names[part] + (ok ? " ok at +" : " failed at +") +
                             std::to_string(now - updateCheck.BegunAt()) + " ms");
}

// The found launcher could not be downloaded or put in place: Launch is free again, and a new check may find it again.
void ForgetFoundLauncher()
{
    launcherFound = 0;
    if (offer != Offer::Launcher) return;
    offer = Offer::None;
    if (offerRunning) EndProgress();
    offerRunning = offerDone = false;
}

void InstallReadyLauncher()
{
    EndProgress();
    ApplyLauncherUpdate();   // closes this window when the new one is up
    ForgetFoundLauncher();
    UpdateLaunchGate();
    Refresh();
}

void FetchAndApply(bool movePc = false);
// The banner's Update button.
void StartOfferedUpdate()
{
    if (offerRunning || offerDone) return;
    if (offer == Offer::Launcher && (state == State::Idle || state == State::Checking))
    {
        offerRunning = true;
        progressPercent = 0;
        UpdateLaunchGate();
        Refresh();
        // Not downloaded yet, or the list is still being read: installed when that is done (LauncherUpdateMessage / UpdatedMessage).
        if (!readyLauncher.empty() && state == State::Idle) InstallReadyLauncher();
        return;
    }
    if (state != State::Idle) return;
    if (offer != Offer::Client) return;
    offerRunning = true;
    prefetchOnly = true;
    try { FetchAndApply(); }
    catch (...) { offerRunning = false; prefetchOnly = false; UpdateLaunchGate(); throw; }
    UpdateLaunchGate();
    Refresh();
}

// movePc: the user chose to use this PC instead of the one the account is on (OtherPcDialog).
void FetchAndApply(bool movePc)
{
    if (!selected.available) throw std::runtime_error(selected.reason);
    Save();
    Busy(State::Fetching);
    Status(Lang::T(L"OriginXを準備しています…", L"Preparing OriginX…"));
    const auto release = selected;
    const Channel wanted = wantedChannel;
    const std::string token = LoginKey(storedAccount.token, LoadAccount(privateDirectory).token);
    const unsigned epoch = accountEpoch.Now();
    // launcher 61: the status read when the launcher opened is used if it is under 5 minutes old (one less request)
    std::optional<AccountStatus> fresh;
    if (accountStatus && accountStatusAt && GetTickCount64() - accountStatusAt < 300000) fresh = accountStatus;   // launcher 62: 5 minutes
    preparation = std::thread([release, wanted, token, epoch, fresh, movePc] {
        auto result = new PackageResult;
        result->epoch = epoch;
        try {
            // The chosen channel first (docs/superpowers/specs/2026-11-09-release-channels-design.md): any problem is a
            // reason shown to the user and the stable release is used, so Launch is never stopped by a channel.
            // One PC per account (PcPass.h): a new pass for 7 days on every launch. Without an answer the one saved here
            // decides, as it does in the HUD and the game.
            PcPass::Answer pc;
            if (!token.empty())
            {
                PcPass::Pc own;
                if (!PcPass::LoadOrMakePc(own)) throw std::runtime_error(Lang::T("この PC の登録に使うファイルを作れませんでした。PC を再起動して、もう一度お試しください。", "Could not create the file that registers this PC. Restart the PC and try again."));
                result->wasHere = PcPass::LoadSaved().moved || !PcPass::LoadSaved().pass.empty();
                pc = PcPass::Ask(own, token, movePc ? "move" : "ask");
            }
            if (pc.state == PcPass::State::OtherPc)
            {
                result->otherPc = true;
                result->moveAt = pc.moveAt;
                if (!PostMessageW(window, PackageMessage, 0, reinterpret_cast<LPARAM>(result))) delete result;
                return;
            }
            if (pc.state == PcPass::State::Blocked)
                throw std::runtime_error(Lang::T("このアカウントは、今 OriginX を使えません。Discord のチケットから問い合わせてください。", "This account cannot use OriginX right now. Please open a ticket in our Discord."));
            AccountStatus status;   // alive until the end: the plan points into it
            // Members only (Channels.h MemberGate): asked on every launch, whatever the channel.
            const AccountStatus* known = nullptr;
            std::string error;
            if (!token.empty())
            {
                // Not the kept one when it is without the list of the chosen channel: this PC may have been approved since.
                const bool lacksList = fresh && wanted != Channel::Stable && (wanted == Channel::Early ? fresh->early : fresh->test).is_null();
                if (fresh && !lacksList) { status = *fresh; known = &status; result->status = status; }
                else try { status = FetchStatus(token); known = &status; result->status = status; }
                catch (const std::exception& e) { error = e.what(); }
            }
            PcPass::Pass pass;
            const PcPass::Check saved = PcPass::CheckSaved("r1", &pass);   // "r1": what any general release needs
            const long long nowSeconds = static_cast<long long>(std::time(nullptr));
            const std::string refused = MemberGate(!token.empty(), known, error, saved == PcPass::Check::Ok ? nowSeconds : 0, nowSeconds);
            if (!refused.empty()) throw std::runtime_error(refused);
            if (saved != PcPass::Check::Ok)
                throw std::runtime_error(saved == PcPass::Check::ClockBack ?
                    Lang::T("PC の時計が正しくありません。Windows の時刻を合わせて、もう一度起動してください。", "This PC's clock is wrong. Set the Windows time and launch again.") :
                    Lang::T("この PC で使えるか確認できませんでした。インターネットにつながっているか確かめて、もう一度起動してください。", "Could not check that this PC may use OriginX. Check your internet connection and launch again."));
            if (wanted != Channel::Stable && known && !known->signatureProblem.empty())
                result->note = std::string(ChannelName(wanted)) + Lang::T("を使えないため、安定版で起動します。理由: ", " cannot be used, so launching on Stable. Reason: ") + SignatureFailedMessage();
            else if (wanted != Channel::Stable && !PcPass::BuildAllowed("r1-test1", pass.channels))
                result->note = pc.preview == "refused" ?
                    Lang::T("この PC では先行版・テスト版を使えないため、安定版で起動します。", "Early and test versions are not allowed on this PC, so launching on Stable.") :
                    Lang::T("先行版・テスト版は、この PC の確認が終わるまで使えません。それまでは安定版で起動します。", "Early and test versions wait until this PC is approved. Launching on Stable until then.");
            else if (wanted != Channel::Stable)
            {
                const LaunchPlan plan = PlanLaunch(wanted, known, error, release.target.id, &release);
                result->note = plan.reason;
                if (plan.release)
                {
                    try
                    {
                        result->root = DownloadPackage(*plan.release, PackageFolder(plan.channel, *plan.release));
                        result->local = false;
                        result->channel = plan.channel;
                        result->target = plan.release->target;
                    }
                    catch (const std::exception& e)
                    {
                        // e.g. the signed link expired during a long download: nothing half-written is used
                        result->note = std::string(ChannelName(wanted)) + Lang::T("を取得できなかったため、安定版で起動します。理由: ", " could not be fetched, so launching on Stable. Reason: ") + e.what();
                        result->root.clear();
                    }
                }
            }
            if (result->root.empty())
            {
                bool local = false;
                for (const auto& candidate : bundledCatalog.releases)
                    if (candidate.available && candidate.target.id == release.target.id && candidate.files == release.files &&
                        candidate.revision == release.revision && candidate.target.loader == release.target.loader) local = true;
                result->local = local;
                if (!local)
                    result->root = DownloadPackage(release);
                else
                {
                    // Bundled files: taken as they are in the MyClient folder (a DLL rebuilt and copied in by hand
                    // works without editing catalog.json); see LocalRelease.
                    const auto bundled = [release](const std::string& key) {
                        // Extra game versions would ship under versions/<id>/ (none now: only 26.51.1, at the bundle root).
                        // The HUD of a bundle sits beside the launcher (MyClient.exe), not under hud/.
                        const std::string name = key == HudFile ? std::string("MyClient.exe") : key;
                        auto source = SafeChild(bundle / "versions" / fs::u8path(release.target.id), name);
                        if (!fs::is_regular_file(source)) source = SafeChild(bundle, name);
                        return source;
                    };
                    std::string folder;
                    const Release onDisk = LocalRelease(release, bundled, Sha256File, folder);
                    result->root = AcquirePackage(privateDirectory / "packages", onDisk, CachedSha256File,
                        [onDisk, bundled](const std::string& url, const fs::path& destination, uint64_t) {
                            for (const auto& file : onDisk.files.items())
                                if (file.value().at("url") == url) { fs::copy_file(bundled(file.key()), destination); return; }
                            throw std::runtime_error(Lang::T("同梱更新ファイルが見つかりません。", "Bundled update file not found."));
                        }, folder);
                }
            }
        }
        catch (const std::exception& error) { result->error = error.what(); }
        if (!PostMessageW(window, PackageMessage, 0, reinterpret_cast<LPARAM>(result))) delete result;
    });
}

// Real controls are shown only when their screen is at rest (pictures of them are drawn while sliding).
void ShowPage()
{
    const int settings[] = {Game, PickGame, AutoDetect, ImportGame, CheckUpdates, Guide};
    // Shown together and painted once: one by one, each control painted on its own before the window caught up.
    SendMessageW(window, WM_SETREDRAW, FALSE, 0);
    for (int id : settings) ShowWindow(GetDlgItem(window, id), !scrolling && page == 1 && settingsTab == 0 ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(window, Apply), SW_HIDE);   // 2026-12-05: Home draws Launch itself; the button keeps its state
    ShowWindow(GetDlgItem(window, HomeSettings), SW_HIDE);
    SendMessageW(window, WM_SETREDRAW, TRUE, 0);
    SyncVersionCards();
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    Refresh();
}

constexpr UINT_PTR SlideTimer = 2;
constexpr UINT_PTR CloseAfterSwitchTimer = 3;
// Closed while the game was starting (author 2026-12-15: closing then left the game without OriginX): the window
// hides and the launcher finishes injecting and starting the HUD, then closes. The timer stops a stuck start.
constexpr UINT_PTR CloseAfterLaunchTimer = 4;
constexpr double SlideMs = 320.0;

// Slide between Home (0) and Settings (1). Settings is below Home: Home moves up out of view.
void GoTo(int target)
{
    if (scrolling || target == page) return;
    scrollFrom = scroll;
    page = target;
    scrolling = true;
    scrollStart = GetTickCount64();
    ShowPage();
    if (!SetTimer(window, SlideTimer, 15, nullptr)) { scrolling = false; scroll = page; ShowPage(); }
}

void AdvanceSlide()
{
    const double t = std::min(1.0, (GetTickCount64() - scrollStart) / SlideMs);
    const double eased = 1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t);
    scroll = scrollFrom + (page - scrollFrom) * eased;
    if (t >= 1.0)
    {
        KillTimer(window, SlideTimer);
        scroll = page;
        scrolling = false;
        ShowPage();
    }
    Refresh();
}

void OpenLogs()
{
    ShellExecuteW(window, L"open", (fs::exists(privateDirectory / "runtime-setup.log") ?
        privateDirectory / "runtime-setup.log" : privateDirectory / "launcher.log").c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// Started by the launcher that just installed this one (--after-update): our window is up, so leave the mark
// it waits for, then take the single-instance lock it lets go of, and only then clear its .old copy.
void TakeOverFromUpdater()
{
    { std::ofstream(StartedMarkPath(privateDirectory, afterUpdateFrom)) << "started\n"; }
    const DWORD wait = singleInstance ? WaitForSingleObject(singleInstance, 15000) : WAIT_FAILED;
    // The old one lets go of the lock a moment before it is gone: its file stayed beside the new one (author, 2027-01-01).
    if (wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED)
        std::thread([exe = launcherExe] { for (int i = 0; i < 40 && !RemoveOldLauncher(exe); ++i) Sleep(500); }).detach();
}

void BuildUi()
{
    // Hidden data holders: the version list and the status text keep their old roles.
    ShowWindow(Control(L"STATIC", L"", 0, 0, 10, 10, StatusText), SW_HIDE);
    editable.push_back(Control(L"COMBOBOX", L"", 0, 0, 10, 200, Version, CBS_DROPDOWNLIST | WS_VSCROLL));
    ShowWindow(GetDlgItem(window, Version), SW_HIDE);
    // Home: the launch and settings buttons in the middle of the window.
    editable.push_back(Control(L"BUTTON", L"Launch", 436, 572, 380, 90, Apply, WS_TABSTOP | BS_OWNERDRAW));   // v2: overlapping the bottom of the screenshot area
    Control(L"BUTTON", L"Settings", 0, 0, 10, 10, HomeSettings, WS_TABSTOP | BS_OWNERDRAW, false, false);   // kept for its id; the gear in the top bar replaced it
    // Settings page.
    editable.push_back(Control(L"EDIT", L"", 328 + kTabDx, 116 + kTabDy, 516, 42, Game, WS_BORDER | ES_AUTOHSCROLL | ES_READONLY | WS_TABSTOP));
    editable.push_back(Control(L"BUTTON", Lang::T(L"自動検出", L"Auto-detect"), 856 + kTabDx, 116 + kTabDy, 126, 42, AutoDetect, WS_TABSTOP | BS_OWNERDRAW));
    editable.push_back(Control(L"BUTTON", Lang::T(L"選択…", L"Select…"), 990 + kTabDx, 116 + kTabDy, 126, 42, PickGame, WS_TABSTOP | BS_OWNERDRAW));
    editable.push_back(Control(L"BUTTON", Lang::T(L"フォルダーを追加…", L"Add folder…"), 896 + kTabDx, 210 + kTabDy, 220, 42, ImportGame, WS_TABSTOP | BS_OWNERDRAW));
    editable.push_back(Control(L"BUTTON", Lang::T(L"更新を確認", L"Check for updates"), 896 + kTabDx, 318 + kTabDy, 220, 42, CheckUpdates, WS_TABSTOP | BS_OWNERDRAW));
    editable.push_back(Control(L"BUTTON", Lang::T(L"使い方・必要な部品", L"Guide & required components"), 896 + kTabDx, 426 + kTabDy, 220, 42, Guide, WS_TABSTOP | BS_OWNERDRAW));
    ShowPage();
    // Downloaded on its own (no folder around it), the launcher has no bundled list: the list comes from the
    // update check right below, and everything it names is downloaded.
    // The retired-key mark is needed before the saved lists below are checked.
    try
    {
        if (fs::exists(privateDirectory / "launcher.json"))
        {
            const auto early = ReadJson(privateDirectory / "launcher.json");
            for (const char* mark : {"minSigningKey", "minTestSigningKey"})
                if (early.contains(mark) && early.at(mark).is_number_unsigned())
                    NoteSigningKey(static_cast<uint32_t>(std::min<uint64_t>(early.at(mark).get<uint64_t>(), 0xFFFF)));
        }
    }
    catch (const std::exception&) { /* read again, with its errors shown, below */ }
    // Only a local build reads a list beside it. A launcher people download stands in Downloads or on the desktop, where
    // any file of that name would be taken for the bundle's, unsigned (author, 2027-01-01: the list kept for signing).
    if (LauncherBuild == 0 && fs::is_regular_file(bundle / "catalog.json")) bundledCatalog = ParseCatalog(ReadJson(bundle / "catalog.json"));
    catalog = bundledCatalog;
    if (fs::exists(privateDirectory / "catalog.json"))
    {
        try {
            if (!SavedListVerified(privateDirectory / "catalog.json", "catalog/stable"))
                throw std::runtime_error(Lang::T("署名がないか合わないため使いません。更新の確認で取り直します。", "it has no valid signature; the update check fetches it again."));
            auto cached = ParseCatalog(ReadJson(privateDirectory / "catalog.json"));
            // A list saved by an older bundle (e.g. one still naming 26.32 / 26.40) is superseded by the bundled one.
            if (cached.sequence < catalog.sequence) { std::error_code ignored; fs::remove(privateDirectory / "catalog.json", ignored); }
            else { CheckAdvance(catalog, cached); catalog = std::move(cached); }
        }
        catch (const std::exception& error) { Status(Lang::T(L"前に受け取った一覧を使えません: ", L"Cannot use the saved list: ") + Wide(error.what())); }
    }
    std::string preferred = "26.51.1";
    if (fs::exists(privateDirectory / "launcher.json"))
    {
        const auto config = ReadJson(privateDirectory / "launcher.json");
        if (config.value("schemaVersion", 0) == 3)
        {
            sources = config.at("sources");
            if (!sources.is_object()) throw std::runtime_error(Lang::T("保存した本体一覧が不正です。", "The saved game list is invalid."));
            if (const auto saved = config.value("selectedVersion", std::string{}); !saved.empty()) { preferred = saved; versionUnchosen = false; }
            if (config.contains("imports") && config.at("imports").is_array()) imports = config.at("imports");
            if (config.contains("xboxSeen") && config.at("xboxSeen").is_string()) xboxSeen = config.at("xboxSeen").get<std::string>();
            if (config.contains("channel") && config.at("channel").is_string()) wantedChannel = ParseChannel(config.at("channel").get<std::string>());
            if (config.contains("syncNormal") && config.at("syncNormal").is_boolean()) syncNormal = config.at("syncNormal").get<bool>();
            if (config.contains("folderSwitchConsent") && config.at("folderSwitchConsent").is_boolean()) folderSwitchConsent = config.at("folderSwitchConsent").get<bool>();
            if (config.contains("skippedLauncherBuild") && config.at("skippedLauncherBuild").is_number_unsigned())
                skippedLauncherBuild = config.at("skippedLauncherBuild").get<uint64_t>();
            for (const char* mark : {"minSigningKey", "minTestSigningKey"})
                if (config.contains(mark) && config.at(mark).is_number_unsigned())
                    NoteSigningKey(static_cast<uint32_t>(std::min<uint64_t>(config.at(mark).get<uint64_t>(), 0xFFFF)));
        }
        else { sources["26.51.1"] = config.value("game", std::string{}); versionUnchosen = false; }
    }
    if (fs::exists(privateDirectory / "versions_db.json"))
    {
        try { LoadVersionDb(privateDirectory / "versions_db.json"); }
        catch (const std::exception&) { /* Replaced by the download below. */ }
    }
    ScanInstalled();
    // The Xbox app updates the game by itself (e.g. 26.51.1 -> 26.60.5). When its install changed to another
    // version MyClient supports, that version is chosen; a version picked by hand stays until the install changes.
    for (const auto& [id, path] : installedGames)
    {
        if (Lower(path.u8string()).find("xboxgames") == std::string::npos || id == xboxSeen) continue;
        for (const auto& release : catalog.releases)
            if (release.available && release.target.id == id) preferred = id;
        xboxSeen = id;
    }
    RefreshVersions(preferred);
    if (const auto first = VersionToShow(); first != selected.target.id) RefreshVersions(first);
    FetchVersionDb();
    QueryNormalVersion();
    LoadSavedRemoteStop();
    if (!SetTimer(window, 1, 500, nullptr)) throw std::runtime_error(Lang::T("接続確認タイマーを開始できません。", "Cannot start the connection check timer."));
    PostMessageW(window, CheckMessage, 0, 0);
    // The saved Discord login: the name and icon are drawn at once, the roles are asked in the background.
    storedAccount = LoadAccount(privateDirectory);
    ReloadAvatar();   // CheckMessage asks the site
    if (afterUpdateFrom) TakeOverFromUpdater();
}


// ----------------------------- Reskinned window painting -----------------------------
RECT MR(int x, int y, int w, int h) { return RECT{Sc(x), Sc(y), Sc(x + w), Sc(y + h)}; }
// Top bar (2026-11 redesign, user-approved mock): Home / News / Versions / Logs tabs, the gear for Settings,
// the account and the release channel on the right. Drawn on both screens.
// Launcher v2 (user-approved mock, 2026-11-26, OderSo-like): the window draws its own frame. The top bar holds the
// logo, the name and build, the account, the channel and minimise / close; the pages are an icon rail on the left.
RECT MinimiseRect() { return MR(1060, 16, 43, 34); }
RECT CloseRect() { return MR(1103, 16, 43, 34); }
constexpr int kTitleBarHeight = 64;
RECT LogFileLink() { return MR(960, 600, 156, 30); }   // authored in the old tab place (shifted by kTabDx / kTabDy)

std::vector<VersionRow> CurrentVersionRows()
{
    std::vector<CatalogEntry> entries;
    for (const auto& release : catalog.releases) entries.push_back({release.target.id, release.available});
    std::vector<std::string> installed;
    for (const auto& [id, path] : installedGames) installed.push_back(id);
    std::vector<std::string> downloadable;
    for (const auto& [id, urls] : versionLinks) downloadable.push_back(id);
    const auto rows = ClientVersionRows(VersionRows(publishedVersions, entries, installed, downloadable));
    std::string description;
    for (const auto& row : rows) description += "id=" + row.id + " supported=" + (row.supported ? "1" : "0") +
        " installed=" + (row.installed ? "1" : "0") + " downloadable=" + (row.downloadable ? "1" : "0") +
        " selectable=" + (ClientVersionSelectable(row.id, row.supported) ? "1" : "0") +
        " reason=" + (!ClientVersionSelectable(row.id, row.supported) ? "unsupported/outside supported version range" :
            row.installed ? "selectable/installed" : row.downloadable ? "selectable/downloadable" : "selectable/no distribution link") + "\n";
    static std::string previous;
    if (description != previous) { previous = description; VersionDiagnostic("rows changed\n" + description); }
    return rows;
}

// The card shows the OriginX choice (what Launch starts), not Windows' normal-launch version:
// after a stopped or refused switch the two differ, and Launch says the chosen one (2026-11-19).
size_t VersionCardChoice(const VersionFamilyRows& family)
{
    for (const auto& id : {switchingId, selected.target.id, normalVersionId})
        if (!id.empty())
            for (size_t i = 0; i < family.rows.size(); ++i) if (family.rows[i].id == id) return i;
    for (size_t i = 0; i < family.rows.size(); ++i) if (family.rows[i].supported) return i;
    return 0;
}

std::wstring DisplayGameVersion(const std::string& id)
{
    return Wide(id.rfind("1.", 0) == 0 ? id : "1." + id);
}

void SyncVersionCards()
{
    versionFamilies = GroupVersionRows(CurrentVersionRows());
    for (int slot = 0; slot < VersionCardsShown; ++slot)
    {
        HWND& control = versionCardControls[slot];
        const size_t index = static_cast<size_t>(slot);
        const bool visible = false;   // 2026-12-05: Versions draws its own list (DrawVersions); the families still feed it
        if (!visible) { if (control) ShowWindow(control, SW_HIDE); continue; }
        if (!control)
        {
            control = Control(L"COMBOBOX", L"", 700 + kTabDx, 174 + kTabDy + slot * 154, 392, 270,
                              VersionCardControl + slot, CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL | WS_TABSTOP,
                              false, false); // Keep native white chrome hidden until custom painting and selection are ready.
            if (!control) throw std::runtime_error(Lang::T("バージョン選択欄を作成できません。", "Cannot create the version selector."));
            COMBOBOXINFO info{};
            info.cbSize = sizeof(info);
            if (!GetComboBoxInfo(control, &info) || !info.hwndList)
                throw std::runtime_error(Lang::T("バージョン一覧の表示を準備できません。", "Cannot prepare the version list display."));
            nativeVersionSelectorProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(control, GWLP_WNDPROC,
                reinterpret_cast<LONG_PTR>(VersionSelectorProc)));
            if (!nativeVersionSelectorProc) throw std::runtime_error(Lang::T("バージョン選択欄の配色を設定できません。", "Cannot set the version selector colors."));
            nativeVersionListProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(info.hwndList, GWLP_WNDPROC,
                reinterpret_cast<LONG_PTR>(VersionListProc)));
            if (!nativeVersionListProc) throw std::runtime_error(Lang::T("バージョン一覧の配色を設定できません。", "Cannot set the version list colors."));
            SendMessageW(control, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), Sc(32));
        }
        SendMessageW(control, CB_RESETCONTENT, 0, 0);
        const auto& family = versionFamilies[index];
        for (const auto& row : family.rows)
        {
            const auto label = DisplayGameVersion(row.id) + (!row.supported ? Lang::T(L"　未対応・選択不可", L"  unsupported, cannot choose") : row.installed ? Lang::T(L"　インストール済み", L"  installed") :
                row.downloadable ? Lang::T(L"　ダウンロード", L"  download") : Lang::T(L"　配信リンクなし", L"  no download link"));
            if (SendMessageW(control, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str())) < 0)
                throw std::runtime_error(Lang::T("バージョン一覧を表示できません。", "Cannot show the version list."));
        }
        SendMessageW(control, CB_SETCURSEL, VersionCardChoice(family), 0);
        EnableWindow(control, state == State::Idle);
        ShowWindow(control, SW_SHOW);
        RedrawWindow(control, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME | RDW_UPDATENOW);
    }
    Refresh();
}

void Box(HDC dc, RECT r, int radius, COLORREF fill, COLORREF edge, bool border = true)
{
    HPEN pen = border ? CreatePen(PS_SOLID, 1, edge) : nullptr;
    HBRUSH brush = CreateSolidBrush(fill);
    HGDIOBJ oldPen = SelectObject(dc, border ? static_cast<HGDIOBJ>(pen) : GetStockObject(NULL_PEN));
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, Sc(radius) * 2, Sc(radius) * 2);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    if (pen) DeleteObject(pen);
}

void Txt(HDC dc, const std::wstring& text, RECT r, HFONT f, COLORREF colour,
         UINT flags = DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX)
{
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, colour);
    HGDIOBJ old = SelectObject(dc, f);
    DrawTextW(dc, text.c_str(), -1, &r, flags);
    SelectObject(dc, old);
}

// A Yes/No question in the launcher's own colours (user, 2026-11-19: the white MessageBox looked out of place).
// With `no` empty it is a notice with one button.
// Modal like MessageBoxW: the owner is disabled while it is open. Enter = yes, Esc or closing = no.
struct ConfirmState { std::wstring title, body, yes, no, note; int hot = -1; bool done = false, answer = false; };
RECT ConfirmButton(const RECT& client, int index)
{
    const int w = Sc(client.bottom > Sc(300) ? 176 : 150), h = Sc(44), gap = Sc(12), pad = Sc(24);   // the taller one (a note) has longer buttons
    const int right = client.right - pad - (index == 0 ? 0 : w + gap);
    return RECT{right - w, client.bottom - pad - h, right, client.bottom - pad};
}
LRESULT CALLBACK ConfirmProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    auto* state = reinterpret_cast<ConfirmState*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    switch (message)
    {
    case WM_NCCREATE:
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams));
        break;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps; HDC target = BeginPaint(window, &ps);
        RECT client; GetClientRect(window, &client);
        HDC dc = CreateCompatibleDC(target);
        HBITMAP bitmap = CreateCompatibleBitmap(target, client.right, client.bottom);
        HGDIOBJ oldBitmap = SelectObject(dc, bitmap);
        HBRUSH bg = CreateSolidBrush(ColBg); FillRect(dc, &client, bg); DeleteObject(bg);
        Box(dc, RECT{0, 0, client.right, client.bottom}, 0, ColPanel, ColAccent);
        HBRUSH bar = CreateSolidBrush(ColAccent); RECT top{0, 0, client.right, Sc(4)}; FillRect(dc, &top, bar); DeleteObject(bar);
        const int pad = Sc(24);
        Txt(dc, state->title, RECT{pad, Sc(20), client.right - pad, Sc(56)}, boldFont, RGB(255, 255, 255),
            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        Txt(dc, state->body, RECT{pad, Sc(64), client.right - pad, client.bottom - Sc(84)}, font, RGB(196, 208, 228),
            DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
        if (!state->note.empty())
            Txt(dc, state->note, RECT{pad, client.bottom - Sc(132), client.right - pad, client.bottom - Sc(82)}, font, RGB(143, 163, 196),
                DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
        for (int i = 0; i < (state->no.empty() ? 1 : 2); ++i)
        {
            const RECT b = ConfirmButton(client, i);
            const bool hot = state->hot == i;
            if (i == 0) Box(dc, b, 10, hot ? ColAccentHi : ColAccent, ColAccent, false);
            else Box(dc, b, 10, hot ? ColSecondaryDown : ColSecondary, ColBorder);
            Txt(dc, i == 0 ? state->yes : state->no, b, boldFont, i == 0 ? RGB(255, 255, 255) : ColText,
                DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        BitBlt(target, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, oldBitmap); DeleteObject(bitmap); DeleteDC(dc);
        EndPaint(window, &ps);
        return 0;
    }
    case WM_MOUSEMOVE:
    {
        RECT client; GetClientRect(window, &client);
        const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        int hot = -1;
        for (int i = 0; i < (state->no.empty() ? 1 : 2); ++i) { const RECT b = ConfirmButton(client, i); if (PtInRect(&b, pt)) hot = i; }
        if (hot != state->hot) { state->hot = hot; InvalidateRect(window, nullptr, FALSE); }
        TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, window, 0}; TrackMouseEvent(&track);
        SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(hot >= 0 ? 32649 : 32512)));
        return 0;
    }
    case WM_MOUSELEAVE:
        if (state->hot != -1) { state->hot = -1; InvalidateRect(window, nullptr, FALSE); }
        return 0;
    case WM_LBUTTONUP:
    {
        RECT client; GetClientRect(window, &client);
        const POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        for (int i = 0; i < (state->no.empty() ? 1 : 2); ++i)
        {
            const RECT b = ConfirmButton(client, i);
            if (PtInRect(&b, pt)) { state->answer = i == 0; state->done = true; DestroyWindow(window); return 0; }
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wParam == VK_RETURN || wParam == VK_ESCAPE) { state->answer = wParam == VK_RETURN; state->done = true; DestroyWindow(window); }
        return 0;
    case WM_CLOSE:
        state->done = true; DestroyWindow(window); return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
bool ConfirmDialog(HWND owner, const std::wstring& title, const std::wstring& body, const std::wstring& yes, const std::wstring& no, const std::wstring& note = {})
{
    static bool registered = false;
    HINSTANCE instance = GetModuleHandleW(nullptr);
    if (!registered)
    {
        WNDCLASSW type{};
        type.hInstance = instance; type.lpfnWndProc = ConfirmProc; type.lpszClassName = L"OriginXConfirm";
        type.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        registered = RegisterClassW(&type) != 0;
    }
    ConfirmState state{title, body, yes, no, note};
    const int w = Sc(560), h = Sc(note.empty() ? 280 : 330);
    RECT o{}; GetWindowRect(owner, &o);
    HWND window = CreateWindowExW(WS_EX_DLGMODALFRAME, L"OriginXConfirm", title.c_str(), WS_POPUP,
        o.left + (o.right - o.left - w) / 2, o.top + (o.bottom - o.top - h) / 2, w, h, owner, nullptr, instance, &state);
    if (!window) return MessageBoxW(owner, body.c_str(), title.c_str(), no.empty() ? MB_OK | MB_ICONWARNING : MB_YESNO | MB_ICONQUESTION) == IDYES;
    EnableWindow(owner, FALSE);
    ShowWindow(window, SW_SHOW); SetForegroundWindow(window); SetFocus(window);
    MSG message{};
    while (!state.done && GetMessageW(&message, nullptr, 0, 0) > 0) { TranslateMessage(&message); DispatchMessageW(&message); }
    if (message.message == WM_QUIT) PostQuitMessage(static_cast<int>(message.wParam));
    EnableWindow(owner, TRUE); SetForegroundWindow(owner);
    return state.answer;
}

// The account is on another PC (look approved by the author 2026-12-29). true = use this PC instead.
// moveAt: when that is possible again (0 = now). wasHere: this PC was the account's before.
bool OtherPcDialog(long long moveAt, bool wasHere)
{
    const std::wstring note = Lang::T(L"使う PC を増やしたい場合は、Discord のチケットから申請してください。", L"To use more PCs, please ask in a ticket in our Discord.");
    const std::wstring later = Lang::T(L"あとで", L"Later");
    if (moveAt > 0)
    {
        const std::time_t at = static_cast<std::time_t>(moveAt);
        std::tm local{};
        localtime_s(&local, &at);
        wchar_t when[64]{};
        if (!Lang::English()) swprintf_s(when, L"%d月%d日 %d:%02d", local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min);
        else { wchar_t month[32]{}; wcsftime(month, 32, L"%B", &local); swprintf_s(when, L"%s %d, %d:%02d", month, local.tm_mday, local.tm_hour, local.tm_min); }
        ConfirmDialog(window, Lang::T(L"PC を替えられるのは、7日に1回です", L"You can change PCs once every 7 days"),
            Lang::T(L"次に替えられるのは ", L"The next change is possible on ") + std::wstring(when) +
            Lang::T(L" です。\nそれまでは、前の PC で使えます。", L".\nUntil then, OriginX works on the other PC."), Lang::T(L"閉じる", L"Close"), L"", note);
        return false;
    }
    if (wasHere)
        return ConfirmDialog(window, Lang::T(L"OriginX は、別の PC に替えられました", L"OriginX was moved to another PC"),
            Lang::T(L"この PC では使えません。\n自分で替えていない時は、ほかの人があなたの Discord を使っているかもしれません。Discord のパスワードを変えてください。",
                    L"It no longer works on this PC.\nIf you did not do this, someone else may be using your Discord account. Please change your Discord password."),
            Lang::T(L"この PC に戻す", L"Use this PC"), later, note);
    return ConfirmDialog(window, Lang::T(L"このアカウントは、別の PC で使われています", L"This account is used on another PC"),
        Lang::T(L"OriginX を使えるのは、1人につき1台です。\nこの PC に替えると、前の PC では使えなくなります。\n次に替えられるのは7日後です。",
                L"OriginX works on one PC per person.\nIf you use this PC, it stops working on the other one.\nThe next change is possible after 7 days."),
        Lang::T(L"この PC に替える", L"Use this PC"), later, note);
}

void DrawVersionItem(const DRAWITEMSTRUCT& item)
{
    if (!item.hDC || item.CtlID < VersionCardControl || item.CtlID >= VersionCardControl + VersionCardsShown) return;
    const size_t slot = item.CtlID - VersionCardControl;
    const VersionRow* row = nullptr;
    if (slot < versionFamilies.size() && item.itemID < versionFamilies[slot].rows.size())
        row = &versionFamilies[slot].rows[item.itemID];
    const bool enabled = row && ClientVersionSelectable(row->id, row->supported) && !(item.itemState & ODS_DISABLED);
    const bool highlighted = enabled && (item.itemState & ODS_SELECTED);
    Box(item.hDC, item.rcItem, 0, highlighted ? ColTile : ColPanel, 0, false);
    if (!row) return;
    const auto label = DisplayGameVersion(row->id) + (!row->supported ? Lang::T(L"　未対応・選択不可", L"  unsupported, cannot choose") :
        row->installed ? Lang::T(L"　インストール済み", L"  installed") : row->downloadable ? Lang::T(L"　ダウンロード", L"  download") : Lang::T(L"　配信リンクなし", L"  no download link"));
    RECT text = item.rcItem;
    text.left += Sc(10);
    text.right -= Sc(8);
    Txt(item.hDC, label, text, font, enabled ? ColText : RGB(77, 84, 100),
        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    if (enabled && (item.itemState & ODS_FOCUS)) DrawFocusRect(item.hDC, &item.rcItem);
}

void ClearVersionSelector(HDC dc, const RECT& r)
{
    if (!dc) return;
    const auto brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
    if (!brush) return;
    const COLORREF previous = SetDCBrushColor(dc, ColSide);
    FillRect(dc, &r, brush);
    SetDCBrushColor(dc, previous);
}

void DrawVersionSelector(HWND handle, HDC dc)
{
    if (!handle || !dc) return;
    RECT r{};
    if (!GetClientRect(handle, &r)) return;
    // RoundRect does not touch its four outside corners. Clear the entire client area first.
    ClearVersionSelector(dc, r);
    const bool enabled = IsWindowEnabled(handle) != FALSE;
    const bool focused = GetFocus() == handle;
    Box(dc, r, 6, ColPanel, enabled && focused ? ColAccentHi : ColLine);
    const int arrowWidth = Sc(34);
    const int centreX = r.right - arrowWidth / 2, centreY = (r.top + r.bottom) / 2;
    HPEN pen = CreatePen(PS_SOLID, std::max(1, Sc(2)), enabled ? ColMuted : RGB(77, 84, 100));
    if (pen)
    {
        const HGDIOBJ previous = SelectObject(dc, pen);
        MoveToEx(dc, centreX - Sc(5), centreY - Sc(2), nullptr);
        LineTo(dc, centreX, centreY + Sc(3));
        LineTo(dc, centreX + Sc(5), centreY - Sc(2));
        SelectObject(dc, previous);
        DeleteObject(pen);
    }
    const LRESULT choice = SendMessageW(handle, CB_GETCURSEL, 0, 0);
    const int id = GetDlgCtrlID(handle) - VersionCardControl;
    if (id < 0 || static_cast<size_t>(id) >= versionFamilies.size() || choice == CB_ERR ||
        static_cast<size_t>(choice) >= versionFamilies[static_cast<size_t>(id)].rows.size()) return;
    DRAWITEMSTRUCT item{};
    item.CtlID = GetDlgCtrlID(handle);
    item.itemID = static_cast<UINT>(choice);
    item.hDC = dc;
    item.rcItem = r;
    InflateRect(&item.rcItem, -Sc(2), -Sc(2));
    item.rcItem.right -= arrowWidth;
    item.itemState = enabled ? 0 : ODS_DISABLED;
    DrawVersionItem(item);
}

void DrawVersionBorder(HWND handle)
{
    if (!handle) return;
    RECT r{};
    if (!GetWindowRect(handle, &r)) return;
    r = RECT{0, 0, r.right - r.left, r.bottom - r.top};
    HDC dc = GetWindowDC(handle);
    if (!dc) return;
    HBRUSH brush = CreateSolidBrush(ColLine);
    if (brush)
    {
        // Cover both pixels of the standard raised white popup frame.
        FrameRect(dc, &r, brush);
        InflateRect(&r, -1, -1);
        FrameRect(dc, &r, brush);
        DeleteObject(brush);
    }
    ReleaseDC(handle, dc);
}

LRESULT CALLBACK VersionSelectorProc(HWND handle, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_PAINT)
    {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(handle, &paint);
        if (dc) DrawVersionSelector(handle, dc);
        EndPaint(handle, &paint);
        return 0;
    }
    if (message == WM_PRINTCLIENT)
    {
        if (wParam) DrawVersionSelector(handle, reinterpret_cast<HDC>(wParam));
        return 0;
    }
    if (message == WM_ERASEBKGND)
    {
        RECT r{};
        if (wParam && GetClientRect(handle, &r)) ClearVersionSelector(reinterpret_cast<HDC>(wParam), r);
        return 1;
    }
    const LRESULT result = nativeVersionSelectorProc ? CallWindowProcW(nativeVersionSelectorProc, handle, message, wParam, lParam) :
        DefWindowProcW(handle, message, wParam, lParam);
    if (message == WM_NCPAINT) DrawVersionBorder(handle);
    if (message == WM_SETFOCUS || message == WM_KILLFOCUS || message == WM_ENABLE ||
        message == CB_SETCURSEL || message == CB_SHOWDROPDOWN || message == WM_LBUTTONDOWN ||
        message == WM_LBUTTONUP || message == WM_KEYDOWN || message == WM_KEYUP)
        InvalidateRect(handle, nullptr, FALSE);
    return result;
}

LRESULT CALLBACK VersionListProc(HWND handle, UINT message, WPARAM wParam, LPARAM lParam)
{
    const LRESULT result = nativeVersionListProc ? CallWindowProcW(nativeVersionListProc, handle, message, wParam, lParam) :
        DefWindowProcW(handle, message, wParam, lParam);
    if (message == WM_NCPAINT) DrawVersionBorder(handle);
    return result;
}

std::wstring SecondLine(const std::wstring& text)
{
    const size_t a = text.find(L"\r\n");
    if (a == std::wstring::npos) return {};
    const size_t b = text.find(L"\r\n", a + 2);
    return text.substr(a + 2, b == std::wstring::npos ? std::wstring::npos : b - a - 2);
}

std::wstring Greeting()
{
    SYSTEMTIME t;
    GetLocalTime(&t);
    if (t.wHour >= 5 && t.wHour < 12) return L"Good Morning!";
    if (t.wHour >= 12 && t.wHour < 18) return L"Good Afternoon!";
    return L"Good Evening!";
}

// ---- Home: the Discord account and the release channel (bottom left), the version under Launch ----
// (docs/superpowers/specs/2026-11-09-release-channels-design.md)
struct LoginResult { std::string error, token; std::optional<AccountStatus> status; bool interactive = true; unsigned epoch = 0; bool newAvatar = false; };
std::thread accountThread;
std::atomic<bool> loginCancel{false};
bool channelMenuOpen = false;
std::thread avatarThread;
HBITMAP avatarBitmap = nullptr;

RECT HomeNormalLine() { return MR(282, 500, 600, 24); }   // under Home's buttons, centred
RECT HomeAccountPill() { return MR(22, 686, 236, 48); }   // bottom left (author, 2026-12-05)
RECT HomeAvatarRect() { return MR(28, 692, 36, 36); }
RECT HomeLoginButton() { return MR(22, 686, 236, 48); }
RECT HomeNameRect() { return MR(74, 688, 176, 44); }
RECT HomeChannelButton() { return MR(950, 23, 74, 22); }   // the chip in the version pill
// The channel menu (user, 2026-11-24 mock): one panel under the button, a small heading, then a row per channel.
constexpr int kMenuRow = 42, kMenuHead = 26;
RECT HomeChannelMenuPanel(int count) { return MR(752, 60, 300, kMenuHead + count * kMenuRow + 12); }
RECT HomeChannelMenuRow(int i, int count)
{
    const RECT panel = HomeChannelMenuPanel(count);
    return RECT{panel.left + Sc(10), panel.top + Sc(kMenuHead + 2 + i * kMenuRow), panel.right - Sc(10), panel.top + Sc(kMenuHead + 2 + i * kMenuRow + kMenuRow - 4)};
}
// Settings > General, left of the language switch (moved out of the channel menu, user 2026-11-24).
RECT LogoutRect() { return MR(800, 48, 124, 32); }

bool LoggedIn() { return !storedAccount.token.empty() && !accountExpired; }

void ReloadAvatar()
{
    if (avatarBitmap) { DeleteObject(avatarBitmap); avatarBitmap = nullptr; }
    if (!storedAccount.token.empty()) avatarBitmap = LoadAvatarBitmap(AvatarFile(privateDirectory), HomeAvatarRect().right - HomeAvatarRect().left);
}

// The browser login (interactive) or a refresh of the roles with the saved key, on a thread: both end in LoginMessage.
void StartAccount(bool interactive)
{
    if (accountBusy) return;
    const std::string token = interactive ? std::string{} : storedAccount.token;
    if (!interactive && token.empty()) return;
    if (accountThread.joinable()) accountThread.join();
    accountBusy = true;
    loginCancel = false;
    if (interactive) { Status(Lang::T(L"ブラウザーで Discord にログインしてください。終わるとここへ自動で戻ります。", L"Log in to Discord in your browser. You come back here automatically when done.")); Refresh(); }
    const unsigned epoch = accountEpoch.Now();
    accountThread = std::thread([interactive, token, epoch] {
        auto* result = new LoginResult;
        result->interactive = interactive;
        result->epoch = epoch;
        try
        {
            result->token = interactive ? LoginInBrowser(loginCancel) : token;
            // This PC's pass first (PcPass.h): the status names early and test only with it. A no is told at Launch.
            if (PcPass::Pc own; PcPass::LoadOrMakePc(own)) PcPass::Ask(own, result->token, "ask");
            AccountStatus status = FetchStatus(result->token);
            if (status.token.empty()) status.token = result->token;
            const fs::path icon = AvatarFile(privateDirectory);
            std::error_code ignored;
            if (status.avatarUrl.empty()) fs::remove(icon, ignored);
            else if (status.avatarUrl != LoadAccount(privateDirectory).avatarUrl || !fs::exists(icon, ignored))
            {
                fs::remove(icon, ignored);
                result->newAvatar = true;   // fetched after this answer is in: the updates do not wait for a picture
            }
            result->status = status;
        }
        catch (const std::exception& error) { result->error = error.what(); }
        if (!PostMessageW(window, LoginMessage, 0, reinterpret_cast<LPARAM>(result))) delete result;
    });
}

void StartAvatar(const std::string& url, unsigned epoch)
{
    if (avatarThread.joinable()) return;   // one is coming
    avatarThread = std::thread([url, epoch] {
        FetchAvatar(url, AvatarFile(privateDirectory));
        PostMessageW(window, AvatarMessage, epoch, 0);
    });
}

void Logout()
{
    loginCancel = true;
    accountEpoch.Invalidate();   // a login / refresh still running must not bring the account back
    DeleteAccount(privateDirectory);
    storedAccount = {};
    accountStatus.reset();
    accountExpired = false;
    wantedChannel = Channel::Stable;
    channelMenuOpen = false;
    ReloadAvatar();
    Save();
    Status(Lang::T(L"ログアウトしました。", L"Logged out."));
    Refresh();
}

struct MenuEntry { std::wstring label, who; Channel channel; bool current; };
std::vector<MenuEntry> ChannelMenu()
{
    std::vector<MenuEntry> entries;
    const auto allowed = accountStatus ? AllowedChannels(*accountStatus) : std::vector<Channel>{Channel::Stable};
    for (Channel channel : allowed)
        entries.push_back({Wide(ChannelName(channel)),
                           channel == Channel::Early ? std::wstring(L"creator・partner・developer・moderator")
                           : channel == Channel::Test ? Lang::T(L"moderator（開発中の確認）", L"moderator (work in progress)")
                                                      : Lang::T(L"みんな（一般向け）", L"Everyone (public)"),
                           channel, channel == wantedChannel});
    return entries;
}

// A rounded rectangle with smooth (anti-aliased) edges: coverage from the distance to the rounded outline,
// drawn through a premultiplied 32-bit bitmap. `shadow` > 0 adds a soft dark halo of that many pixels.
void SmoothBox(HDC dc, RECT r, int radius, COLORREF fill, COLORREF edge, bool border, int shadow)
{
    const int pad = shadow, w = r.right - r.left + pad * 2, h = r.bottom - r.top + pad * 2;
    if (w <= 0 || h <= 0) return;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap || !bits) { if (bitmap) DeleteObject(bitmap); Box(dc, r, radius, fill, edge, border); return; }
    auto* px = static_cast<uint32_t*>(bits);
    const double rad = (std::min)(double(radius), (std::min)(r.right - r.left, r.bottom - r.top) / 2.0);
    const double cx0 = pad + rad, cy0 = pad + rad, cx1 = pad + (r.right - r.left) - rad, cy1 = pad + (r.bottom - r.top) - rad;
    auto distance = [&](double x, double y) {   // < 0 inside the rounded rectangle
        const double dx = (std::max)({cx0 - x, 0.0, x - cx1}), dy = (std::max)({cy0 - y, 0.0, y - cy1});
        const double outside = std::sqrt(dx * dx + dy * dy);
        if (outside > 0) return outside - rad;
        return -(std::min)({x - (cx0 - rad), (cx1 + rad) - x, y - (cy0 - rad), (cy1 + rad) - y});
    };
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
        {
            const double d = distance(x + 0.5, y + 0.5);
            double a = std::clamp(0.5 - d, 0.0, 1.0);
            double cr = GetRValue(fill), cg = GetGValue(fill), cb = GetBValue(fill);
            if (border)
            {
                const double e = std::clamp(1.5 + d, 0.0, 1.0) * a;   // the outer pixel ring
                cr += (GetRValue(edge) - cr) * e; cg += (GetGValue(edge) - cg) * e; cb += (GetBValue(edge) - cb) * e;
            }
            double sa = 0;
            if (shadow > 0 && d > -0.5) { const double t = std::clamp(1.0 - (d + 2.0) / shadow, 0.0, 1.0); sa = 0.45 * t * t; }
            const double out = a + sa * (1 - a);
            const double k = out > 0 ? a / out : 0;
            const uint8_t A = static_cast<uint8_t>(out * 255 + 0.5);
            const auto ch = [&](double c) { return static_cast<uint32_t>(c * k * out + 0.5); };
            px[y * w + x] = (uint32_t(A) << 24) | (ch(cr) << 16) | (ch(cg) << 8) | ch(cb);
        }
    HDC source = CreateCompatibleDC(dc);
    HGDIOBJ previous = SelectObject(source, bitmap);
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    AlphaBlend(dc, r.left - pad, r.top - pad, w, h, source, 0, 0, w, h, blend);
    SelectObject(source, previous);
    DeleteDC(source);
    DeleteObject(bitmap);
}

void DrawAvatar(HDC dc, RECT r)
{
    const int size = r.right - r.left;
    if (avatarBitmap)
    {
        HDC source = CreateCompatibleDC(dc);
        HGDIOBJ previous = SelectObject(source, avatarBitmap);
        // made at this size by ReloadAvatar; the bitmap's own size is the source so it is never cut
        BITMAP info{};
        GetObjectW(avatarBitmap, sizeof info, &info);
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        AlphaBlend(dc, r.left, r.top, size, size, source, 0, 0, info.bmWidth, info.bmHeight, blend);
        SelectObject(source, previous);
        DeleteDC(source);
        return;
    }
    // no icon (none set, not downloaded, or it could not be read): a round badge with the first letter of the name
    Box(dc, r, size / 2, RGB(88, 101, 242), RGB(88, 101, 242), false);
    std::wstring name = Wide(storedAccount.name);
    const std::wstring letter = name.empty() ? std::wstring(L"D") : std::wstring(1, static_cast<wchar_t>(towupper(name[0])));
    Txt(dc, letter, r, boldFont, RGB(255, 255, 255), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

void ChannelColours(Channel channel, COLORREF& fill, COLORREF& edge, COLORREF& text)
{
    if (channel == Channel::Test) { fill = RGB(58, 31, 8); edge = RGB(163, 90, 20); text = RGB(255, 200, 138); }
    else if (channel == Channel::Early) { fill = RGB(14, 52, 40); edge = RGB(30, 120, 90); text = RGB(150, 230, 190); }
    else { fill = RGB(15, 42, 87); edge = RGB(29, 77, 156); text = RGB(214, 228, 255); }
}

// The second line under Launch: what Windows starts normally, and a switch to the chosen version when they differ.
bool NormalSwitchOffered()
{
    return state == State::Idle && normalRead == NormalRead::Known && !normalVersionId.empty() && selected.available &&
           normalVersionId != selected.target.id && ClientVersionSelectable(selected.target.id, selected.available);
}

void DrawNormalLine(HDC dc)
{
    RECT area = HomeNormalLine();
    std::wstring label = Lang::T(L"通常起動: ", L"Normal launch: "), value, link;
    if (state == State::Switching && !switchingId.empty())
        value = (normalVersionId.empty() ? std::wstring{} : Wide(normalVersionId) + L" → ") + Wide(switchingId) + Lang::T(L" に切り替え中…", L" switching…");
    else if (normalRead == NormalRead::Unknown || normalRead == NormalRead::Reading) value = Lang::T(L"確認中…", L"Checking…");
    else if (normalRead == NormalRead::Missing) value = normalReadNote.empty() ? std::wstring(Lang::T(L"読み取れません", L"unreadable")) : normalReadNote;
    else
    {
        value = Wide(normalVersionId);
        if (NormalSwitchOffered()) link = Wide(selected.target.id) + Lang::T(L" に切り替える  \u203A", L" — switch  \u203A");
        else if (normalVersionId == selected.target.id) value += Lang::T(L"  \u2713 同じ版", L"  ✓ same version");
    }
    SIZE labelSize{}, valueSize{};
    HGDIOBJ previous = SelectObject(dc, smallFont);
    GetTextExtentPoint32W(dc, label.c_str(), static_cast<int>(label.size()), &labelSize);
    GetTextExtentPoint32W(dc, value.c_str(), static_cast<int>(value.size()), &valueSize);
    SelectObject(dc, previous);
    const UINT flags = DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS;
    SIZE linkSize{};
    if (!link.empty())
    {
        previous = SelectObject(dc, smallFont);
        GetTextExtentPoint32W(dc, link.c_str(), static_cast<int>(link.size()), &linkSize);
        SelectObject(dc, previous);
    }
    const int total = labelSize.cx + valueSize.cx + (link.empty() ? 0 : Sc(14) + linkSize.cx);
    area.left = std::max(area.left, (area.left + area.right - total) / 2);   // centred under Home's buttons
    Txt(dc, label, area, smallFont, RGB(150, 160, 180), flags);
    RECT valueArea{area.left + labelSize.cx, area.top, area.right, area.bottom};
    Txt(dc, value, valueArea, smallFont, ColText, flags);
    if (!link.empty())
        Txt(dc, link, RECT{valueArea.left + valueSize.cx + Sc(14), area.top, area.right, area.bottom}, smallFont, ColAccentHi, flags);
}

// The version switch on Home (design 2026-11-26, the user's approved mock): the four steps with the current one lit,
// each finished step's time, the current step's percent, and the time since the switch began.
RECT SwitchStepsArea() { return MR(382, 428, 400, 196); }   // in the Settings button's place while switching

std::wstring Elapsed(ULONGLONG from, ULONGLONG to)
{
    const unsigned long long seconds = to > from ? (to - from) / 1000 : 0;
    wchar_t text[48];
    if (seconds >= 60) swprintf(text, 48, Lang::T(L"%llu分%02llu秒", L"%llum %02llus"), seconds / 60, seconds % 60);
    else swprintf(text, 48, Lang::T(L"%llu秒", L"%llus"), seconds);
    return text;
}

RECT SwitchTrackArea()
{
    const RECT card = SwitchStepsArea();
    return RECT{card.left + Sc(18), card.top + Sc(140), card.right - Sc(18), card.top + Sc(146)};
}

void DrawSwitchSteps(HDC dc)
{
    const RECT card = SwitchStepsArea();
    SmoothBox(dc, card, Sc(14), HomePanelFill, HomePanelEdge, true);
    const ULONGLONG now = GetTickCount64();
    const int current = std::clamp(switchSeenPhase, 0, 3);
    const bool working = InstallBar::Working(current, progressPercent);
    wchar_t size[48] = L"";
    if (switchTotal) swprintf(size, 48, L" %.2f GB", switchTotal.load() / 1073741824.0);
    const std::wstring names[4] = {
        Lang::T(L"確認", L"Check"),
        switchFromCache ? std::wstring(Lang::T(L"保存済みの版を使う（ダウンロードなし）", L"Saved copy (no download)")) : std::wstring(Lang::T(L"ダウンロード", L"Download")) + size,
        Lang::T(L"Windows にインストール", L"Windows installs it"),
        Lang::T(L"起動の準備", L"Getting ready")};
    for (int i = 0; i < 4; i++)
    {
        const int top = card.top + Sc(16) + i * Sc(30);
        const RECT dot{card.left + Sc(18), top + Sc(3), card.left + Sc(38), top + Sc(23)};
        const bool done = i < current, lit = i == current;
        if (done) SmoothBox(dc, dot, Sc(10), ColAccent, ColAccent, false);
        else SmoothBox(dc, dot, Sc(10), lit ? RGB(22, 34, 64) : HomePanelFill, lit ? ColAccentHi : RGB(55, 62, 75), true);
        Txt(dc, done ? std::wstring(L"\u2713") : std::to_wstring(i + 1), dot, smallFont, done || lit ? RGB(255, 255, 255) : ColMuted,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        const RECT name{dot.right + Sc(12), top, card.right - Sc(110), top + Sc(26)};
        Txt(dc, names[i], name, lit ? boldFont : smallFont, lit ? RGB(255, 255, 255) : done ? RGB(154, 161, 174) : ColMuted,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        std::wstring right;
        if (done && switchPhaseTick[i] && switchPhaseEndTick[i]) right = Lang::T(L"完了 ", L"done ") + Elapsed(switchPhaseTick[i], switchPhaseEndTick[i]);
        else if (lit && i == 2 && working) right = Lang::T(L"作業中", L"Working");
        else if (lit && (i == 1 || i == 2) && progressPercent >= 0) right = std::to_wstring(progressPercent) + L"%";
        if (!right.empty())
            Txt(dc, right, RECT{card.right - Sc(150), top, card.right - Sc(18), top + Sc(26)}, smallFont, RGB(154, 161, 174),
                DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    const RECT track = SwitchTrackArea();
    SmoothBox(dc, track, Sc(3), RGB(30, 33, 40), RGB(30, 33, 40), false);
    if (working)
    {
        // a light moving along the bar, brightest in its middle (InstallBar.h)
        const int width = track.right - track.left;
        HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(DC_BRUSH));
        for (int x = 0; x < width; x++)
        {
            const double a = InstallBar::GlowAlpha((x + 0.5) / width, now);
            if (a <= 0.0) continue;
            const double hi = a * a;   // the middle turns lighter blue
            auto mix = [&](int base, int accent, int light) {
                return static_cast<int>(base + (accent - base) * a + (light - accent) * hi * a);
            };
            SetDCBrushColor(dc, RGB(mix(30, GetRValue(ColAccent), GetRValue(ColAccentHi)), mix(33, GetGValue(ColAccent), GetGValue(ColAccentHi)),
                                    mix(40, GetBValue(ColAccent), GetBValue(ColAccentHi))));
            const RECT column{track.left + x, track.top, track.left + x + 1, track.bottom};
            FillRect(dc, &column, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        }
        SelectObject(dc, oldBrush);
    }
    if (progressPercent > 0 && (current == 1 || current == 2))
    {
        RECT fill = track;
        fill.right = fill.left + std::max<LONG>(Sc(6), (track.right - track.left) * progressPercent / 100);
        SmoothBox(dc, fill, Sc(3), ColAccent, ColAccent, false);
    }
    Txt(dc, Lang::T(L"経過 ", L"Elapsed ") + Elapsed(switchStartTick, now) + Lang::T(L"  ・  このウィンドウは閉じないでください", L"  ·  Keep this window open"),
        RECT{card.left + Sc(18), card.top + Sc(154), card.right - Sc(18), card.bottom - Sc(8)}, smallFont, ColMuted,
        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
}

// The background of both screens (2026-11 redesign): near black, a soft blue glow from the top, dark ridges at the
// bottom. Built once per window size into a bitmap (per-pixel glow is too slow to redo on every paint).
HBITMAP backdropBitmap = nullptr;
int backdropW = 0, backdropH = 0;

[[maybe_unused]] void DrawBackdrop(HDC dc, int width, int height)   // v1 background, kept for the next look
{
    if (!backdropBitmap || backdropW != width || backdropH != height)
    {
        if (backdropBitmap) DeleteObject(backdropBitmap);
        backdropBitmap = nullptr;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bitmap || !bits)
        {
            if (bitmap) DeleteObject(bitmap);
            RECT all{0, 0, width, height};
            HBRUSH brush = CreateSolidBrush(RGB(11, 12, 16));
            FillRect(dc, &all, brush);
            DeleteObject(brush);
            return;
        }
        auto* px = static_cast<uint32_t*>(bits);
        for (int y = 0; y < height; y++)
            for (int x = 0; x < width; x++)
            {
                double r = 11, g = 12, b = 16;
                const double ux = (x - width * 0.5) / (width * 0.7), uy = y / (height * 0.6);
                const double top = std::clamp(1.0 - std::sqrt(ux * ux + uy * uy), 0.0, 1.0);
                const double a1 = 0.30 * top * top;
                r += (47 - r) * a1; g += (109 - g) * a1; b += (255 - b) * a1;
                const double vx = (x - width * 0.5) / (width * 0.6), vy = (y - height * 1.1) / (height * 0.5);
                const double low = std::clamp(1.0 - std::sqrt(vx * vx + vy * vy), 0.0, 1.0);
                const double a2 = 0.8 * low;
                r += (22 - r) * a2; g += (48 - g) * a2; b += (107 - b) * a2;
                px[y * width + x] = (uint32_t(r + 0.5) << 16) | (uint32_t(g + 0.5) << 8) | uint32_t(b + 0.5);
            }
        HDC source = CreateCompatibleDC(dc);
        HGDIOBJ previous = SelectObject(source, bitmap);
        // Ridges: straight-edged peaks like the mock, two layers.
        const double ridge[][2] = {{0, .62}, {.12, .55}, {.26, .60}, {.40, .52}, {.52, .58}, {.64, .50}, {.78, .57}, {.90, .51}, {1, .55}};
        for (int layer = 0; layer < 2; layer++)
        {
            std::vector<POINT> points;
            for (const auto& p : ridge)
                points.push_back({static_cast<LONG>(p[0] * width), static_cast<LONG>(height * (layer ? p[1] + .14 : p[1] + .22) + (layer ? 0 : 0))});
            points.push_back({width, height});
            points.push_back({0, height});
            HBRUSH brush = CreateSolidBrush(layer ? RGB(11, 15, 26) : RGB(15, 22, 40));
            HGDIOBJ ob = SelectObject(source, brush), op = SelectObject(source, GetStockObject(NULL_PEN));
            if (layer) for (auto& p : points) if (p.y < height) p.y = static_cast<LONG>(std::min<double>(height, p.y + height * 0.14));
            Polygon(source, points.data(), static_cast<int>(points.size()));
            SelectObject(source, op);
            SelectObject(source, ob);
            DeleteObject(brush);
        }
        SelectObject(source, previous);
        DeleteDC(source);
        backdropBitmap = bitmap;
        backdropW = width;
        backdropH = height;
    }
    HDC source = CreateCompatibleDC(dc);
    HGDIOBJ previous = SelectObject(source, backdropBitmap);
    BitBlt(dc, 0, 0, width, height, source, 0, 0, SRCCOPY);
    SelectObject(source, previous);
    DeleteDC(source);
}

// ----------------------------- Flarial-style look (docs/superpowers/specs/2026-12-05-launcher-flarial-style-design.md) ----
// A rounded box with smooth edges, a vertical gradient fill (`fillAlpha` opaque), a rim of `edge` at `edgeAlpha` and an
// outer glow of `glow` fading over `glowPx` pixels, drawn through a premultiplied bitmap so the background shows through.
void FancyBox(HDC dc, RECT r, int radius, COLORREF top, COLORREF bottom, double fillAlpha, COLORREF edge, double edgeAlpha,
              COLORREF glow = 0, int glowPx = 0, double glowAlpha = 0)
{
    const int pad = std::max(0, glowPx), rw = r.right - r.left, rh = r.bottom - r.top, w = rw + pad * 2, h = rh + pad * 2;
    if (rw <= 0 || rh <= 0) return;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap || !bits) { if (bitmap) DeleteObject(bitmap); SmoothBox(dc, r, radius, top, edge, edgeAlpha > 0); return; }
    auto* px = static_cast<uint32_t*>(bits);
    const double rad = (std::min)(double(radius), (std::min)(rw, rh) / 2.0);
    const double cx0 = pad + rad, cy0 = pad + rad, cx1 = pad + rw - rad, cy1 = pad + rh - rad;
    auto distance = [&](double x, double y) {   // < 0 inside the rounded rectangle
        const double dx = (std::max)({cx0 - x, 0.0, x - cx1}), dy = (std::max)({cy0 - y, 0.0, y - cy1});
        const double outside = std::sqrt(dx * dx + dy * dy);
        if (outside > 0) return outside - rad;
        return -(std::min)({x - (cx0 - rad), (cx1 + rad) - x, y - (cy0 - rad), (cy1 + rad) - y});
    };
    for (int y = 0; y < h; y++)
    {
        const double t = std::clamp((y - pad + 0.5) / rh, 0.0, 1.0);
        const double fr = GetRValue(top) + (GetRValue(bottom) - GetRValue(top)) * t;
        const double fg = GetGValue(top) + (GetGValue(bottom) - GetGValue(top)) * t;
        const double fb = GetBValue(top) + (GetBValue(bottom) - GetBValue(top)) * t;
        for (int x = 0; x < w; x++)
        {
            const double d = distance(x + 0.5, y + 0.5);
            const double cover = std::clamp(0.5 - d, 0.0, 1.0);
            double a = cover * fillAlpha, pr = fr * a, pg = fg * a, pb = fb * a;
            const double ra = std::clamp(1.5 + d, 0.0, 1.0) * cover * edgeAlpha;   // the outer pixel ring
            pr = GetRValue(edge) * ra + pr * (1 - ra); pg = GetGValue(edge) * ra + pg * (1 - ra); pb = GetBValue(edge) * ra + pb * (1 - ra);
            a = ra + a * (1 - ra);
            if (glowPx > 0 && d > -0.5)
            {
                const double g = std::clamp(1.0 - (d + 0.5) / glowPx, 0.0, 1.0), ga = glowAlpha * g * g * (1 - a);
                pr += GetRValue(glow) * ga; pg += GetGValue(glow) * ga; pb += GetBValue(glow) * ga;
                a += ga;
            }
            const auto ch = [](double v) { return static_cast<uint32_t>(std::clamp(v, 0.0, 255.0) + 0.5); };
            px[y * w + x] = (ch(a * 255) << 24) | (ch(pr) << 16) | (ch(pg) << 8) | ch(pb);
        }
    }
    HDC source = CreateCompatibleDC(dc);
    HGDIOBJ previous = SelectObject(source, bitmap);
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    AlphaBlend(dc, r.left - pad, r.top - pad, w, h, source, 0, 0, w, h, blend);
    SelectObject(source, previous);
    DeleteDC(source);
    DeleteObject(bitmap);
}

// The glassy pill / panel used on the picture (dark, see-through, a faint light rim).
void GlassBox(HDC dc, RECT r, int radius, double alpha = 0.66)
{
    FancyBox(dc, r, radius, RGB(11, 16, 32), RGB(11, 16, 32), alpha, RGB(255, 255, 255), 0.10);
}

// The window's background: the author's screenshot blurred and darkened (HomeShot.h), still while pages slide.
HBITMAP backgroundBitmap = nullptr;
int backgroundW = -1, backgroundH = -1;
void DrawBackground(HDC dc, int width, int height)
{
    if (backgroundW != width || backgroundH != height)
    {
        if (backgroundBitmap) DeleteObject(backgroundBitmap);
        backgroundBitmap = HomeShot::Background(width, height, std::max(4, Sc(22)));
        backgroundW = width;
        backgroundH = height;
    }
    if (!backgroundBitmap)
    {
        RECT all{0, 0, width, height};
        HBRUSH base = CreateSolidBrush(RGB(8, 11, 20));
        FillRect(dc, &all, base);
        DeleteObject(base);
        return;
    }
    HDC source = CreateCompatibleDC(dc);
    HGDIOBJ previous = SelectObject(source, backgroundBitmap);
    BitBlt(dc, 0, 0, width, height, source, 0, 0, SRCCOPY);
    SelectObject(source, previous);
    DeleteDC(source);
}

// Top right: the Minecraft version OriginX starts and the channel; it opens Settings > Versions (the chip: the
// channel menu). The Discord account moved to Home's bottom left (author, 2026-12-05: swap them).
RECT VersionPillRect() { return MR(760, 16, 292, 36); }

void DrawChannelMenu(HDC dc)
{
    if (!channelMenuOpen) return;
    const auto entries = ChannelMenu();
    const int count = static_cast<int>(entries.size());
    const RECT panel = HomeChannelMenuPanel(count);
    SmoothBox(dc, panel, Sc(14), RGB(14, 18, 32), RGB(48, 58, 84), true, Sc(12));
    Txt(dc, Lang::T(L"配信先を選ぶ", L"Choose a channel"), RECT{panel.left + Sc(20), panel.top + Sc(8), panel.right, panel.top + Sc(kMenuHead)}, smallFont,
        RGB(150, 160, 182), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    for (int i = 0; i < count; i++)
    {
        const RECT row = HomeChannelMenuRow(i, count);
        COLORREF fill, edge, text;
        ChannelColours(entries[i].channel, fill, edge, text);
        if (entries[i].current) SmoothBox(dc, row, Sc(10), RGB(28, 36, 60), RGB(28, 36, 60), false);
        const int mid = (row.top + row.bottom) / 2;
        SmoothBox(dc, RECT{row.left + Sc(14), mid - Sc(5), row.left + Sc(24), mid + Sc(5)}, Sc(5), edge, edge, false);
        Txt(dc, entries[i].label, RECT{row.left + Sc(40), row.top + Sc(2), row.right - Sc(32), mid + Sc(1)}, menuNameFont, ColText,
            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        Txt(dc, entries[i].who, RECT{row.left + Sc(40), mid + Sc(1), row.right - Sc(32), row.bottom - Sc(2)}, menuNoteFont, RGB(160, 168, 188),
            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        if (entries[i].current)
            Txt(dc, L"\u2713", RECT{row.right - Sc(32), row.top, row.right - Sc(8), row.bottom}, menuNameFont, text, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
}

void DrawTopBar(HDC dc)
{
    // The logo, scaled smoothly once per size (GDI's icon scaling leaves jagged edges).
    const int logoSize = Sc(42);
    if (!logoBitmap || logoBitmapSize != logoSize)
    {
        if (logoBitmap) DeleteObject(logoBitmap);
        logoBitmap = HomeShot::Logo(GetModuleHandleW(nullptr), logoSize);
        logoBitmapSize = logoSize;
    }
    if (logoBitmap)
    {
        HDC source = CreateCompatibleDC(dc);
        HGDIOBJ previous = SelectObject(source, logoBitmap);
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        AlphaBlend(dc, Sc(14), Sc(10), logoSize, logoSize, source, 0, 0, logoSize, logoSize, blend);
        SelectObject(source, previous);
        DeleteDC(source);
    }
    else if (logoIcon) DrawIconEx(dc, Sc(14), Sc(10), logoIcon, logoSize, logoSize, 0, nullptr, DI_NORMAL);
    SIZE nameSize{};
    HGDIOBJ previousFont = SelectObject(dc, boldFont);
    GetTextExtentPoint32W(dc, L"OriginX", 7, &nameSize);
    SelectObject(dc, previousFont);
    Txt(dc, L"OriginX", MR(64, 9, 120, 28), boldFont, RGB(255, 255, 255), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    Txt(dc, L"Client", RECT{Sc(64) + nameSize.cx + Sc(6), Sc(9), Sc(300), Sc(37)}, boldFont, RGB(255, 255, 255), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    Txt(dc, LauncherBuild ? L"Launcher build " + std::to_wstring(LauncherBuild) : std::wstring(L"Launcher"), MR(64, 35, 200, 16), smallFont,
        RGB(120, 128, 144), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    // The version pill: "Minecraft 26.51.1", the channel chip, a small arrow.
    const RECT pill = VersionPillRect();
    GlassBox(dc, pill, Sc(10));
    const RECT chip = HomeChannelButton();
    const int textRight = chip.left - Sc(8);
    SIZE word{};
    previousFont = SelectObject(dc, smallFont);
    GetTextExtentPoint32W(dc, L"Minecraft", 9, &word);
    SelectObject(dc, previousFont);
    Txt(dc, L"Minecraft", RECT{pill.left + Sc(14), pill.top, textRight, pill.bottom}, smallFont, RGB(190, 198, 212), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    Txt(dc, Wide(selected.target.id), RECT{pill.left + Sc(14) + word.cx + Sc(7), pill.top, textRight, pill.bottom}, titleFont, RGB(255, 255, 255),
        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    COLORREF fill, edge, text;
    ChannelColours(wantedChannel, fill, edge, text);
    SmoothBox(dc, chip, (chip.bottom - chip.top) / 2, fill, edge, true);
    Txt(dc, Wide(ChannelName(wantedChannel)), chip, menuNoteFont, text, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    Txt(dc, L"\u25BC", RECT{chip.right, pill.top, pill.right - Sc(4), pill.bottom}, smallFont, RGB(140, 148, 164), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    Txt(dc, L"\uE921", MinimiseRect(), iconFont, RGB(214, 219, 228), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);   // ChromeMinimize
    Txt(dc, L"\uE8BB", CloseRect(), iconFont, RGB(214, 219, 228), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);      // ChromeClose
    DrawChannelMenu(dc);
}

// Home, bottom left: the Discord account (avatar, name, "Discord connected") or the login button.
void DrawAccountPill(HDC dc)
{
    const RECT pill = HomeAccountPill();
    if (!LoggedIn())
    {
        FancyBox(dc, pill, (pill.bottom - pill.top) / 2, RGB(88, 101, 242), RGB(71, 82, 196), 0.92, RGB(255, 255, 255), 0.18);
        Txt(dc, accountBusy ? Lang::T(L"ブラウザーで確認しています…", L"Waiting for the browser…") : (accountExpired ? Lang::T(L"Discord でログインし直す", L"Log in with Discord again") : Lang::T(L"Discord でログイン", L"Log in with Discord")), pill, titleFont,
            RGB(255, 255, 255), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        return;
    }
    GlassBox(dc, pill, (pill.bottom - pill.top) / 2);
    DrawAvatar(dc, HomeAvatarRect());
    const RECT name = HomeNameRect();
    const int mid = (name.top + name.bottom) / 2;
    Txt(dc, storedAccount.name.empty() ? std::wstring(L"Discord") : Wide(storedAccount.name), RECT{name.left, name.top, name.right, mid + Sc(1)}, titleFont, ColText,
        DT_LEFT | DT_BOTTOM | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    Txt(dc, Lang::T(L"Discord と連携中", L"Discord connected"), RECT{name.left, mid + Sc(2), name.right, name.bottom}, menuNoteFont, RGB(143, 160, 187),
        DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
}

// Home's two buttons, drawn by the window (child buttons would show a solid colour at their corners over the
// picture). The hidden Apply button still holds Launch's state: enabled and its label.
RECT HomeLaunchRect() { return MR(402, 336, 360, 78); }
RECT HomeSettingsRect() { return MR(402, 428, 360, 62); }
RECT HomeNewsTab() { return MR(1130, 318, 34, 116); }

void DrawHomeButtons(HDC dc)
{
    HWND apply = GetDlgItem(window, Apply);
    const bool enabled = apply && IsWindowEnabled(apply);
    wchar_t label[128]{};
    if (apply) GetWindowTextW(apply, label, 127);
    const RECT launch = HomeLaunchRect();
    if (enabled) FancyBox(dc, launch, Sc(16), RGB(61, 141, 255), RGB(29, 99, 230), 1.0, RGB(156, 202, 255), 0.45, ColAccent, Sc(26), 0.35);
    else FancyBox(dc, launch, Sc(16), RGB(30, 36, 52), RGB(24, 29, 42), 0.92, RGB(255, 255, 255), 0.08);
    const COLORREF ink = enabled ? RGB(255, 255, 255) : RGB(150, 160, 180);
    const std::wstring text = label[0] ? label : L"Launch";
    SIZE size{};
    HGDIOBJ previous = SelectObject(dc, homeButtonFont);
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    SelectObject(dc, previous);
    const bool play = text == L"Launch";
    const int tri = Sc(18), gap = play ? Sc(16) : 0, total = (play ? tri + gap : 0) + size.cx;
    const int left = (launch.left + launch.right - total) / 2, mid = (launch.top + launch.bottom) / 2;
    if (play)
    {
        POINT points[3] = {{left, mid - tri / 2 - 1}, {left, mid + tri / 2 + 1}, {left + tri * 7 / 8, mid}};
        HBRUSH brush = CreateSolidBrush(ink);
        HGDIOBJ ob = SelectObject(dc, brush), op = SelectObject(dc, GetStockObject(NULL_PEN));
        Polygon(dc, points, 3);
        SelectObject(dc, op);
        SelectObject(dc, ob);
        DeleteObject(brush);
    }
    Txt(dc, text, RECT{left + (play ? tri + gap : 0), launch.top, launch.right, launch.bottom}, homeButtonFont, ink, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (state == State::Switching) return;   // the switch's steps take the Settings button's place
    const RECT settings = HomeSettingsRect();
    FancyBox(dc, settings, Sc(14), RGB(14, 20, 36), RGB(10, 15, 28), 0.80, RGB(255, 255, 255), 0.11);
    const std::wstring word = L"Settings";
    previous = SelectObject(dc, settingsButtonFont);
    GetTextExtentPoint32W(dc, word.c_str(), static_cast<int>(word.size()), &size);
    SelectObject(dc, previous);
    const int glyph = Sc(22), gap2 = Sc(12), start = (settings.left + settings.right - (glyph + gap2 + size.cx)) / 2;
    Txt(dc, L"\uE713", RECT{start, settings.top, start + glyph, settings.bottom}, iconFont, RGB(226, 231, 240), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    Txt(dc, word, RECT{start + glyph + gap2, settings.top, settings.right, settings.bottom}, settingsButtonFont, RGB(226, 231, 240), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

// The right edge: a "News" tab (opens Settings > News), its word running down.
void DrawNewsTab(HDC dc)
{
    const RECT tab = HomeNewsTab();
    FancyBox(dc, RECT{tab.left, tab.top, tab.right + Sc(14), tab.bottom}, Sc(10), RGB(11, 16, 32), RGB(11, 16, 32), 0.72, RGB(255, 255, 255), 0.10);
    const int dot = Sc(6), cx = (tab.left + tab.right) / 2;
    SmoothBox(dc, RECT{cx - dot / 2, tab.top + Sc(14), cx - dot / 2 + dot, tab.top + Sc(14) + dot}, dot / 2, RGB(74, 160, 255), RGB(74, 160, 255), false);
    if (!newsFont) return;
    const std::wstring word = L"News";
    SIZE size{};
    HGDIOBJ previous = SelectObject(dc, newsFont);
    GetTextExtentPoint32W(dc, word.c_str(), static_cast<int>(word.size()), &size);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(223, 229, 239));
    // Turned a quarter clockwise: the run goes down from (x, y) and the letters' tops face right.
    const int x = cx + size.cy / 2, y = tab.top + Sc(28) + (tab.bottom - tab.top - Sc(28) - size.cx) / 2;
    TextOutW(dc, x, y, word.c_str(), static_cast<int>(word.size()));
    SelectObject(dc, previous);
}

bool InRect(const RECT& r, int x, int y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }

// Bottom right: Discord, YouTube, X and TikTok (SocialLinks.h). The one under the mouse lights up.
int socialHot = -1;
RECT HomeSocialRect(int i) { return MR(SocialLinks::At(i).x, SocialLinks::At(i).y, SocialLinks::kSize, SocialLinks::kSize); }
int SocialAt(int x, int y)
{
    for (int i = 0; i < SocialLinks::kCount; ++i) if (InRect(HomeSocialRect(i), x, y)) return i;
    return -1;
}
// A smooth one-colour shape, size x size: how much of each pixel it covers (SocialLinks.h, BackArrow.h).
void DrawMask(HDC dc, const std::vector<uint8_t>& mask, int x, int y, int size, COLORREF ink)
{
    BITMAPINFO info{};
    info.bmiHeader = {sizeof info.bmiHeader, size, -size, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bitmap || !bits) { if (bitmap) DeleteObject(bitmap); return; }
    for (size_t p = 0; p < mask.size(); ++p)
    {
        const uint32_t a = mask[p];
        static_cast<uint32_t*>(bits)[p] = (a << 24) | (GetRValue(ink) * a / 255 << 16) | (GetGValue(ink) * a / 255 << 8) | (GetBValue(ink) * a / 255);
    }
    HDC source = CreateCompatibleDC(dc);
    HGDIOBJ previous = SelectObject(source, bitmap);
    AlphaBlend(dc, x, y, size, size, source, 0, 0, size, size, BLENDFUNCTION{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA});
    SelectObject(source, previous);
    DeleteDC(source);
    DeleteObject(bitmap);
}
void DrawSocialLinks(HDC dc)
{
    for (int i = 0; i < SocialLinks::kCount; ++i)
    {
        const RECT box = HomeSocialRect(i);
        const bool hot = i == socialHot;
        if (hot) FancyBox(dc, box, Sc(14), RGB(24, 36, 66), RGB(18, 28, 54), 0.92, ColAccent, 0.95);
        else FancyBox(dc, box, Sc(14), RGB(14, 20, 36), RGB(10, 15, 28), 0.80, RGB(255, 255, 255), 0.11);
        const int size = Sc(23);
        DrawMask(dc, SocialLinks::Mask(i, size), (box.left + box.right - size) / 2, (box.top + box.bottom - size) / 2, size,
                 hot ? RGB(255, 255, 255) : RGB(170, 183, 208));
    }
}

// The update offer (user, 2026-11-26) as a slim bar at the bottom centre, with its button.
RECT UpdateBannerRect() { return MR(352, 682, 460, 50); }
RECT UpdateBannerButton() { return MR(706, 689, 98, 36); }
bool UpdateBannerShown()
{
    return offer != Offer::None && state != State::Switching &&
           (offerRunning || offerDone || state == State::Idle || (offer == Offer::Launcher && state == State::Checking && !launchAfterCheck));
}
// While nothing is offered: checking, up to date (for a moment) or the check failed (UpdateCheck.h).
UpdateCheck::View UpdateCheckView()
{
    if (state != State::Idle && state != State::Checking) return UpdateCheck::View::None;
    return updateCheck.Show(GetTickCount64(), UpdateBannerShown());
}
constexpr UINT_PTR CheckTimer = 8;   // turns the ring while checking and takes "up to date" away
void DrawUpdateCheck(HDC dc, UpdateCheck::View view)
{
    const RECT box = UpdateBannerRect();
    const int round = (box.bottom - box.top) / 2, mid = (box.top + box.bottom) / 2;
    const bool failed = view == UpdateCheck::View::Failed, current = view == UpdateCheck::View::UpToDate;
    if (current) FancyBox(dc, box, round, RGB(16, 58, 40), RGB(14, 48, 34), 0.85, RGB(60, 207, 122), 0.6);
    else if (failed) FancyBox(dc, box, round, RGB(40, 34, 44), RGB(32, 28, 38), 0.88, RGB(226, 160, 110), 0.5);
    else FancyBox(dc, box, round, RGB(18, 26, 46), RGB(14, 20, 36), 0.85, RGB(110, 140, 190), 0.4);
    const std::wstring text = failed ? Lang::T(L"更新を確認できませんでした", L"Could not check for updates") :
                              current ? Lang::T(L"最新です", L"Up to date") : Lang::T(L"更新を確認しています…", L"Checking for updates…");
    const COLORREF ink = current ? RGB(150, 240, 190) : RGB(226, 236, 255);
    if (failed)
    {
        const RECT button = UpdateBannerButton();
        Txt(dc, text, RECT{box.left + Sc(22), box.top, button.left - Sc(10), box.bottom}, titleFont, ink, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        FancyBox(dc, button, (button.bottom - button.top) / 2, RGB(61, 141, 255), RGB(29, 99, 230), 1.0, RGB(156, 202, 255), 0.4);
        Txt(dc, Lang::T(L"再試行", L"Retry"), button, titleFont, RGB(255, 255, 255), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        return;
    }
    SIZE size{};
    HGDIOBJ previous = SelectObject(dc, titleFont);
    GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &size);
    SelectObject(dc, previous);
    const int mark = Sc(18), gap = Sc(12), left = (box.left + box.right - (mark + gap + size.cx)) / 2;
    if (current) Txt(dc, L"\uE73E", RECT{left, box.top, left + mark, box.bottom}, iconFont, ink, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    else
    {
        const int lit = static_cast<int>(GetTickCount64() / 90 % 8);
        for (int i = 0; i < 8; i++)   // a ring of dots, the lit one going round with a tail
        {
            const int behind = (lit - i + 8) % 8, level = std::max(60, 255 - behind * 34);
            const double angle = i * 3.14159265 / 4;
            const int x = left + mark / 2 + static_cast<int>(std::lround(std::cos(angle) * Sc(7))), y = mid + static_cast<int>(std::lround(std::sin(angle) * Sc(7)));
            const COLORREF dot = RGB(level * 156 / 255, level * 202 / 255, level);
            SmoothBox(dc, RECT{x - Sc(2), y - Sc(2), x + Sc(2), y + Sc(2)}, Sc(2), dot, dot, false);
        }
    }
    Txt(dc, text, RECT{left + mark + gap, box.top, box.right, box.bottom}, titleFont, ink, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetTimer(window, CheckTimer, 90, nullptr);
}
void DrawUpdateBanner(HDC dc)
{
    if (const auto view = UpdateCheckView(); view != UpdateCheck::View::None) { DrawUpdateCheck(dc, view); return; }
    if (!UpdateBannerShown()) return;
    const RECT box = UpdateBannerRect();
    const bool done = offerDone && !offerRunning;
    const int round = (box.bottom - box.top) / 2;
    if (done) FancyBox(dc, box, round, RGB(16, 58, 40), RGB(14, 48, 34), 0.85, RGB(60, 207, 122), 0.6);
    else FancyBox(dc, box, round, RGB(19, 48, 106), RGB(16, 40, 90), 0.85, RGB(74, 141, 255), 0.55);
    std::wstring title = done ? Lang::T(L"アップデートしました", L"Updated") : Lang::T(L"アップデート", L"Update");
    std::wstring sub = offerDetail;
    if (offerRunning)
    {
        title = Lang::T(L"アップデート中 ", L"Updating ") + (progressPercent >= 0 ? std::to_wstring(progressPercent) + L"%" : std::wstring{});
        sub = offer == Offer::Launcher ? Lang::T(L"ランチャーを再起動します", L"Restarting the launcher") : Lang::T(L"ダウンロードして確認しています", L"Downloading and checking");
    }
    const int right = (!done && !offerRunning) ? UpdateBannerButton().left - Sc(10) : box.right - Sc(20);
    SIZE size{};
    HGDIOBJ previous = SelectObject(dc, titleFont);
    GetTextExtentPoint32W(dc, title.c_str(), static_cast<int>(title.size()), &size);
    SelectObject(dc, previous);
    Txt(dc, title, RECT{box.left + Sc(22), box.top, right, box.bottom}, titleFont, done ? RGB(150, 240, 190) : RGB(156, 202, 255), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    Txt(dc, sub, RECT{box.left + Sc(22) + size.cx + Sc(10), box.top, right, box.bottom}, smallFont, RGB(226, 236, 255), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    if (offerRunning && progressPercent >= 0)
    {
        const RECT track{box.left + Sc(22), box.bottom - Sc(9), box.right - Sc(22), box.bottom - Sc(6)};
        RECT fill = track;
        fill.right = fill.left + std::max<LONG>(Sc(4), (track.right - track.left) * progressPercent / 100);
        if (progressPercent > 0) SmoothBox(dc, fill, Sc(2), ColAccentHi, ColAccentHi, false);
    }
    if (!done && !offerRunning)
    {
        const RECT button = UpdateBannerButton();
        FancyBox(dc, button, (button.bottom - button.top) / 2, RGB(61, 141, 255), RGB(29, 99, 230), 1.0, RGB(156, 202, 255), 0.4);
        Txt(dc, Lang::T(L"更新する", L"Update"), button, titleFont, RGB(255, 255, 255), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
}

void DrawHome(HDC dc, int width, int height)
{
    (void)width;
    (void)height;
    // The greeting, or what is happening, in the middle.
    const std::wstring id = Wide(selected.target.id);
    const bool found = !Text(Game).empty();
    std::wstring title = Greeting(), sub = Lang::T(L"準備できました。遊びますか？", L"Ready to play?");
    if (state == State::Fetching) { title = L"Getting OriginX"; sub = L"Downloading and verifying files for " + id + L"..."; }
    else if (state == State::Switching) { title = L"Changing Minecraft to " + Wide(switchingId); sub.clear(); }
    else if (state == State::Preparing || state == State::Installing)
    {
        title = L"Preparing Minecraft " + id;
        sub = SecondLine(progressText);
        if (sub.empty()) sub = L"Please keep this window open.";
    }
    else if (state == State::Waiting || state == State::Attaching) { title = L"Starting Minecraft"; sub = L"Waiting for the game to connect..."; }
    else if (!selected.available) sub = L"Minecraft " + id + L" is waiting for OriginX support.";
    else if (!found) sub = L"Minecraft " + id + Lang::T(L" がこの PC に見つかりません。Versions で入っている版を選んでください。", L" is not on this PC. Pick your version in Versions.");
    Txt(dc, title, MR(132, 200, 900, 70), greetBigFont ? greetBigFont : greetFont, RGB(255, 255, 255), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    if (!sub.empty()) Txt(dc, sub, MR(132, 272, 900, 28), font, RGB(200, 207, 219), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

    DrawHomeButtons(dc);
    if (state == State::Switching) DrawSwitchSteps(dc);
    else DrawNormalLine(dc);

    // Under the buttons: the progress bar and the latest message (errors in red).
    if (progressPercent >= 0 && state != State::Switching && !offerRunning)
    {
        const RECT track = MR(452, 538, 260, 6);
        SmoothBox(dc, track, Sc(3), RGB(30, 36, 52), RGB(30, 36, 52), false);
        RECT fill = track;
        fill.right = fill.left + std::max<LONG>(Sc(6), (track.right - track.left) * progressPercent / 100);
        if (progressPercent > 0) SmoothBox(dc, fill, Sc(3), ColAccent, ColAccent, false);
        Txt(dc, std::to_wstring(progressPercent) + L"%", MR(720, 528, 60, 26), smallFont, RGB(255, 255, 255), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    const std::wstring status = Text(StatusText);
    if (!status.empty() && state != State::Switching)
    {
        size_t cut = status.find(L"\r\n");   // at most two lines; an error whole, down to the update bar
        if (cut != std::wstring::npos) cut = statusError ? std::wstring::npos : status.find(L"\r\n", cut + 2);
        Txt(dc, status.substr(0, cut), MR(232, 560, 700, statusError ? 114 : 44), smallFont, statusError ? ColError : RGB(186, 198, 220),
            DT_CENTER | DT_TOP | DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
    }
    DrawUpdateBanner(dc);
    DrawAccountPill(dc);
    DrawNewsTab(dc);
    DrawSocialLinks(dc);
}

// ----------------------------- Loading screen (author, 2026-12-15) -----------------------------
// While an update is downloaded and applied, the whole window shows the clock with the night sky turning round it
// (LoadingClock.h, look B, author 2026-12-28): the ring's light, the long hand and the stars' trails follow the percent.
constexpr UINT_PTR LoadingTimer = 7;
bool loadingTimerOn = false;
ULONGLONG loadingStart = 0, loadingDrawn = 0;
HFONT loadingPercentFont = nullptr, loadingWordFont = nullptr;
LoadingClock::Scene loadingScene;
LoadingClock::Motion loadingMotion;
std::vector<uint32_t> loadingPixels;

// Only while an update (launcher or OriginX) is being applied. After Launch the normal Home page with its progress
// bar stays, as before the clock (author, 2026-12-16).
bool LoadingScreenShown()
{
    return offerRunning;
}

// How far the update that was asked for is, 0..1; < 0 while that is not known (the list is still being read, or checked).
double OfferedUpdatePart()
{
    if (offer == Offer::Client) return packageProgress.Part();
    if (!readyLauncher.empty()) return 1;
    return launcherBytes ? std::min(1.0, static_cast<double>(launcherGot) / static_cast<double>(launcherBytes)) : -1;
}

void DrawLoadingScreen(HDC dc, int width, int height)
{
    const ULONGLONG now = GetTickCount64();
    if (!loadingStart) { loadingStart = loadingDrawn = now; loadingMotion = {}; }
    const double t = (now - loadingStart) / 1000.0;
    // Once it was known it stays: after the last byte the files are checked and put in place, which has no percent of its own.
    const double part = OfferedUpdatePart();
    loadingMotion.Step(part < 0 && loadingMotion.shown >= 0 ? 1 : part, (now - loadingDrawn) / 1000.0);
    loadingDrawn = now;
    loadingScene.Render(width, height, LoadingClock::Frame{t, loadingMotion.shown, loadingMotion.trail}, loadingPixels);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;   // top-down
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    SetDIBitsToDevice(dc, 0, 0, width, height, 0, 0, 0, height, loadingPixels.data(), &info, DIB_RGB_COLORS);

    const auto layout = LoadingClock::LayoutFor(width, height);
    const auto px = [&](double authored) { return static_cast<int>(std::lround(authored * layout.s)); };
    const auto made = [&](double size, int weight) {
        return CreateFontW(-px(size), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                           CLEARTYPE_QUALITY, VARIABLE_PITCH, L"Segoe UI");
    };
    if (!loadingPercentFont) loadingPercentFont = made(40, FW_LIGHT);
    if (!loadingWordFont) loadingWordFont = made(16, FW_NORMAL);
    if (loadingMotion.shown >= 0)
        Txt(dc, std::to_wstring(static_cast<int>(loadingMotion.shown * 100 + 0.5)) + L"%", RECT{px(40), height - px(100), px(400), height - px(42)},
            loadingPercentFont, RGB(255, 255, 255), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    Txt(dc, offer == Offer::Launcher ? L"Updating the launcher" : L"Downloading the update", RECT{px(42), height - px(48), px(600), height - px(20)},
        loadingWordFont, RGB(190, 203, 234), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    // The latest message when it is an error, under the clock.
    const std::wstring status = Text(StatusText);
    if (statusError && !status.empty())
        Txt(dc, status, RECT{px(120), static_cast<LONG>(layout.cy + layout.R * 1.12), width - px(120), height - px(104)}, smallFont, ColError,
            DT_CENTER | DT_TOP | DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);

    if (!loadingTimerOn && SetTimer(window, LoadingTimer, 33, nullptr)) loadingTimerOn = true;
}

// ----------------------------- Settings: a second screen below Home -----------------------------
// Versions (author, 2026-12-05: the cards were hard to read): one row per supported version, the chosen one first
// and lit, the others newest first with what their button does; unsupported versions on one grey line.
constexpr int kVersionRowsShown = 6;
int versionListScroll = 0;
RECT VersionRowRect(int slot) { return MR(328, 84 + slot * 62, 788, 54); }   // authored in the old tab place (shifted)
RECT VersionRowButton(int slot)
{
    const RECT row = VersionRowRect(slot);
    return RECT{row.right - Sc(14) - Sc(214), row.top + Sc(9), row.right - Sc(14), row.bottom - Sc(9)};
}

std::vector<VersionRow> VersionList(std::vector<std::string>* unsupported = nullptr)
{
    std::vector<VersionRow> list;
    for (const auto& family : versionFamilies)
        for (const auto& row : family.rows)
        {
            if (ClientVersionSelectable(row.id, row.supported)) list.push_back(row);
            else if (unsupported) unsupported->push_back(row.id);
        }
    std::stable_sort(list.begin(), list.end(), [](const VersionRow& a, const VersionRow& b) {
        // Newest first, always: the version in use stays where it belongs (the author asked, 2026-12-09)
        return CompareVersionIds(a.id, b.id) > 0;
    });
    if (unsupported)
        std::sort(unsupported->begin(), unsupported->end(), [](const std::string& a, const std::string& b) { return CompareVersionIds(a, b) > 0; });
    return list;
}

void ClampVersionScroll(size_t count)
{
    versionListScroll = std::clamp(versionListScroll, 0, std::max(0, static_cast<int>(count) - kVersionRowsShown));
}

// What a row's button says; empty when the row has no button (the chosen version, or one being switched to).
std::wstring VersionRowAction(const VersionRow& row)
{
    if (row.id == switchingId || row.id == selected.target.id) return {};
    if (row.installed) return Lang::T(L"これを使う", L"Use this");
    if (row.downloadable) return Lang::T(L"ダウンロードして使う", L"Download & use");
    return Lang::T(L"配信リンクなし", L"No download link");
}

RECT SyncSwitchRect() { return MR(1032, 532, 72, 34); }

void DrawSyncSwitch(HDC dc)
{
    const RECT track = SyncSwitchRect();
    const int height = track.bottom - track.top, inset = Sc(4);
    if (syncNormal) FancyBox(dc, track, height / 2, RGB(90, 162, 255), RGB(29, 99, 230), 1.0, RGB(156, 202, 255), 0.3);
    else SmoothBox(dc, track, height / 2, ColSide, ColBorder, true);
    const int knob = height - 2 * inset;
    const int left = syncNormal ? track.right - inset - knob : track.left + inset;
    SmoothBox(dc, RECT{left, track.top + inset, left + knob, track.top + inset + knob}, knob / 2, RGB(255, 255, 255), RGB(255, 255, 255), false);
}

void DrawVersions(HDC dc)
{
    Txt(dc, channelVersionsNote.empty() ? Lang::T(L"選んだ版が Launch で起動します。", L"The version you choose is the one Launch starts.") : channelVersionsNote,
        MR(328, 46, 788, 28), smallFont, ColMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    std::vector<std::string> unsupported;
    const auto list = VersionList(&unsupported);
    ClampVersionScroll(list.size());
    if (list.empty()) Txt(dc, Lang::T(L"バージョンの一覧を読み込んでいます…", L"Loading the version list…"), MR(332, 92, 700, 40), font, ColMuted);
    std::string newest;
    for (const auto& row : list) if (newest.empty() || CompareVersionIds(row.id, newest) > 0) newest = row.id;
    const bool idle = state == State::Idle;
    for (int slot = 0; slot < kVersionRowsShown; ++slot)
    {
        const size_t index = static_cast<size_t>(versionListScroll + slot);
        if (index >= list.size()) break;
        const VersionRow& row = list[index];
        const RECT r = VersionRowRect(slot);
        const bool chosen = row.id == selected.target.id;
        if (chosen) FancyBox(dc, r, Sc(12), RGB(24, 52, 104), RGB(16, 30, 58), 1.0, RGB(90, 162, 255), 0.75);
        else SmoothBox(dc, r, Sc(12), RGB(20, 25, 37), RGB(33, 41, 58), true);
        const int mid = (r.top + r.bottom) / 2;
        const std::wstring id = Wide(row.id);
        SIZE size{};
        HGDIOBJ previous = SelectObject(dc, heroFont);
        GetTextExtentPoint32W(dc, id.c_str(), static_cast<int>(id.size()), &size);
        SelectObject(dc, previous);
        const int textLeft = r.left + Sc(22);
        Txt(dc, id, RECT{textLeft, r.top, r.left + Sc(260), r.bottom}, heroFont, RGB(255, 255, 255), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        int after = textLeft + size.cx + Sc(10);
        if (row.id == newest && list.size() > 1)
        {
            const RECT tag{after, mid - Sc(11), after + Sc(46), mid + Sc(11)};
            SmoothBox(dc, tag, Sc(11), RGB(20, 44, 92), RGB(54, 110, 210), true);
            Txt(dc, L"NEW", tag, menuNoteFont, RGB(156, 202, 255), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            after = tag.right + Sc(10);
        }
        const int statusLeft = std::max(static_cast<int>(r.left) + Sc(170), after);
        std::wstring place = row.installed ? Lang::T(L"この PC にあります", L"On this PC") : Lang::T(L"この PC にありません", L"Not on this PC");
        if (row.id == normalVersionId) place += Lang::T(L"・通常起動", L" \u00B7 normal launch");
        if (row.installed)
        {
            SmoothBox(dc, RECT{statusLeft, mid - Sc(5), statusLeft + Sc(10), mid + Sc(5)}, Sc(5), RGB(74, 222, 150), RGB(74, 222, 150), false);
            Txt(dc, place, RECT{statusLeft + Sc(18), r.top, r.right - Sc(240), r.bottom}, smallFont, RGB(200, 210, 226), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        }
        else Txt(dc, place, RECT{statusLeft, r.top, r.right - Sc(240), r.bottom}, smallFont, ColMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        const RECT button = VersionRowButton(slot);
        if (row.id == switchingId)
        {
            const std::wstring now = switchPhase.load() == 0 ? Lang::T(L"確認中…", L"Checking…") : switchPhase.load() == 1 ?
                Lang::T(L"ダウンロード中 ", L"Downloading ") + std::to_wstring(std::max(progressPercent, 0)) + L"%" : Lang::T(L"インストール中…", L"Installing…");
            Txt(dc, now, button, titleFont, ColAccentHi, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        else if (chosen) Txt(dc, Lang::T(L"\u2713 使用中", L"\u2713 Using now"), button, titleFont, RGB(156, 202, 255), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        else
        {
            const bool usable = idle && (row.installed || row.downloadable);
            SmoothBox(dc, button, Sc(10), usable ? RGB(34, 41, 58) : RGB(22, 26, 36), usable ? RGB(58, 68, 94) : RGB(34, 40, 54), true);
            Txt(dc, VersionRowAction(row), button, titleFont, usable ? RGB(236, 240, 248) : ColDisabledText, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
    }
    const int shown = static_cast<int>(std::min<size_t>(list.size() - std::min<size_t>(list.size(), versionListScroll), kVersionRowsShown));
    int y = 84 + std::max(1, shown) * 62;
    if (list.size() > static_cast<size_t>(kVersionRowsShown))
        Txt(dc, Lang::T(L"ホイールでほかの版も見られます（全 ", L"Scroll for more (") + std::to_wstring(list.size()) + Lang::T(L" 件）", L" in all)"),
            MR(328, y - 6, 788, 20), menuNoteFont, ColMuted, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (!unsupported.empty())
    {
        std::wstring ids;
        for (const auto& id : unsupported) ids += (ids.empty() ? L"" : L" \u00B7 ") + Wide(id);
        Txt(dc, Lang::T(L"OriginX 未対応: ", L"Not supported by OriginX yet: ") + ids, MR(332, y + 12, 780, 22), smallFont, RGB(110, 122, 146),
            DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }
    Txt(dc, Lang::T(L"公開一覧: ", L"Published list: ") + versionDbNote, MR(332, y + 36, 780, 20), menuNoteFont, RGB(96, 106, 128),
        DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    // The normal-launch switch (moved here from General).
    const RECT box = MR(328, 516, 788, 68);
    SmoothBox(dc, box, Sc(12), RGB(20, 25, 37), RGB(33, 41, 58), true);
    Txt(dc, Lang::T(L"通常起動も切り替える", L"Switch the normal launch too"), MR(350, 524, 640, 26), titleFont, ColText, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    Txt(dc, syncNormal ? Lang::T(L"Launch と版の選択で、Windows の通常起動の版も合わせます。", L"Launch and choosing a version also change Windows' normal-launch version.")
                       : Lang::T(L"いつもの Minecraft の版は変わりません。", L"Your usual Minecraft version stays as it is."),
        MR(350, 550, 660, 24), smallFont, ColMuted, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    DrawSyncSwitch(dc);
}

void Divider(HDC dc, int y)
{
    RECT line = MR(328, y, 788, 1);
    line.bottom = line.top + 1;
    HBRUSH brush = CreateSolidBrush(ColLine);
    FillRect(dc, &line, brush);
    DeleteObject(brush);
}

// Settings > General, top right: 日本語 | English (user, 2026-11-17). The HUD reads the same choice (LangWin.h).
RECT LanguageRect(int half) { return MR(936 + half * 90, 48, 90, 32); }

void DrawLanguageSwitch(HDC dc)
{
    for (int half = 0; half < 2; half++)
    {
        const bool on = (half == 1) == Lang::English();
        const RECT r = LanguageRect(half);
        Box(dc, r, Sc(8), on ? ColAccent : ColSide, on ? ColAccent : ColBorder);
        Txt(dc, half ? L"English" : L"日本語", r, smallFont, on ? RGB(255, 255, 255) : ColMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
}

// The texts set when the window was made; the drawn ones follow on the next paint.
void Relabel()
{
    const std::pair<int, const wchar_t*> labels[] = {
        {AutoDetect, Lang::T(L"自動検出", L"Auto-detect")}, {PickGame, Lang::T(L"選択…", L"Select…")},
        {ImportGame, Lang::T(L"フォルダーを追加…", L"Add folder…")}, {CheckUpdates, Lang::T(L"更新を確認", L"Check for updates")},
        {Guide, Lang::T(L"使い方・必要な部品", L"Guide & required components")}};
    for (const auto& [id, text] : labels) SetWindowTextW(GetDlgItem(window, id), text);
    SetWindowTextW(window, Lang::T(L"OriginX Client — 適用・起動", L"OriginX Client — Apply & Launch"));
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

void DrawGeneral(HDC dc)
{
    const UINT wrap = DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX;
    Txt(dc, L"Game location", MR(328, 52, 500, 28), boldFont, ColText);
    DrawLanguageSwitch(dc);
    if (LoggedIn())
    {
        const RECT r = LogoutRect();
        Box(dc, r, Sc(8), ColSide, ColBorder);
        Txt(dc, Lang::T(L"ログアウト", L"Log out"), r, smallFont, ColMuted, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    Txt(dc, Lang::T(L"選択した版（", L"The Minecraft game for the chosen version (") + Wide(selected.target.id) + Lang::T(L"）のMinecraft本体。自動検出、または「選択…」で指定します。", L"). Auto-detect, or set it with \"Select…\"."),
        MR(328, 82, 790, 24), smallFont, ColMuted);
    Divider(dc, 178);
    Txt(dc, L"Version folders", MR(328, 198, 500, 28), boldFont, ColText);
    Txt(dc, Lang::T(L"LeviLauncherなどで入れた版のフォルダーを追加すると、Version の一覧に出ます。", L"Add a version folder installed with LeviLauncher or similar to show it in the Version list."), MR(328, 228, 540, 44), smallFont, ColMuted, wrap);
    Divider(dc, 286);
    Txt(dc, L"Updates", MR(328, 306, 500, 28), boldFont, ColText);
    Txt(dc, Lang::T(L"新しい版があるか調べます。ランチャーを開いた時にも調べています。", L"Looks for new versions. The launcher also does this when it opens."), MR(328, 336, 540, 44), smallFont, ColMuted, wrap);
    Divider(dc, 394);
    Txt(dc, L"Help", MR(328, 414, 500, 28), boldFont, ColText);
    Txt(dc, Lang::T(L"使い方と、ゲームに必要なWindowsの部品。", L"How to use it, and the Windows components the game needs."), MR(328, 444, 540, 44), smallFont, ColMuted, wrap);
}

void DrawLogs(HDC dc)
{
    Txt(dc, L"Open log file", LogFileLink(), smallFont, ColAccentHi, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    const RECT inner = MR(324, 40, 792, 552);
    Box(dc, inner, 12, ColSide, ColLine);
    const int timeWidth = Sc(52), pad = Sc(14);
    std::vector<int> heights(history.size());
    int total = 0;
    for (size_t n = 0; n < history.size(); n++)
    {
        RECT measure{inner.left + pad + timeWidth, 0, inner.right - pad, 0};
        HGDIOBJ old = SelectObject(dc, smallFont);
        DrawTextW(dc, history[n].text.c_str(), -1, &measure, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, old);
        heights[n] = measure.bottom - measure.top + Sc(8);
        total += heights[n];
    }
    const int room = inner.bottom - inner.top - 2 * pad;
    size_t first = 0;
    while (first < history.size() && total > room) total -= heights[first++];   // oldest lines scroll away
    int top = inner.top + pad;
    for (size_t n = first; n < history.size(); n++)
    {
        const LogLine& line = history[n];
        const COLORREF colour = line.error ? ColError : line.live ? ColAccentHi : ColText;
        Txt(dc, line.time, RECT{inner.left + pad, top, inner.left + pad + timeWidth, top + heights[n]}, smallFont, ColMuted);
        Txt(dc, line.text, RECT{inner.left + pad + timeWidth, top, inner.right - pad, top + heights[n]}, smallFont, colour,
            DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
        top += heights[n];
    }
}

// News (2026-11 redesign): filled from the signed news list in a later change; until then, a quiet empty state.
void DrawNews(HDC dc)
{
    Txt(dc, Lang::T(L"更新のお知らせはまだありません。", L"No news yet."), MR(328, 52, 788, 30), font, ColMuted);
}

// Settings: one dark panel on the picture, the arrow back to Home (author, 2026-12-30: look A), the title and text tabs (General, Versions, Logs, News).
RECT SettingsPanelRect() { return MR(154, 72, 840, 664); }
RECT SettingsBackRect() { return MR(180, 95, 38, 38); }
bool backHot = false;   // the mouse is on it
RECT SettingsTabRect(int i) { return MR(590 + i * 94, 96, 92, 36); }   // i = settingsTab

void DrawSettingsScene(HDC dc, int width, int height)
{
    (void)width;
    (void)height;
    // Opaque ColPanel: the General page's real controls paint that colour around themselves.
    FancyBox(dc, SettingsPanelRect(), Sc(18), ColPanel, ColPanel, 1.0, RGB(255, 255, 255), 0.09, RGB(0, 0, 0), Sc(26), 0.55);
    const RECT back = SettingsBackRect();
    if (backHot) FancyBox(dc, back, Sc(11), RGB(24, 36, 66), RGB(18, 28, 54), 1.0, ColAccent, 0.95);
    else FancyBox(dc, back, Sc(11), RGB(20, 28, 48), RGB(14, 21, 38), 1.0, RGB(255, 255, 255), 0.13);
    const int arrow = Sc(20);
    DrawMask(dc, BackArrow::Mask(arrow), (back.left + back.right - arrow) / 2 - Sc(1), (back.top + back.bottom - arrow) / 2, arrow,
             backHot ? RGB(255, 255, 255) : RGB(223, 230, 245));
    Txt(dc, L"Settings", MR(234, 88, 300, 50), homeButtonFont, RGB(255, 255, 255), DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    const RECT first = SettingsTabRect(0), last = SettingsTabRect(3);
    SmoothBox(dc, RECT{first.left - Sc(4), first.top - Sc(4), last.right + Sc(4), last.bottom + Sc(4)}, Sc(12), RGB(8, 11, 19), RGB(30, 37, 54), true);
    const wchar_t* names[4] = {L"General", L"Versions", L"Logs", L"News"};
    for (int i = 0; i < 4; i++)
    {
        const RECT r = SettingsTabRect(i);
        const bool on = i == settingsTab;
        if (on) FancyBox(dc, r, Sc(9), RGB(61, 141, 255), RGB(29, 99, 230), 1.0, RGB(156, 202, 255), 0.35, ColAccent, Sc(8), 0.25);
        Txt(dc, names[i], r, tabFont, on ? RGB(255, 255, 255) : RGB(139, 147, 163), DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    // The tab content is authored at the old place and shifted here.
    POINT origin{};
    GetViewportOrgEx(dc, &origin);
    SetViewportOrgEx(dc, origin.x + Sc(kTabDx), origin.y + Sc(kTabDy), nullptr);
    if (settingsTab == 1) DrawVersions(dc);
    else if (settingsTab == 2) DrawLogs(dc);
    else if (settingsTab == 3) DrawNews(dc);
    else DrawGeneral(dc);
    SetViewportOrgEx(dc, origin.x, origin.y, nullptr);
}

// While the screens slide the real controls are hidden; draw pictures of them in their places.
void DrawControlFaces(HDC dc, const std::vector<int>& ids)
{
    for (int id : ids)
    {
        HWND control = GetDlgItem(window, id);
        if (!control) continue;
        RECT r;
        GetWindowRect(control, &r);
        MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&r), 2);
        wchar_t label[512]{};
        GetWindowTextW(control, label, 511);
        if (id == Game)
        {
            Box(dc, r, 4, ColPanel, ColBorder);
            RECT text{r.left + Px(6), r.top, r.right - Px(6), r.bottom};
            Txt(dc, label, text, font, ColText, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
            continue;
        }
        DrawButtonFace(dc, r, label, static_cast<UINT>(id), !IsWindowEnabled(control), false, false,
                       ButtonUnder(static_cast<UINT>(id), (r.top + r.bottom) / 2));
    }
}

// The picture stays; Home is on top and Settings right below it. `scroll` is 0 on Home, 1 on Settings, in between
// while sliding. The top bar stays too.
void DrawUi(HDC dc, int width, int height)
{
    if (LoadingScreenShown() && scroll == 0 && !scrolling)
    {
        DrawLoadingScreen(dc, width, height);
        DrawTopBar(dc);
        return;
    }
    loadingStart = 0;
    DrawBackground(dc, width, height);
    const int offset = static_cast<int>(std::lround(scroll * height));
    if (offset < height)
    {
        SetViewportOrgEx(dc, 0, -offset, nullptr);
        DrawHome(dc, width, height);
    }
    if (offset > 0)
    {
        SetViewportOrgEx(dc, 0, height - offset, nullptr);
        DrawSettingsScene(dc, width, height);
        if (scrolling && settingsTab == 0) DrawControlFaces(dc, {Game, AutoDetect, PickGame, ImportGame, CheckUpdates, Guide});
    }
    SetViewportOrgEx(dc, 0, 0, nullptr);
    DrawTopBar(dc);
}


// Launch was pressed: once the update check has its answers, start - or stop when that check found an update.
void LaunchIfChecked()
{
    if (!launchAfterCheck || state != State::Idle || updateCheck.Running(GetTickCount64())) return;
    launchAfterCheck = false;
    const bool held = launchHeldForCheck;
    launchHeldForCheck = false;
    LaunchTime("update check done");
    UpdateLaunchGate();
    if (offerRunning || (held && offer != Offer::None && !offerDone))
    {
        launchClickAt = 0;
        Status(Lang::T(L"アップデートがあります。先に更新してください。", L"There is an update. Update first, then launch."));
        return;
    }
    if (!selected.available) throw std::runtime_error(selected.reason);
    launchNote.clear();
    // (user, 2026-11-09) Switch on: Windows' normal-launch version follows the chosen one (no download when
    // Windows already has it). Off: OriginX's copy / the found install starts, Windows is not touched; a version
    // not on this PC at all can only come from Windows, so that is asked first.
    const std::string id = selected.target.id;
    if (syncNormal) StartSwitch(id, true);
    else if (installedGames.count(id) || !Text(Game).empty()) FetchAndApply();
    else if (ConfirmDialog(window, Lang::T(L"Minecraft ", L"Minecraft ") + Wide(id) + Lang::T(L" をダウンロードしますか？", L" — download?"),
                           L"Minecraft " + Wide(id) + Lang::T(L" はまだこの PC にありません。\r\n\r\nMicrosoft からダウンロード（数GB）して Windows に入れてから起動します。"
                                  L"Windows の通常起動の版も ", L" is not on this PC yet.\r\n\r\nIt will be downloaded from Microsoft (several GB) and installed in Windows before launching. "
                                  L"Windows' normal-launch version also changes to ") + Wide(id) + Lang::T(L" に変わります。", L"."),
                           Lang::T(L"ダウンロード", L"Download"), Lang::T(L"やめる", L"Cancel")))
        StartSwitch(id, true, true);
    else Status(Lang::T(L"起動を取り消しました（Minecraft ", L"Launch cancelled (Minecraft ") + Wide(id) + Lang::T(L" はこの PC にありません）。", L" is not on this PC)."));
}

LRESULT CALLBACK WindowProc(HWND handle, UINT message, WPARAM wParam, LPARAM lParam)
{
    try
    {
        switch (message)
        {
        case WM_CREATE: window = handle; BuildUi(); return 0;
        case WM_NCHITTEST:
        {
            // v2: no Windows title bar; the top bar drags the window except where it has something to click.
            POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(handle, &point);
            if (point.y >= 0 && point.y < Sc(kTitleBarHeight))
            {
                const RECT active[] = {MinimiseRect(), CloseRect(), VersionPillRect()};
                for (const RECT& r : active) if (InRect(r, point.x, point.y)) return HTCLIENT;
                if (channelMenuOpen) return HTCLIENT;
                return HTCAPTION;
            }
            return HTCLIENT;
        }
        case CheckMessage: CheckEverything(); return 0;
        case LauncherFoundMessage:   // a newer stable launcher: its download goes on in the thread
            launcherFound = static_cast<uint64_t>(wParam);
            LauncherUpdateDiagnostic("Launcher build " + std::to_string(launcherFound) + " found; offered while it downloads");
            UpdateLaunchGate();
            UpdateAnswer(UpdateCheck::Launcher, true);
            Refresh();
            LaunchIfChecked();
            return 0;
        case AvatarMessage:
            if (avatarThread.joinable()) avatarThread.join();
            if (storedAccount.token.empty()) DeleteAccount(privateDirectory);   // logged out meanwhile: the icon file goes too
            ReloadAvatar();
            Refresh();
            return 0;
        case LauncherUpdateMessage:
        {
            std::unique_ptr<LauncherUpdateResult> result(reinterpret_cast<LauncherUpdateResult*>(lParam));
            if (selfUpdateThread.joinable()) selfUpdateThread.join();
            if (result->stopFetched)
            {
                remoteStop = result->stop;
                NoteRemoteStop("site");
                const auto text = RemoteStopText();
                if (!text.empty()) Status(text);
            }
            else if (result->stopAsked)
            {
                std::error_code ignored;
                RemoteStopLog(fs::is_regular_file(SavedLauncherList(), ignored) ? "could not get the stop information; the last checked one stays"
                                                                             : "could not get the stop information and none is saved; nothing stopped");
            }
            if (!result->error.empty()) Status(Lang::T(L"ランチャーの更新は確認できませんでした（このまま使えます）: ", L"Could not check for launcher updates (you can keep using it): ") + Wide(result->error));
            if (!result->error.empty())
            {
                if (launcherFound) updateCheck.Fail(UpdateCheck::Launcher);   // found, but not downloaded: the bar says so, with Retry
                ForgetFoundLauncher();
                UpdateAnswer(UpdateCheck::Launcher, false);
            }
            else if (!result->file.empty())
            {
                readyLauncher = result->file;
                readyLauncherBuild = launcherFound = result->build;
                UpdateAnswer(UpdateCheck::Launcher, true);
                if (offerRunning && offer == Offer::Launcher && state == State::Idle) { InstallReadyLauncher(); return 0; }   // Update was pressed already
            }
            else
            {
                CheckTestLauncherUpdate();   // nothing newer on stable: a test account may have a test build
                UpdateAnswer(UpdateCheck::Launcher, true);
            }
            UpdateLaunchGate();
            Refresh();
            LaunchIfChecked();
            return 0;
        }
        case ApplyLauncherMessage: ApplyLauncherUpdate(); return 0;
        case UpdatedMessage:
        {
            std::unique_ptr<UpdateResult> result(reinterpret_cast<UpdateResult*>(lParam));
            if (preparation.joinable()) preparation.join();
            Busy(State::Idle);
            if (result->error.empty()) { catalog = std::move(result->catalog); channelOnlyIds.clear(); replacedStable.clear(); MergeChannelVersions(); }
            RefreshVersions(VersionToShow());
            Status(result->error.empty() ? Lang::T(L"版を選んで Launch を押してください。", L"Choose a version and press Launch.") :
                Lang::T(L"つながらないので、前に受け取った一覧を使います。", L"Offline: using the list from last time.") + Wide(result->error));
            UpdateAnswer(UpdateCheck::List, result->error.empty());
            if (offerRunning && offer == Offer::Launcher && !readyLauncher.empty()) { InstallReadyLauncher(); return 0; }
            LaunchIfChecked();
            return 0;
        }
        case VersionDbMessage:
        {
            std::unique_ptr<VersionDbResult> result(reinterpret_cast<VersionDbResult*>(lParam));
            if (versionDbThread.joinable()) versionDbThread.join();
            if (result->error.empty())
            {
                publishedVersions = std::move(result->versions);
                versionLinks = std::move(result->links);
                versionDbNote = Lang::T(L"最新", L"up to date");
            }
            else if (publishedVersions.empty()) versionDbNote = Lang::T(L"受け取れませんでした: ", L"Cannot get: ") + Wide(result->error);
            SyncVersionCards();
            return 0;
        }
        case SwitchedMessage:
        {
            std::unique_ptr<SwitchResult> result(reinterpret_cast<SwitchResult*>(lParam));
            if (!result) throw std::runtime_error(Lang::T("Minecraftの版変更の結果を受け取れませんでした。", "Did not receive the result of changing the Minecraft version."));
            if (switchThread.joinable()) switchThread.join();
            if (closeAfterSwitch)
            {
                CacheLog("switch stopped, closing; Windows was not changed");
                DestroyWindow(handle);
                return 0;
            }
            Busy(State::Idle);
            EndProgress();
            switchingId.clear();
            ScanInstalled();
            QueryNormalVersion();   // what Windows starts normally now, whatever the result
            if (result->need == 1)
            {
                // Design 2026-11-19 section 5-3: asked once; the answer is kept (user, 2026-11-19). No name of the
                // other launcher (user, 2026-11-19).
                if (ConfirmDialog(window, Lang::T(L"今の Minecraft の登録を外しますか？", L"Unregister the current Minecraft?"),
                                  Lang::T(L"今の Minecraft は別のランチャーで入れたものです。選んだ版を入れるには、その登録を一度外します。\r\n\r\n"
                                          L"外す前にワールドと設定を退避します。別のランチャーのフォルダーには触れません。"
                                          L"入れられなかったときは元の登録に戻します。\r\n\r\n"
                                          L"別のランチャーでまた使うときは、そちらで登録し直しが要る場合があります。この確認は今回だけです。",
                                          L"The current Minecraft was installed by another launcher. To install the chosen version, its registration is removed once.\r\n\r\n"
                                          L"Worlds and settings are backed up first. The other launcher's folder is not touched. "
                                          L"If the install fails, the previous registration is put back.\r\n\r\n"
                                          L"To use the other launcher again, it may need to register the game again. You are asked only this once."),
                                  Lang::T(L"外して入れる", L"Unregister and install"), Lang::T(L"やめる", L"Cancel")))
                {
                    folderSwitchConsent = true;
                    Save();
                    StartSwitch(result->id, result->launchAfter);
                    return 0;
                }
                result->error = Lang::T("登録を外すのをやめたため、通常起動の版は変更していません。", "Unregistering was cancelled, so the normal-launch version was not changed.");
            }
            else if (result->need == 2 &&
                     ConfirmDialog(window, Lang::T(L"開発者モードを ON にしてください", L"Turn on Developer Mode"), Wide(result->error),
                                   Lang::T(L"Windows の設定を開く", L"Open Windows Settings"), Lang::T(L"閉じる", L"Close")))
                ShellExecuteW(window, L"open", L"ms-settings:developers", nullptr, nullptr, SW_SHOWNORMAL);
            if (!result->error.empty() && result->launchAfter)
            {
                // Launch does not need Windows' registered version: OriginX starts its own copy of the chosen version.
                // The registered (Start menu) version stays as it was; say why, then go on.
                if (!installedGames.count(result->id) && Text(Game).empty())
                    throw std::runtime_error("Minecraft " + result->id + Lang::T(" を Windows に入れられなかったため、起動できません（この PC にこの版がありません）。\n理由: ", " could not be installed in Windows, so it cannot launch (this version is not on this PC).\nReason: ") + result->error);
                launchNote = Lang::T(L"Windowsの通常起動の版は変更できませんでした（Start menuなどのMinecraftは今のまま）。OriginXは選んだ版 ", L"Could not change Windows' normal-launch version (Minecraft in the Start menu etc. stays as it is). OriginX launches the chosen version ") +
                             Wide(result->id) + Lang::T(L" で起動します。\r\n理由: ", L".\r\nReason: ") + Wide(result->error);
                PushLog(launchNote, true, false);
                FetchAndApply();
                return 0;
            }
            bool listed = false;
            for (const auto& release : catalog.releases) if (release.target.id == result->id) listed = true;
            if (!result->error.empty())
            {
                // A Versions card or the switch under Launch: OriginX takes the chosen version anyway (user, 2026-11-09);
                // only Windows' registered (Start menu) version stays as it was. Say why.
                if (listed) { RefreshVersions(result->id); Save(); }
                else SyncVersionCards();
                Status(Lang::T(L"OriginX の版は ", L"OriginX version set to ") + Wide(result->id) + Lang::T(L" にしました。Windowsの通常起動の版は変更できませんでした（Start menuなどのMinecraftは今のまま）。\r\n理由: ", L". Could not change Windows' normal-launch version (Minecraft in the Start menu etc. stays as it is).\r\nReason: ") +
                       Wide(result->error));
                if (listed) GoTo(0);
                return 0;
            }
            normalVersionId = result->id;
            normalRead = NormalRead::Known;
            if (listed) { RefreshVersions(result->id); Save(); }
            else SyncVersionCards();
            Status(Lang::T(L"通常起動の Minecraft を ", L"Set the normal-launch Minecraft to ") + Wide(result->id) + Lang::T(L" に設定し、Windowsの登録を確認しました。", L" and confirmed the Windows registration.") +
                   (result->warning.empty() ? L"" : L"\r\n" + Wide(result->warning)) +
                   (installedGames.count(result->id) ? L"" : Lang::T(L"\r\n（この PC の一覧にまだ出ない場合は、Settings の自動検出を押してください。）", L"\r\n(If it is not in this PC's list yet, press Auto-detect in Settings.)")));
            if (result->launchAfter) FetchAndApply();
            else if (listed) GoTo(0);
            return 0;
        }
        case NormalVersionMessage:
        {
            std::unique_ptr<NormalQueryResult> result(reinterpret_cast<NormalQueryResult*>(lParam));
            if (normalQueryThread.joinable()) normalQueryThread.join();
            if (result && !result->id.empty()) { normalVersionId = result->id; normalRead = NormalRead::Known; normalReadNote.clear();
                // first start: the list came before this answer (the other order is in UpdatedMessage)
                if (const auto first = VersionToShow(); state == State::Idle && first != selected.target.id) RefreshVersions(first);
            }
            else
            {
                normalVersionId.clear();
                normalRead = NormalRead::Missing;
                normalReadNote = result ? Wide(result->error) : std::wstring(Lang::T(L"読み取れません", L"unreadable"));
                if (result) PushLog(Lang::T(L"Windowsの通常起動の版: ", L"Windows' normal-launch version: ") + normalReadNote, false, false);
            }
            SyncVersionCards();
            Refresh();
            if (normalQueryAgain) QueryNormalVersion();
            return 0;
        }
        case LoginMessage:
        {
            std::unique_ptr<LoginResult> result(reinterpret_cast<LoginResult*>(lParam));
            if (accountThread.joinable()) accountThread.join();
            accountBusy = false;
            if (!accountEpoch.Current(result->epoch))
            {
                // the user logged out while this ran: drop it, and the icon file it may have written meanwhile
                if (storedAccount.token.empty()) DeleteAccount(privateDirectory);
                UpdateAnswer(UpdateCheck::Account, true);
                Refresh();
                LaunchIfChecked();
                return 0;
            }
            if (result->status)
            {
                NoteAccountStatus(*result->status);
                MergeChannelVersions();
                RefreshVersions(selected.target.id);
                ReloadAvatar();
                if (result->newAvatar) StartAvatar(result->status->avatarUrl, result->epoch);
                CheckTestLauncherUpdate();
                if (result->interactive) Status(Lang::T(L"Discord にログインしました: ", L"Logged in to Discord: ") + Wide(result->status->name));
            }
            else if (result->interactive) { Refresh(); throw std::runtime_error(result->error); }
            else
            {
                // the saved key could not be checked: the account stays as drawn, except when the key has expired
                // (a check later on that gets no answer keeps the last one: Launch asks again when it is old)
                if (result->error.find(Lang::T("期限が切れました", "expired")) != std::string::npos) { accountStatus.reset(); accountExpired = true; }
            }
            UpdateLaunchGate();
            // The test/early list only matters while such a channel is chosen; an expired login shows its own button.
            UpdateAnswer(UpdateCheck::Account, result->status || accountExpired || wantedChannel == Channel::Stable);
            Refresh();
            LaunchIfChecked();
            return 0;
        }
        case PackageMessage:
        {
            std::unique_ptr<PackageResult> result(reinterpret_cast<PackageResult*>(lParam));
            if (launchClickAt) LaunchTime("DLL package ready");
            if (preparation.joinable()) preparation.join();
            Busy(State::Idle);
            if (result->status && accountEpoch.Current(result->epoch)) NoteAccountStatus(*result->status);   // not after a logout
            if (result->otherPc)
            {
                const bool move = OtherPcDialog(result->moveAt, result->wasHere);
                if (move && accountEpoch.Current(result->epoch) && state == State::Idle) { FetchAndApply(true); return 0; }
                prefetchOnly = false;
                offerRunning = false;
                Status(Lang::T(L"このアカウントは、別の PC で使われています。", L"This account is used on another PC."));
                UpdateLaunchGate();
                Refresh();
                return 0;
            }
            if (!result->note.empty())
            {
                // the chosen channel could not be used: the reason is shown with the launch result and kept in the log
                const std::wstring note = Wide(result->note);
                launchNote += (launchNote.empty() ? std::wstring{} : std::wstring(L"\r\n")) + note;
                PushLog(note, true, false);
            }
            if (signatureStopped)
            {
                const std::wstring note = Wide(SignatureStoppedNote());
                launchNote += (launchNote.empty() ? std::wstring{} : std::wstring(L"\r\n")) + note;
            }
            if (prefetchOnly)
            {
                prefetchOnly = false;
                offerRunning = false;
                if (!result->error.empty()) { UpdateLaunchGate(); Refresh(); throw std::runtime_error(result->error); }
                offerDone = true;   // saved: Launch uses this copy without downloading again
                Status(Lang::T(L"アップデートしました。", L"Updated."));
                UpdateLaunchGate();
                if (const auto now = GetTickCount64(); LookAgainAfterClientUpdate(launcherFound != 0, updateCheck.Running(now)))
                {
                    updateCheck.Begin(now);
                    AskForLauncher();
                }
                Refresh();
                return 0;
            }
            if (!result->error.empty()) throw std::runtime_error(result->error);
            packageRoot = result->root;
            packageLocal = result->local;
            launchTarget = result->target ? *result->target : selected.target;
            ApplyClient();
            return 0;
        }
        case PreparedMessage:
        {
            std::unique_ptr<PreparationResult> result(reinterpret_cast<PreparationResult*>(lParam));
            if (preparation.joinable()) preparation.join();
            Busy(State::Idle);
            EndProgress();
            if (!result->error.empty()) throw std::runtime_error(result->error);
            pending = result->instance;
            SetWindowTextW(GetDlgItem(window, Game), (pending.directory / "Minecraft.Windows.exe").c_str());
            Save();
            PrepareRuntimeOrLaunch();
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wParam) >= VersionCardControl && LOWORD(wParam) < VersionCardControl + VersionCardsShown)
            {
                // Commit only when the dropdown closes with a selection; arrow browsing/Escape never installs.
                if (HIWORD(wParam) == CBN_SELENDOK && state == State::Idle)
                {
                    const int slot = LOWORD(wParam) - VersionCardControl;
                    const size_t familyIndex = static_cast<size_t>(slot);
                    const HWND control = versionCardControls[slot];
                    const LRESULT choice = control ? SendMessageW(control, CB_GETCURSEL, 0, 0) : CB_ERR;
                    if (familyIndex < versionFamilies.size() && choice != CB_ERR &&
                        static_cast<size_t>(choice) < versionFamilies[familyIndex].rows.size())
                    {
                        const auto row = versionFamilies[familyIndex].rows[static_cast<size_t>(choice)];
                        if (!ClientVersionSelectable(row.id, row.supported))
                        {
                            Status(Lang::T(L"この版では OriginX がまだ使えないので、選べません。", L"OriginX does not work on this version yet, so it cannot be chosen."));
                            SendMessageW(control, CB_SETCURSEL, VersionCardChoice(versionFamilies[familyIndex]), 0);
                            Refresh();
                        }
                        else
                        {
                            try { SelectUserVersion(row.id); }
                            catch (...) { SyncVersionCards(); throw; }
                            Refresh();
                        }
                    }
                }
                else if (HIWORD(wParam) == CBN_SELENDCANCEL)
                {
                    const int slot = LOWORD(wParam) - VersionCardControl;
                    const size_t index = static_cast<size_t>(slot);
                    if (versionCardControls[slot] && index < versionFamilies.size())
                        SendMessageW(versionCardControls[slot], CB_SETCURSEL, VersionCardChoice(versionFamilies[index]), 0);
                }
                return 0;
            }
            if (LOWORD(wParam) == Version && HIWORD(wParam) == CBN_SELCHANGE && state == State::Idle)
            {
                const auto index = SendDlgItemMessageW(window, Version, CB_GETCURSEL, 0, 0);
                if (index != CB_ERR && static_cast<size_t>(index) < catalog.releases.size())
                    SelectUserVersion(catalog.releases[static_cast<size_t>(index)].target.id);
                return 0;
            }
            if (HIWORD(wParam) != BN_CLICKED) return 0;
            switch (LOWORD(wParam))
            {
            case PickGame: if (state == State::Idle) Pick(Game); break;
            case AutoDetect: if (state == State::Idle && FindInstalledGame(false)) Save(); break;
            case ImportGame: if (state == State::Idle) ImportFolder(); break;
            case Apply:
                if (offer != Offer::None && !offerDone) break;   // an update is offered: the banner first
                if (offerDone) { offer = Offer::None; offerDone = false; }
                if (updateCheck.Running(GetTickCount64()) && !launchAfterCheck)   // the check at start is still running: wait for it
                {
                    launchClickAt = GetTickCount64();
                    LaunchTime("launch pressed during the update check");
                    launchAfterCheck = launchHeldForCheck = true;
                    Status(Lang::T(L"更新を確認してから起動します…", L"Checking for updates before launching…"));
                    UpdateLaunchGate();
                    Refresh();
                }
                else if (launchAfterCheck) break;
                else if (state == State::Idle) { launchClickAt = GetTickCount64(); LaunchTime("launch pressed"); launchAfterCheck = true; CheckForUpdates(); }
                else if (state == State::Checking) { launchAfterCheck = true; Status(Lang::T(L"更新を確認してから起動します…", L"Checking for updates before launching…")); }
                break;
            case CheckUpdates: CheckEverything(); break;
            case Guide:
                ShellExecuteW(handle, L"open", fs::is_regular_file(bundle / "README-ja.md") ? (bundle / "README-ja.md").c_str()
                              : L"https://originx.originx-client.workers.dev/", nullptr, nullptr, SW_SHOWNORMAL);
                break;
            case Logs: OpenLogs(); break;
            case HomeSettings: settingsTab = 0; GoTo(1); break;
            }
            return 0;
        case WM_TIMER:
            if (wParam == CloseAfterSwitchTimer) { KillTimer(handle, CloseAfterSwitchTimer); DestroyWindow(handle); return 0; }
            if (wParam == CloseAfterLaunchTimer) { KillTimer(handle, CloseAfterLaunchTimer); DestroyWindow(handle); return 0; }
            if (wParam == WorkingTimer)
            {
                if (state == State::Switching && InstallBar::Working(std::clamp(switchSeenPhase, 0, 3), progressPercent))
                {
                    const RECT track = SwitchTrackArea();
                    InvalidateRect(handle, &track, FALSE);
                }
                else KillTimer(handle, WorkingTimer);
                return 0;
            }
            if (wParam == LoadingTimer)
            {
                if (!LoadingScreenShown()) { KillTimer(handle, LoadingTimer); loadingTimerOn = false; }
                InvalidateRect(handle, nullptr, FALSE);
                return 0;
            }
            if (wParam == CheckTimer)
            {
                const auto view = UpdateCheckView();
                if (page != 0 || (view != UpdateCheck::View::Checking && view != UpdateCheck::View::UpToDate)) KillTimer(handle, CheckTimer);
                const RECT bar = UpdateBannerRect();
                InvalidateRect(handle, &bar, FALSE);
                return 0;
            }
            if (wParam == SlideTimer) AdvanceSlide();
            else Tick();
            return 0;
        case WM_DRAWITEM:
        {
            const auto* item = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (item && item->CtlType == ODT_BUTTON) { DrawButton(*item); return TRUE; }
            if (item && item->CtlType == ODT_COMBOBOX && item->CtlID >= VersionCardControl &&
                item->CtlID < VersionCardControl + VersionCardsShown) { DrawVersionItem(*item); return TRUE; }
            break;
        }
        case WM_MEASUREITEM:
        {
            auto* item = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            if (item && item->CtlType == ODT_COMBOBOX && item->CtlID >= VersionCardControl &&
                item->CtlID < VersionCardControl + VersionCardsShown)
            {
                item->itemHeight = static_cast<UINT>(Sc(32));
                return TRUE;
            }
            break;
        }
        case WM_ERASEBKGND: return 1;   // everything is drawn from the back buffer
        case WM_MOUSEMOVE:
        case WM_MOUSELEAVE:
        {
            // only Home's links and the way back from Settings answer to the mouse passing over them, and only while nothing lies on top of the page
            const bool home = message == WM_MOUSEMOVE && page == 0 && !scrolling && !channelMenuOpen && !offerRunning;
            const int hot = home ? SocialAt(static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))) : -1;
            if (hot != socialHot)
            {
                socialHot = hot;
                for (int i = 0; i < SocialLinks::kCount; ++i) { const RECT box = HomeSocialRect(i); InvalidateRect(handle, &box, FALSE); }
            }
            const bool back = message == WM_MOUSEMOVE && page == 1 && !scrolling &&
                              InRect(SettingsBackRect(), static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)));
            if (back != backHot) { backHot = back; const RECT box = SettingsBackRect(); InvalidateRect(handle, &box, FALSE); }
            if (hot >= 0 || back)
            {
                SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32649)));   // the hand
                TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, handle, 0};
                TrackMouseEvent(&track);
            }
            break;
        }
        case WM_LBUTTONDOWN:
        {
            int x = static_cast<short>(LOWORD(lParam)), y = static_cast<short>(HIWORD(lParam));
            if (scrolling) return 0;
            if (channelMenuOpen)
            {
                // a click inside the menu picks an entry, a click anywhere else only closes it
                const auto entries = ChannelMenu();
                const int count = static_cast<int>(entries.size());
                channelMenuOpen = false;
                for (int i = 0; i < count; i++)
                    if (InRect(HomeChannelMenuRow(i, count), x, y))
                    {
                        { wantedChannel = entries[i].channel; Save(); MergeChannelVersions(); RefreshVersions(selected.target.id); CheckTestLauncherUpdate(); }
                        break;
                    }
                Refresh();
                return 0;
            }
            if (InRect(MinimiseRect(), x, y)) { ShowWindow(window, SW_MINIMIZE); return 0; }
            // Update pressed, the new launcher still downloading: nothing behind the loading screen is pressed.
            if (offerRunning && offer == Offer::Launcher && !InRect(CloseRect(), x, y)) return 0;
            if (page == 0 && UpdateBannerShown() && InRect(UpdateBannerButton(), x, y)) { StartOfferedUpdate(); return 0; }
            if (page == 0 && UpdateCheckView() == UpdateCheck::View::Failed && InRect(UpdateBannerButton(), x, y)) { CheckEverything(); return 0; }
            if (InRect(CloseRect(), x, y)) { PostMessageW(window, WM_CLOSE, 0, 0); return 0; }
            // Top bar, on both screens: the version pill opens Settings > Versions, its chip the channel menu.
            if (LoggedIn() && InRect(HomeChannelButton(), x, y)) { channelMenuOpen = true; Refresh(); return 0; }
            if (InRect(VersionPillRect(), x, y))
            {
                settingsTab = 1;
                if (page == 0) GoTo(1); else ShowPage();
                return 0;
            }
            if (page == 0)
            {
                if (InRect(HomeLaunchRect(), x, y))
                {
                    if (IsWindowEnabled(GetDlgItem(window, Apply))) SendMessageW(window, WM_COMMAND, MAKEWPARAM(Apply, BN_CLICKED), 0);
                    return 0;
                }
                if (state != State::Switching && InRect(HomeSettingsRect(), x, y)) { settingsTab = 0; GoTo(1); return 0; }
                if (InRect(HomeNewsTab(), x, y)) { settingsTab = 3; GoTo(1); return 0; }
                if (const int link = SocialAt(x, y); link >= 0)
                {
                    ShellExecuteW(window, L"open", SocialLinks::kLinks[link].url, nullptr, nullptr, SW_SHOWNORMAL);
                    return 0;
                }
                if (!LoggedIn() && InRect(HomeLoginButton(), x, y)) { StartAccount(true); return 0; }
                if (InRect(HomeNormalLine(), x, y) && NormalSwitchOffered()) StartSwitch(selected.target.id, false);
                return 0;
            }
            if (InRect(SettingsBackRect(), x, y)) { backHot = false; GoTo(0); return 0; }
            for (int i = 0; i < 4; i++)
                if (InRect(SettingsTabRect(i), x, y)) { settingsTab = i; ShowPage(); return 0; }
            // The tab content is drawn shifted (kTabDx / kTabDy); its rects are authored at the old place.
            x -= Sc(kTabDx);
            y -= Sc(kTabDy);
            if (settingsTab == 2 && InRect(LogFileLink(), x, y)) OpenLogs();
            if (settingsTab == 0 && LoggedIn() && InRect(LogoutRect(), x, y)) { Logout(); return 0; }
            for (int half = 0; settingsTab == 0 && half < 2; half++)
                if (InRect(LanguageRect(half), x, y) && (half == 1) != Lang::English())
                {
                    Lang::Current() = half ? Lang::Id::En : Lang::Id::Ja;
                    Lang::Save(Lang::Current());
                    Relabel();
                    Status(Lang::T(L"表示の言語を日本語にしました。HUD は次に起動したときに切り替わります。",
                                   L"Switched the language to English. The HUD switches the next time it starts."));
                    return 0;
                }
            if (settingsTab == 1 && state == State::Idle)
            {
                const auto list = VersionList();
                ClampVersionScroll(list.size());
                for (int slot = 0; slot < kVersionRowsShown; ++slot)
                {
                    const size_t index = static_cast<size_t>(versionListScroll + slot);
                    if (index >= list.size() || !InRect(VersionRowButton(slot), x, y)) continue;
                    const VersionRow row = list[index];
                    if (row.id == selected.target.id || row.id == switchingId) return 0;
                    if (!ClientVersionSelectable(row.id, row.supported))
                        Status(Lang::T(L"この版では OriginX がまだ使えないので、選べません。", L"OriginX does not work on this version yet, so it cannot be chosen."));
                    else
                    {
                        try { SelectUserVersion(row.id); }
                        catch (...) { SyncVersionCards(); throw; }
                    }
                    Refresh();
                    return 0;
                }
            }
            if (settingsTab == 1 && state == State::Idle && InRect(SyncSwitchRect(), x, y))
            {
                syncNormal = !syncNormal;
                Save();
                Status(syncNormal ? Lang::T(L"通常起動の版も切り替えます（Launch・版の選択で Windows の版も合わせます）。", L"Also switches the normal-launch version (Launch and choosing a version also set Windows' version).")
                                  : Lang::T(L"通常起動の版は切り替えません（OriginX だけ選んだ版で起動します）。", L"Does not switch the normal-launch version (only OriginX launches the chosen version)."));
            }
            return 0;
        }
        case WM_MOUSEWHEEL:
            if (page == 1 && !scrolling && settingsTab == 1)
            {
                versionListScroll += GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? -1 : 1;
                ClampVersionScroll(VersionList().size());
                Refresh();
                return 0;
            }
            break;
        case WM_PAINT:
        {
            PAINTSTRUCT paint;
            HDC dc = BeginPaint(handle, &paint);
            RECT client;
            GetClientRect(handle, &client);
            const int width = client.right - client.left, height = client.bottom - client.top;
            HDC memory = CreateCompatibleDC(dc);
            HBITMAP bitmap = CreateCompatibleBitmap(dc, width, height);
            HGDIOBJ previous = SelectObject(memory, bitmap);
            DrawUi(memory, width, height);
            BitBlt(dc, 0, 0, width, height, memory, 0, 0, SRCCOPY);
            SelectObject(memory, previous);
            DeleteObject(bitmap);
            DeleteDC(memory);
            EndPaint(handle, &paint);
            return 0;
        }
        case WM_CTLCOLORBTN:
            // Owner-drawn buttons erase with this brush before WM_DRAWITEM; the default is the light system button
            // colour, which flashed white when Settings showed them. DrawButtonFace paints the whole rect itself.
            return reinterpret_cast<LRESULT>(GetStockObject(NULL_BRUSH));
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX:
            SetTextColor(reinterpret_cast<HDC>(wParam), ColText);
            SetBkColor(reinterpret_cast<HDC>(wParam), ColPanel);
            return reinterpret_cast<LRESULT>(panelBrush);
        case WM_CTLCOLORSTATIC:
        {
            const int id = GetDlgCtrlID(reinterpret_cast<HWND>(lParam));
            HDC dc = reinterpret_cast<HDC>(wParam);
            if (id == StatusText || id == Game)  // read-only edit boxes are reported as "static"
            {
                SetTextColor(dc, id == StatusText && statusError ? ColError : ColText);
                SetBkColor(dc, ColPanel);
                return reinterpret_cast<LRESULT>(panelBrush);
            }
            SetTextColor(dc, id == TitleText ? ColAccentHi : id == Caption ? ColMuted : ColText);
            SetBkColor(dc, ColBg);
            return reinterpret_cast<LRESULT>(background);
        }
        case WM_CLOSE:
            if (state == State::Switching && !closeAfterSwitch)
            {
                // Before Windows is changed: stop, delete the partial download and close; the game stays as it was.
                for (int from : {0, 1})
                    if (switchPhase.compare_exchange_strong(from, SwitchStopped))
                    {
                        switchCancel = true;
                        closeAfterSwitch = true;
                        CacheLog("the window was closed while switching to " + switchingId + "; stopping before Windows is changed");
                        ShowWindow(handle, SW_HIDE);
                        SetTimer(handle, CloseAfterSwitchTimer, 20000, nullptr);   // a stuck connection does not keep it open
                        return 0;
                    }
                // While Windows installs: a warning, the window stays (user, 2026-11-22).
                ConfirmDialog(handle, Lang::T(L"今は閉じられません", L"Cannot close right now"),
                              Lang::T(L"今は Minecraft をインストール中なので閉じられません！\r\n\r\n途中で止めるとゲームが壊れることがあります。終わるまで（1〜2分）待ってから閉じてください。",
                                      L"Minecraft is being installed right now, so the launcher cannot close!\r\n\r\nStopping halfway can break the game. Wait until it is done (1–2 minutes), then close it."),
                              L"OK", L"");
                return 0;
            }
            if (closeAfterSwitch) return 0;
            if ((state == State::Waiting || state == State::Attaching) && !closeAfterLaunch)
            {
                closeAfterLaunch = true;
                CacheLog("the window was closed while the game was starting; finishing the start hidden, then closing");
                ShowWindow(handle, SW_HIDE);
                SetTimer(handle, CloseAfterLaunchTimer, 180000, nullptr);
                return 0;
            }
            if (closeAfterLaunch && state != State::Idle) return 0;
            if (state == State::Installing || state == State::Preparing || state == State::Checking || state == State::Fetching)
            {
                Status(Lang::T(L"準備が終わるまで、この画面を閉じないでください。", L"Keep this window open until it is ready."));
                return 0;
            }
            DestroyWindow(handle);
            return 0;
        case WM_DESTROY:
            loginCancel = true;
            if (accountThread.joinable()) accountThread.detach();
            if (avatarThread.joinable()) avatarThread.detach();
            if (avatarBitmap) DeleteObject(avatarBitmap);
            KillTimer(handle, 1);
            KillTimer(handle, SlideTimer);
            KillTimer(handle, WorkingTimer);
            if (versionDbThread.joinable()) versionDbThread.detach();
            if (switchThread.joinable()) switchThread.detach();
            if (normalQueryThread.joinable()) normalQueryThread.detach();
            if (selfUpdateThread.joinable()) selfUpdateThread.detach();
            if (hudProcess) CloseHandle(hudProcess);
            if (gameProcess) CloseHandle(gameProcess);
            PostQuitMessage(0);
            return 0;
        }
    }
    catch (const std::exception& error)
    {
        if (state != State::Installing && state != State::Switching) Busy(State::Idle);
        ShowError(Lang::T(L"うまくいきませんでした:\r\n", L"That did not work:\r\n") + Wide(error.what()));
    }
    return DefWindowProcW(handle, message, wParam, lParam);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show)
{
    SetProcessDPIAware();
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    try
    {
        std::vector<wchar_t> path(32768);
        const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (!length || length >= path.size()) throw std::runtime_error(Lang::T("配布フォルダーを取得できません。", "Cannot get the distribution folder."));
        launcherExe = fs::path(std::wstring(path.data(), length));
        bundle = launcherExe.parent_path();
        {   // --after-update <pid>: started by the launcher that installed this one (design 2026-11-20)
            int count = 0;
            if (LPWSTR* args = CommandLineToArgvW(GetCommandLineW(), &count))
            {
                for (int i = 1; i + 1 < count; ++i)
                    if (std::wstring(args[i]) == L"--after-update") afterUpdateFrom = static_cast<DWORD>(std::wcstoul(args[i + 1], nullptr, 10));
                LocalFree(args);
            }
        }
        privateDirectory = KnownFolder(FOLDERID_LocalAppData) / "MyClient";
        HashCacheDirectory() = privateDirectory / "hash-cache";
        fs::create_directories(privateDirectory);
        TrimLauncherLog();
        LauncherUpdateDiagnostic("Launcher build " + std::to_string(LauncherBuild));
        Lang::Load(launcherExe);   // the saved choice, else the site page it was downloaded from, else Windows
        versionDbNote = Lang::T(L"未取得", L"not fetched");
        HANDLE single = singleInstance = CreateMutexW(nullptr, TRUE, L"Local\\MyClient.Launcher");
        const DWORD mutexError = GetLastError();
        if (!single) throw std::runtime_error(Lang::T("ランチャーの起動状態を確認できません。", "Cannot check the launcher's running state."));
        // After a self-update the old launcher still holds the lock until our mark: wait for it in TakeOverFromUpdater.
        if (mutexError == ERROR_ALREADY_EXISTS && !afterUpdateFrom)
        {
            HWND previous = FindWindowW(L"MyClientLauncherWindow", nullptr);
            if (previous) { ShowWindow(previous, SW_RESTORE); SetForegroundWindow(previous); }
            CloseHandle(single);
            singleInstance = nullptr;
            CoUninitialize();
            return 0;
        }
        if (mutexError != ERROR_ALREADY_EXISTS) RemoveOldLauncher(launcherExe);   // we hold the lock: no hand-over runs
        HDC screen = GetDC(nullptr);
        dpi = GetDeviceCaps(screen, LOGPIXELSX);
        ReleaseDC(nullptr, screen);
        font = CreateFontW(-Px(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                           OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");
        heading = CreateFontW(-Px(27), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");
        smallFont = CreateFontW(-Px(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");
        boldFont = CreateFontW(-Px(18), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");
        heroFont = CreateFontW(-Px(23), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");
        titleFont = CreateFontW(-Px(15), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");
        launchFont = CreateFontW(-Sc(30), 0, 0, 0, FW_EXTRABOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        launchSubFont = CreateFontW(-Sc(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                    OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        greetBigFont = CreateFontW(-Sc(50), 0, 0, 0, FW_EXTRABOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                   OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        homeButtonFont = CreateFontW(-Sc(25), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");   // Japanese labels too ("更新が必要です")
        settingsButtonFont = CreateFontW(-Sc(22), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");   // Japanese labels too ("更新が必要です")
        newsFont = CreateFontW(-Px(13), 0, 2700, 2700, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,   // runs downward
                               OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        greetFont = CreateFontW(-Px(34), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");
        versionLabelFont = CreateFontW(-Px(48), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");
        menuNameFont = CreateFontW(-Px(14), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                   OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");
        menuNoteFont = CreateFontW(-Px(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                   OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");
        symFont = CreateFontW(-Px(16), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI Symbol");
        iconFont = CreateFontW(-Px(16), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe MDL2 Assets");
        eyebrowFont = CreateFontW(-Px(11), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        tabFont = CreateFontW(-Px(14), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Yu Gothic UI");
        logoIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(2), IMAGE_ICON, Sc(44), Sc(44), LR_DEFAULTCOLOR));
        background = CreateSolidBrush(ColBg);
        panelBrush = CreateSolidBrush(ColPanel);
        WNDCLASSW type{};
        type.hInstance = instance;
        type.lpfnWndProc = WindowProc;
        type.lpszClassName = L"MyClientLauncherWindow";
        type.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
        type.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        type.hbrBackground = background;
        type.style = CS_DROPSHADOW;
        RegisterClassW(&type);
        // v2: the window draws its own frame (WS_POPUP), centred on the work area; minimise stays (WS_MINIMIZEBOX)
        // so the taskbar button works. Windows 11 rounds its corners (DWMWA_WINDOW_CORNER_PREFERENCE).
        const int windowW = Sc(1164), windowH = Sc(750);
        RECT work{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        // Composited (author 2026-12-15: Settings' buttons still flashed white when the page came up): the window and
        // its buttons are painted together off screen and shown at once, so no button is ever seen half-drawn.
        constexpr DWORD style = WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX;
        HWND handle = CreateWindowExW(WS_EX_COMPOSITED, type.lpszClassName, Lang::T(L"OriginX Client — 適用・起動", L"OriginX Client — Apply & Launch"), style,
            work.left + std::max(0, static_cast<int>(work.right - work.left - windowW) / 2),
            work.top + std::max(0, static_cast<int>(work.bottom - work.top - windowH) / 2), windowW, windowH,
            nullptr, nullptr, instance, nullptr);
        if (HMODULE dwm = LoadLibraryW(L"dwmapi.dll"))
        {
            using SetAttribute = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
            if (const auto set = reinterpret_cast<SetAttribute>(reinterpret_cast<void*>(GetProcAddress(dwm, "DwmSetWindowAttribute"))))
            {
                const int round = 2;        // DWMWCP_ROUND
                if (handle) set(handle, 33, &round, sizeof round);   // DWMWA_WINDOW_CORNER_PREFERENCE (Windows 11; ignored before)
            }
        }
        if (!handle) throw std::runtime_error(Lang::T("ランチャー画面を作成できません。", "Cannot create the launcher window."));
        ShowWindow(handle, show);
        MSG message{};
        while (GetMessageW(&message, nullptr, 0, 0) > 0)
            if (!IsDialogMessageW(handle, &message)) { TranslateMessage(&message); DispatchMessageW(&message); }
        DeleteObject(font);
        DeleteObject(heading);
        DeleteObject(background);
        DeleteObject(panelBrush);
        DeleteObject(smallFont);
        DeleteObject(boldFont);
        DeleteObject(heroFont);
        DeleteObject(greetFont);
        if (launchFont) DeleteObject(launchFont);
        if (launchSubFont) DeleteObject(launchSubFont);
        if (versionLabelFont) DeleteObject(versionLabelFont);
        if (menuNameFont) DeleteObject(menuNameFont);
        if (menuNoteFont) DeleteObject(menuNoteFont);
        DeleteObject(symFont);
        DeleteObject(titleFont);
        if (backgroundBitmap) DeleteObject(backgroundBitmap);
        for (HFONT f : {greetBigFont, homeButtonFont, settingsButtonFont, newsFont}) if (f) DeleteObject(f);
        if (logoIcon) DestroyIcon(logoIcon);
        if (logoBitmap) DeleteObject(logoBitmap);
        if (singleInstance) CloseHandle(singleInstance);
    }
    catch (const std::exception& error)
    {
        MessageBoxW(nullptr, Wide(error.what()).c_str(), L"OriginX Client Launcher", MB_OK | MB_ICONERROR);
        CoUninitialize();
        return 1;
    }
    CoUninitialize();
    return 0;
}
