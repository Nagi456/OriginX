#include "FpsDisplay.h"
#include "MotionBlur.h"
#include "PlayerTools.h"
#include "HudSession.h"
#include "EarlyPack.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "CapeVisibility.h"
#include "ConfigText.h"
#include "ImeText.h"
#include "PcPassHud.h"   // winsock before windows.h
#include "HudRelease.h"
#include "HudJapanese.h"
#include <atomic>
#include <condition_variable>
#include <windows.h>
#include "LangWin.h"
#include "LogPrivacy.h"
#include <tlhelp32.h>
#include <windowsx.h>
#include <imm.h>
#include <shellapi.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <tuple>
#include <cmath>
#include <cstring>
#include <chrono>
#include <algorithm>
#include <fstream>
#include <filesystem>
#include <sstream>
#include <functional>
#include "launcher/PidOption.h"
#include "SkinChannel.h"
#include "SkinLibrary.h"
#include "CapeLibrary.h"
#include "CapeClient.h"
#include "CapeChannel.h"
#include "SkinModel.h"
#include "MinecraftDataProvider.h"
#include "GameLanguage.h"
#include "AutoRq.h"
#include "ItemIcons.h"
#include "SlotIcons.h"
#include "QuickCommands.h"
#include "Presets.h"
#include "ReplayLibrary.h"
#include "PixelFont.h"
#include "ReplayMouse.h"
#include "ReplayLeave.h"
#include "ReplayPlayer.h"
#include "ReplayCamera.h"
#include "ReplayExport.h"
#include "ReplayEdit.h"
#include "OverlayAlpha.h"
#include "DeferredSave.h"
#include "CardMotion.h"
#include "MenuMotion.h"
#include "MenuPlace.h"
#include "SmoothScroll.h"
#include "HomeArt.h"
#include "HomeArtCache.h"
#include "HudFrameChannel.h"
#include "HitboxLook.h"
#include "CursorSpriteChannel.h"
#include "PingMonitor.h"
#include "DebugScreen.h"
#include "ClientTimer.h"
#include "BlockDetails.h"
#include "BlockLook.h"
#include "KeyCapture.h"
#include "Keystrokes.h"         // the keys the Keystrokes HUD shows, and how they light up
#include "RepaintPolicy.h"
#include "MenuPark.h"
#include "ModuleIconRaster.h"
#include "ModulePictureLook.h"   // the modules' pictures in the menu
#include "OverlayCloak.h"
#include "PresentPolicy.h"
#include "ToastPaintStats.h"
#include <mutex>
#include <thread>
#include <psapi.h>
#include "HiveStats.h"
#include "LitePack.h"
#include "HomeBrandPack.h"
#include "HomeSky.h"
#include "GameList.h"
#include "PackLeftovers.h"
#include "JavaChatPack.h"
#include "JavaChatDisplay.h"
#include "MarksPack.h"
#include "FloatPack.h"
#include "HomeReplayInput.h"
#include "MouseHookThread.h"
#include <cstdarg>
#include "TextureReloadPolicy.h"
#include "ClosetLayout.h"
#include "CapeModel.h"
#include "TexturePacks.h"
#include "PackInstall.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

// ============================================================
// MyClient - current build
// External Windows overlay prototype for Minecraft Bedrock.
//
// Current features:
//   - Keystrokes HUD
//   - CPS Counter (LMB/RMB)
//   - Live armor durability HUD
//   - Arrow Counter (requires a game data adapter)
//   - Minecraft render FPS
//   - Block Outline foundation
//   - HUD editor (drag / wheel resize)
//   - Feature shortcuts
//   - Settings
//   - Hive party invitation detection/whitelist acceptance (live test pending)
// ============================================================


// ------------------------- Features --------------------------

// Everything starts OFF on a fresh install. Toggles are saved to
// myclient_config.txt (next to MyClient.exe) and restored on every start.
bool keystrokesEnabled = false;
bool cpsEnabled = false;
bool keystrokesMouse = true;   // Keystrokes: LMB and RMB with the clicks per second, under the space bar (2026-12-28 author)
bool cpsLabel = true;      // CPS Counter: "[CPS: 1 - 0]"; off: "[1 - 0]" (2026-12-07 author)
bool comboEnabled = false;
bool comboHideZero = false;
bool armorHudEnabled = false;
bool resourceBackground = false;   // Resource Counter: a dark box behind each row
bool arrowBackground = false;      // Arrow Counter: a dark box behind the row
bool resourceTranslucent = false;  // ...and that box see-through (switches the overlay to per-pixel alpha)
bool arrowTranslucent = false;
// Translucent boxes drawn this frame (device coordinates); see OverlayAlpha.h.
std::vector<OverlayAlpha::Translucent> translucentRects;
std::vector<OverlayAlpha::Ink> textInks;   // text on the glass pages (OverlayAlpha::SoftenInk)
bool inkTracking = false;                  // set while DrawMenu draws a glass page
std::vector<OverlayAlpha::Glass> glassShapes;   // glass boxes of the Mods page this frame; corners smoothed after Convert
bool overlayAlphaShown = false;     // the last frame went out with per-pixel alpha
DWORD overlayAlphaError = 0;        // Windows refused per-pixel alpha (UpdateLayeredWindow); solid boxes are used
bool armorShowDurability = true;   // Armor HUD: durability numbers next to / under the icons
bool armorHorizontal = true;       // Armor HUD: icons in a row (true) or a column (false)
bool arrowCounterEnabled = false;
bool resourceCounterEnabled = false;
bool pingEnabled = false;
// Feature List: shows the names of the features that are switched on
bool featureListEnabled = false;
// Shulker Preview: lists what the shulker boxes in your inventory contain
bool shulkerEnabled = false;
// Tab List: names of the players in this world / server
bool tabListEnabled = true;    // on by default (2026-11-03 user request)
bool tabListShown = false;     // ...shown now: only while its key is held (the switch only makes the key work)
bool chunkBorderEnabled = false;
bool replayEnabled = false;      // Replay Mod: record the game's incoming packets to a file
bool nickEnabled = false;
std::wstring nickText = L"Nick";   // name shown above your own character (third person)
bool nickEditing = false;
bool hitboxEnabled = false;
int hitboxFilter = 1;           // bits: 1 players, 2 items, 4 entities, 8 mobs
bool chunkBorderSlime = true;   // green lines on the ground of slime chunks (test355)
// Hive Statistic (part of Hive Utils): stats of the players in this match
bool hiveStatsEnabled = false;
// 2026-12-11: Hive's stats API (api.playhive.com/v0) now answers 401 "A valid API key is required" to everyone.
// Until a key is granted (asked for, see TODO) Hive Statistic is unavailable: it never shows, never asks the API,
// and its switch stays off. The saved setting is kept, so turning this back on restores it.
constexpr bool kHiveStatsAvailable = false;
bool hiveStatsAuto = true;     // pick the game from the scoreboard title
std::string hiveDetectedTitle;
int hiveDetectedGame = -1;
int hiveStatsGame = HiveStats::kAllGames;   // index into HiveStats::kGames, kAllGames or kHidden; used when the game is unknown
// Hive Utils groups Party Auto Accept and Auto RQ. hiveEnabled is the group's master switch;
// the two sub-features keep their own flags (partyAutoAcceptEnabled / autoRqEnabled).
bool hiveEnabled = true;
bool HiveStatsShown() { return kHiveStatsAvailable && hiveStatsEnabled && hiveEnabled; }

// Texture pack switching (Textures page)
bool texturesEnabled = true;   // on by default (2026-11-03 user request)
// Lite (FPS): generated resource pack hiding clouds / sun+moon / fog / rain+snow
bool liteEnabled = false;
// Presets: named snapshots of which modules are ON (myclient_presets.txt next to the config)
std::vector<Presets::Preset> presets;
bool presetsLoaded = false;
bool presetEditing = false;      // typing in the preset name box
// Japanese input (ImeText.h): the text being converted, drawn in the box being typed in, and where the box's caret
// is (window coordinates) so the IME's candidate list opens there and not at the screen's top-left.
std::wstring imeComposing;
POINT imeAnchor{-1, -1};
std::wstring ImeTail(bool typingHere, bool caretOn = true) { return MyClientIme::Tail(imeComposing, typingHere, caretOn); }
bool applyingPreset = false;     // ToggleFeature stays quiet (no toast / sound per module) while a preset is applied
bool deferLiteApply = false;     // a shared config is being applied: ToggleFeature marks liteApplyPending instead of ApplyLite()
bool liteApplyPending = false;   // ...and the apply calls ApplyLite() once at the end
int liteApplyCount = 0;          // ApplyLite() calls so far (the Share page shows how many one apply made)
std::wstring presetNameText;
std::wstring presetStatus;
// Fast Inventory: inventory / container screens open with a 0.1 s transition (same generated pack)
bool fastInventoryEnabled = false;
bool fastInventoryByPack = false;   // it works through the game's own setting (ScreenAnimations.h); the pack only where the DLL cannot
// Left Hand: your first-person arm and item on the left (mirrored animations in the same pack)
bool leftHandEnabled = false;
bool minimapEnabled=false, minimapRotate=false, minimapCoordinates=true, minimapMobs=true, minimapBorder=true;
bool waypointsOnScreen=false, deathPointEnabled=true, netherCoords=true;   // on screen: off at first (author 2026-12-02)
// (stage 1 of the map features)   // map features stage 1 (2026-12-02)
int minimapSize=1, minimapZoom=1, minimapBorderIndex=0;
bool minimapWorldMobs=true;
bool worldMapBiomes=false;   // the world map's Biomes view (map stage 3)
bool worldMapChunks=false;   // the world map's chunk grid (2026-12-01 author request)
bool minimapSlime=false, worldMapSlime=false;   // slime chunks in green (2026-12-25 author request)
constexpr int kMinimapBorderCount=4;
const COLORREF kMinimapBorders[kMinimapBorderCount]={RGB(240,60,65),RGB(255,180,60),RGB(80,180,255),RGB(255,255,255)};   // index kMinimapBorderCount: your own (minimapBorderHsv)
bool hitEffectEnabled = false;      // Hit Effect: Java-style crit particles on every hit
bool hitEffectCrit = true;          // ...white crit sparks on every hit
bool hitEffectMagic = true;         // ...blue sparks with an enchanted weapon
bool blockAnimationEnabled = false; // Block Animation: the break particles also when you place a block
int blockAnimationAmount = 1;       // ...0 Low, 1 Normal, 2 High
bool gameLanguageEnabled = false;   // Game Language: the Switch key works only while On (the list always does)
std::string gameLanguagePrevious;   // ...the language before the current one ("ja_JP"), for the Switch key
bool motionBlurEnabled = false;     // Motion Blur: the last shown picture fades into the next (before the HUD)
int motionBlurStrength = 1;         // ...0 Low, 1 Normal, 2 High
// The player's tools (test335; PlayerToolsUi.h, client/PlayerTools.cpp)
bool autoJumpEnabled = false, autoSneakEnabled = false, autoSprintEnabled = false;
bool autoSneakToggle = false;   // the sneak key switches sneaking on / off instead of sneaking all the time
bool cameraTiltEnabled = false;     // the view leans into turns (MyClientTools::CameraTilt), most with an elytra
int cameraTiltWalk = 40, cameraTiltElytra = 70;   // percent
bool inventoryHudEnabled = false, inventoryHudLines = true;   // your 27 slots on the screen; lines between the cells
bool schematicEnabled = false;      // a .mcstructure shown half see-through in the world (SchematicUi.h)
bool schematicHideReady = false;   // the list of materials without what is ready
int schematicMaterialsKey = 'L';   // opens / closes the list of materials while a schematic is shown (0 = none)
int schematicMoreKey = VK_F10;       // the arrow keys work all of its controls after this one (0 = none)
bool schematicArrows = true, schematicBelow = false, schematicShown = false;   // the arrow keys work it; with a layer, those under it show too; one was shown when the client closed
bool schematicFeet = false;          // read from a config of before test357 only
int schematicOpacity = 60;          // percent
int autoSprintMode = 0;             // 0 Hold W, 1 Auto run (own worlds and Realms; Hold W on a server)
bool deathCoordsEnabled = false;
bool potionEffectsEnabled = false, potionEffectsName = true, potionEffectsTime = true, potionEffectsWarn = true;
bool fovEnabled = false, fovSteady = false;
int fovValue = 90;                  // degrees, MyClientTools::FovMin..FovMax
bool paperDollEnabled = false, paperDollAlways = true;
bool fogColorEnabled = false;
int fogColorIndex = 7, fogDensity = 100;   // index into kHudInks (its count = your own colour); percent, 100..500
bool connectedGlassEnabled = false;    // glass without the lines between the blocks (GlassEdges.h)
bool homeScreenEnabled = true;         // Minecraft's title screen in OriginX's look (client pack, HomeLook.h)
bool homeScreenPause = true;           // ...and the pause screen in the same look (PauseLook.h)
bool customInventoryEnabled = false;   // the inventory screen in separate pieces (client pack, InventoryLook.h)
bool freelookEnabled = false, freelookToggle = false;   // toggle: press for on / off instead of holding
bool floatPanelsEnabled = false;    // Floating Panels: chests split into themed panels that slide in (own pack)
int floatPanelsTheme = (int)FloatTheme::Id::Sakura;   // ...one of FloatTheme::Id
bool floatPanelsLogo = true;        // ...the OriginX logo for a moment when a chest opens
bool dayTimerEnabled = false;       // Day Timer: time left until night / morning in a world with a day cycle
bool dayTimerBoth = false;          // ...show both lines (off: only the next one)
bool blockDetailsEnabled = false;   // Block Details: the block under the crosshair (name, source, tool) at the top
bool blockDetailsSource = true;     // ...the line saying where it comes from (Minecraft / the add-on)
bool blockDetailsMobs = true, blockDetailsChests = true;   // ...mobs with their health; what was in a chest when it was last open
bool blockDetailsTool = true;       // ...the tool that mines it, with a tick / cross for the held item
bool healthWarningEnabled = false;  // Health Warning: the screen edges glow red while your health is low
int healthWarningAt = 6;            // ...at or below this many points (1 = half a heart; 6 = 3 hearts)
int healthWarningStrength = 70;     // ...how strong the glow is (percent)
bool healthWarningPulse = true;     // ...it beats like a heart (faster the lower you are)
bool coordinatesEnabled = false;    // Coordinates: your X / Y / Z on the HUD
bool coordinatesDecimals = false;   // ...with one decimal (off: block numbers, like Java's "Block" line)
bool coordinatesFacing = true;      // ...a second line with the way you face
bool commandHotkeysEnabled = false; // Command Hotkeys: a key types a saved line in the chat ('/...' = a command)
struct CommandHotkey { int key = 0; std::wstring text; };
constexpr int kCommandHotkeyCount = 8;
CommandHotkey commandHotkeys[kCommandHotkeyCount];
int quickCommandKeys[QuickCommands::kCount] = {};   // ...and the keys of the ready-made ones (QuickCommands.h)
int commandHotkeyEditing = -1;      // the line being typed on the page (-1 = none)
int shortcutSlot = -1;              // the Command Hotkeys line whose key is being set (-1 = the module's own key)
std::wstring commandHotkeyStatus;   // the last line sent and what became of it (the page's "Last sent")
int commandHotkeyTone = 0;
bool timerEnabled = false;          // Timer: a countdown or a stopwatch on the HUD (one module, two modes)
int timerMode = 0;                  // ...0 Timer (counts down), 1 Stopwatch (counts up)
int timerMinutes = 5;               // ...the countdown's length
int timerSeconds = 0;
bool timerFlash = true;             // ...when the countdown runs out: the time blinks red
bool timerSound = true;             // ...and three beeps play
int timerStartKey = 0;              // ...keys while playing: start / pause, reset (0 = none)
int timerResetKey = 0;
// Replay playback keys (settings: Replay Mod > Keys): pause, add a camera point (free camera), take back the last one.
int replayPauseKey = 'K';
int replayPointKey = 'P';
int replayUndoKey = 'O';
ClientTimer::Clock timerClock;
ULONGLONG timerDoneAt = 0;          // the countdown ran out at (0 = it has not)
bool cpsLimiterEnabled = false;     // CPS Limiter: presses over the limit never reach the game
int cpsLimitLeft = 12;              // ...max presses a second (0 = no limit)
int cpsLimitRight = 20;
bool itemCounterEnabled = false;    // Item Counter: hold Alt over an item to count it (inventory, shulkers, container)
bool itemCounterStacks = true;      // ...also say how many stacks the total is
bool packDisplayEnabled = false;    // Pack Display: the texture packs you have on, listed on the HUD
bool javaChatEnabled = false;
bool packDisplayIcons = true;       // ...with each pack's picture (pack_icon.png)
std::string WideToUtf8(const std::wstring& text);
std::wstring Utf8ToWide(const std::string& text);
// The Command Hotkeys lines in the config: UTF-8 bytes as hex digits (the config stream is not Unicode-safe).
std::wstring HexOfUtf8(const std::string& bytes)
{
    static const wchar_t digits[] = L"0123456789abcdef";
    std::wstring out;
    for (unsigned char b : bytes) { out += digits[b >> 4]; out += digits[b & 15]; }
    return out;
}
std::string Utf8OfHex(const std::wstring& hex)
{
    const auto nibble = [](wchar_t c) { return c >= L'0' && c <= L'9' ? c - L'0' : c >= L'a' && c <= L'f' ? c - L'a' + 10
                                             : c >= L'A' && c <= L'F' ? c - L'A' + 10 : -1; };
    std::string out;
    for (size_t i = 0; i + 1 < hex.size(); i += 2)
    {
        const int hi = nibble(hex[i]), lo = nibble(hex[i + 1]);
        if (hi < 0 || lo < 0) return {};
        out += (char)(hi << 4 | lo);
    }
    return out;
}
bool debugMenuEnabled = true;       // Debug Menu: its key (F3) shows the Java-style debug screen in a world
bool debugScreenShown = false;      // ...shown now (not saved, like Java's F3)
int debugTextSize = 100;            // ...its text size in percent (100 = 24 px at GUI scale 1)
// Frame Generation: the DLL shows made-up frames between the game's frames
bool frameGenEnabled = false;
int frameGenMultiplier = 2;         // kept from older configs; the DLL only reads it as on (2 or more), test344
int frameGenMethod = 0;             // MyClientFeatures::FrameGenMethod: 0 motion, 1 blend, 2 copy (test)
bool fpsReal = false;               // FPS HUD: the real FPS while Frame Generation is on (RealFpsShown)
bool frameGenPacing = true;         // spread the extra frames over the game's frame time
bool liteClouds = true, liteSky = true, liteFog = true, liteWeather = true;
bool liteNoCrit = false, liteNoPotion = false;   // Optimization: No Critical Hit Effect / No Potion Effect
bool liteEntityLimit = false;      // Optimization: "No far entities" row
int liteEntityDistance = 64;       // entities farther than this are not drawn (8..128, steps of 8)
bool liteCullMobs = true, liteCullItems = true, liteCullMisc = true;   // ...which kinds that distance hides
bool litePlayerLimit = false;      // far-away players hidden too, at their own distance
int litePlayerDistance = 64;       // (8..128, steps of 8)
bool liteNoParticles = false, liteNoShadows = false, liteNoNameTags = false;
// Optimization rows on the DLL's render hooks (2026-11-04): the sky itself, actors behind the camera, far block
// entities (chests, signs...) and sub-chunk rows far above / below the camera.
bool liteNoSkyFull = false, liteCullBehind = false, liteBlockEntityLimit = false, liteVerticalLimit = false;
bool liteCullWalls = false, liteCullWallPlayers = false;   // skip actors behind walls (and players too)
int liteBlockEntityDistance = 32;  // 8..128 blocks, steps of 8
int liteVerticalRows = 4;          // sub-chunk rows (16 blocks) kept above and below the camera, 1..8
// Optimization > System: done by the HUD on the game's process (Windows calls), undone when switched off.
bool liteHighPriority = false, liteNoThrottle = false, liteGpuPriority = false;
// FPS limit (r57-test42, stutter): on by default at the display's rate. Code 1..6 = 60/120/144/165/240/display.
bool liteFpsLimit = true;
int liteFpsLimitCode = 6;
// Render Distance (Optimization): sets Minecraft's own view distance from here (in chunks).
bool liteRenderEnabled = false;
int liteRenderDistance = 12;
uint32_t renderRequestCounter = 0;   // bumped when a new distance should be applied in the game
std::wstring liteStatus;
bool ApplyLite();
void RequestRenderDistance();
void RefreshTextures();
// Auto RQ: queue the next Hive game when you die or the game ends. mode = index into MyClientAutoRq::kModes
bool autoRqEnabled = false;
int autoRqMode = -1;   // -1 = Auto: the game being played
uint32_t texturesSeq = 0;            // bumped after every list rewrite; the DLL reloads when it changes
TexturePacks::State texState;
bool texScanned = false;
// global_resource_packs.json as last read / written here: a newer file was changed by the game's own settings.
std::filesystem::file_time_type texFileTime = std::filesystem::file_time_type::min();
ULONGLONG texFileCheckedAt = 0;
// Textures page: clicking packs edits a copy of the active stack; Done writes it (see ApplyPendingTextures).
std::vector<TexturePacks::Entry> texPendingStack;
bool texEditing = false;
std::wstring texSubpackFor;      // Textures page: folder of the pack whose subpack list is open ("" = closed)

std::wstring texStatus;
bool texNotApplied = false;   // texStatus says the edited list waits for Done
bool fpsEnabled = false;
bool partyAutoAcceptEnabled = false;
bool blockOutlineEnabled = false;
bool zoomEnabled = false;

// Full Bright: keeps the game's night-vision brightness on while enabled.
bool fullbrightEnabled = false;
bool nametagEnabled = false;

// True while the configured Zoom key is physically held.
// The DLL validates this heartbeat before applying a temporary FOV change.
std::atomic<bool> zoomActive{false};

// Zoom factor x100 (300 = 3x). Changed with the mouse wheel while the Zoom key is held.
std::atomic<int> zoomFactorX100{300};
std::atomic<bool> zoomFactorDirty{false};

// The world map (M) zooms with the wheel: the same hook, installed while the map is open, hands the wheel to it.
std::atomic<bool> worldMapWheel{false};
std::atomic<int> worldMapWheelDelta{0};

// Windows hook events retain short clicks that can fall between two 16ms polling samples. The hook runs in a thread of its own
// (MouseHookThread.h): what it shares with the drawing loop is atomic.
std::atomic<bool> homeReplayHookWanted{false};
HomeReplayInput homeReplayInput;
RECT homeReplayScreenRect{};   // the drawing loop's; the hook asks homeReplayInput
extern HWND overlayWindow;
// The HUD is not DPI aware: at a display scale other than 100% Windows draws the overlay scaled, while the cursor
// (GetPhysicalCursorPos, the low-level hook's pt) is in physical pixels. r57-test53 at 125%: every press landed
// ~1.25x below the Replays button's rectangle. Map a physical screen point into overlay client (logical) pixels.
bool OverlayClientFromPhysical(POINT physical, POINT& client, double* scale = nullptr)
{
    RECT wr{};
    if (!overlayWindow || !GetWindowRect(overlayWindow, &wr) || wr.right <= wr.left || wr.bottom <= wr.top) return false;
    // Windows' own conversion first (2026-11-19, test59 at 125%: the button still reacted away from where it is
    // drawn with the ratio below). It maps a physical point into this DPI-unaware window's logical space.
    using ToLogicalFn = BOOL(WINAPI*)(HWND, LPPOINT);
    static const auto toLogical = reinterpret_cast<ToLogicalFn>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "PhysicalToLogicalPointForPerMonitorDPI")));
    if (POINT logical = physical; toLogical && toLogical(overlayWindow, &logical)) {
        client = logical;
        if (scale) {
            POINT one{wr.left, wr.top}, two{wr.right, wr.bottom};
            using ToPhysicalFn = BOOL(WINAPI*)(HWND, LPPOINT);
            static const auto toPhysical = reinterpret_cast<ToPhysicalFn>(
                reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "LogicalToPhysicalPointForPerMonitorDPI")));
            *scale = toPhysical && toPhysical(overlayWindow, &one) && toPhysical(overlayWindow, &two) && two.y > one.y
                ? double(two.y - one.y) / double(wr.bottom - wr.top) : 1.0;
        }
        return ScreenToClient(overlayWindow, &client) != FALSE;
    }
    POINT tl{wr.left, wr.top}, br{wr.right, wr.bottom};
    double sx = 1.0, sy = 1.0;
    // Windows 8.1+; looked up at run time (the HUD builds for Windows 7, _WIN32_WINNT 0x0601).
    using ToPhysicalFn = BOOL(WINAPI*)(HWND, LPPOINT);
    static const auto toPhysical = reinterpret_cast<ToPhysicalFn>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "LogicalToPhysicalPointForPerMonitorDPI")));
    if (toPhysical && toPhysical(overlayWindow, &tl) && toPhysical(overlayWindow, &br) &&
        br.x > tl.x && br.y > tl.y) {
        sx = double(br.x - tl.x) / double(wr.right - wr.left);
        sy = double(br.y - tl.y) / double(wr.bottom - wr.top);
    } else { tl = {wr.left, wr.top}; }
    client = {wr.left + LONG(std::lround((physical.x - tl.x) / sx)), wr.top + LONG(std::lround((physical.y - tl.y) / sy))};
    if (scale) *scale = sy;
    return ScreenToClient(overlayWindow, &client) != FALSE;
}
// The cursor in overlay client pixels the way the overlay itself is laid out and drawn: GetCursorPos in this
// DPI-unaware process gives the same logical pixels as the window rectangles it is handed (ClientToScreen,
// ScreenToClient), so the button's drawn rectangle and the cursor need no conversion between them.
// 2026-11-20 author report: with the physical->logical mapping below the button reacted above where it is drawn.
bool OverlayCursorLogical(POINT& client)
{
    return GetCursorPos(&client) && overlayWindow && ScreenToClient(overlayWindow, &client);
}
bool OverlayCursorClient(POINT& client, double* scale = nullptr)
{
    POINT physical{};
    if (GetPhysicalCursorPos(&physical) && OverlayClientFromPhysical(physical, client, scale)) return true;
    return GetCursorPos(&client) && overlayWindow && ScreenToClient(overlayWindow, &client);
}
// One line per call to %LOCALAPPDATA%\MyClient\logs\<name>, opened (and emptied) on the first line.
void DiagLine(FILE*& file, bool& opened, const wchar_t* name, const std::string& line)
{
    if (!opened) {
        opened = true;
        wchar_t local[MAX_PATH]{};
        const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
        if (size && size < MAX_PATH) {
            const std::wstring folder = std::wstring(local) + L"\\MyClient\\logs";
            CreateDirectoryW((std::wstring(local) + L"\\MyClient").c_str(), nullptr);
            CreateDirectoryW(folder.c_str(), nullptr);
            file = _wfopen((folder + L"\\" + name).c_str(), L"wb");
        }
    }
    if (!file) return;
    SYSTEMTIME now{};
    GetLocalTime(&now);
    std::fprintf(file, "%02u:%02u:%02u.%03u INFO [OriginX] %s\r\n", now.wHour, now.wMinute, now.wSecond, now.wMilliseconds, line.c_str());
    std::fflush(file);
}
// 2026-12-09 diagnostics (the toast bar still stuttered on the Modules page with test222): one line per toast bar
// shown with the menu open, to %LOCALAPPDATA%\MyClient\logs\hud-toast.log (ToastPaintStats.h).
void ToastDiag(const std::string& line)
{
    static FILE* file = nullptr;
    static bool opened = false;
    DiagLine(file, opened, L"hud-toast.log", line);
}
// 2026-12-11 diagnostics (test228: clicking Minecraft brought the parked menu back but left the other app over the
// game): one line per wake, to %LOCALAPPDATA%\MyClient\logs\hud-menu.log.
void MenuDiag(const std::string& line)
{
    static FILE* file = nullptr;
    static bool opened = false;
    DiagLine(file, opened, L"hud-menu.log", line);
}
// r57-test52 diagnostics (the home Replays button did nothing): what the hook saw, counted on the hook thread
// and written once per press by the GUI loop to %LOCALAPPDATA%\MyClient\logs\hud-replay.log.
std::atomic<uint32_t> homeReplayHookDowns{0}, homeReplayHookInside{0};
void HomeReplayDiag(const char* format, ...)
{
    static FILE* file = nullptr;
    static bool opened = false;
    if (!opened) {
        opened = true;
        wchar_t local[MAX_PATH]{};
        const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
        if (size && size < MAX_PATH) {
            const std::wstring folder = std::wstring(local) + L"\\MyClient\\logs";
            CreateDirectoryW((std::wstring(local) + L"\\MyClient").c_str(), nullptr);
            CreateDirectoryW(folder.c_str(), nullptr);
            file = _wfopen((folder + L"\\hud-replay.log").c_str(), L"wb");
        }
    }
    if (!file) return;
    SYSTEMTIME now{};
    GetLocalTime(&now);
    std::fprintf(file, "%02u:%02u:%02u.%03u INFO [OriginX] ", now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
    char text[2048];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof text, format, args);
    va_end(args);
    std::fprintf(file, "%s\r\n", LogPrivacy::Redact(std::string_view(text)).c_str());
    std::fflush(file);
}

// Armor HUD icons (2026-11-19, test58 on an OderSo folder install: no picture at all although the DLL's copy of
// the textures was there), Resource Counter and Arrow Counter: which folder the HUD read and which pack each picture
// came from, once per item and pack, to %LOCALAPPDATA%\MyClient\logs\hud-icons.log.
void HudIconDiag(const std::wstring& gameDir, const std::string& item, const ItemIcons::Icon* found)
{
    static FILE* file = nullptr;
    static bool opened = false;
    static std::set<std::wstring> seen;
    if (!seen.insert(gameDir + L"|" + Utf8ToWide(item) + L"|" + (found ? found->from.wstring() : L"")).second || seen.size() > 200) return;
    if (!opened) {
        opened = true;
        wchar_t local[MAX_PATH]{};
        const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
        if (size && size < MAX_PATH) {
            const std::wstring folder = std::wstring(local) + L"\\MyClient\\logs";
            CreateDirectoryW((std::wstring(local) + L"\\MyClient").c_str(), nullptr);
            CreateDirectoryW(folder.c_str(), nullptr);
            file = _wfopen((folder + L"\\hud-icons.log").c_str(), L"wb");
        }
    }
    if (!file) return;
    SYSTEMTIME now{};
    GetLocalTime(&now);
    std::fprintf(file, "%02u:%02u:%02u.%03u INFO [OriginX] icon '%s' from '%s': %s%s\r\n", now.wHour, now.wMinute,
                 now.wSecond, now.wMilliseconds, item.c_str(), LogPrivacy::Redact(gameDir).c_str(), found ? "loaded, pack " : "MISSING",
                 found ? LogPrivacy::Redact(found->from.wstring()).c_str() : "");
    std::fflush(file);
}

LRESULT CALLBACK ZoomWheelHook(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION && homeReplayHookWanted && (wParam == WM_LBUTTONDOWN || wParam == WM_LBUTTONUP)) {
        const auto* mouse = reinterpret_cast<MSLLHOOKSTRUCT*>(lParam);
        if (mouse) {
            POINT client{};
            const bool inside = OverlayCursorLogical(client) && homeReplayInput.Inside(client.x, client.y);
            if (wParam == WM_LBUTTONDOWN) { ++homeReplayHookDowns; if (inside) ++homeReplayHookInside; }
            homeReplayInput.Event(wParam == WM_LBUTTONDOWN, inside);
        }
    }
    if (code == HC_ACTION && wParam == WM_MOUSEWHEEL && worldMapWheel.load() && !zoomActive)
    {
        const auto* info = reinterpret_cast<MSLLHOOKSTRUCT*>(lParam);
        worldMapWheelDelta += static_cast<short>(HIWORD(info->mouseData));
        return 1;   // the game's hotbar does not scroll while the map is open
    }
    if (code == HC_ACTION && wParam == WM_MOUSEWHEEL && zoomActive)
    {
        const auto* info = reinterpret_cast<MSLLHOOKSTRUCT*>(lParam);
        const short delta = static_cast<short>(HIWORD(info->mouseData));
        if (delta != 0)
        {
            double f = zoomFactorX100.load() / 100.0;
            f *= delta > 0 ? 1.15 : 1.0 / 1.15;
            f = f < 1.2 ? 1.2 : (f > 20.0 ? 20.0 : f);
            zoomFactorX100 = static_cast<int>(f * 100.0 + 0.5);
            zoomFactorDirty = true;
            return 1;   // keep the hotbar from scrolling while zooming
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}
MouseHookThread mouseHook(ZoomWheelHook);

enum class MenuCategory
{
    Feature,
    HUD,
    Settings,
    Presets,
    Home,     // the radial first screen (DrawHome)
    Closet
};

MenuCategory selectedCategory =
    MenuCategory::Feature;

bool menuOpen = false;
// While a recording plays (2026-11-12, user request): the mouse reaches the replay bar without the G menu. From the
// recorded player's eyes always (nothing to look at with the mouse there), with the free camera after a press of left
// Alt (ReplayMouse.h). Only the bar is drawn, the menu stays closed (UpdateReplayBarMode).
bool replayBarMode = false;
ReplayMouse::Latch replayMouse;
int64_t replayScrubMs = -1;   // the progress line is held: the time under the mouse, -1 = not held
int replayBarHot = -1;       // the button under the mouse, in the order of ReplayBarButtons
uint64_t replayBarClickSeenAt = 0;   // the overlay got the bar click as a message (the polling fallback skips it)
// A key the bar does not use, pressed while the bar had the keyboard (Esc, T, F5...): the game gets it back
// (review 2026-11-12: from the eyes the game never saw Esc or the chat key). The bar steps aside for a moment.
int replayBarForwardKey = 0;
ULONGLONG replayBarSuspendUntil = 0;
// F1, as in the game: every picture of this HUD hidden too, until F1 again (the menu still opens with G).
bool hideAllUi = false;
bool hudEditMode = false;
ULONGLONG editorNoticeUntil = 0;   // shows "positions reset" in the HUD editor toolbar for a moment
bool gameActive = true; // Minecraft (or this overlay) is the foreground window
bool menuParked = false; // the menu stays open, hidden, while another app is in front (no pause screen)
bool parkedWakeRelease = false; // the press that brought the put-away menu back still has its release to come
bool overlayLowered = false; // another app is in front: the overlay sits right above the game, not on top of everything


// ------------------------- Detail Feature -------------------

enum class DetailFeature
{
    None,
    Keystrokes,
    CPS,
    Armor,
    Arrows,
    FPS,
    PartyAutoAccept,
    BlockOutline,
    Zoom,
    Resources,
    Fullbright,
    Nametag,
    Ping,
    Textures,
    AutoRq,
    FeatureList,
    ShulkerPreview,
    HiveUtils,
    TabList,
    HiveStats,
    ChunkBorder,
    Hitbox,
    Nick,
    Replay,
    MenuSounds,   // removed 2026-12-25 (author); its number stays, presets and pins store these values
    Lite,
    FastInventory,
    LeftHand,
    HitEffect,
    FrameGen,
    MenuOpen,
    DayTimer,
    DebugMenu,
    BlockDetails,
    HealthWarning,
    Coordinates,
    CommandHotkeys,
    Timer,
    CpsLimiter,
    ItemCounter,
    PackDisplay,
    JavaChat,
    Minimap,
    Combo,
    BlockAnimation,
    GameLanguage,
    FloatingPanels,
    MotionBlur,
    AutoJump,
    AutoSneak,
    AutoSprint,
    DeathCoords,
    PotionEffects,
    FovChanger,
    PaperDoll,
    FogColor,
    Freelook,
    CustomInventory,
    CameraTilt,
    Schematic,
    InventoryHud,
    ConnectedGlass,
    HomeScreen   // keep new features last: presets store these values
};
constexpr int kLastDetailFeature = (int)DetailFeature::HomeScreen;   // the last one above (pins of newer ones were lost on a restart)

DetailFeature detailFeature =
    DetailFeature::None;


HWND minecraftWindow = nullptr;
HWND overlayWindow = nullptr;

// Almost-invisible window under the G menu. A colour-keyed layered window lets the
// mouse pass through its transparent pixels, so without this the game kept the
// pointer (hidden cursor, camera still turning) everywhere outside the menu.
HWND catcherWindow = nullptr;

bool previousGState = false;


// ------------------------- Shortcuts -------------------------

struct ShortcutSettings
{
    int keystrokes = 0;
    int cps = 0;
    int armor = 0;
    int arrows = 0;
    int fps = 0;
    int party = 0;
    int blockOutline = 0;
    int zoom = 'C';
    // Added with 0.5.0: every feature can have a key (0 = None).
    int resources = 0;
    int fullbright = 0;
    int nametag = 0;
    int ping = 0;
    int textures = 0;
    int autoRq = 0;
    int featureList = 0;
    int shulker = 0;
    int hive = 0;
    int tabList = VK_TAB;   // default key; changeable in the settings
    int hiveStats = 0;
    int chunkBorder = 0;
    int hitbox = 0;
    int nick = 0;
    int replay = 0;
    int lite = 0;
    int fastInventory = 0;
    int leftHand = 0;
    int minimap = 'M'; // world map key, not a module toggle
    int hitEffect = 0;
    int frameGen = 0;
    int menuKey = 'G';   // Menu Open: opens / closes this menu (never None)
    int dayTimer = 0;
    int debugMenu = VK_F3;   // Debug Menu: shows / hides the debug screen (0 = no key)
    int blockDetails = 0;
    int healthWarning = 0;
    int coordinates = 0;
    int commandHotkeys = 0;
    int timer = 0;
    int cpsLimiter = 0;
    int itemCounter = 0;
    int packDisplay = 0;
    int combo = 0;
    int blockAnimation = 0;
    int gameLanguage = 0;
    int floatPanels = 0;
    int motionBlur = 0;
    int autoJump = 0, autoSneak = 0, autoSprint = 0, deathCoords = 0, potionEffects = 0, fov = 0, paperDoll = 0, fogColor = 0;
    int freelook = 'V';   // held (or pressed) to look around, not a module toggle
    int customInventory = 0, cameraTilt = 0, schematic = 0, inventoryHud = 0, connectedGlass = 0, homeScreen = 0;
    int minimapToggle = 0, javaChat = 0;   // shows / hides the minimap (its own `minimap` key opens the world map); Java Chat
};

ShortcutSettings shortcuts;

bool waitingForShortcut = false;
// Which feature the key being waited for belongs to (set together with waitingForShortcut).
DetailFeature shortcutFeature = DetailFeature::None;

struct BlockOutlineSettings
{
    COLORREF color = RGB(80, 180, 255);
    int lineWidth = 2;
    bool showOnlyWhenTargeted = true;
};

BlockOutlineSettings blockOutlineSettings;

// Colours offered in the Block Outline details screen (6 per row).
const COLORREF kOutlinePalette[12] =
{
    RGB(255,255,255), RGB(255, 60, 60), RGB(255,150, 40), RGB(255,220, 50),
    RGB(140,230, 60), RGB( 50,200,100), RGB( 60,220,230), RGB( 80,180,255),
    RGB( 60,100,255), RGB(150, 90,255), RGB(255,100,190), RGB(  0,  0,  0)
};

// ------------------------- HUD -------------------------------

struct HudElement
{
    int x;
    int y;
    float scale;
};


// Where every HUD part starts, and where "Reset HUD layout" puts it back: none over another (1920 x 1080, scale 100 %).
struct HudPlaces
{
    HudElement keystrokes{25, 115, 1.0f}, cps{25, 288, 1.0f}, armor{25, 315, 1.0f}, arrows{25, 455, 1.0f}, fps{25, 505, 1.0f}, resources{25, 555, 1.0f};
    HudElement combo{210, 305, 1.0f}, dayTimer{210, 455, 1.0f}, ping{210, 505, 1.0f}, coordinates{210, 555, 1.0f}, timer{210, 655, 1.0f};
    HudElement paperDoll{250, 40, 1.0f}, featureList{450, 25, 1.0f}, shulker{700, 120, 1.0f}, hiveStats{20, 200, 1.0f};
    HudElement blockDetails{810, 12, 1.0f};   // the top-left of a 300-wide area; the box is centred in it
    HudElement tabList{865, 110, 1.0f};       // centred near the top, under the Block Details box
    HudElement minimap{-1, 20, 1.0f};         // x = -1: put at the window's right edge when first drawn
    HudElement potionEffects{1660, 300, 1.0f}, packDisplay{1640, 640, 1.0f};
    HudElement javaChat{12, -1, 1.0f};        // y = -1: put at the window's bottom edge when first drawn
    HudElement inventory{12, -1, 1.0f};       // likewise; above Java Chat's place when that is on
};
constexpr HudPlaces kHudPlaces;

HudElement keystrokesHud = kHudPlaces.keystrokes;
HudElement cpsHud = kHudPlaces.cps;
HudElement armorHud = kHudPlaces.armor;
HudElement arrowHud = kHudPlaces.arrows;
HudElement fpsHud = kHudPlaces.fps;
HudElement resourceHud = kHudPlaces.resources;
HudElement comboHud = kHudPlaces.combo;
HudElement dayTimerHud = kHudPlaces.dayTimer;
HudElement pingHud = kHudPlaces.ping;
HudElement coordinatesHud = kHudPlaces.coordinates;
HudElement timerHud = kHudPlaces.timer;
HudElement paperDollHud = kHudPlaces.paperDoll;
HudElement featureListHud = kHudPlaces.featureList;
HudElement shulkerHud = kHudPlaces.shulker;
HudElement hiveStatsHud = kHudPlaces.hiveStats;
HudElement blockDetailsHud = kHudPlaces.blockDetails;
HudElement tabListHud = kHudPlaces.tabList;
HudElement minimapHud = kHudPlaces.minimap;
HudElement potionEffectsHud = kHudPlaces.potionEffects;
HudElement packDisplayHud = kHudPlaces.packDisplay;
HudElement javaChatHud = kHudPlaces.javaChat;
HudElement inventoryHudPlace = kHudPlaces.inventory;


enum class HudElementId
{
    None,
    Keystrokes,
    CPS,
    Armor,
    Arrows,
    FPS,
    Resources,
    Ping,
    FeatureList,
    ShulkerPreview,
    TabList,
    HiveStats,
    DayTimer,
    BlockDetails,
    Coordinates,
    Timer,
    PackDisplay,
    JavaChat,
    Minimap,
    Combo,
    PotionEffects,
    PaperDoll,
    InventoryHud   // keep new ones last (HUD_COLORS is saved by number) and kHudLookCount after the last
};


HudElementId selectedHud =
    HudElementId::None;

HudElementId draggingHud =
    HudElementId::None;

POINT dragOffset{};


// ------------------------- Party settings -------------------

std::vector<std::wstring> partyPlayers;

std::wstring partyInput;

// Feature search box (top of the Feature page).
std::wstring searchQuery;
bool searchActive = false;

// Mods page (glass panel): its tab, light or dark glass, and the pinned modules (Quick Access, in pin order).
enum class ModsTab { Quick = 0, Visual = 1, Hud = 2, Input = 3, Misc = 4 };
constexpr int kModsTabCount = 5;
ModsTab modsTab = ModsTab::Quick;   // Quick = "All" since 2026-12-16 (pinned modules come first in every tab)
bool glassDark = true;   // the menu is navy only (2026-11-30: like the home screen); light glass was removed
// Settings > HUD > Show in recordings (2026-11-27 author request, default on). Off: the HUD and the G menu stay in the
// window again, so OBS's game capture does not see them; what the game DLL itself draws (block outline, ...) stays.
bool showInRecordings = true;

// The menu's colours. border / panel / side / fill / chip are glass (translucent, found by colour: OverlayAlpha),
// the others are solid ink: text, muted (notes), icon, track (an off switch / slider) and line (hairlines).
struct GlassColors
{
    COLORREF border, panel, fill, text, muted, icon, track;
    uint8_t borderA, panelA, fillA;
    COLORREF side, chip, line;   // a switched-on tile, buttons / tracks on the panel, divider lines
    uint8_t sideA, chipA;
    COLORREF sel;                // the chosen part of a segmented control (the page switcher)
    uint8_t selA;
};
// Look of the glass pages, chosen on the Settings page (saved as GLASS_LOOK): the accent colour, the tint of
// the light and of the dark glass (index 0 = the original colours), the panel's drop shadow and how opaque
// the glass is (percent).
const COLORREF kGlassAccents[] = { RGB(108,184,255), RGB(124,77,214), RGB(206,72,150), RGB(206,64,64),
                                   RGB(222,118,30), RGB(40,152,86), RGB(22,146,158) };
const COLORREF kGlassLightTints[] = { RGB(233,237,245), RGB(236,227,220), RGB(236,222,230), RGB(218,229,240),
                                      RGB(221,236,227), RGB(229,224,240) };
const COLORREF kGlassDarkTints[] = { RGB(16,22,42), RGB(24,28,72), RGB(9,9,11), RGB(10,34,38), RGB(32,20,48),
                                     RGB(13,32,20), RGB(44,16,18) };
constexpr int kGlassAccentCount = 7, kGlassLightCount = 6, kGlassDarkCount = 7;
int glassAccentIndex = 0;
int glassLightIndex = 0;
int glassDarkIndex = 0;
// The menu's text colour (2026-12-17 design): index into kGlassTexts, == count = your own (glassTextHsv).
const COLORREF kGlassTexts[] = { RGB(232,236,248), RGB(255,255,255), RGB(214,226,255), RGB(255,240,214), RGB(214,255,236),
                                 RGB(255,222,236), RGB(200,210,230), RGB(255,233,160), RGB(170,220,255), RGB(190,255,200),
                                 RGB(255,190,200), RGB(220,200,255) };
constexpr int kGlassTextCount = 12;
int glassTextIndex = 0;
int glassShadow = 50;     // 0..100
int glassOpacity = 100;   // 20..100
// How solid the G menu's surfaces are, percent (test335 author request: see the game through it; 100 = as before).
constexpr int kMenuOpacityMin = 45, kMenuOpacityDefault = 71;
int menuOpacity = kMenuOpacityDefault;
bool MenuSeeThrough() { return glassDark && menuOpacity < 100; }
RECT menuVeilRect{};      // the panel in the picture being drawn (empty = none)
std::vector<OverlayAlpha::Kept> menuKept;   // pictures in it that stay solid (skins, swatches, previews)
void KeepSolid(const RECT& r, int radius = 0)
{
    if (MenuSeeThrough()) menuKept.push_back({(int)r.left, (int)r.top, (int)r.right, (int)r.bottom, radius});
}
// The rainbow button before each palette: a colour of your own (index = the palette's count), picked as
// hue 0..359 / saturation 0..100 / brightness 0..100. 0 accent, 1 light glass, 2 dark glass.
struct GlassHsv { int h, s, v; };
GlassHsv glassTextHsv{225, 6, 97};
GlassHsv fogColorHsv{205, 60, 90};
GlassHsv minimapBorderHsv{0, 75, 94};
GlassHsv glassCustom[3] = { {219, 80, 87}, {219, 6, 93}, {229, 37, 11} };
int glassPickerOpen = -1;   // whose picker is open under its palette (-1 = none)

COLORREF HsvToRgb(const GlassHsv& c)
{
    const float h = (float)(((c.h % 360) + 360) % 360) / 60.0f, sat = std::clamp(c.s, 0, 100) / 100.0f, val = std::clamp(c.v, 0, 100) / 100.0f;
    const int sector = (int)h;
    const float f = h - sector, p = val * (1 - sat), q = val * (1 - sat * f), t = val * (1 - sat * (1 - f));
    float r = val, g = t, b = p;
    switch (sector)
    {
    case 1: r = q; g = val; b = p; break;
    case 2: r = p; g = val; b = t; break;
    case 3: r = p; g = q; b = val; break;
    case 4: r = t; g = p; b = val; break;
    case 5: r = val; g = p; b = q; break;
    default: break;
    }
    return RGB((int)std::lround(r * 255), (int)std::lround(g * 255), (int)std::lround(b * 255));
}

COLORREF AddRgb(COLORREF c, int r, int g, int b)
{
    return RGB(std::clamp(GetRValue(c) + r, 0, 255), std::clamp(GetGValue(c) + g, 0, 255), std::clamp(GetBValue(c) + b, 0, 255));
}
COLORREF MixRgb(COLORREF a, COLORREF b, int percentB)
{
    const auto m = [&](int x, int y) { return (x * (100 - percentB) + y * percentB) / 100; };
    return RGB(m(GetRValue(a), GetRValue(b)), m(GetGValue(a), GetGValue(b)), m(GetBValue(a), GetBValue(b)));
}

// Glass colours are only used for glass (OverlayAlpha finds them by colour): text and icons use others.
COLORREF GlassAccent()
{
    return glassAccentIndex == kGlassAccentCount ? HsvToRgb(glassCustom[0]) : kGlassAccents[std::clamp(glassAccentIndex, 0, kGlassAccentCount - 1)];
}
COLORREF GlassAccentLight() { return MixRgb(GlassAccent(), RGB(255,255,255), 55); }   // a switch on an accent row
constexpr uint8_t kGlassAccentAlpha = 235;
GlassColors GlassTheme()
{
    // Each glass colour is used only for glass (OverlayAlpha finds it by colour), so they all differ a little.
    if (glassDark)
    {
        const COLORREF p = glassDarkIndex == kGlassDarkCount ? HsvToRgb(glassCustom[2])
                                                             : kGlassDarkTints[std::clamp(glassDarkIndex, 0, kGlassDarkCount - 1)];
        // 2026-12-17 design (dawn sky): an opaque navy panel, OFF tiles a little lighter, ON tiles a light navy;
        // text in the chosen menu text colour, the muted text made from it.
        const COLORREF text = glassTextIndex >= kGlassTextCount ? HsvToRgb(glassTextHsv)
                                                                 : kGlassTexts[std::clamp(glassTextIndex, 0, kGlassTextCount - 1)];
        GlassColors c{};
        c.panel = p;
        c.fill = MixRgb(p, RGB(48,64,112), 25);
        c.side = MixRgb(p, RGB(70,90,150), 48);
        c.chip = MixRgb(p, RGB(0,0,0), 26);
        c.line = MixRgb(p, RGB(255,255,255), 10);
        c.border = AddRgb(c.line, 1, 0, 0);
        c.sel = c.side == MixRgb(p, GlassAccent(), 30) ? AddRgb(c.side, 0, 1, 0) : MixRgb(p, GlassAccent(), 30);
        c.track = MixRgb(p, RGB(150,175,225), 30);
        c.text = text;
        c.muted = MixRgb(text, p, 30);
        c.icon = MixRgb(text, p, 18);
        if (menuOpacity < 100)   // the game shows through: the softer inks come closer to white
        {
            const int up = (100 - menuOpacity) * 3 / 4;
            c.muted = MixRgb(c.muted, RGB(240,244,255), up);
            c.icon = MixRgb(c.icon, RGB(240,244,255), up);
        }
        c.borderA = c.panelA = c.fillA = c.sideA = c.chipA = c.selA = 255;
        if (c.chip == c.fill) c.chip = AddRgb(c.chip, 0, 0, 1);
        if (c.track == c.fill || c.track == c.side) c.track = AddRgb(c.track, 1, 0, 0);
        return c;
    }
    const COLORREF p = glassLightIndex == kGlassLightCount ? HsvToRgb(glassCustom[1])
                                                           : kGlassLightTints[std::clamp(glassLightIndex, 0, kGlassLightCount - 1)];
    GlassColors c{AddRgb(p, 15, 13, 9), p, AddRgb(p, 19, 15, 9), RGB(20,26,42), RGB(88,98,118), RGB(58,69,96),
                  RGB(198,204,216), 210, 236, 196, 0, 0, 0, 0, 0, 0, 0};
    c.side = AddRgb(p, 21, 17, 10);   // switched-on tile: white
    c.chip = AddRgb(p, -9, -8, -5);   // a neutral grey-blue track (not a washed blue)
    c.line = AddRgb(p, -22, -19, -14);
    c.sel = AddRgb(p, 20, 17, 10);
    c.sideA = 246;
    c.chipA = 236;
    c.selA = 252;
    // Keep the glass colours apart (a tint near white would make them equal).
    if (c.side == c.fill) c.side = AddRgb(c.fill, 1, 1, 0);
    if (c.sel == c.side || c.sel == c.fill) c.sel = AddRgb(c.side, 1, 0, 1);
    if (c.border == c.side || c.border == c.sel) c.border = AddRgb(c.border, -2, -2, -1);
    return c;
}

// HUD colours: each HUD module's text, box, border and (Keystrokes) pressed key, picked on its page
// (saved as HUD_COLORS). The index picks from HudPalette: 0 is the module's own colour ("Default"), the
// palette's size is a colour of your own (the rainbow button, hue / saturation / brightness).
enum HudPart { HudText, HudBox, HudBorder, HudPressed, kHudPartCount };
const COLORREF kHudInks[] = { RGB(255,255,255), RGB(190,192,200), RGB(255,215,80), RGB(255,150,60), RGB(255,95,90),
                              RGB(255,120,200), RGB(180,130,255), RGB(90,160,255), RGB(90,230,235), RGB(100,220,130) };
const COLORREF kHudBoxes[] = { RGB(6,6,8), RGB(48,52,62), RGB(18,26,58), RGB(40,20,60), RGB(60,16,26), RGB(14,46,26),
                               RGB(12,40,46), RGB(90,92,100), RGB(232,234,240) };
constexpr int kHudInkCount = 10, kHudBoxCount = 9;
struct HudLook
{
    int index[kHudPartCount] = {};
    GlassHsv custom[kHudPartCount] = { {0,0,100}, {230,30,12}, {0,0,100}, {210,68,86} };
    bool border = false;
    // The "Black background" / "Translucent" switches of the modules that had none (the Arrow and Resource
    // Counters keep theirs). box: -1 the module's own (a box, the Armor HUD none), 0 off, 1 on.
    int box = -1;
    bool see = false;
};
constexpr int kHudLookCount = (int)HudElementId::InventoryHud + 1;
HudLook hudLooks[kHudLookCount];
// Settings, "HUD style" (author, 2026-12-26: the look of Block Details for the whole HUD, and this to go back). HudLook.h.
enum { kHudStyleMinecraft, kHudStyleClassic };
int hudStyle = kHudStyleMinecraft;
bool HudMinecraftLook() { return hudStyle == kHudStyleMinecraft; }
// Does the module's box have the purple frame? Block Details in both styles; the ones with a look of their own in neither.
bool HudTooltipLook(HudElementId id)
{
    switch (id)
    {
    case HudElementId::BlockDetails: return true;
    case HudElementId::HiveStats:
    case HudElementId::JavaChat:
    case HudElementId::Minimap:
    case HudElementId::PaperDoll:
    case HudElementId::InventoryHud: return false;
    default: return HudMinecraftLook();
    }
}
// The author's picture: dark cells the game shows through. (Set like this, not in a constexpr-able initializer: MinGW's GCC
// then left this one's other members at 0 instead of their defaults.)
const bool inventoryHudSeeThrough = hudLooks[(int)HudElementId::InventoryHud].see = true;

bool HudBoxOn(HudElementId id)
{
    if ((int)id <= 0 || (int)id >= kHudLookCount) return true;
    const int box = hudLooks[(int)id].box;
    return box < 0 ? id != HudElementId::Armor && id != HudElementId::CPS && id != HudElementId::PotionEffects : box != 0;   // CPS: one line, no box (2026-12-07)
}
// The box the module really draws (the counters keep their own switch).
bool HudBoxShown(HudElementId id)
{
    return id == HudElementId::Arrows ? arrowBackground : id == HudElementId::Resources ? resourceBackground : HudBoxOn(id);
}
// Background "Frame only": a border instead of the box (never both).
bool HudFrameOnly(HudElementId id)
{
    return (int)id > 0 && (int)id < kHudLookCount && hudLooks[(int)id].border && !HudBoxShown(id);
}
bool HudSeeThrough(HudElementId id)
{
    if (!HudBoxOn(id) || (int)id <= 0 || (int)id >= kHudLookCount) return false;
    const HudLook& look = hudLooks[(int)id];
    return look.see || (id == HudElementId::JavaChat && look.box < 0);   // the chat's own box, until one is chosen
}

// The swatch of each module's own text colour ("Default"; modules that colour their text by meaning show
// one of those colours). Fixed, so the indices into its palette stay the same.
COLORREF HudOwnTextSwatch(HudElementId id)
{
    switch (id)
    {
    case HudElementId::Armor:     return RGB(110,230,110);
    case HudElementId::Resources: return RGB(215,215,215);
    case HudElementId::Ping:      return RGB(100,220,130);
    case HudElementId::HiveStats: return RGB(230,230,230);
    default:                      return RGB(255,255,255);
    }
}
COLORREF HudOwnBoxSwatch(HudElementId id)
{
    return HudTooltipLook(id) ? RGB(16,0,16) : id == HudElementId::Keystrokes ? RGB(35,35,35)
           : id == HudElementId::Arrows || id == HudElementId::Resources || id == HudElementId::Armor ? RGB(14,14,18)
           : id == HudElementId::InventoryHud ? RGB(29,30,31)
                                                                                                   : RGB(20,20,20);
}

// The palette of `part` of module `id`: the module's own colour first, then the shared ones (without a
// copy of the first).
std::vector<COLORREF> HudPalette(HudElementId id, HudPart part)
{
    const COLORREF own = part == HudText ? HudOwnTextSwatch(id) : part == HudBox ? HudOwnBoxSwatch(id)
                         : part == HudPressed ? RGB(70,150,220) : HudTooltipLook(id) && HudBoxShown(id) ? RGB(42,10,94) : GlassAccent();
    std::vector<COLORREF> colors{own};
    const COLORREF* shared = part == HudBox ? kHudBoxes : kHudInks;
    for (int i = 0, n = part == HudBox ? kHudBoxCount : kHudInkCount; i < n; i++)
        if (part != HudText || shared[i] != own) colors.push_back(shared[i]);
    return colors;
}

// The colour to draw `part` of HUD module `id` with; `ownColor` is what the module uses by default.
COLORREF HudColor(HudElementId id, HudPart part, COLORREF ownColor)
{
    if ((int)id <= 0 || (int)id >= kHudLookCount) return ownColor;
    const HudLook& look = hudLooks[(int)id];
    const int i = look.index[part];
    if (i <= 0) return ownColor;
    const std::vector<COLORREF> palette = HudPalette(id, part);
    COLORREF c = i < (int)palette.size() ? palette[i] : HsvToRgb(look.custom[part]);
    if (c == RGB(255,0,255)) c = RGB(254,0,255);   // the overlay's colour key would hide it
    return c;
}

GlassHsv RgbToHsv(COLORREF c)
{
    const int r = GetRValue(c), g = GetGValue(c), b = GetBValue(c);
    const int hi = std::max({r, g, b}), lo = std::min({r, g, b}), d = hi - lo;
    int h = 0;
    if (d > 0)
        h = hi == r ? 60 * (g - b) / d : hi == g ? 120 + 60 * (b - r) / d : 240 + 60 * (r - g) / d;
    return {(h + 360) % 360, hi == 0 ? 0 : d * 100 / hi, hi * 100 / 255};
}

// Block Outline colour: kOutlinePalette, then the rainbow button (index 12 = hue / saturation / brightness of
// your own). Saved in BLOCK_OUTLINE.
constexpr int kOutlineCount = 12;
int blockOutlineIndex = 7;   // blue
GlassHsv blockOutlineHsv = {205, 69, 100};
COLORREF BlockOutlineColor()
{
    return blockOutlineIndex >= 0 && blockOutlineIndex < kOutlineCount ? kOutlinePalette[blockOutlineIndex] : HsvToRgb(blockOutlineHsv);
}

// Health Warning glow colour: kHealthPalette, then the rainbow button (your own hue / saturation / brightness).
// Saved at the end of HEALTHWARNING.
const COLORREF kHealthPalette[] = {RGB(224,16,16), RGB(255,110,20), RGB(255,210,40), RGB(60,200,80), RGB(40,200,220),
                                   RGB(50,110,255), RGB(150,70,240), RGB(240,80,180), RGB(255,255,255), RGB(0,0,0)};
constexpr int kHealthPaletteCount = (int)(sizeof(kHealthPalette) / sizeof(kHealthPalette[0]));
int healthWarningIndex = 0;   // red
GlassHsv healthWarningHsv = {0, 93, 88};
COLORREF HealthWarningColor()
{
    return healthWarningIndex >= 0 && healthWarningIndex < kHealthPaletteCount ? kHealthPalette[healthWarningIndex]
                                                                                : HsvToRgb(healthWarningHsv);
}

// Hitbox colours by kind (player, item, entity, mob): 0 the rainbow that keeps changing (HitboxLook.h; author 2026-12-23),
// then kHudInks, then your own colour (index = palette size). Saved in HITBOX, sent to the DLL as Shared.hitboxRgb.
int hitboxColorIndex[4] = {};
GlassHsv hitboxHsv[4] = {{0, 73, 100}, {44, 76, 100}, {0, 0, 92}, {135, 59, 86}};
int hitboxSpeed = MyClientHitboxLook::kDefaultSpeed;   // the rainbow's
// The line at eye height and the line where a body looks: 0 = red / blue, then as above.
struct HitboxLine
{
    COLORREF own;
    bool on;
    int index;
    GlassHsv hsv;
};
HitboxLine hitboxLines[2] = {{RGB(255, 0, 0), true, 0, {0, 100, 100}}, {RGB(0, 0, 255), true, 0, {240, 100, 100}}};
std::vector<COLORREF> HitboxPalette(COLORREF first)
{
    std::vector<COLORREF> colors{first};
    colors.insert(colors.end(), kHudInks, kHudInks + kHudInkCount);
    return colors;
}
COLORREF HitboxRainbow()
{
    const uint32_t rgb = MyClientHitboxLook::RainbowRgb(GetTickCount64(), MyClientHitboxLook::PeriodMs(hitboxSpeed));
    return RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
}
COLORREF HitboxChosen(int index, const GlassHsv& hsv, COLORREF first)
{
    COLORREF c = index <= 0 ? first : index <= kHudInkCount ? kHudInks[index - 1] : HsvToRgb(hsv);
    if (c == RGB(255,0,255)) c = RGB(254,0,255);   // the overlay's colour key would hide it
    return c;
}
COLORREF HitboxColor(int kind) { return HitboxChosen(hitboxColorIndex[kind & 3], hitboxHsv[kind & 3], HitboxRainbow()); }
uint32_t HitboxField(COLORREF c)
{
    return MyClientFeatures::HitboxCustom | (uint32_t)GetRValue(c) << 16 | (uint32_t)GetGValue(c) << 8 | GetBValue(c);
}

std::vector<DetailFeature> pinnedFeatures;

bool partyAddingPlayer = false;


// ------------------------- Settings --------------------------

std::wstring clientName =
    L"OriginX Client";

float guiScale = 1.0f;

bool menuAnimation = true;

// Menu colour theme (index into kThemes), saved in the config file.
int themeIndex = 0;

// True only while the G menu itself is being drawn (not the in-game HUD).
bool menuDrawing = false;

bool MenuLightMode();
COLORREF MenuTextColor(COLORREF c);
COLORREF MenuBoxColor(COLORREF c);


// ------------------------- CPS -------------------------------

std::vector<
    std::chrono::steady_clock::time_point
> leftClicks;

std::vector<
    std::chrono::steady_clock::time_point
> rightClicks;


// ------------------------- Paths -----------------------------

std::wstring GetExecutableDirectory()
{
    wchar_t path[MAX_PATH]{};

    GetModuleFileNameW(
        nullptr,
        path,
        MAX_PATH
    );

    return std::filesystem::path(path)
        .parent_path()
        .wstring();
}


std::wstring ConfigPath()
{
    return GetExecutableDirectory()
        + L"\\myclient_config.txt";
}


// ------------------------- Helpers ---------------------------

bool IsInside(
    int mx,
    int my,
    int x,
    int y,
    int w,
    int h)
{
    return mx >= x &&
           mx <= x + w &&
           my >= y &&
           my <= y + h;
}


std::wstring KeyName(int vk)
{
    if (vk == 0)
        return L"Not Set";

    if (vk == VK_SPACE)
        return L"SPACE";

    if (vk == VK_RETURN)
        return L"ENTER";

    if (vk == VK_TAB)
        return L"TAB";

    if (vk == VK_SHIFT)
        return L"SHIFT";

    if (vk == VK_CONTROL)
        return L"CTRL";

    if (vk == VK_MENU)
        return L"ALT";

    if (vk == VK_ESCAPE)
        return L"ESC";

    if (vk == VK_BACK)
        return L"BACKSPACE";

    if (vk == VK_LEFT)
        return L"LEFT";

    if (vk == VK_RIGHT)
        return L"RIGHT";

    if (vk == VK_UP)
        return L"UP";

    if (vk == VK_DOWN)
        return L"DOWN";

    if (vk == VK_DELETE)
        return L"DELETE";

    if (vk == VK_INSERT)
        return L"INSERT";

    if (vk == VK_HOME)
        return L"HOME";

    if (vk == VK_END)
        return L"END";

    if (vk == VK_PRIOR)
        return L"PAGEUP";

    if (vk == VK_NEXT)
        return L"PAGEDOWN";

    if (vk >= VK_F1 &&
        vk <= VK_F24)
    {
        return L"F" +
            std::to_wstring(
                vk - VK_F1 + 1
            );
    }

    UINT scan =
        MapVirtualKeyW(
            static_cast<UINT>(vk),
            MAPVK_VK_TO_VSC
        );

    if (scan)
    {
        LONG lp =
            static_cast<LONG>(
                scan << 16
            );

        wchar_t name[128]{};

        if (GetKeyNameTextW(
                lp,
                name,
                128) > 0)
        {
            return name;
        }
    }

    if (vk >= 32 &&
        vk <= 126)
    {
        return std::wstring(
            1,
            static_cast<wchar_t>(vk)
        );
    }

    return L"VK " +
        std::to_wstring(vk);
}


bool IsReservedShortcut(int vk)
{
    return vk == shortcuts.menuKey ||
           vk == VK_ESCAPE;
}


int* GetShortcutPtr(
    DetailFeature f)
{
    switch (f)
    {
    case DetailFeature::Keystrokes:
        return &shortcuts.keystrokes;

    case DetailFeature::Combo: return &shortcuts.combo;
    case DetailFeature::BlockAnimation: return &shortcuts.blockAnimation;
    case DetailFeature::GameLanguage: return &shortcuts.gameLanguage;
    case DetailFeature::FloatingPanels: return &shortcuts.floatPanels;
    case DetailFeature::MotionBlur: return &shortcuts.motionBlur;
    case DetailFeature::AutoJump: return &shortcuts.autoJump;
    case DetailFeature::AutoSneak: return &shortcuts.autoSneak;
    case DetailFeature::AutoSprint: return &shortcuts.autoSprint;
    case DetailFeature::DeathCoords: return &shortcuts.deathCoords;
    case DetailFeature::PotionEffects: return &shortcuts.potionEffects;
    case DetailFeature::FovChanger: return &shortcuts.fov;
    case DetailFeature::PaperDoll: return &shortcuts.paperDoll;
    case DetailFeature::FogColor: return &shortcuts.fogColor;
    case DetailFeature::Freelook: return &shortcuts.freelook;
    case DetailFeature::CustomInventory: return &shortcuts.customInventory;
    case DetailFeature::CameraTilt: return &shortcuts.cameraTilt;
    case DetailFeature::Schematic: return &shortcuts.schematic;
    case DetailFeature::InventoryHud: return &shortcuts.inventoryHud;
    case DetailFeature::ConnectedGlass: return &shortcuts.connectedGlass;
    case DetailFeature::HomeScreen: return &shortcuts.homeScreen;
    case DetailFeature::JavaChat: return &shortcuts.javaChat;
    case DetailFeature::CPS:
        return &shortcuts.cps;

    case DetailFeature::Armor:
        return &shortcuts.armor;

    case DetailFeature::Arrows:
        return &shortcuts.arrows;

    case DetailFeature::FPS:
        return &shortcuts.fps;

    case DetailFeature::PartyAutoAccept:
        return &shortcuts.party;

    case DetailFeature::BlockOutline:
        return &shortcuts.blockOutline;

    case DetailFeature::Zoom:
        return &shortcuts.zoom;

    case DetailFeature::Resources:
        return &shortcuts.resources;

    case DetailFeature::Fullbright:
        return &shortcuts.fullbright;

    case DetailFeature::Nametag:
        return &shortcuts.nametag;

    case DetailFeature::Ping:
        return &shortcuts.ping;

    case DetailFeature::Textures:
        return &shortcuts.textures;

    case DetailFeature::AutoRq:
        return &shortcuts.autoRq;

    case DetailFeature::FeatureList:
        return &shortcuts.featureList;

    case DetailFeature::ShulkerPreview:
        return &shortcuts.shulker;

    case DetailFeature::HiveUtils:
        return &shortcuts.hive;

    case DetailFeature::TabList:
        return &shortcuts.tabList;

    case DetailFeature::HiveStats:
        return &shortcuts.hiveStats;

    case DetailFeature::ChunkBorder:
        return &shortcuts.chunkBorder;

    case DetailFeature::Hitbox:
        return &shortcuts.hitbox;

    case DetailFeature::Nick:
        return &shortcuts.nick;

    case DetailFeature::Replay:
        return &shortcuts.replay;

    case DetailFeature::Lite:
        return &shortcuts.lite;

    case DetailFeature::FastInventory:
        return &shortcuts.fastInventory;

    case DetailFeature::LeftHand:
        return &shortcuts.leftHand;
    case DetailFeature::Minimap: return &shortcuts.minimap;
    case DetailFeature::HitEffect:
        return &shortcuts.hitEffect;
    case DetailFeature::FrameGen:
        return &shortcuts.frameGen;
    case DetailFeature::MenuOpen:
        return &shortcuts.menuKey;
    case DetailFeature::DayTimer:
        return &shortcuts.dayTimer;
    case DetailFeature::DebugMenu:
        return &shortcuts.debugMenu;
    case DetailFeature::BlockDetails:
        return &shortcuts.blockDetails;
    case DetailFeature::HealthWarning:
        return &shortcuts.healthWarning;
    case DetailFeature::Coordinates:
        return &shortcuts.coordinates;
    case DetailFeature::CommandHotkeys:
        return &shortcuts.commandHotkeys;
    case DetailFeature::Timer:
        return &shortcuts.timer;
    case DetailFeature::CpsLimiter:
        return &shortcuts.cpsLimiter;
    case DetailFeature::ItemCounter:
        return &shortcuts.itemCounter;

    case DetailFeature::PackDisplay:
        return &shortcuts.packDisplay;

    default:
        return nullptr;
    }
}


// The key a Key row sets: a module's own key, or (slot >= 0) one Command Hotkeys line's key.
int* KeyTargetOf(DetailFeature f, int slot)
{
    if (f == DetailFeature::CommandHotkeys && slot >= 0 && slot < kCommandHotkeyCount)
        return &commandHotkeys[slot].key;
    if (f == DetailFeature::CommandHotkeys && slot >= kCommandHotkeyCount && slot < kCommandHotkeyCount + QuickCommands::kCount)
        return &quickCommandKeys[slot - kCommandHotkeyCount];
    if (f == DetailFeature::Timer && slot == 0)
        return &timerStartKey;
    if (f == DetailFeature::Timer && slot == 1)
        return &timerResetKey;
    if (f == DetailFeature::Schematic && slot == 0)
        return &schematicMaterialsKey;
    if (f == DetailFeature::Schematic && slot == 1)
        return &schematicMoreKey;
    if (f == DetailFeature::Minimap && slot == 0)
        return &shortcuts.minimapToggle;
    if (f == DetailFeature::Replay && slot == 0)
        return &replayPauseKey;
    if (f == DetailFeature::Replay && slot == 1)
        return &replayPointKey;
    if (f == DetailFeature::Replay && slot == 2)
        return &replayUndoKey;
    return GetShortcutPtr(f);
}

// What a module's own key is until it is changed (0 = none): right-clicking its button puts this back.
int FirstKeyOf(DetailFeature f)
{
    static ShortcutSettings first;
    const int* key = GetShortcutPtr(f);
    return key ? *reinterpret_cast<const int*>(reinterpret_cast<const char*>(&first) + (reinterpret_cast<const char*>(key) - reinterpret_cast<const char*>(&shortcuts))) : 0;
}


bool IsValidPlayerTag(const std::wstring& value)
{
    std::string tag;
    for (wchar_t c : value) {
        if (static_cast<uint32_t>(c) > 127) return false;
        tag += static_cast<char>(c);
    }
    return MyClientParty::ValidTag(tag);
}


// ------------------------- Persistence ----------------------
// Simple wide text format.
// Party names are stored after PARTY_BEGIN until PARTY_END.

// Bits 0/1 hide our cape/mark; bit 2 shows other marks. Atomic snapshot across UI/service.
std::atomic<uint32_t> capeVisibility{CapeVisibility::Default};
std::mutex capeWakeMutex;
std::condition_variable capeWake;
bool capeSettingsPending = false;
void NotifyCapeSettings() {
    { std::lock_guard lock(capeWakeMutex); capeSettingsPending = true; }
    capeWake.notify_one();
}

// The settings are written in full to a temporary file next to the real one, checked after close,
// and only then moved over it (2026-11-20): a stop mid-write or a full disk keeps the previous file.
// The file is UTF-8, so a Nick in any language no longer stops the stream and loses the lines after it.
// The same for any small file the HUD rewrites whole (presets, replay list): `bytes` as they are.
void NotifySaveFailed(const std::wstring& path);

bool ReplaceFileBytes(const std::wstring& path, const std::string& bytes)
{
    const std::wstring temp = path + L".tmp";
    HANDLE out = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD written = 0;
    bool ok = WriteFile(out, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) &&
              written == bytes.size() && FlushFileBuffers(out);
    if (!CloseHandle(out)) ok = false;
    if (!ok) {
        DeleteFileW(temp.c_str());
        return false;
    }
    if (!MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temp.c_str());
        return false;
    }
    return true;
}

// The config goes to disk on its own thread (test334): what was clicked is drawn first. Everything that reads the file, and
// the end of the program, waits for it (ConfigSaver().Flush()).
DeferredSave& ConfigSaver()
{
    static DeferredSave saver([](const std::wstring& path, const std::string& bytes) { return ReplaceFileBytes(path, bytes); });
    return saver;
}

// Every setting, one line each. A new line also needs its place in Presets.h (kDetailLines or kNotInPresets).
void WriteConfig(std::wostream& file)
{
    file << L"VERSION 4\n";

    file << L"FEATURES "
         << keystrokesEnabled << L' '
         << cpsEnabled << L' '
         << armorHudEnabled << L' '
         << arrowCounterEnabled << L' '
         << fpsEnabled << L' '
         << partyAutoAcceptEnabled << L' '
         << blockOutlineEnabled << L' '
         << zoomEnabled
         << L"\n";

    file << L"SHORTCUTS "
         << shortcuts.keystrokes << L' '
         << shortcuts.cps << L' '
         << shortcuts.armor << L' '
         << shortcuts.arrows << L' '
         << shortcuts.fps << L' '
         << shortcuts.party << L' '
         << shortcuts.blockOutline << L' '
         << shortcuts.zoom
         << L"\n";

    file << L"SHORTCUTS2 "
         << shortcuts.resources << L' '
         << shortcuts.fullbright << L' '
         << shortcuts.nametag << L' '
         << shortcuts.ping << L' '
         << shortcuts.textures << L' '
         << shortcuts.autoRq << L' '
         << shortcuts.featureList << L' '
         << shortcuts.shulker << L' '
         << shortcuts.hive << L' '
         << shortcuts.tabList << L' '
         << shortcuts.hiveStats << L' '
         << shortcuts.chunkBorder << L' '
         << shortcuts.hitbox << L' '
         << shortcuts.nick << L' '
         << shortcuts.replay << L' '
         << 0 << L' '   // was Menu Sounds: the values are read by position
         << shortcuts.lite << L' '
         << shortcuts.fastInventory << L' '
         << shortcuts.leftHand << L' '
         << shortcuts.hitEffect << L' '
         << shortcuts.frameGen << L' '
         << shortcuts.menuKey << L' '
         << shortcuts.dayTimer << L' '
         << shortcuts.debugMenu << L' '
         << shortcuts.blockDetails << L' '
         << shortcuts.healthWarning << L' '
         << shortcuts.coordinates << L' '
         << shortcuts.commandHotkeys << L' '
         << shortcuts.timer << L' '
         << shortcuts.cpsLimiter << L' '
         << shortcuts.itemCounter << L' '
         << shortcuts.packDisplay << L' ' << shortcuts.minimap << L' ' << shortcuts.combo << L' ' << shortcuts.blockAnimation << L' ' << shortcuts.gameLanguage << L' ' << shortcuts.floatPanels << L' ' << shortcuts.motionBlur
         << L' ' << shortcuts.autoJump
         << L' ' << shortcuts.autoSneak
         << L' ' << shortcuts.autoSprint
         << L' ' << shortcuts.deathCoords
         << L' ' << shortcuts.potionEffects
         << L' ' << shortcuts.fov
         << L' ' << shortcuts.paperDoll
         << L' ' << shortcuts.fogColor
         << L' ' << shortcuts.freelook
         << L' ' << shortcuts.customInventory
         << L' ' << shortcuts.cameraTilt
         << L' ' << shortcuts.schematic
         << L' ' << shortcuts.inventoryHud
         << L' ' << shortcuts.connectedGlass << L' ' << shortcuts.minimapToggle << L' ' << shortcuts.javaChat << L' ' << shortcuts.homeScreen
         << L"\n";

    file << L"REPLAY "
         << replayEnabled
         << L"\n";
    file << L"REPLAYKEYS " << replayPauseKey << L' ' << replayPointKey << L' ' << replayUndoKey << L"\n";

    file << L"FASTINV " << fastInventoryEnabled << L"\n";

    file << L"ARMORHUD " << armorShowDurability << L' ' << armorHorizontal << L"\n";
    file << L"COUNTERBG " << resourceBackground << L' ' << arrowBackground << L' '
         << resourceTranslucent << L' ' << arrowTranslucent << L"\n";

    file << L"LEFTHAND " << leftHandEnabled << L"\n";
    file << L"COMBO " << comboEnabled << L' ' << comboHideZero << L' ' << comboHud.x << L' ' << comboHud.y << L' ' << comboHud.scale << L"\n";
    file << L"MINIMAP " << minimapEnabled << L' ' << minimapSize << L' ' << minimapZoom << L' ' << minimapRotate << L' ' << minimapCoordinates << L' ' << minimapMobs << L' ' << minimapBorder << L' ' << minimapBorderIndex << L' ' << minimapHud.x << L' ' << minimapHud.y << L' ' << minimapHud.scale << L' ' << worldMapChunks << L' ' << worldMapBiomes << L' ' << minimapSlime << L' ' << worldMapSlime
         << L' ' << minimapBorderHsv.h << L' ' << minimapBorderHsv.s << L' ' << minimapBorderHsv.v << L"\n";
    file << L"WAYPOINTS " << waypointsOnScreen << L' ' << deathPointEnabled << L' ' << netherCoords << L"\n";
    file << L"HITEFFECT " << hitEffectEnabled << L' ' << hitEffectMagic << L' ' << hitEffectCrit << L"\n";
    file << L"BLOCKANIM " << blockAnimationEnabled << L' ' << blockAnimationAmount << L"\n";
    file << L"GAMELANG " << gameLanguageEnabled << L' '
         << (gameLanguagePrevious.empty() ? std::wstring(L"-") : std::wstring(gameLanguagePrevious.begin(), gameLanguagePrevious.end())) << L"\n";
    file << L"MOTIONBLUR " << motionBlurEnabled << L' ' << motionBlurStrength << L"\n";
    file << L"AUTOMOVE " << autoJumpEnabled << L' ' << autoSneakEnabled << L' ' << autoSprintEnabled << L' ' << autoSprintMode << L' ' << autoSneakToggle << L"\n";
    file << L"DEATHCOORDS " << deathCoordsEnabled << L"\n";
    file << L"INVENTORYHUD " << inventoryHudEnabled << L' ' << inventoryHudPlace.x << L' ' << inventoryHudPlace.y << L' ' << inventoryHudPlace.scale
         << L' ' << inventoryHudLines << L"\n";
    file << L"POTIONEFFECTS " << potionEffectsEnabled << L' ' << potionEffectsHud.x << L' ' << potionEffectsHud.y << L' ' << potionEffectsHud.scale
         << L' ' << potionEffectsTime << L' ' << potionEffectsWarn << L' ' << potionEffectsName << L"\n";
    file << L"FOVCHANGER " << fovEnabled << L' ' << fovValue << L' ' << fovSteady << L"\n";
    file << L"PAPERDOLL " << paperDollEnabled << L' ' << paperDollHud.x << L' ' << paperDollHud.y << L' ' << paperDollHud.scale
         << L' ' << paperDollAlways << L"\n";
    file << L"FOGCOLOR " << fogColorEnabled << L' ' << fogColorIndex << L' ' << fogDensity << L' '
         << fogColorHsv.h << L' ' << fogColorHsv.s << L' ' << fogColorHsv.v << L"\n";
    file << L"MENUOPACITY " << menuOpacity << L"\n";
    file << L"FREELOOK " << freelookEnabled << L' ' << freelookToggle << L"\n";
    file << L"CUSTOMINVENTORY " << customInventoryEnabled << L"\n";
    file << L"CONNECTEDGLASS " << connectedGlassEnabled << L"\n";
    file << L"HOMESCREEN " << homeScreenEnabled << L' ' << homeScreenPause << L"\n";
    file << L"CAMERATILT " << cameraTiltEnabled << L' ' << cameraTiltWalk << L' ' << cameraTiltElytra << L"\n";
    file << L"SCHEMATIC " << schematicEnabled << L' ' << schematicOpacity << L" 0 " << schematicShown << L' ' << schematicHideReady << L' ' << schematicMaterialsKey << L' '
         << schematicBelow << L' ' << schematicArrows << L' ' << schematicMoreKey << L"\n";
    file << L"FLOATPANELS " << floatPanelsEnabled << L' ' << floatPanelsTheme << L' ' << floatPanelsLogo << L"\n";
    file << L"FPSREAL " << fpsReal << L"\n";
    file << L"FRAMEGEN " << frameGenEnabled << L' ' << frameGenMultiplier << L' ' << frameGenMethod << L' ' << frameGenPacing << L"\n";

    file << L"LITE " << liteEnabled << L' ' << liteClouds << L' ' << liteSky << L' ' << liteFog << L' ' << liteWeather
         << L' ' << liteEntityDistance << L' ' << litePlayerLimit << L' ' << liteEntityLimit
         << L' ' << liteRenderEnabled << L' ' << liteRenderDistance << L' ' << liteNoCrit << L' ' << liteNoPotion << L"\n";
    file << L"LITE2 " << liteNoParticles << L' ' << liteNoShadows << L' ' << liteNoNameTags << L' ' << liteCullMobs
         << L' ' << liteCullItems << L' ' << liteCullMisc << L' ' << litePlayerLimit << L' ' << litePlayerDistance
         << L' ' << liteHighPriority << L' ' << liteNoThrottle << L' ' << liteGpuPriority << L"\n";
    file << L"LITE3 " << liteNoSkyFull << L' ' << liteCullBehind << L' ' << liteBlockEntityLimit << L' ' << liteBlockEntityDistance
         << L' ' << liteVerticalLimit << L' ' << liteVerticalRows << L' ' << liteCullWalls << L' ' << liteCullWallPlayers << L"\n";
    file << L"LITE4 " << liteFpsLimit << L' ' << liteFpsLimitCode << L"\n";

    const uint32_t visibility = capeVisibility.load();
    file << L"CAPEVIS "; CapeVisibility::Write(file, visibility); file << L"\n";
    file << L"NICK "
         << nickEnabled << L' '
         << nickText
         << L"\n";

    file << L"HITBOX "
         << hitboxEnabled << L' '
         << hitboxFilter;
    for (int k = 0; k < 4; k++)
        file << L' ' << hitboxColorIndex[k] << L' ' << hitboxHsv[k].h << L' ' << hitboxHsv[k].s << L' ' << hitboxHsv[k].v;
    file << L' ' << hitboxSpeed;
    for (const HitboxLine& line : hitboxLines)
        file << L' ' << line.on << L' ' << line.index << L' ' << line.hsv.h << L' ' << line.hsv.s << L' ' << line.hsv.v;
    file << L"\n";

    file << L"CHUNKBORDER " << chunkBorderEnabled << L" 2 " << chunkBorderSlime << L"\n";   // 2: the distance of before test355, which older versions want

    file << L"BLOCK_OUTLINE "
         << blockOutlineSettings.lineWidth << L' '
         << GetRValue(BlockOutlineColor()) << L' '
         << GetGValue(BlockOutlineColor()) << L' '
         << GetBValue(BlockOutlineColor()) << L' '
         << blockOutlineSettings.showOnlyWhenTargeted << L' '
         << blockOutlineIndex << L' '
         << blockOutlineHsv.h << L' ' << blockOutlineHsv.s << L' ' << blockOutlineHsv.v
         << L"\n";

    file << L"FULLBRIGHT "
         << fullbrightEnabled
         << L"\n";

    file << L"NAMETAG "
         << nametagEnabled
         << L"\n";

    file << L"TEXTURES "
         << texturesEnabled
         << L"\n";

    file << L"AUTORQ "
         << autoRqEnabled << L' '
         << autoRqMode << L" 1"
         << L"\n";

    file << L"ZOOM "
          << shortcuts.zoom << L' '
          << zoomEnabled
          << L"\n";

    file << L"HUD "
         << keystrokesHud.x << L' '
         << keystrokesHud.y << L' '
         << keystrokesHud.scale << L' '

         << cpsHud.x << L' '
         << cpsHud.y << L' '
         << cpsHud.scale << L' '

         << armorHud.x << L' '
         << armorHud.y << L' '
         << armorHud.scale << L' '

         << arrowHud.x << L' '
         << arrowHud.y << L' '
         << arrowHud.scale << L' '

         << fpsHud.x << L' '
         << fpsHud.y << L' '
         << fpsHud.scale

         << L"\n";

    file << L"RESOURCES "
         << resourceCounterEnabled << L' '
         << resourceHud.x << L' '
         << resourceHud.y << L' '
         << resourceHud.scale
         << L"\n";

    file << L"PING "
         << pingEnabled << L' '
         << pingHud.x << L' '
         << pingHud.y << L' '
         << pingHud.scale
         << L"\n";

    file << L"BLOCKDETAILS " << blockDetailsEnabled << L' ' << blockDetailsHud.x << L' ' << blockDetailsHud.y << L' '
         << blockDetailsHud.scale << L' ' << blockDetailsSource << L' ' << blockDetailsTool << L' ' << blockDetailsMobs << L' ' << blockDetailsChests << L"\n";
    file << L"DEBUGMENU " << debugMenuEnabled << L' ' << debugTextSize << L"\n";
    file << L"HEALTHWARNING " << healthWarningEnabled << L' ' << healthWarningAt << L' ' << healthWarningStrength << L' '
         << healthWarningPulse << L' ' << healthWarningIndex << L' '
         << healthWarningHsv.h << L' ' << healthWarningHsv.s << L' ' << healthWarningHsv.v << L"\n";
    file << L"COORDINATES " << coordinatesEnabled << L' ' << coordinatesHud.x << L' ' << coordinatesHud.y << L' '
         << coordinatesHud.scale << L' ' << coordinatesDecimals << L' ' << coordinatesFacing << L"\n";
    // The lines are UTF-8 in hex: the config stream is not Unicode-safe ("-" = empty).
    file << L"COMMANDHOTKEYS " << commandHotkeysEnabled << L"\n";
    for (int i = 0; i < kCommandHotkeyCount; i++)
    {
        const std::wstring hex = HexOfUtf8(WideToUtf8(commandHotkeys[i].text));
        file << L"COMMANDKEY " << i << L' ' << commandHotkeys[i].key << L' ' << (hex.empty() ? L"-" : hex) << L"\n";
    }
    for (int i = 0; i < QuickCommands::kCount; i++)
        if (quickCommandKeys[i]) file << L"QUICKKEY " << QuickCommands::kAll[i].id << L' ' << quickCommandKeys[i] << L"\n";
    file << L"TIMER " << timerEnabled << L' ' << timerHud.x << L' ' << timerHud.y << L' ' << timerHud.scale << L' '
         << timerMode << L' ' << timerMinutes << L' ' << timerSeconds << L' ' << timerFlash << L' ' << timerSound << L' '
         << timerStartKey << L' ' << timerResetKey << L"\n";
    file << L"CPSLABEL " << cpsLabel << L"\n";
    file << L"KEYSTROKES " << keystrokesMouse << L"\n";
    file << L"CPSLIMITER " << cpsLimiterEnabled << L' ' << cpsLimitLeft << L' ' << cpsLimitRight << L"\n";
    file << L"ITEMCOUNTER " << itemCounterEnabled << L' ' << itemCounterStacks << L"\n";
    file << L"PACKDISPLAY " << packDisplayEnabled << L' ' << packDisplayHud.x << L' ' << packDisplayHud.y << L' '
         << packDisplayHud.scale << L' ' << packDisplayIcons << L"\n";
    file << L"JAVACHAT " << javaChatEnabled << L' ' << javaChatHud.x << L' ' << javaChatHud.y << L' ' << javaChatHud.scale << L"\n";
    file << L"DAYTIMER " << dayTimerEnabled << L' ' << dayTimerHud.x << L' ' << dayTimerHud.y << L' '
         << dayTimerHud.scale << L' ' << dayTimerBoth << L"\n";

    file << L"FEATURELIST "
         << featureListEnabled << L' '
         << featureListHud.x << L' '
         << featureListHud.y << L' '
         << featureListHud.scale
         << L"\n";

    file << L"HIVE " << hiveEnabled << L"\n";

    file << L"SHULKER "
         << shulkerEnabled << L' '
         << shulkerHud.x << L' '
         << shulkerHud.y << L' '
         << shulkerHud.scale
         << L"\n";

    file << L"ZOOMLEVEL " << zoomFactorX100.load() << L"\n";

    file << L"TABLIST "
         << tabListEnabled << L' '
         << tabListHud.x << L' '
         << tabListHud.y << L' '
         << tabListHud.scale
         << L"\n";

    file << L"HIVESTATS "
         << hiveStatsEnabled << L' '
         << hiveStatsHud.x << L' '
         << hiveStatsHud.y << L' '
         << hiveStatsHud.scale << L' '
         << hiveStatsGame << L' '
         << hiveStatsAuto
         << L"\n";

    file << L"CLIENT "
         << clientName
         << L"\n";

    file << L"GUI_SCALE "
         << guiScale
         << L"\n";

    file << L"MENU_ANIMATION "
         << menuAnimation
         << L"\n";

    file << L"GLASS_DARK " << glassDark << L"\n";
    file << L"SHOW_IN_RECORDINGS " << showInRecordings << L"\n";
    file << L"HUD_STYLE " << hudStyle << L"\n";
    file << L"GLASS_LOOK " << glassAccentIndex << L' ' << glassLightIndex << L' ' << glassDarkIndex << L' '
         << glassShadow << L' ' << glassOpacity;
    for (const GlassHsv& c : glassCustom)
        file << L' ' << c.h << L' ' << c.s << L' ' << c.v;
    file << L"\n";
    file << L"MENU_TEXT " << glassTextIndex << L' ' << glassTextHsv.h << L' ' << glassTextHsv.s << L' ' << glassTextHsv.v << L"\n";
    for (int id = 1; id < kHudLookCount; id++)
    {
        const HudLook& look = hudLooks[id];
        file << L"HUD_COLORS " << id << L' ' << look.border;
        for (int i : look.index) file << L' ' << i;
        for (const GlassHsv& c : look.custom) file << L' ' << c.h << L' ' << c.s << L' ' << c.v;
        file << L' ' << look.box << L' ' << look.see << L"\n";
    }

    file << L"PINNED";
    for (DetailFeature f : pinnedFeatures)
        file << L' ' << (int)f;
    file << L"\n";


    file << L"PARTY_BEGIN\n";

    for (const auto& p :
         partyPlayers)
    {
        file << p << L"\n";
    }

    file << L"PARTY_END\n";
}

void SaveConfig()
{
    std::wostringstream file;
    WriteConfig(file);
    if (!file.good()) { NotifySaveFailed(ConfigPath()); return; }
    ConfigSaver().Post(ConfigPath(), ConfigText::EncodeUtf8(file.str()));
}


// Takes over the settings on these lines (a whole config, or a preset's part of one); what they lack stays as it is.
void ReadConfig(std::wistream& file)
{
    std::wstring key;

    bool readingParty = false;

    std::wstring line;

    while (std::getline(
        file,
        line))
    {
        if (line == L"PARTY_BEGIN")
        {
            readingParty = true;
            continue;
        }

        if (line == L"PARTY_END")
        {
            readingParty = false;
            continue;
        }

        if (readingParty)
        {
            if (IsValidPlayerTag(line))
            {
                partyPlayers.push_back(
                    line
                );
            }

            continue;
        }

        std::wistringstream ss(line);

        ss >> key;

        if (key == L"FEATURES")
        {
            ss >> keystrokesEnabled
               >> cpsEnabled
               >> armorHudEnabled
               >> arrowCounterEnabled
               >> fpsEnabled
               >> partyAutoAcceptEnabled;

            // Compatible with old config files.
            if (!(ss >> blockOutlineEnabled))
            {
                blockOutlineEnabled = false;
            }

            if (!(ss >> zoomEnabled))
            {
                zoomEnabled = false;
            }
        }
        else if (key == L"SHORTCUTS")
        {
            ss >> shortcuts.keystrokes
               >> shortcuts.cps
               >> shortcuts.armor
               >> shortcuts.arrows
               >> shortcuts.fps
               >> shortcuts.party;

            // Compatible with old config files.
            if (!(ss >> shortcuts.blockOutline))
            {
                shortcuts.blockOutline = 0;
            }

            if (!(ss >> shortcuts.zoom))
            {
                shortcuts.zoom = 'C';
            }
        }
        else if (key == L"SHORTCUTS2")
        {
            // Optional line: configs written by older versions simply lack it.
            ShortcutSettings read = shortcuts;
            if (ss >> read.resources >> read.fullbright >> read.nametag >> read.ping >>
                      read.textures >> read.autoRq >> read.featureList)
            {
                ss >> read.shulker;   // optional: absent in configs from before Shulker Preview
                ss >> read.hive;      // optional: absent in configs from before Hive Utils
                int tabKey = shortcuts.tabList;
                if (ss >> tabKey)     // optional: absent in configs from before Tab List
                    shortcuts.tabList = tabKey;
                int statsKey = shortcuts.hiveStats;
                if (ss >> statsKey)   // optional: absent in configs from before Hive Statistic
                    shortcuts.hiveStats = statsKey;
                int chunkKey = shortcuts.chunkBorder;
                if (ss >> chunkKey)   // optional: absent in configs from before Chunk Border
                    shortcuts.chunkBorder = chunkKey;
                int hitboxKey = shortcuts.hitbox;
                if (ss >> hitboxKey)  // optional: absent in configs from before Hitbox
                    shortcuts.hitbox = hitboxKey;
                int nickKey = shortcuts.nick;
                if (ss >> nickKey)    // optional: absent in configs from before Nick
                    shortcuts.nick = nickKey;
                int replayKey = shortcuts.replay;
                if (ss >> replayKey)  // optional: absent in configs from before Replay Mod
                    shortcuts.replay = replayKey;
                int soundKey = 0;
                ss >> soundKey;       // the place of Menu Sounds, removed 2026-12-25
                int liteKey = shortcuts.lite;
                if (ss >> liteKey)    // optional: absent in configs from before Lite
                    shortcuts.lite = liteKey;
                int fastKey = shortcuts.fastInventory;
                if (ss >> fastKey)    // optional: absent in configs from before Fast Inventory
                    shortcuts.fastInventory = fastKey;
                int handKey = shortcuts.leftHand;
                if (ss >> handKey)    // optional: absent in configs from before Left Hand
                    shortcuts.leftHand = handKey;
                int hitKey = shortcuts.hitEffect;
                if (ss >> hitKey)     // optional: absent in configs from before Hit Effect
                    shortcuts.hitEffect = hitKey;
                int frameGenKey = shortcuts.frameGen;
                if (ss >> frameGenKey)   // optional: absent in configs from before Frame Generation
                    shortcuts.frameGen = frameGenKey;
                int menuKey = shortcuts.menuKey;
                if (ss >> menuKey && menuKey > 0 && menuKey < 256 && menuKey != VK_ESCAPE)   // optional: before Menu Open
                    shortcuts.menuKey = menuKey;
                int dayTimerKey = shortcuts.dayTimer;
                if (ss >> dayTimerKey)   // optional: absent in configs from before Day Timer
                    shortcuts.dayTimer = dayTimerKey;
                int debugKey = shortcuts.debugMenu;
                if (ss >> debugKey && debugKey >= 0 && debugKey < 256 && debugKey != VK_ESCAPE)   // optional: before Debug Menu
                    shortcuts.debugMenu = debugKey;
                int blockDetailsKey = shortcuts.blockDetails;
                if (ss >> blockDetailsKey)   // optional: absent in configs from before Block Details
                    shortcuts.blockDetails = blockDetailsKey;
                int healthWarningKey = shortcuts.healthWarning;
                if (ss >> healthWarningKey)   // optional: absent in configs from before Health Warning
                    shortcuts.healthWarning = healthWarningKey;
                int coordinatesKey = shortcuts.coordinates, commandHotkeysKey = shortcuts.commandHotkeys;
                if (ss >> coordinatesKey)     // optional: absent in configs from before Coordinates
                    shortcuts.coordinates = coordinatesKey;
                if (ss >> commandHotkeysKey)  // optional: absent in configs from before Command Hotkeys
                    shortcuts.commandHotkeys = commandHotkeysKey;
                int timerKey = shortcuts.timer, cpsLimiterKey = shortcuts.cpsLimiter;
                if (ss >> timerKey)           // optional: absent in configs from before Timer
                    shortcuts.timer = timerKey;
                if (ss >> cpsLimiterKey)      // optional: absent in configs from before CPS Limiter
                    shortcuts.cpsLimiter = cpsLimiterKey;
                int itemCounterKey = shortcuts.itemCounter;
                if (ss >> itemCounterKey)     // optional: absent in configs from before Item Counter
                    shortcuts.itemCounter = itemCounterKey;
                int packDisplayKey = shortcuts.packDisplay;
                if (ss >> packDisplayKey)     // optional: absent in configs from before Pack Display
                    shortcuts.packDisplay = packDisplayKey;
                int mapKey=shortcuts.minimap; if(ss >> mapKey && mapKey>=0 && mapKey<256 && mapKey!=VK_ESCAPE)shortcuts.minimap=mapKey;
                int comboKey = shortcuts.combo;
                if (ss >> comboKey) shortcuts.combo = comboKey;
                int blockAnimationKey = shortcuts.blockAnimation;
                if (ss >> blockAnimationKey)  // optional: absent in configs from before Block Animation
                    shortcuts.blockAnimation = blockAnimationKey;
                int gameLanguageKey = shortcuts.gameLanguage;
                if (ss >> gameLanguageKey)    // optional: absent in configs from before Game Language
                    shortcuts.gameLanguage = gameLanguageKey;
                int floatPanelsKey = shortcuts.floatPanels;
                if (ss >> floatPanelsKey)     // optional: absent in configs from before Floating Panels
                    shortcuts.floatPanels = floatPanelsKey;
                int motionBlurKey = shortcuts.motionBlur;
                if (ss >> motionBlurKey)      // optional: absent in configs from before Motion Blur
                    shortcuts.motionBlur = motionBlurKey;
                // optional: absent in configs from before test335
                for (int* tool : {&shortcuts.autoJump, &shortcuts.autoSneak, &shortcuts.autoSprint, &shortcuts.deathCoords, &shortcuts.potionEffects, &shortcuts.fov, &shortcuts.paperDoll, &shortcuts.fogColor, &shortcuts.freelook, &shortcuts.customInventory, &shortcuts.cameraTilt, &shortcuts.schematic, &shortcuts.inventoryHud, &shortcuts.connectedGlass, &shortcuts.minimapToggle, &shortcuts.javaChat, &shortcuts.homeScreen})
                    if (int vk = 0; ss >> vk) *tool = vk;
                shortcuts.shulker = read.shulker;
                shortcuts.hive = read.hive;
                shortcuts.resources = read.resources;
                shortcuts.fullbright = read.fullbright;
                shortcuts.nametag = read.nametag;
                shortcuts.ping = read.ping;
                shortcuts.textures = read.textures;
                shortcuts.autoRq = read.autoRq;
                shortcuts.featureList = read.featureList;
            }
        }
        else if (key == L"FULLBRIGHT")
        {
            // Optional line: configs written by older versions simply lack it.
            bool enabled = false;
            if (ss >> enabled)
            {
                fullbrightEnabled = enabled;
            }
        }
        else if (key == L"AUTORQ")
        {
            bool enabled = false;
            int mode = 0;
            if (ss >> enabled >> mode)
            {
                autoRqEnabled = enabled;
                autoRqMode = std::clamp(mode, -1, (int)MyClientAutoRq::kModeCount - 1);
                int withAuto = 0;   // written since there is Auto; before that an untouched line read "0 0"
                if (!(ss >> withAuto) && !enabled && mode == 0) autoRqMode = -1;
            }
        }
        else if (key == L"TEXTURES")
        {
            bool enabled = false;
            if (ss >> enabled)
            {
                texturesEnabled = enabled;
                // (a second value was written for a few days by the in-world apply switch; it is gone: always applied in the world)
            }
        }
        else if (key == L"NAMETAG")
        {
            bool enabled = false;
            if (ss >> enabled)
            {
                nametagEnabled = enabled;
            }
        }
        else if (key == L"ZOOM")
        {
            int zoomKey = 'C';
            bool enabled = false;

            ss >> zoomKey >> enabled;

            if (zoomKey == 'G' || zoomKey == VK_ESCAPE)
            {
                zoomKey = 'C';
            }

            shortcuts.zoom = zoomKey;
            zoomEnabled = enabled;
        }
        else if (key == L"BLOCK_OUTLINE")
        {
            int lineWidth = 2;

            int r = 80;
            int g = 180;
            int b = 255;

            bool targetedOnly = true;

            ss >> lineWidth
               >> r
               >> g
               >> b
               >> targetedOnly;

            blockOutlineSettings.lineWidth =
                std::clamp(
                    lineWidth,
                    1,
                    8
                );

            r = std::clamp(
                r,
                0,
                255
            );

            g = std::clamp(
                g,
                0,
                255
            );

            b = std::clamp(
                b,
                0,
                255
            );

            blockOutlineSettings.color =
                RGB(
                    r,
                    g,
                    b
                );

            blockOutlineSettings.showOnlyWhenTargeted =
                targetedOnly;

            // The palette entry, or the rainbow button's own colour (configs from before it: found by the colour).
            int index = -1;
            GlassHsv hsv{};
            if (ss >> index >> hsv.h >> hsv.s >> hsv.v)
            {
                blockOutlineIndex = std::clamp(index, 0, kOutlineCount);
                blockOutlineHsv = {std::clamp(hsv.h, 0, 359), std::clamp(hsv.s, 0, 100), std::clamp(hsv.v, 0, 100)};
            }
            else
            {
                blockOutlineIndex = kOutlineCount;
                blockOutlineHsv = RgbToHsv(blockOutlineSettings.color);
                for (int i = 0; i < kOutlineCount; i++)
                    if (kOutlinePalette[i] == blockOutlineSettings.color)
                        blockOutlineIndex = i;
            }
            blockOutlineSettings.color = BlockOutlineColor();
        }
        else if (key == L"HUD")
        {
            ss >> keystrokesHud.x
               >> keystrokesHud.y
               >> keystrokesHud.scale

               >> cpsHud.x
               >> cpsHud.y
               >> cpsHud.scale

               >> armorHud.x
               >> armorHud.y
               >> armorHud.scale

               >> arrowHud.x
               >> arrowHud.y
               >> arrowHud.scale

               >> fpsHud.x
               >> fpsHud.y
               >> fpsHud.scale;
            // The first places until test378: the space bar has grown (test376), and the mouse buttons are where the CPS Counter was.
            if (keystrokesHud.x == 25 && (keystrokesHud.y == 125 || keystrokesHud.y == 115) && cpsHud.x == 25 && cpsHud.y == 235)
            {
                keystrokesHud.y = kHudPlaces.keystrokes.y;
                cpsHud.y = kHudPlaces.cps.y;
            }
        }
        else if (key == L"RESOURCES")
        {
            // Optional line: configs written by older versions simply lack it.
            bool enabled = resourceCounterEnabled;
            HudElement element = resourceHud;
            if (ss >> enabled >> element.x >> element.y >> element.scale)
            {
                resourceCounterEnabled = enabled;
                resourceHud = element;
            }
        }
        else if (key == L"PING")
        {
            // Optional line: configs written by older versions simply lack it.
            bool enabled = pingEnabled;
            HudElement element = pingHud;
            if (ss >> enabled >> element.x >> element.y >> element.scale)
            {
                pingEnabled = enabled;
                pingHud = element;
            }
        }
        else if (key == L"HEALTHWARNING")
        {
            bool enabled = healthWarningEnabled, pulse = healthWarningPulse;
            int at = healthWarningAt, strength = healthWarningStrength;
            if (ss >> enabled) healthWarningEnabled = enabled;
            if (ss >> at) healthWarningAt = std::clamp(at, 1, 20);
            if (ss >> strength) healthWarningStrength = std::clamp(strength, 20, 100);
            if (ss >> pulse) healthWarningPulse = pulse;
            int index = 0;
            GlassHsv hsv{};
            if (ss >> index >> hsv.h >> hsv.s >> hsv.v)   // optional: absent before the colour setting
            {
                healthWarningIndex = std::clamp(index, 0, kHealthPaletteCount);
                healthWarningHsv = {std::clamp(hsv.h, 0, 359), std::clamp(hsv.s, 0, 100), std::clamp(hsv.v, 0, 100)};
            }
        }
        else if (key == L"BLOCKDETAILS")
        {
            bool enabled = blockDetailsEnabled, source = blockDetailsSource, tool = blockDetailsTool;
            HudElement element = blockDetailsHud;
            if (ss >> enabled >> element.x >> element.y >> element.scale)
            {
                blockDetailsEnabled = enabled;
                blockDetailsHud = element;
                if (ss >> source >> tool) { blockDetailsSource = source; blockDetailsTool = tool; }
                if (bool mobs, chests; ss >> mobs >> chests) { blockDetailsMobs = mobs; blockDetailsChests = chests; }
            }
        }
        else if (key == L"DEBUGMENU")
        {
            bool on = true;
            if (ss >> on) debugMenuEnabled = on;
            int size = 100;
            if (ss >> size) debugTextSize = std::clamp(size, 50, 200);   // optional: absent before Text size
        }
        else if (key == L"COORDINATES")
        {
            bool enabled = coordinatesEnabled, decimals = coordinatesDecimals, facing = coordinatesFacing;
            HudElement element = coordinatesHud;
            if (ss >> enabled >> element.x >> element.y >> element.scale)
            {
                coordinatesEnabled = enabled;
                coordinatesHud = element;
                if (ss >> decimals) coordinatesDecimals = decimals;
                if (ss >> facing) coordinatesFacing = facing;
            }
        }
        else if (key == L"TIMER")
        {
            bool enabled = timerEnabled, flash = timerFlash, sound = timerSound;
            HudElement element = timerHud;
            int mode = timerMode, minutes = timerMinutes, seconds = timerSeconds, startKey = timerStartKey, resetKey = timerResetKey;
            if (ss >> enabled >> element.x >> element.y >> element.scale)
            {
                timerEnabled = enabled;
                timerHud = element;
                if (ss >> mode >> minutes >> seconds >> flash >> sound)
                {
                    timerMode = std::clamp(mode, 0, 1);
                    timerMinutes = std::clamp(minutes, 0, 60);
                    timerSeconds = std::clamp(seconds, 0, 59);
                    timerFlash = flash;
                    timerSound = sound;
                }
                const auto validKey = [](int vk) { return vk > 0 && vk < 256 && vk != VK_ESCAPE ? vk : 0; };
                if (ss >> startKey >> resetKey)
                {
                    timerStartKey = validKey(startKey);
                    timerResetKey = validKey(resetKey);
                }
            }
        }
        else if (key == L"JAVACHAT")
        {
            bool enabled = false;
            HudElement element = javaChatHud;
            if (ss >> enabled >> element.x >> element.y >> element.scale) {
                javaChatEnabled = enabled;
                element.scale = std::clamp(element.scale, 0.5f, 3.0f);
                javaChatHud = element;
            }
        }
        else if (key == L"PACKDISPLAY")
        {
            bool enabled = packDisplayEnabled, icons = packDisplayIcons;
            HudElement element = packDisplayHud;
            if (ss >> enabled >> element.x >> element.y >> element.scale)
            {
                packDisplayEnabled = enabled;
                packDisplayHud = element;
                if (ss >> icons) packDisplayIcons = icons;
            }
        }
        else if (key == L"ITEMCOUNTER")
        {
            bool enabled = itemCounterEnabled, stacks = itemCounterStacks;
            if (ss >> enabled)
            {
                itemCounterEnabled = enabled;
                if (ss >> stacks) itemCounterStacks = stacks;
            }
        }
        else if (key == L"CPSLABEL")
        {
            bool v = true;
            if (ss >> v) cpsLabel = v;
        }
        else if (key == L"KEYSTROKES")
        {
            bool v = true;
            if (ss >> v) keystrokesMouse = v;
        }
        else if (key == L"CPSLIMITER")
        {
            bool enabled = cpsLimiterEnabled;
            int left = cpsLimitLeft, right = cpsLimitRight;
            if (ss >> enabled)
            {
                cpsLimiterEnabled = enabled;
                if (ss >> left >> right)
                {
                    cpsLimitLeft = std::clamp(left, 0, 30);
                    cpsLimitRight = std::clamp(right, 0, 30);
                }
            }
        }
        else if (key == L"COMMANDHOTKEYS")
        {
            bool enabled = commandHotkeysEnabled;
            if (ss >> enabled) commandHotkeysEnabled = enabled;
        }
        else if (key == L"COMMANDKEY")
        {
            int slot = -1, vk = 0;
            std::wstring hex;
            if (ss >> slot >> vk >> hex && slot >= 0 && slot < kCommandHotkeyCount)
            {
                commandHotkeys[slot].key = vk > 0 && vk < 256 && vk != VK_ESCAPE ? vk : 0;
                commandHotkeys[slot].text = hex == L"-" ? std::wstring() : Utf8ToWide(Utf8OfHex(hex)).substr(0, 200);
            }
        }
        else if (key == L"QUICKKEY")
        {
            std::wstring id;
            int vk = 0;
            if (ss >> id >> vk)
                if (const int i = QuickCommands::IndexOf(WideToUtf8(id)); i >= 0)
                    quickCommandKeys[i] = vk > 0 && vk < 256 && vk != VK_ESCAPE ? vk : 0;
        }
        else if (key == L"DAYTIMER")
        {
            bool enabled = dayTimerEnabled, both = dayTimerBoth;
            HudElement element = dayTimerHud;
            if (ss >> enabled >> element.x >> element.y >> element.scale)
            {
                dayTimerEnabled = enabled;
                dayTimerHud = element;
                if (ss >> both) dayTimerBoth = both;
            }
        }
        else if (key == L"FEATURELIST")
        {
            bool enabled = featureListEnabled;
            HudElement element = featureListHud;
            if (ss >> enabled >> element.x >> element.y >> element.scale)
            {
                featureListEnabled = enabled;
                featureListHud = element;
            }
        }
        else if (key == L"HIVE")
        {
            bool enabled = hiveEnabled;
            if (ss >> enabled) hiveEnabled = enabled;
        }
        else if (key == L"SHULKER")
        {
            bool enabled = shulkerEnabled;
            HudElement element = shulkerHud;
            if (ss >> enabled >> element.x >> element.y >> element.scale)
            {
                shulkerEnabled = enabled;
                shulkerHud = element;
            }
        }
        else if (key == L"ZOOMLEVEL")
        {
            int level = 300;
            if (ss >> level && level >= 120 && level <= 2000)
                zoomFactorX100 = level;
        }
        else if (key == L"LEFTHAND")
        {
            bool on = false;
            if (ss >> on) leftHandEnabled = on;
        }
        else if (key == L"COMBO") {
            bool enabled = comboEnabled, hideZero = comboHideZero;
            int x = comboHud.x, y = comboHud.y; float scale = comboHud.scale;
            if (ss >> enabled) comboEnabled = enabled;
            if (ss >> hideZero) comboHideZero = hideZero;
            if (ss >> x >> y >> scale && std::isfinite(scale))
                comboHud = {x, y, std::clamp(scale, 0.5f, 3.0f)};
        }
        else if (key == L"MINIMAP") {
            ss >> minimapEnabled;
            int n; if(ss>>n)minimapSize=std::clamp(n,0,2);if(ss>>n)minimapZoom=std::clamp(n,0,3);
            ss>>minimapRotate>>minimapCoordinates>>minimapMobs>>minimapBorder;
            if(ss>>n)minimapBorderIndex=std::clamp(n,0,kMinimapBorderCount);
            ss>>minimapHud.x>>minimapHud.y;float scale;if(ss>>scale && std::isfinite(scale))minimapHud.scale=std::clamp(scale,0.5f,3.f);
            bool chunks;if(ss>>chunks)worldMapChunks=chunks;bool biomes;if(ss>>biomes)worldMapBiomes=biomes;   // optional: absent before the world map's Chunks switch
            bool slime;if(ss>>slime)minimapSlime=slime;if(ss>>slime)worldMapSlime=slime;   // optional: absent before test355
            GlassHsv own;if(ss>>own.h>>own.s>>own.v)minimapBorderHsv={std::clamp(own.h,0,359),std::clamp(own.s,0,100),std::clamp(own.v,0,100)};   // optional: absent before test368
        }
        else if (key == L"CAVEMODE") { /* cave mode was removed (2026-12-02); old files still have the line */ }
        else if (key == L"WAYPOINTS") {
            bool a, b, c;
            if (ss >> a >> b >> c) { waypointsOnScreen = a; deathPointEnabled = b; netherCoords = c; }
        }
        else if (key == L"HITEFFECT")
        {
            bool on = false, magic = true;
            if (ss >> on >> magic) { hitEffectEnabled = on; hitEffectMagic = magic; }
            bool crit = true;
            if (ss >> crit) hitEffectCrit = crit;   // optional: absent before the split switches
        }
        else if (key == L"AUTOMOVE")
        {
            bool jump = false, sneak = false, sprint = false;
            int mode = 0;
            if (ss >> jump >> sneak >> sprint) { autoJumpEnabled = jump; autoSneakEnabled = sneak; autoSprintEnabled = sprint; }
            if (ss >> mode) autoSprintMode = mode == 1 ? 1 : 0;
            if (bool toggle = false; ss >> toggle) autoSneakToggle = toggle;   // optional: absent before test336
        }
        else if (key == L"DEATHCOORDS")
        {
            bool on = false;
            if (ss >> on) deathCoordsEnabled = on;
        }
        else if (key == L"INVENTORYHUD")
        {
            bool on = false, lines = true;
            HudElement e{};
            if (!(ss >> on >> e.x >> e.y >> e.scale) || !std::isfinite(e.scale)) continue;
            e.scale = std::clamp(e.scale, 0.5f, 2.5f);
            inventoryHudEnabled = on;
            inventoryHudPlace = e;
            if (ss >> lines) inventoryHudLines = lines;
        }
        else if (key == L"POTIONEFFECTS" || key == L"PAPERDOLL")
        {
            bool on = false, a = true, b = true;
            HudElement e{};
            if (!(ss >> on >> e.x >> e.y >> e.scale) || !std::isfinite(e.scale)) continue;
            e.scale = std::clamp(e.scale, 0.5f, 3.0f);
            const bool hasA = static_cast<bool>(ss >> a), hasB = static_cast<bool>(ss >> b);
            if (key == L"PAPERDOLL") { paperDollEnabled = on; paperDollHud = e; if (hasA) paperDollAlways = a; }
            else { potionEffectsEnabled = on; potionEffectsHud = e; if (hasA) potionEffectsTime = a; if (hasB) potionEffectsWarn = b; if (ss >> a) potionEffectsName = a; }
        }
        else if (key == L"FOVCHANGER")
        {
            bool on = false, steady = false;
            int fov = 90;
            if (ss >> on) fovEnabled = on;
            if (ss >> fov) fovValue = std::clamp(fov, (int)MyClientTools::FovMin, (int)MyClientTools::FovMax);
            if (ss >> steady) fovSteady = steady;
        }
        else if (key == L"FOGCOLOR")
        {
            bool on = false;
            int index = 0, density = 100;
            GlassHsv own{};
            if (ss >> on) fogColorEnabled = on;
            if (ss >> index >> density) { fogColorIndex = std::clamp(index, 0, kHudInkCount); fogDensity = std::clamp(density, 100, 500); }
            if (ss >> own.h >> own.s >> own.v) fogColorHsv = {std::clamp(own.h, 0, 359), std::clamp(own.s, 0, 100), std::clamp(own.v, 0, 100)};
        }
        else if (key == L"MENUOPACITY")
        {
            if (int v = 0; ss >> v) menuOpacity = std::clamp(v, kMenuOpacityMin, 100);
        }
        else if (key == L"CUSTOMINVENTORY")
        {
            if (bool on = false; ss >> on) customInventoryEnabled = on;
        }
        else if (key == L"HOMESCREEN")
        {
            if (bool on = true; ss >> on) homeScreenEnabled = on;
            if (bool on = true; ss >> on) homeScreenPause = on;
        }
        else if (key == L"CONNECTEDGLASS")
        {
            if (bool on = false; ss >> on) connectedGlassEnabled = on;
        }
        else if (key == L"CAMERATILT")
        {
            bool on = false;
            int walk = 0, elytra = 0;
            if (ss >> on) cameraTiltEnabled = on;
            if (ss >> walk) cameraTiltWalk = std::clamp(walk, 0, 100);
            if (ss >> elytra) cameraTiltElytra = std::clamp(elytra, 0, 100);
        }
        else if (key == L"SCHEMATIC")
        {
            bool on = false, layer = false, shown = false, hide = false;
            int opacity = 0;
            if (ss >> on) schematicEnabled = on;
            if (ss >> opacity) schematicOpacity = std::clamp(opacity, 10, 100);
            if (ss >> layer) schematicFeet = layer;
            if (ss >> shown) schematicShown = shown;
            if (ss >> hide) schematicHideReady = hide;
            if (int vk = 0; ss >> vk && vk >= 0 && vk < 256 && vk != VK_ESCAPE) schematicMaterialsKey = vk;
            if (bool below = false; ss >> below) schematicBelow = below;
            if (bool arrows = true; ss >> arrows) schematicArrows = arrows;
            if (int vk = 0; ss >> vk && vk >= 0 && vk < 256 && vk != VK_ESCAPE) schematicMoreKey = vk;
        }
        else if (key == L"FREELOOK")
        {
            bool on = false, toggle = false;
            if (ss >> on) freelookEnabled = on;
            if (ss >> toggle) freelookToggle = toggle;
        }
        else if (key == L"MOTIONBLUR")
        {
            bool on = false;
            int strength = 1;
            if (ss >> on) motionBlurEnabled = on;
            if (ss >> strength) motionBlurStrength = std::clamp(strength, 0, 2);   // optional
        }
        else if (key == L"BLOCKANIM")
        {
            bool on = false;
            int amount = 1;
            if (ss >> on) blockAnimationEnabled = on;
            if (ss >> amount) blockAnimationAmount = std::clamp(amount, 0, 2);
        }
        else if (key == L"GAMELANG")
        {
            bool on = false;
            std::wstring previous;
            if (ss >> on) gameLanguageEnabled = on;
            if (ss >> previous)
            {
                std::string code;
                for (wchar_t ch : previous) code.push_back(ch < 128 ? (char)ch : '?');
                gameLanguagePrevious = MyClientGameLanguage::ValidCode(code) ? code : std::string();
            }
        }
        else if (key == L"FLOATPANELS")
        {
            bool on = false, logo = true;
            int theme = (int)FloatTheme::Id::Sakura;
            if (ss >> on) floatPanelsEnabled = on;
            if (ss >> theme) floatPanelsTheme = (int)FloatTheme::Clamp(theme);   // optional values
            if (ss >> logo) floatPanelsLogo = logo;
        }
        else if (key == L"FPSREAL")
        {
            bool on = false;
            if (ss >> on) fpsReal = on;
        }
        else if (key == L"FRAMEGEN")
        {
            bool on = false, pacing = true;
            int multiplier = 0, method = 0;
            if (ss >> on >> multiplier >> method >> pacing)
            {
                // Older files kept 0 (x2) / 1 (x3) here.
                frameGenMultiplier = multiplier <= 1 ? 2 + std::max(multiplier, 0)
                                                     : std::min(multiplier, (int)MyClientFeatures::FrameGenMaxMultiplier);
                frameGenEnabled = on; frameGenPacing = pacing;
                frameGenMethod = method >= 0 && method <= 2 ? method : 0;
            }
        }
        else if (key == L"COUNTERBG")
        {
            bool resources = false, arrows = false;
            if (ss >> resources >> arrows)
            {
                resourceBackground = resources;
                arrowBackground = arrows;
                bool resourcesSee = false, arrowsSee = false;
                if (ss >> resourcesSee >> arrowsSee)   // absent in older configs
                {
                    resourceTranslucent = resourcesSee;
                    arrowTranslucent = arrowsSee;
                }
            }
        }
        else if (key == L"ARMORHUD")
        {
            bool durability = true, horizontal = true;
            if (ss >> durability >> horizontal)
            {
                armorShowDurability = durability;
                armorHorizontal = horizontal;
            }
        }
        else if (key == L"FASTINV")
        {
            bool on = false;
            if (ss >> on) fastInventoryEnabled = on;
        }
        else if (key == L"LITE")
        {
            bool on = false, c = true, k = true, f = true, w = true;
            if (ss >> on >> c >> k >> f >> w)
            {
                liteEnabled = on; liteClouds = c; liteSky = k; liteFog = f; liteWeather = w;
                int distance = 64; bool players = false, limit = false;   // optional: absent in older configs
                if (ss >> distance >> players)
                {
                    liteEntityLimit = distance > 0;   // the first test build stored "0" for off
                    if (ss >> limit) liteEntityLimit = limit;
                    bool render = false; int chunks = 12;   // optional: absent in configs from before Render Distance
                    if (ss >> render >> chunks)
                    {
                        liteRenderEnabled = render;
                        liteRenderDistance = std::clamp(chunks / 2 * 2, 4, 48);
                        bool noCrit = false, noPotion = false;   // optional: absent in older configs
                        if (ss >> noCrit >> noPotion) { liteNoCrit = noCrit; liteNoPotion = noPotion; }
                    }
                    liteEntityDistance = std::clamp(distance / 8 * 8, 8, 128);
                    // Older configs: "Hide far players too" used the entity distance (LITE2 overrides this).
                    litePlayerLimit = players && liteEntityLimit;
                    litePlayerDistance = liteEntityDistance;
                }
            }
        }
        else if (key == L"LITE2")
        {
            bool particles = false, shadows = false, tags = false, mobs = true, items = true, misc = true, players = false;
            int playerDistance = 64;
            bool priority = false, throttle = false, gpu = false;
            if (ss >> particles >> shadows >> tags >> mobs >> items >> misc >> players >> playerDistance >> priority >> throttle >> gpu)
            {
                liteNoParticles = particles; liteNoShadows = shadows; liteNoNameTags = tags;
                liteCullMobs = mobs; liteCullItems = items; liteCullMisc = misc;
                litePlayerLimit = players; litePlayerDistance = std::clamp(playerDistance / 8 * 8, 8, 128);
                liteHighPriority = priority; liteNoThrottle = throttle; liteGpuPriority = gpu;
            }
        }
        else if (key == L"LITE3")
        {
            bool sky = false, behind = false, blocks = false, vertical = false;
            int blockDistance = 32, rows = 4;
            if (ss >> sky >> behind >> blocks >> blockDistance >> vertical >> rows)
            {
                liteNoSkyFull = sky; liteCullBehind = behind; liteBlockEntityLimit = blocks; liteVerticalLimit = vertical;
                liteBlockEntityDistance = std::clamp(blockDistance / 8 * 8, 8, 128);
                liteVerticalRows = std::clamp(rows, 1, (int)MyClientFeatures::VerticalRowsMax);
                bool walls = false, wallPlayers = false;   // added 2026-12-20: older files leave them off
                if (ss >> walls >> wallPlayers) { liteCullWalls = walls; liteCullWallPlayers = wallPlayers; }
            }
        }
        else if (key == L"LITE4")
        {
            bool limit = true; int code = 6;
            if (ss >> limit >> code) { liteFpsLimit = limit; liteFpsLimitCode = std::clamp(code, 1, 6); }
        }
        else if (key == L"REPLAY")
        {
            // Recording never starts by itself after a restart: the switch always begins OFF.
            replayEnabled = false;
        }
        else if (key == L"REPLAYKEYS")
        {
            int pause = replayPauseKey, point = replayPointKey, undo = replayUndoKey;
            const auto validKey = [](int vk) { return vk > 0 && vk < 256 && vk != VK_ESCAPE ? vk : 0; };
            if (ss >> pause >> point >> undo)
            {
                replayPauseKey = validKey(pause);
                replayPointKey = validKey(point);
                replayUndoKey = validKey(undo);
            }
        }
        else if (key == L"CAPEVIS")
        {
            unsigned visibility = CapeVisibility::Default;
            if (CapeVisibility::Read(ss, visibility)) capeVisibility.store(visibility);
        }
        else if (key == L"NICK")
        {
            bool enabled = nickEnabled;
            if (ss >> enabled)
            {
                nickEnabled = enabled;
                std::wstring name;
                std::getline(ss, name);
                if (!name.empty() && name[0] == L' ')
                    name.erase(0, 1);
                if (!name.empty())
                    nickText = name.substr(0, 24);
            }
        }
        else if (key == L"HITBOX")
        {
            bool enabled = hitboxEnabled;
            if (ss >> enabled)
            {
                hitboxEnabled = enabled;
                int filter = hitboxFilter;
                if (ss >> filter)
                    hitboxFilter = filter & 0xF;
                for (int k = 0; k < 4; k++)   // optional: absent in configs from before the hitbox colours
                {
                    int index = 0;
                    GlassHsv hsv{};
                    if (!(ss >> index >> hsv.h >> hsv.s >> hsv.v))
                        break;
                    hitboxColorIndex[k] = std::clamp(index, 0, kHudInkCount + 1);
                    hitboxHsv[k] = {std::clamp(hsv.h, 0, 359), std::clamp(hsv.s, 0, 100), std::clamp(hsv.v, 0, 100)};
                }
                int speed = 0;   // optional: absent in configs from before the rainbow and the two lines
                if (ss >> speed)
                    hitboxSpeed = std::clamp(speed, MyClientHitboxLook::kSlowest, MyClientHitboxLook::kFastest);
                for (HitboxLine& line : hitboxLines)
                {
                    HitboxLine read = line;
                    if (!(ss >> read.on >> read.index >> read.hsv.h >> read.hsv.s >> read.hsv.v))
                        break;
                    line.on = read.on;
                    line.index = std::clamp(read.index, 0, kHudInkCount + 1);
                    line.hsv = {std::clamp(read.hsv.h, 0, 359), std::clamp(read.hsv.s, 0, 100), std::clamp(read.hsv.v, 0, 100)};
                }
            }
        }
        else if (key == L"CHUNKBORDER")
        {
            bool enabled = false, slime = true;
            int distance = 0;   // not used since test355
            if (ss >> enabled) chunkBorderEnabled = enabled;
            if (ss >> distance >> slime) chunkBorderSlime = slime;   // optional: absent before test355
        }
        else if (key == L"TABLIST")
        {
            bool enabled = tabListEnabled;
            HudElement element = tabListHud;
            if (ss >> enabled >> element.x >> element.y >> element.scale)
            {
                tabListEnabled = enabled;
                // The old default (top right) was saved as-is by every config: never moved, so take the new one.
                if (!(element.x == 1000 && element.y == 120 && element.scale == 1.0f))
                    tabListHud = element;
            }
        }
        else if (key == L"HIVESTATS")
        {
            bool enabled = hiveStatsEnabled;
            HudElement element = hiveStatsHud;
            int game = hiveStatsGame;
            if (ss >> enabled >> element.x >> element.y >> element.scale >> game)
            {
                bool autoGame = true;
                if (ss >> autoGame)
                    hiveStatsAuto = autoGame;
                hiveStatsEnabled = enabled;
                hiveStatsHud = element;
                hiveStatsGame = std::clamp(game, HiveStats::kHidden, HiveStats::kGameCount - 1);
                if (!HiveStats::Pickable(hiveStatsGame)) hiveStatsGame = HiveStats::kAllGames;   // a game taken off the table (2026-11-20)
            }
        }
        else if (key == L"CLIENT")
        {
            std::getline(
                ss,
                clientName
            );

            if (!clientName.empty() &&
                clientName.front() == L' ')
            {
                clientName.erase(
                    clientName.begin()
                );
            }

            // Configs written before the rename still say "MyClient": use the new name.
            if (clientName == L"MyClient" || clientName.empty())
                clientName = L"OriginX Client";
        }
        else if (key == L"GUI_SCALE")
        {
            ss >> guiScale;

            guiScale =
                std::clamp(
                    guiScale,
                    0.75f,
                    1.5f
                );
        }
        else if (key == L"MENU_ANIMATION")
        {
            ss >> menuAnimation;
        }
        else if (key == L"GLASS_DARK")
        {
            bool ignored = true;
            ss >> ignored;   // light glass was removed: always navy
        }
        else if (key == L"SHOW_IN_RECORDINGS")
        {
            ss >> showInRecordings;
        }
        else if (key == L"HUD_STYLE")
        {
            int style = kHudStyleMinecraft;
            if (ss >> style) hudStyle = std::clamp<int>(style, kHudStyleMinecraft, kHudStyleClassic);
        }
        else if (key == L"HUD_COLORS")
        {
            int id = 0;
            HudLook read;
            ss >> id >> read.border;
            for (int& i : read.index) ss >> i;
            for (GlassHsv& c : read.custom) ss >> c.h >> c.s >> c.v;
            if (ss && id > 0 && id < kHudLookCount)
            {
                for (int i = 0; i < kHudPartCount; i++)
                {
                    read.index[i] = std::clamp(read.index[i], 0, (int)HudPalette((HudElementId)id, (HudPart)i).size());
                    read.custom[i] = {std::clamp(read.custom[i].h, 0, 359), std::clamp(read.custom[i].s, 0, 100),
                                      std::clamp(read.custom[i].v, 0, 100)};
                }
                int box = -1;
                bool see = false;
                if (ss >> box >> see)   // older lines: no background switches
                {
                    read.box = std::clamp(box, -1, 1);
                    read.see = see;
                }
                hudLooks[id] = read;
            }
        }
        else if (key == L"GLASS_LOOK")
        {
            ss >> glassAccentIndex >> glassLightIndex >> glassDarkIndex >> glassShadow >> glassOpacity;
            for (GlassHsv& c : glassCustom)
            {
                GlassHsv read = c;
                if (!(ss >> read.h >> read.s >> read.v)) break;   // older configs: no colours of your own
                c = {std::clamp(read.h, 0, 359), std::clamp(read.s, 0, 100), std::clamp(read.v, 0, 100)};
            }
            glassAccentIndex = std::clamp(glassAccentIndex, 0, kGlassAccentCount);   // == count: your own colour
            glassLightIndex = std::clamp(glassLightIndex, 0, kGlassLightCount);
            glassDarkIndex = std::clamp(glassDarkIndex, 0, kGlassDarkCount);
            glassShadow = std::clamp(glassShadow, 0, 100);
            glassOpacity = std::clamp(glassOpacity, 20, 100);
        }
        else if (key == L"MENU_TEXT")
        {
            GlassHsv read = glassTextHsv;
            ss >> glassTextIndex;
            if (ss >> read.h >> read.s >> read.v)
                glassTextHsv = {std::clamp(read.h, 0, 359), std::clamp(read.s, 0, 100), std::clamp(read.v, 0, 100)};
            glassTextIndex = std::clamp(glassTextIndex, 0, kGlassTextCount);
        }
        else if (key == L"PINNED")
        {
            pinnedFeatures.clear();
            int value = 0;
            while (ss >> value)
                if (value > (int)DetailFeature::None && value <= kLastDetailFeature && value != (int)DetailFeature::MenuSounds &&
                    std::find(pinnedFeatures.begin(), pinnedFeatures.end(), (DetailFeature)value) == pinnedFeatures.end())
                    pinnedFeatures.push_back((DetailFeature)value);
        }
        else if (key == L"FAVORITE")
        {
            // Favourites were removed; older configs still carry these lines.
        }
        else if (key == L"THEME")
        {
            themeIndex = 0;   // old configs stored a theme number; the colour scheme is fixed now
        }
    }
}

void LoadConfig()
{
    ConfigSaver().Flush();
    std::ifstream raw(std::filesystem::path{ConfigPath()}, std::ios::binary);
    if (!raw.is_open())
        return;
    // UTF-8 (2026-11-20 on) or the older one-byte-per-character file.
    std::wistringstream file(ConfigText::DecodeFile(std::string(std::istreambuf_iterator<char>(raw), {})));

    capeVisibility.store(CapeVisibility::Default); // old configs have no CAPEVIS line
    partyPlayers.clear();
    ReadConfig(file);
}


void ResetHudLayout()
{
    keystrokesHud = kHudPlaces.keystrokes;
    cpsHud = kHudPlaces.cps;
    armorHud = kHudPlaces.armor;
    arrowHud = kHudPlaces.arrows;
    fpsHud = kHudPlaces.fps;
    resourceHud = kHudPlaces.resources;
    comboHud = kHudPlaces.combo;
    dayTimerHud = kHudPlaces.dayTimer;
    pingHud = kHudPlaces.ping;
    coordinatesHud = kHudPlaces.coordinates;
    timerHud = kHudPlaces.timer;
    paperDollHud = kHudPlaces.paperDoll;
    featureListHud = kHudPlaces.featureList;
    shulkerHud = kHudPlaces.shulker;
    hiveStatsHud = kHudPlaces.hiveStats;
    blockDetailsHud = kHudPlaces.blockDetails;
    tabListHud = kHudPlaces.tabList;
    minimapHud = kHudPlaces.minimap;
    potionEffectsHud = kHudPlaces.potionEffects;
    packDisplayHud = kHudPlaces.packDisplay;
    javaChatHud = kHudPlaces.javaChat;
    inventoryHudPlace = kHudPlaces.inventory;
    SaveConfig();
}


// ------------------------- Input -----------------------------

bool IsKeyDown(int key)
{
    return (
        GetAsyncKeyState(key)
        & 0x8000
    ) != 0;
}

bool IsZoomRequested()
{
    return zoomEnabled && !menuOpen && !hudEditMode &&
           GetForegroundWindow() == minecraftWindow &&
           shortcuts.zoom != 0 &&
           IsKeyDown(shortcuts.zoom);
}


void ShowMouseCursor()
{
    while (ShowCursor(TRUE) < 0)
    {
    }

    ClipCursor(nullptr);
}


void HideMouseCursor()
{
    while (ShowCursor(FALSE) >= 0)
    {
    }

    ClipCursor(nullptr);
}

// While the menu is closed, the overlay lets the mouse through completely (WS_EX_TRANSPARENT). WM_NCHITTEST's
// HTTRANSPARENT passes only to windows of the same thread, so over the overlay's painted parts (the home screen's
// Replays button, the replay message under it) the mouse stayed on the overlay, whose thread keeps the cursor hidden
// (HideMouseCursor): the cursor vanished there (2026-11-12). The home Replays button reads the mouse by polling, so
// it still works.
bool WorldMapOpen();   // the M world map takes the mouse too (defined after MapHud.h)
void UpdateOverlayClickThrough()
{
    if (!overlayWindow) return;
    const LONG_PTR style = GetWindowLongPtrW(overlayWindow, GWL_EXSTYLE);
    // Lowered behind another app: a click on what still shows goes to the game, which brings it to the front;
    // with the menu put away there, the overlay takes it and brings the menu back (MenuPark.h).
    const bool through = MenuPark::OverlayClickThrough(overlayLowered, menuOpen, menuParked, replayBarMode, WorldMapOpen());
    if (((style & WS_EX_TRANSPARENT) != 0) == through) return;
    SetWindowLongPtrW(overlayWindow, GWL_EXSTYLE, through ? (style | WS_EX_TRANSPARENT) : (style & ~static_cast<LONG_PTR>(WS_EX_TRANSPARENT)));
}


// ------------------------- Minecraft window -----------------

// The launcher pins the HUD to the exact game process it started/verified.
DWORD requestedMinecraftPid = 0;

BOOL CALLBACK FindRequestedMinecraft(HWND window, LPARAM parameter)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    wchar_t title[256]{};
    GetWindowTextW(window, title, 256);
    if (pid == requestedMinecraftPid && IsWindowVisible(window) &&
        std::wstring(title) == L"Minecraft")
    {
        *reinterpret_cast<HWND*>(parameter) = window;
        return FALSE;
    }
    return TRUE;
}

HWND FindMinecraft()
{
    if (requestedMinecraftPid)
    {
        HWND found = nullptr;
        EnumWindows(FindRequestedMinecraft, reinterpret_cast<LPARAM>(&found));
        return found;
    }
    HWND hwnd =
        FindWindowW(
            nullptr,
            L"Minecraft"
        );

    if (hwnd &&
        IsWindowVisible(hwnd))
    {
        return hwnd;
    }

    return nullptr;
}


// ------------------------- CPS ------------------------------

void CleanClicks(
    std::vector<
        std::chrono::steady_clock::time_point
    >& clicks)
{
    auto limit =
        std::chrono::steady_clock::now()
        - std::chrono::seconds(1);

    clicks.erase(
        std::remove_if(
            clicks.begin(),
            clicks.end(),
            [limit](const auto& t)
            {
                return t < limit;
            }
        ),
        clicks.end()
    );
}


// CPS Limiter: the game's own mouse input drops the presses over the limit (ClickLimit in the DLL: the game reads the mouse
// past every Windows hook). The CPS counter leaves out the same presses.
bool CpsLimiting()
{
    return cpsLimiterEnabled && MinecraftDataProvider::IsInWorld() && !MinecraftDataProvider::IsGameMenuOpen() &&
           (MinecraftDataProvider::ToolsReady() & MyClientTools::ClicksLimited);
}
bool CountsAsClick(ClientTimer::ClickWindow& window, int limit)
{
    return !CpsLimiting() || limit <= 0 || window.Allow(GetTickCount64(), limit);
}


void AddLeftClick()
{
    static ClientTimer::ClickWindow window;
    if (!CountsAsClick(window, cpsLimitLeft)) return;
    leftClicks.push_back(
        std::chrono::steady_clock::now()
    );
}


void AddRightClick()
{
    static ClientTimer::ClickWindow window;
    if (!CountsAsClick(window, cpsLimitRight)) return;
    rightClicks.push_back(
        std::chrono::steady_clock::now()
    );
}


int GetLeftCPS()
{
    CleanClicks(leftClicks);

    return static_cast<int>(
        leftClicks.size()
    );
}


int GetRightCPS()
{
    CleanClicks(rightClicks);

    return static_cast<int>(
        rightClicks.size()
    );
}


// Fonts used for drawing text, created once per (size, face) and kept for the life of the HUD
// (creating and deleting a font for every string cost more than drawing the text itself).
// The weight of the text drawn next (FW_BOLD unless a FontStyle below says otherwise).
int uiFontWeight = FW_BOLD;
HFONT UiFont(int size, const wchar_t* face = L"Segoe UI")
{
    static std::map<std::tuple<int, int, std::wstring>, HFONT> fonts;
    HFONT& font = fonts[{size, uiFontWeight, face}];
    if (!font)
        font = CreateFontW(size, 0, 0, 0, uiFontWeight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                           CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, face);
    return font;
}

// Text weight (and letter spacing on `hdc`, in pixels) for the text drawn and measured while it lives:
// FontStyle style(FW_SEMIBOLD); or FontStyle caps(FW_BOLD, hdc, 2) for spaced-out small capitals.
struct FontStyle
{
    int oldWeight;
    HDC dc;
    int oldExtra = 0;
    explicit FontStyle(int weight, HDC hdc = nullptr, int tracking = 0) : oldWeight(uiFontWeight), dc(tracking ? hdc : nullptr)
    {
        uiFontWeight = weight;
        if (dc) oldExtra = SetTextCharacterExtra(dc, tracking);
    }
    ~FontStyle()
    {
        uiFontWeight = oldWeight;
        if (dc) SetTextCharacterExtra(dc, oldExtra);
    }
    FontStyle(const FontStyle&) = delete;
    FontStyle& operator=(const FontStyle&) = delete;
};

// ------------------------- Drawing ---------------------------

uint32_t* DibPixels(HDC hdc, int& width, int& height);
// Glass pages: remembers where text of colour `color` goes (device pixels), so its anti-aliased edge can
// be made see-through like the glass under it (OverlayAlpha::SoftenInk). The DC's font is the text's.
void NoteInk(HDC hdc, int x, int y, const std::wstring& text, COLORREF color)
{
    int width = 0, height = 0;
    if (!DibPixels(hdc, width, height) || text.empty()) return;
    SIZE size{};
    if (!GetTextExtentPoint32W(hdc, text.c_str(), (int)text.size(), &size)) return;
    POINT p[2] = {{x - 1, y - 1}, {x + size.cx + 2, y + size.cy + 1}};
    LPtoDP(hdc, p, 2);
    textInks.push_back({(int)p[0].x, (int)p[0].y, (int)p[1].x, (int)p[1].y,
                        ((uint32_t)GetRValue(color) << 16) | ((uint32_t)GetGValue(color) << 8) | GetBValue(color)});
}

void DrawTextSimple(
    HDC hdc,
    int x,
    int y,
    const std::wstring& text,
    COLORREF color,
    int size = 18)
{
    color = MenuTextColor(color);

    if (size < 1)
        size = 1;

    HFONT font =
        UiFont(size);

    HFONT oldFont =
        (HFONT)SelectObject(
            hdc,
            font
        );

    SetTextColor(
        hdc,
        color
    );

    SetBkMode(
        hdc,
        TRANSPARENT
    );

    if (inkTracking)
        NoteInk(hdc, x, y, text, color);

    TextOutW(
        hdc,
        x,
        y,
        text.c_str(),
        static_cast<int>(
            text.size()
        )
    );

    SelectObject(
        hdc,
        oldFont
    );

}


void DrawBox(
    HDC hdc,
    int x,
    int y,
    int w,
    int h,
    COLORREF color)
{
    color = MenuBoxColor(color);

    HBRUSH brush =
        CreateSolidBrush(color);

    RECT r{
        x,
        y,
        x + w,
        y + h
    };

    FillRect(
        hdc,
        &r,
        brush
    );

    DeleteObject(brush);
}


// Fold arrow: a thin chevron drawn with lines (same look on every font), pointing up when the
// section is open and down when it is folded. (cx, cy) is its centre. Both arms are 45-degree strokes
// drawn outward from the tip, so they rasterise as exact mirror images (no lopsided arm).
void DrawLineSmooth(HDC hdc, float x0, float y0, float x1, float y1, float thick, COLORREF color);   // defined below

// Fold arrow (up / down): two smooth 2 px strokes at 45 degrees, mirror-symmetric about cx.
void DrawChevron(HDC hdc, int cx, int cy, bool up, COLORREF color, int size = 4)
{
    const float fx = cx + 0.5f, fy = cy + 0.5f, arm = size + 1.0f;
    const float dir = up ? 1.0f : -1.0f;               // arms go down from an up-tip, up from a down-tip
    const float tipY = fy - dir * arm / 2;
    DrawLineSmooth(hdc, fx, tipY, fx - arm, tipY + dir * arm, 2.0f, color);
    DrawLineSmooth(hdc, fx, tipY, fx + arm, tipY + dir * arm, 2.0f, color);
}


// Offset from DrawTextSimple's y to the middle of the capitals / digits at `size`, from the real font
// metrics, so a drawn symbol lines up with the text on any font.
int TextMiddle(HDC hdc, int size)
{
    HFONT font = UiFont(size);
    HFONT oldFont = (HFONT)SelectObject(hdc, font);
    TEXTMETRICW tm{};
    GetTextMetricsW(hdc, &tm);
    int cap = tm.tmAscent * 7 / 10;   // fallback when the outline metrics are unavailable
    OUTLINETEXTMETRICW otm{};
    otm.otmSize = sizeof(otm);
    if (GetOutlineTextMetricsW(hdc, sizeof(otm), &otm) && otm.otmsCapEmHeight > 0)
        cap = (int)otm.otmsCapEmHeight;
    SelectObject(hdc, oldFont);
    return tm.tmAscent - cap / 2;
}

// Width of `text` in the font DrawTextSimple uses at `size`.
int TextWidth(HDC hdc, const std::wstring& text, int size)
{
    HFONT font = UiFont(size);
    HFONT oldFont = (HFONT)SelectObject(hdc, font);
    SIZE extent{};
    GetTextExtentPoint32W(hdc, text.c_str(), (int)text.size(), &extent);
    SelectObject(hdc, oldFont);
    return extent.cx;
}


void DrawOutline(
    HDC hdc,
    int x,
    int y,
    int w,
    int h,
    COLORREF color)
{
    HPEN pen =
        CreatePen(
            PS_SOLID,
            2,
            color
        );

    HPEN oldPen =
        (HPEN)SelectObject(
            hdc,
            pen
        );

    HBRUSH oldBrush =
        (HBRUSH)SelectObject(
            hdc,
            GetStockObject(
                HOLLOW_BRUSH
            )
        );

    Rectangle(
        hdc,
        x,
        y,
        x + w,
        y + h
    );

    SelectObject(
        hdc,
        oldBrush
    );

    SelectObject(
        hdc,
        oldPen
    );

    DeleteObject(pen);
}


// ---- Menu themes: each theme is just a background + an accent colour;
// every other menu colour is derived from those two.
struct MenuTheme
{
    const wchar_t* name;
    COLORREF bg;
    COLORREF accent;
    bool light;   // light background (dark text) instead of the usual dark theme
};

// One fixed colour scheme (navy background, sky-blue accent). The theme switcher was removed;
// only per-feature colours (block outline, resources) are still configurable.
const MenuTheme kThemes[] =
{
    { L"Blue", RGB(8,14,26), RGB(34,150,240), false }
};

const int kThemeCount = 1;

COLORREF MixColor(
    COLORREF a,
    COLORREF b,
    float t)
{
    auto ch =
        [&](int (*get)(COLORREF))
        {
            return (int)(
                get(a) +
                (get(b) - get(a)) * t
            );
        };

    return RGB(
        ch([](COLORREF c) { return (int)GetRValue(c); }),
        ch([](COLORREF c) { return (int)GetGValue(c); }),
        ch([](COLORREF c) { return (int)GetBValue(c); })
    );
}

struct ThemeColors
{
    COLORREF bg;
    COLORREF card;
    COLORREF tile;
    COLORREF button;
    COLORREF accent;
    COLORREF accentHi;
    COLORREF text;
    COLORREF muted;
    COLORREF off;
    COLORREF onAccent;   // text colour used on top of the accent colour
};

ThemeColors CurrentTheme()
{
    const MenuTheme& m =
        kThemes[
            std::clamp(
                themeIndex,
                0,
                kThemeCount - 1
            )
        ];

    ThemeColors t{};

    if (m.light)
    {
        t.bg = m.bg;
        t.card = MixColor(m.bg, m.accent, 0.08f);
        t.tile = MixColor(m.bg, m.accent, 0.20f);
        t.button = MixColor(m.bg, m.accent, 0.13f);
        t.accent = m.accent;
        t.accentHi = m.accent;
        t.text = RGB(28,30,40);
        t.muted = MixColor(m.bg, RGB(0,0,0), 0.50f);
        t.off = MixColor(m.bg, RGB(110,110,125), 0.28f);
        t.onAccent = RGB(255,255,255);
        return t;
    }

    t.bg = m.bg;
    t.card = MixColor(m.bg, m.accent, 0.13f);
    t.tile = MixColor(m.bg, m.accent, 0.32f);
    t.button = MixColor(m.bg, m.accent, 0.24f);
    t.accent = m.accent;
    t.accentHi = MixColor(m.accent, RGB(255,255,255), 0.45f);
    t.text = MixColor(RGB(255,255,255), m.accent, 0.08f);
    t.muted = MixColor(m.bg, RGB(255,255,255), 0.55f);
    t.off = MixColor(m.bg, RGB(150,150,160), 0.30f);

    // Bright accents (white, yellow) need dark text on top of them.
    const int luminance =
        (299 * GetRValue(m.accent) +
         587 * GetGValue(m.accent) +
         114 * GetBValue(m.accent)) / 1000;

    t.onAccent =
        luminance > 150
            ? RGB(18,16,24)
            : RGB(255,255,255);

    return t;
}


bool MenuLightMode()
{
    return menuDrawing &&
           kThemes[
               std::clamp(
                   themeIndex,
                   0,
                   kThemeCount - 1
               )
           ].light;
}

// Menu text colours are written for dark themes (white / light grey).
// On a light theme they are flipped to dark so they stay readable.
COLORREF MenuTextColor(COLORREF c)
{
    if (!MenuLightMode())
        return c;

    const int r = GetRValue(c);
    const int g = GetGValue(c);
    const int b = GetBValue(c);

    const bool grey =
        abs(r - g) < 24 &&
        abs(g - b) < 24 &&
        abs(r - b) < 24;

    if (grey)
    {
        const int v = std::max(28, 255 - r);
        return RGB(v, v, std::min(255, v + 6));
    }

    return RGB(r * 55 / 100, g * 55 / 100, b * 55 / 100);
}

COLORREF MenuBoxColor(COLORREF c)
{
    return MenuLightMode()
               ? MixColor(c, RGB(255,255,255), 0.80f)
               : c;
}


// Gaming-purple menu theme. The menu is drawn on a magenta colour-key buffer,
// so rounded corners simply show the game behind the overlay.
// The overlay's back buffer (32-bit, top-down), registered by the paint code before it draws.
// DrawRoundBox blends its corners straight into these pixels; on any other DC it falls back to GDI.
HDC smoothDc = nullptr;
uint32_t* smoothBits = nullptr;
int smoothW = 0, smoothH = 0;
uint32_t* DibPixels(HDC hdc, int& width, int& height)
{
    if (hdc != smoothDc || !smoothBits)
        return nullptr;
    width = smoothW;
    height = smoothH;
    return smoothBits;
}

// Blends `color` into one back-buffer pixel with coverage `a` (0..255). Over the transparent key colour
// there is nothing to blend with: the pixel is filled when at least half covered.
void BlendPixel(uint32_t* px, int width, int height, int x, int y, COLORREF color, uint32_t a)
{
    if (a == 0 || x < 0 || y < 0 || x >= width || y >= height) return;
    uint32_t& d = px[(size_t)y * width + x];
    const uint32_t fr = GetRValue(color), fg = GetGValue(color), fb = GetBValue(color);
    if ((d & 0x00FFFFFFu) == 0x00FF00FFu)
    {
        if (a >= 128) d = (fr << 16) | (fg << 8) | fb;
        return;
    }
    const uint32_t dr = (d >> 16) & 0xFF, dg = (d >> 8) & 0xFF, db = d & 0xFF;
    d = (((fr * a + dr * (255 - a)) / 255) << 16) | (((fg * a + dg * (255 - a)) / 255) << 8) | ((fb * a + db * (255 - a)) / 255);
}

// Smooth filled triangle (logical coordinates, may be fractional). Falls back to a GDI polygon.
void FillTriangleSmooth(HDC hdc, float x0, float y0, float x1, float y1, float x2, float y2, COLORREF color)
{
    int width = 0, height = 0;
    uint32_t* px = DibPixels(hdc, width, height);
    if (!px)
    {
        HBRUSH b = CreateSolidBrush(color);
        HGDIOBJ ob = SelectObject(hdc, b), op = SelectObject(hdc, GetStockObject(NULL_PEN));
        POINT tri[3] = {{(LONG)std::lround(x0), (LONG)std::lround(y0)}, {(LONG)std::lround(x1), (LONG)std::lround(y1)},
                        {(LONG)std::lround(x2), (LONG)std::lround(y2)}};
        Polygon(hdc, tri, 3);
        SelectObject(hdc, ob); SelectObject(hdc, op); DeleteObject(b);
        return;
    }
    POINT o{0, 0};
    LPtoDP(hdc, &o, 1);
    const float ox = (float)o.x, oy = (float)o.y;
    x0 += ox; x1 += ox; x2 += ox; y0 += oy; y1 += oy; y2 += oy;
    const auto edge = [](float ax, float ay, float bx, float by, float x, float y) { return (bx - ax) * (y - ay) - (by - ay) * (x - ax); };
    const float area = edge(x0, y0, x1, y1, x2, y2);
    if (area == 0) return;
    const int left = (int)std::floor(std::min({x0, x1, x2})), right = (int)std::ceil(std::max({x0, x1, x2}));
    const int top = (int)std::floor(std::min({y0, y1, y2})), bottom = (int)std::ceil(std::max({y0, y1, y2}));
    constexpr int kSub = 4;
    for (int y = top; y < bottom; y++)
        for (int x = left; x < right; x++)
        {
            int inside = 0;
            for (int sy = 0; sy < kSub; sy++)
                for (int sx = 0; sx < kSub; sx++)
                {
                    const float qx = x + (sx + 0.5f) / kSub, qy = y + (sy + 0.5f) / kSub;
                    const float w0 = edge(x1, y1, x2, y2, qx, qy), w1 = edge(x2, y2, x0, y0, qx, qy), w2 = edge(x0, y0, x1, y1, qx, qy);
                    if (area > 0 ? (w0 >= 0 && w1 >= 0 && w2 >= 0) : (w0 <= 0 && w1 <= 0 && w2 <= 0)) inside++;
                }
            BlendPixel(px, width, height, x, y, color, inside * 255 / (kSub * kSub));
        }
}

// Smooth filled polygon (logical coordinates, any shape; even-odd rule). Needs the back buffer.
void FillPolygonSmooth(HDC hdc, const float* xs, const float* ys, int n, COLORREF color)
{
    int width = 0, height = 0;
    uint32_t* px = DibPixels(hdc, width, height);
    if (!px || n < 3)
        return;
    POINT o{0, 0};
    LPtoDP(hdc, &o, 1);
    std::vector<float> X(xs, xs + n), Y(ys, ys + n);
    for (int i = 0; i < n; i++) { X[i] += o.x; Y[i] += o.y; }
    const int left = (int)std::floor(*std::min_element(X.begin(), X.end())), right = (int)std::ceil(*std::max_element(X.begin(), X.end()));
    const int top = (int)std::floor(*std::min_element(Y.begin(), Y.end())), bottom = (int)std::ceil(*std::max_element(Y.begin(), Y.end()));
    constexpr int kSub = 4;
    for (int y = top; y < bottom; y++)
        for (int x = left; x < right; x++)
        {
            int inside = 0;
            for (int sy = 0; sy < kSub; sy++)
                for (int sx = 0; sx < kSub; sx++)
                {
                    const float qx = x + (sx + 0.5f) / kSub, qy = y + (sy + 0.5f) / kSub;
                    bool in = false;
                    for (int i = 0, j = n - 1; i < n; j = i++)
                        if ((Y[i] > qy) != (Y[j] > qy) && qx < (X[j] - X[i]) * (qy - Y[i]) / (Y[j] - Y[i]) + X[i])
                            in = !in;
                    inside += in;
                }
            BlendPixel(px, width, height, x, y, color, inside * 255 / (kSub * kSub));
        }
}

// Smooth line with round ends, `thick` pixels wide (logical coordinates). Falls back to a GDI pen.
void DrawLineSmooth(HDC hdc, float x0, float y0, float x1, float y1, float thick, COLORREF color)
{
    int width = 0, height = 0;
    uint32_t* px = DibPixels(hdc, width, height);
    if (!px)
    {
        HPEN pen = CreatePen(PS_SOLID, std::max(1, (int)std::lround(thick)), color);
        HGDIOBJ op = SelectObject(hdc, pen);
        MoveToEx(hdc, (int)std::lround(x0), (int)std::lround(y0), nullptr);
        LineTo(hdc, (int)std::lround(x1), (int)std::lround(y1));
        SelectObject(hdc, op); DeleteObject(pen);
        return;
    }
    POINT o{0, 0};
    LPtoDP(hdc, &o, 1);
    x0 += o.x; x1 += o.x; y0 += o.y; y1 += o.y;
    const float r = thick / 2, dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy;
    const int left = (int)std::floor(std::min(x0, x1) - r), right = (int)std::ceil(std::max(x0, x1) + r);
    const int top = (int)std::floor(std::min(y0, y1) - r), bottom = (int)std::ceil(std::max(y0, y1) + r);
    constexpr int kSub = 4;
    for (int y = top; y < bottom; y++)
        for (int x = left; x < right; x++)
        {
            // Well inside or outside the stroke (a pixel's samples are at most 0.54 from its middle): no need to sample.
            {
                const float mx = x + 0.5f, my = y + 0.5f;
                const float t = std::clamp(len2 > 0 ? ((mx - x0) * dx + (my - y0) * dy) / len2 : 0.0f, 0.0f, 1.0f);
                const float ex = mx - (x0 + t * dx), ey = my - (y0 + t * dy), d2 = ex * ex + ey * ey;
                if (d2 > (r + 0.75f) * (r + 0.75f)) continue;
                if (r > 0.75f && d2 < (r - 0.75f) * (r - 0.75f)) { BlendPixel(px, width, height, x, y, color, 255); continue; }
            }
            int inside = 0;
            for (int sy = 0; sy < kSub; sy++)
                for (int sx = 0; sx < kSub; sx++)
                {
                    const float qx = x + (sx + 0.5f) / kSub, qy = y + (sy + 0.5f) / kSub;
                    float t = len2 > 0 ? ((qx - x0) * dx + (qy - y0) * dy) / len2 : 0;
                    t = std::clamp(t, 0.0f, 1.0f);
                    const float ex = qx - (x0 + t * dx), ey = qy - (y0 + t * dy);
                    if (ex * ex + ey * ey <= r * r) inside++;
                }
            BlendPixel(px, width, height, x, y, color, inside * 255 / (kSub * kSub));
        }
}

// Rounded box with smooth (anti-aliased) corners. The straight parts are plain GDI fills; each corner
// pixel is blended by how much of it lies inside the arc. Over the transparent key colour (magenta)
// there is nothing to blend with, so those pixels are either filled (half covered or more) or left.
void GlassBox(HDC hdc, const RECT& r, int radius, COLORREF color, uint8_t alpha, uint8_t corners = OverlayAlpha::AllRound, const RECT* hole = nullptr);   // with the glass pages

void DrawRoundBox(
    HDC hdc,
    int x,
    int y,
    int w,
    int h,
    int radius,
    COLORREF fill)
{
    radius = std::max(0, std::min(radius, std::min(w, h) / 2));
    HBRUSH brush = CreateSolidBrush(fill);

    int width = 0, height = 0;
    uint32_t* px = DibPixels(hdc, width, height);
    if (!px || radius < 2)
    {
        HGDIOBJ oldBrush = SelectObject(hdc, brush);
        HGDIOBJ oldPen = SelectObject(hdc, GetStockObject(NULL_PEN));
        RoundRect(hdc, x, y, x + w + 1, y + h + 1, radius * 2, radius * 2);
        SelectObject(hdc, oldPen);
        SelectObject(hdc, oldBrush);
        DeleteObject(brush);
        return;
    }

    // Same footprint as the GDI RoundRect above (it fills one pixel past w and h).
    w += 1;
    h += 1;

    const RECT parts[3] = {
        {x + radius, y, x + w - radius, y + h},
        {x, y + radius, x + radius, y + h - radius},
        {x + w - radius, y + radius, x + w, y + h - radius},
    };
    for (const RECT& r : parts)
        if (r.right > r.left && r.bottom > r.top)
            FillRect(hdc, &r, brush);
    DeleteObject(brush);
    GdiFlush();

    // Corner squares, in device pixels (the menu draws with a viewport offset).
    POINT origin{x, y};
    LPtoDP(hdc, &origin, 1);
    const uint32_t fr = GetRValue(fill), fg = GetGValue(fill), fb = GetBValue(fill);
    const uint32_t key = 0x00FF00FFu;   // RGB(255,0,255) as stored in the DIB (0x00RRGGBB)

    // Coverage (0..255) of the top-left corner square, 4x4 samples per pixel; cached per radius and
    // mirrored for the other corners.
    static std::map<int, std::vector<uint8_t>> coverageByRadius;
    std::vector<uint8_t>& coverage = coverageByRadius[radius];
    if (coverage.empty())
    {
        constexpr int kSub = 4;
        coverage.resize((size_t)radius * radius);
        for (int j = 0; j < radius; j++)
            for (int i = 0; i < radius; i++)
            {
                int inside = 0;
                for (int sy = 0; sy < kSub; sy++)
                    for (int sx = 0; sx < kSub; sx++)
                    {
                        const float dx = radius - (i + (sx + 0.5f) / kSub), dy = radius - (j + (sy + 0.5f) / kSub);
                        if (dx * dx + dy * dy <= (float)radius * radius) inside++;
                    }
                coverage[(size_t)j * radius + i] = (uint8_t)(inside * 255 / (kSub * kSub));
            }
    }

    for (int corner = 0; corner < 4; corner++)
    {
        const bool right = corner & 1, bottom = corner & 2;
        const int left = origin.x + (right ? w - radius : 0);
        const int top = origin.y + (bottom ? h - radius : 0);
        for (int j = 0; j < radius; j++)
        {
            const int py = top + j;
            if (py < 0 || py >= height) continue;
            const int cj = bottom ? radius - 1 - j : j;
            for (int i = 0; i < radius; i++)
            {
                const int qx = left + i;
                if (qx < 0 || qx >= width) continue;
                const uint32_t a = coverage[(size_t)cj * radius + (right ? radius - 1 - i : i)];
                if (a == 0) continue;
                uint32_t& d = px[(size_t)py * width + qx];
                if ((d & 0x00FFFFFFu) == key)
                {
                    if (a >= 128) d = (fr << 16) | (fg << 8) | fb;
                    continue;
                }
                const uint32_t dr = (d >> 16) & 0xFF, dg = (d >> 8) & 0xFF, db = d & 0xFF;
                d = (((fr * a + dr * (255 - a)) / 255) << 16) | (((fg * a + dg * (255 - a)) / 255) << 8) |
                    ((fb * a + db * (255 - a)) / 255);
            }
        }
    }
}


void DrawTextCentered(
    HDC hdc,
    int x,
    int y,
    int w,
    int h,
    const std::wstring& text,
    COLORREF color,
    int size,
    const wchar_t* face = L"Segoe UI")
{
    HFONT font =
        UiFont(size, face);

    HFONT oldFont =
        (HFONT)SelectObject(hdc, font);

    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);

    RECT r{x, y, x + w, y + h};
    if (inkTracking)
    {
        SIZE size{};
        if (GetTextExtentPoint32W(hdc, text.c_str(), (int)text.size(), &size))
            NoteInk(hdc, x + (w - size.cx) / 2, y + (h - size.cy) / 2, text, color);
    }

    DrawTextW(
        hdc,
        text.c_str(),
        static_cast<int>(text.size()),
        &r,
        DT_CENTER | DT_VCENTER |
            DT_SINGLELINE | DT_NOPREFIX
    );

    SelectObject(hdc, oldFont);
}


void DrawButton(
    HDC hdc,
    int x,
    int y,
    int w,
    int h,
    const std::wstring& text,
    bool selected)
{
    const ThemeColors t = CurrentTheme();

    DrawRoundBox(
        hdc,
        x,
        y,
        w,
        h,
        10,
        selected
            ? t.accent
            : t.button
    );

    // Centred in the box; 17 px in tall buttons, smaller in short ones, shrunk further if the text is too wide.
    int size = h >= 40 ? 17 : h >= 32 ? 15 : 14;
    while (size > 10 && TextWidth(hdc, text, size) > w - 16)
        size--;
    DrawTextCentered(hdc, x, y, w, h, text, selected ? t.onAccent : t.text, size);
}


// Trash buttons (delete): the first click arms the button (it turns red), a second click within
// kTrashArmMs deletes. One armed item at a time, identified by a string such as "preset:PvP".
constexpr ULONGLONG kTrashArmMs = 4000;
std::wstring trashArmedId;
ULONGLONG trashArmedAt = 0;
bool TrashArmed(const std::wstring& id) { return trashArmedId == id && GetTickCount64() - trashArmedAt < kTrashArmMs; }
// True when this click confirms the delete; otherwise the button is armed and false is returned.
bool TrashConfirm(const std::wstring& id)
{
    if (TrashArmed(id)) { trashArmedId.clear(); return true; }
    trashArmedId = id;
    trashArmedAt = GetTickCount64();
    return false;
}
void DrawReplayIconButton(HDC hdc, const RECT& r, int kind, COLORREF fill, COLORREF ink);   // defined with the Replays panel


// ------------------------- HUD drawing ----------------------

// A rounded box drawn hard-edged in `rgb` at device rect `r` (a pixel takes the colour when at least half
// of it is inside), for OverlayAlpha to find by colour and smooth (see OverlayAlpha::Glass).
void HardRoundBox(HDC hdc, uint32_t* px, int width, int height, const OverlayAlpha::Glass& glass, COLORREF color, const RECT* hole = nullptr)
{
    HBRUSH brush = CreateSolidBrush(color);
    const int radius = glass.radius;
    // Three boxes that do not overlap (it was two that did); what `hole` covers is left out.
    const RECT boxes[3] = {{glass.left + radius, glass.top, glass.right - radius, glass.top + radius},
                           {glass.left, glass.top + radius, glass.right, glass.bottom - radius},
                           {glass.left + radius, glass.bottom - radius, glass.right - radius, glass.bottom}};
    for (const RECT& box : boxes)
    {
        if (box.right <= box.left || box.bottom <= box.top) continue;
        if (!hole) { FillRect(hdc, &box, brush); continue; }
        OverlayAlpha::Translucent parts[4];
        const int n = OverlayAlpha::AroundHole({(int)box.left, (int)box.top, (int)box.right, (int)box.bottom, 0, 0}, hole->left, hole->top, hole->right, hole->bottom, parts);
        for (int k = 0; k < n; k++)
        {
            const RECT part{parts[k].left, parts[k].top, parts[k].right, parts[k].bottom};
            FillRect(hdc, &part, brush);
        }
    }
    DeleteObject(brush);
    GdiFlush();
    for (int corner = 0; corner < 4 && radius > 0; corner++)
    {
        const int left = (corner & 1) ? glass.right - radius : glass.left, top = (corner & 2) ? glass.bottom - radius : glass.top;
        for (int y = std::max(0, top); y < top + radius && y < height; y++)
            for (int x = std::max(0, left); x < left + radius && x < width; x++)
                if (OverlayAlpha::GlassCoverage(glass, x, y) >= 128)
                    px[(size_t)y * width + x] = glass.color;
    }
}

// HUD boxes and frames have smooth round corners: drawn hard-edged, then made solid / see-through and their
// corners blended by OverlayAlpha (Convert, SmoothGlass) like the glass pages. kHudClear at alpha 0 is
// "nothing": the inside of a frame (so its inner edge is smooth too) and the ground under text without a box
// (its anti-aliased edge then fades into the game instead of the colour key's magenta).
constexpr uint8_t kHudBoxAlpha = 150;
constexpr COLORREF kHudClear = RGB(3,1,2);
int HudRadius(float s) { return std::max(3, (int)std::lround(9 * s)); }

// A module page's preview has a ground of its own (its sky and grass, or whatever is there): while a HUD draws on it, its
// see-through boxes are mixed with that ground. As see-through glass they would show the real game through the menu.
struct PreviewGround
{
    bool on = false;
    RECT box{};                     // device pixels
    std::vector<uint32_t> pixels;   // the box before the HUD was drawn
    uint32_t At(int x, int y) const { return pixels[(size_t)(y - box.top) * (box.right - box.left) + (x - box.left)]; }
} previewGround;

void PreviewBox(uint32_t* px, int width, int height, const OverlayAlpha::Glass& glass, COLORREF color)
{
    const RECT& in = previewGround.box;
    for (int y = std::max<int>(glass.top, in.top); y < std::min<int>(glass.bottom, in.bottom); y++)
        for (int x = std::max<int>(glass.left, in.left); x < std::min<int>(glass.right, in.right); x++)
        {
            const uint32_t cover = OverlayAlpha::GlassCoverage(glass, x, y), ground = previewGround.At(x, y);
            if (glass.alpha == 0) BlendPixel(px, width, height, x, y, RGB((ground >> 16) & 0xFF, (ground >> 8) & 0xFF, ground & 0xFF), cover);
            else BlendPixel(px, width, height, x, y, color, cover * glass.alpha / 255);
        }
}

void HudSmoothBox(HDC hdc, int x, int y, int w, int h, int radius, COLORREF color, uint8_t alpha)
{
    if (w <= 0 || h <= 0) return;
    if (previewGround.on)
    {
        int width = 0, height = 0;
        if (uint32_t* px = DibPixels(hdc, width, height))
        {
            POINT o{x, y};
            LPtoDP(hdc, &o, 1);
            GdiFlush();
            PreviewBox(px, width, height, {o.x, o.y, o.x + w, o.y + h, std::clamp(radius, 0, std::min(w, h) / 2), 0, alpha}, color);
            return;
        }
    }
    if (overlayAlphaError)   // the colour key only: solid boxes, nothing for the clear ones
    {
        if (alpha > 0) DrawRoundBox(hdc, x, y, w - 1, h - 1, radius, color);
        return;
    }
    int width = 0, height = 0;
    uint32_t* px = DibPixels(hdc, width, height);
    if (!px)
    {
        if (alpha > 0) DrawRoundBox(hdc, x, y, w - 1, h - 1, radius, color);
        return;
    }
    POINT o{x, y};
    LPtoDP(hdc, &o, 1);
    radius = std::clamp(radius, 0, std::min(w, h) / 2);
    const uint32_t rgb = ((uint32_t)GetRValue(color) << 16) | ((uint32_t)GetGValue(color) << 8) | GetBValue(color);
    const OverlayAlpha::Glass glass{o.x, o.y, o.x + w, o.y + h, radius, rgb, alpha};
    POINT org{};
    SetViewportOrgEx(hdc, 0, 0, &org);   // device pixels
    HardRoundBox(hdc, px, width, height, glass, color);
    SetViewportOrgEx(hdc, org.x, org.y, nullptr);
    translucentRects.push_back({glass.left, glass.top, glass.right, glass.bottom, rgb, alpha});
    glassShapes.push_back(glass);
}

// The frame of a HUD module whose Background is "Frame only" (default: the menu's accent colour): a 2 px
// rounded ring, nothing inside.
void DrawHudBorder(HDC hdc, HudElementId id, int x, int y, int w, int h, int radius)
{
    if (!HudFrameOnly(id))
        return;
    const int t = 2;
    HudSmoothBox(hdc, x, y, w, h, radius, HudColor(id, HudBorder, GlassAccent()), 255);
    HudSmoothBox(hdc, x + t, y + t, w - 2 * t, h - 2 * t, std::max(0, radius - t), kHudClear, 0);
}

// A box behind a HUD module (or one key) in `color`, see-through when its Translucent switch is on.
void FillHudBox(HDC hdc, HudElementId id, int x, int y, int w, int h, int radius, COLORREF color)
{
    HudSmoothBox(hdc, x, y, w, h, radius, color, HudSeeThrough(id) ? kHudBoxAlpha : 255);
}

struct HudPlace;
// The module's Background: its box, its frame, or (None) only the clear ground under its text.
const HudPlace& NoteHud(HudElementId id, int x, int y, int w, int h, int inX = 0, int inY = 0);   // HudLook.h
void DrawHudBox(HDC hdc, HudElementId id, int x, int y, int w, int h, int radius, COLORREF ownColor)
{
    if (id != HudElementId::Keystrokes && id != HudElementId::JavaChat) NoteHud(id, x, y, w, h);   // these: a box for each key; only the lines there are
    if (HudBoxOn(id)) FillHudBox(hdc, id, x, y, w, h, radius, HudColor(id, HudBox, ownColor));
    else if (HudFrameOnly(id)) DrawHudBorder(hdc, id, x, y, w, h, radius);
    else HudSmoothBox(hdc, x, y, w, h, 0, kHudClear, 0);
}

// The text's soft edges are made see-through only over see-through glass.
bool HudInk(HudElementId id) { return HudSeeThrough(id) && !previewGround.on; }

// HUD text: with a 1 px shadow when there is no box behind it (straight over the game); on a translucent
// box its anti-aliased edge is made see-through too (OverlayAlpha::SoftenInk).
// In the Minecraft look it is in the game's letters, `size` high with the space over and under them.
int GameTextWidth(HDC hdc, const std::wstring& text, float unit);   // HudLook.h
void GameText(HDC hdc, int x, int y, const std::wstring& text, COLORREF color, float unit, bool shaded = true);
void DrawHudText(HDC hdc, HudElementId id, int x, int y, const std::wstring& text, COLORREF color, int size)
{
    if (HudMinecraftLook()) { GameText(hdc, x, y + size / 8, text, color, size / 8.0f); return; }
    if (!HudBoxOn(id)) DrawTextSimple(hdc, x + 1, y + 1, text, RGB(25,25,25), size);
    const bool was = inkTracking;
    inkTracking = was || HudInk(id);
    DrawTextSimple(hdc, x, y, text, color, size);
    inkTracking = was;
}
void DrawHudTextCentered(HDC hdc, HudElementId id, int x, int y, int w, int h, const std::wstring& text, COLORREF color, int size)
{
    if (HudMinecraftLook()) { DrawHudText(hdc, id, x + (w - GameTextWidth(hdc, text, size / 8.0f)) / 2, y + (h - size) / 2, text, color, size); return; }
    if (!HudBoxOn(id)) DrawTextCentered(hdc, x + 1, y + 1, w, h, text, RGB(25,25,25), size);
    const bool was = inkTracking;
    inkTracking = was || HudInk(id);
    DrawTextCentered(hdc, x, y, w, h, text, color, size);
    inkTracking = was;
}

#include "HudLook.h"

double ToastClockMs();
// How far each key is lit, as far as this drawing's moment (Keystrokes.h).
const Keystrokes::Light* KeystrokeLights(const Keystrokes::Layout& layout)
{
    static Keystrokes::Light lights[7];
    static double last = 0;
    const double now = ToastClockMs();
    for (int i = 0; i < 7; ++i) lights[i].Step(IsKeyDown(layout.keys[i].key), now - last);
    last = now;
    return lights;
}
// The space bar's sign, a line, with the letters' shadow.
void DrawSpaceSign(HDC hdc, int x, int y, int w, int h, int thick, COLORREF color)
{
    const int long_ = w / 3, left = x + (w - long_) / 2, top = y + (h - 3 * thick) / 2;
    HudSmoothBox(hdc, left + thick, top + thick, long_, 2 * thick, 0, RGB(GetRValue(color) / 4, GetGValue(color) / 4, GetBValue(color) / 4), 255);
    HudSmoothBox(hdc, left, top, long_, 2 * thick, 0, color, 255);
}

Keystrokes::Layout KeystrokeLayout()
{
    const float s = keystrokesHud.scale;
    return Keystrokes::Place(std::max(10, (int)(40 * s)), std::max(2, (int)(5 * s)), keystrokesMouse);
}
// A mouse button's two lines: its name and the clicks in the last second.
std::pair<std::wstring, std::wstring> KeystrokeClicks(int key)
{
    return {key == Keystrokes::kLeft ? L"LMB" : L"RMB", std::to_wstring(key == Keystrokes::kLeft ? GetLeftCPS() : GetRightCPS())};
}

// The keys as small boxes. A pressed one fills with its colour, also without the box, and is a little smaller while it is down.
void DrawKeystrokesPixel(HDC hdc)
{
    constexpr HudElementId id = HudElementId::Keystrokes;
    const HudPen pen(hdc, id, keystrokesHud.scale);
    const auto layout = KeystrokeLayout();
    const HudPlace p = PlaceHud(id, keystrokesHud, layout.w, layout.h);
    const auto* lights = KeystrokeLights(layout);
    const COLORREF pressed = HudColor(id, HudPressed, RGB(70,150,220)), words = HudColor(id, HudText, RGB(255,255,255));
    const COLORREF frame = HudColor(id, HudBorder, kTooltipFrame);
    const int dot = pen.dot(), lit = HudSeeThrough(id) ? kHudBoxAlpha : 255;
    const auto middle = [&](const std::wstring& text, int x, int w, int y) { pen.write(text, x + (w - pen.width(text)) / 2, y, words); };
    for (int i = 0; i < layout.count; ++i)
    {
        const auto& c = layout.keys[i];
        const float level = lights[i].level;
        const int in = (int)std::lround(dot * level), x = p.x + c.x + in, y = p.y + c.y + in, w = c.w - 2 * in, h = c.h - 2 * in;
        if (HudBoxOn(id) && level > 0)
            DrawTooltipShape(hdc, x, y, w, h, dot, Keystrokes::Mix(HudColor(id, HudBox, kTooltipGround), pressed, level), frame,
                             (uint8_t)Keystrokes::Fade(HudSeeThrough(id) ? kHudBoxAlpha : kTooltipAlpha, lit, level));
        else
        {
            DrawTooltipBox(hdc, id, x, y, w, h, dot);
            const uint8_t shown = (uint8_t)Keystrokes::Fade(0, lit, level);
            if (shown && HudFrameOnly(id)) HudSmoothBox(hdc, x + dot, y + dot, w - 2 * dot, h - 2 * dot, 0, pressed, shown);
            else if (shown) DrawTooltipShape(hdc, x, y, w, h, dot, pressed, frame, shown, shown);
        }
        if (c.key == VK_SPACE) { DrawSpaceSign(hdc, x, y, w, h, dot, words); continue; }
        if (c.key > Keystrokes::kRight) { middle(std::wstring(1, (wchar_t)c.key), x, w, y + (h - pen.px(7)) / 2); continue; }
        const auto [name, clicks] = KeystrokeClicks(c.key);
        const int top = y + (h - pen.px(16)) / 2;   // two lines, 7 high each
        middle(name, x, w, top);
        middle(clicks, x, w, top + pen.px(9));
    }
    OutlineHud(hdc, id);
}

void DrawKeystrokes(HDC hdc)
{
    if (!keystrokesEnabled)
        return;
    if (HudMinecraftLook()) { DrawKeystrokesPixel(hdc); return; }

    constexpr HudElementId id = HudElementId::Keystrokes;
    const float s = keystrokesHud.scale;
    const auto layout = KeystrokeLayout();
    const HudPlace p = PlaceHud(id, keystrokesHud, layout.w, layout.h);
    const auto* lights = KeystrokeLights(layout);
    const COLORREF pressed = HudColor(id, HudPressed, RGB(70,150,220)), words = HudColor(id, HudText, RGB(255,255,255));
    const int alpha = HudSeeThrough(id) ? kHudBoxAlpha : 255, thick = std::max(1, (int)(2 * s));
    for (int i = 0; i < layout.count; ++i)
    {
        const auto& c = layout.keys[i];
        const float level = lights[i].level;
        const int in = (int)std::lround(thick * level), x = p.x + c.x + in, y = p.y + c.y + in, w = c.w - 2 * in, h = c.h - 2 * in;
        // a pressed key always shows, also without the box
        if (HudBoxOn(id) && level > 0)
            HudSmoothBox(hdc, x, y, w, h, HudRadius(s), Keystrokes::Mix(HudColor(id, HudBox, RGB(35,35,35)), pressed, level), (uint8_t)alpha);
        else
        {
            DrawHudBox(hdc, id, x, y, w, h, HudRadius(s), RGB(35,35,35));
            const int edge = HudFrameOnly(id) ? thick : 0;
            if (const uint8_t shown = (uint8_t)Keystrokes::Fade(0, alpha, level))
                HudSmoothBox(hdc, x + edge, y + edge, w - 2 * edge, h - 2 * edge, std::max(0, HudRadius(s) - edge), pressed, shown);
        }
        if (c.key == VK_SPACE) DrawSpaceSign(hdc, x, y, w, h, thick, words);
        else if (c.key <= Keystrokes::kRight)
        {
            const auto [name, clicks] = KeystrokeClicks(c.key);
            const int size = std::max(8, (int)(15 * s)), line = (int)std::lround(17 * s), top = y + (h - 2 * line) / 2;
            DrawHudText(hdc, id, x + (w - TextWidth(hdc, name, size)) / 2, top, name, words, size);
            DrawHudText(hdc, id, x + (w - TextWidth(hdc, clicks, size)) / 2, top + line, clicks, words, size);
        }
        else
        {
            const std::wstring letter(1, (wchar_t)c.key);
            const int size = std::max(10, (int)(20 * s));
            DrawHudText(hdc, id, x + (w - TextWidth(hdc, letter, size)) / 2, y + (int)(8 * s) - in, letter, words, size);
        }
    }
    if (hudEditMode && selectedHud == id)
        DrawOutline(hdc, p.x, p.y, layout.w, layout.h, RGB(80,180,255));
}


std::wstring ComboText()
{
    const auto state = MinecraftDataProvider::Combo();
    return L"Combo " + (state.available ? std::to_wstring(state.combo) : std::wstring(L"---"));
}

bool ComboVisible()
{
    const auto state = MinecraftDataProvider::Combo();
    return comboEnabled && (hudEditMode || !comboHideZero || !state.available || state.combo != 0);
}

int ComboHudWidth(HDC hdc)
{
    const float s = comboHud.scale;
    return std::max((int)(165 * s), TextWidth(hdc, ComboText(), std::max(10, (int)(17 * s))) + (int)(24 * s));
}

void DrawCombo(HDC hdc)
{
    if (!ComboVisible()) return;
    if (HudMinecraftLook())
    {
        DrawHudLines(hdc, HudElementId::Combo, comboHud, {{{ComboText(), HudColor(HudElementId::Combo, HudText, RGB(255,255,255))}}});
        return;
    }
    const float s = comboHud.scale;
    const int x = comboHud.x, y = comboHud.y;
    const int w = ComboHudWidth(hdc), h = std::max(20, (int)(32 * s));
    DrawHudBox(hdc, HudElementId::Combo, x, y, w, h, HudRadius(s), RGB(20,20,20));
    DrawHudText(hdc, HudElementId::Combo, x + (int)(12 * s), y + (int)(7 * s), ComboText(),
        HudColor(HudElementId::Combo, HudText, RGB(255,255,255)), std::max(10, (int)(17 * s)));
    if (hudEditMode && selectedHud == HudElementId::Combo) DrawOutline(hdc, x, y, w, h, RGB(80,180,255));
}

// CPS Counter (2026-12-07 author's picture): one line "[CPS: 1 - 0]", white with a dark shadow and no box. The text is
// not smoothed: smoothed edges mix with the overlay's colour key (magenta) and look pink.
std::wstring CpsText()
{
    const std::wstring counts = std::to_wstring(GetLeftCPS()) + L" - " + std::to_wstring(GetRightCPS());
    return cpsLabel ? L"[CPS: " + counts + L"]" : L"[" + counts + L"]";
}
int CpsTextSize() { return std::max(10, (int)(20 * cpsHud.scale)); }
HFONT CpsFont(int size)
{
    static std::map<int, HFONT> fonts;
    HFONT& f = fonts[size];
    if (!f) f = CreateFontW(size, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                            CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    return f;
}
int CpsPad() { return HudBoxOn(HudElementId::CPS) || HudFrameOnly(HudElementId::CPS) ? std::max(4, (int)(8 * cpsHud.scale)) : 0; }
// The drawn size (window pixels), for the hit test and the edit outline.
SIZE CpsHudSize(HDC dc)
{
    const int size = CpsTextSize(), shadow = std::max(1, size / 10), pad = CpsPad();
    HFONT old = (HFONT)SelectObject(dc, CpsFont(size));
    SIZE t{};
    const std::wstring text = CpsText();
    GetTextExtentPoint32W(dc, text.c_str(), (int)text.size(), &t);
    SelectObject(dc, old);
    return {t.cx + shadow + pad * 2, t.cy + shadow + pad * 2};
}
void DrawCPS(HDC hdc)
{
    if (!cpsEnabled)
        return;
    if (HudMinecraftLook())
    {
        DrawHudLines(hdc, HudElementId::CPS, cpsHud, {{{CpsText(), HudColor(HudElementId::CPS, HudText, RGB(255,255,255))}}});
        return;
    }
    const int x = cpsHud.x, y = cpsHud.y, size = CpsTextSize(), shadow = std::max(1, size / 10), pad = CpsPad();
    const SIZE box = CpsHudSize(hdc);
    if (HudBoxOn(HudElementId::CPS) || HudFrameOnly(HudElementId::CPS))
        DrawHudBox(hdc, HudElementId::CPS, x, y, box.cx, box.cy, HudRadius(cpsHud.scale), RGB(20,20,20));
    const std::wstring text = CpsText();
    HFONT old = (HFONT)SelectObject(hdc, CpsFont(size));
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(40,40,40));
    TextOutW(hdc, x + pad + shadow, y + pad + shadow, text.c_str(), (int)text.size());
    SetTextColor(hdc, HudColor(HudElementId::CPS, HudText, RGB(255,255,255)));
    TextOutW(hdc, x + pad, y + pad, text.c_str(), (int)text.size());
    SelectObject(hdc, old);
    if (hudEditMode && selectedHud == HudElementId::CPS)
        DrawOutline(hdc, x, y, box.cx, box.cy, RGB(80,180,255));
}


// Game icons for the HUD (Armor HUD, Resource Counter): one cache, looked up in the player's active
// resource packs (same list the Textures page shows) before the game's own textures.
template<class Cache>
void RefreshGameTextureCache(Cache& cache, uint64_t& revision)
{
    const auto current = MinecraftDataProvider::GameTextureRevision();
    if (revision == current) return;
    cache.Clear();
    revision = current;
}

ItemIcons::Cache& HudIcons()
{
    static ItemIcons::Cache icons;
    static uint64_t revision = 0;
    RefreshGameTextureCache(icons, revision);
    return icons;
}

// The client's logo mark at `size` x `size`, decoded from the full-size PNG resource (RCDATA 3 in
// myclient.rc) with a high-quality filter: the .ico only has fixed sizes, and stretching those looks rough.
bool DrawLogo(HDC hdc, int x, int y, int size)
{
    static std::map<int, ItemIcons::Icon> bySize;
    ItemIcons::Icon& icon = bySize[size];
    if (!icon.tried)
    {
        icon.tried = true;
        HMODULE module = GetModuleHandleW(nullptr);
        if (HRSRC res = FindResourceW(module, MAKEINTRESOURCEW(3), MAKEINTRESOURCEW(10)))   // 10 = RT_RCDATA
            if (HGLOBAL mem = LoadResource(module, res))
                if (const void* data = LockResource(mem))
                    ItemIcons::DecodeWicMemory(data, SizeofResource(module, res), size, size, icon.image);
    }
    if (!ItemIcons::MakeBitmap(icon))
        return false;
    ItemIcons::Draw(hdc, icon, x, y, size);
    return true;
}
// Rebuilt only when the active list changes (it is asked for several times per HUD frame).
const std::vector<std::filesystem::path>& ActiveTexturePacks()
{
    if (!texScanned) RefreshTextures();
    static std::vector<std::string> builtFor;   // each entry's text: its subpack counts too
    static size_t builtForPacks = 0;
    static std::vector<std::filesystem::path> packs;
    const auto& stack = texState.stack;
    if (builtForPacks != texState.packs.size() ||
        !std::equal(stack.begin(), stack.end(), builtFor.begin(), builtFor.end(), [](const TexturePacks::Entry& e, const std::string& text) { return e.json == text; }))
    {
        builtFor.clear();
        for (const auto& entry : stack) builtFor.push_back(entry.json);
        builtForPacks = texState.packs.size();
        packs = TexturePacks::PictureFolders(texState);
    }
    return packs;
}

SlotIcons::Cache& HudSlotIcons()
{
    static SlotIcons::Cache icons;
    static uint64_t revision = 0;
    RefreshGameTextureCache(icons, revision);
    return icons;
}
// An item's picture as the game's inventory has it, the player's texture packs first (their own picture lists too).
const ItemIcons::Icon* HudItemPicture(const std::string& item, int size)
{
    const std::wstring gameDir = MinecraftDataProvider::GameTextureDirectory();
    const auto& packs = ActiveTexturePacks();
    if (!SlotIcons::DrawnFlat(item))
        if (const auto* found = HudSlotIcons().Get(gameDir, packs, item, size)) return found;
    return HudIcons().Get(gameDir, packs, item);
}
// The same without waiting for files: one not read yet is made on another thread and `pending` is set (Shulker Preview).
// `first`: needed on screen now.
const ItemIcons::Icon* HudItemPictureLater(const std::string& item, int size, bool first, bool& pending)
{
    return HudSlotIcons().Later(MinecraftDataProvider::GameTextureDirectory(), ActiveTexturePacks(), item, size, first, pending);
}

// Armor HUD size before scaling, for drawing and for the HUD editor's hit test.
constexpr int kArmorIcon = 32;
// Between two pictures. In a row with the game's letters: wide enough for a space between two numbers of three digits.
int ArmorGap() { return HudMinecraftLook() && armorHorizontal && armorShowDurability ? 10 : 6; }
void ArmorHudSize(int& w, int& h)
{
    if (armorHorizontal)
    {
        w = 4 * kArmorIcon + 3 * ArmorGap();
        h = kArmorIcon + (armorShowDurability ? (HudMinecraftLook() ? 18 : 16) : 0);
    }
    else
    {
        w = kArmorIcon + (armorShowDurability ? 8 + (HudMinecraftLook() ? 82 : 64) : 0);   // "363/363" in the game's letters: 82
        h = 4 * kArmorIcon + 3 * ArmorGap();
    }
}

int ArmorHudWidth() { int w = 0, h = 0; ArmorHudSize(w, h); return w; }
int ArmorHudHeight() { int w = 0, h = 0; ArmorHudSize(w, h); return h; }

// Durability colour: green above half, yellow above a quarter, red below.
COLORREF ArmorColor(const MyClientFeatures::Armor& armor)
{
    if (armor.state != MyClientFeatures::Durable || armor.maximum == 0) return RGB(230,230,230);
    const unsigned percent = armor.remaining * 100 / armor.maximum;
    return percent > 50 ? RGB(110,230,110) : percent > 25 ? RGB(240,210,80) : RGB(240,90,80);
}

// Text with a 1 px dark shadow, readable straight over the game (the Armor HUD has no box).
void DrawShadowText(HDC hdc, int x, int y, const std::wstring& text, COLORREF color, int size)
{
    DrawTextSimple(hdc, x + 1, y + 1, text, RGB(25,25,25), size);
    DrawTextSimple(hdc, x, y, text, color, size);
}

// Armor icons straight over the game (no box), in a row or a column. Each icon is the item's own texture
// (active texture packs first, then the game's), an empty slot shows the game's empty-slot outline.
// Durability: the remaining points under each icon in a row, "remaining/maximum" beside it in a column.
// Red pixel-art "!!" over the top-left corner of an armor icon (dark outline so it reads on any background).
void DrawLowDurabilityMark(HDC hdc, int ix, int iy, int icon)
{
    const int p = std::max(1, icon / 16);           // one texture pixel
    const int left = ix - p, top = iy - 2 * p;        // sticks out of the icon a little, like the game's badges
    const auto fill = [&](int px, int py, int pw, int ph, COLORREF color)
    {
        const RECT r{left + px * p, top + py * p, left + (px + pw) * p, top + (py + ph) * p};
        HBRUSH b = CreateSolidBrush(color);
        FillRect(hdc, &r, b);
        DeleteObject(b);
    };
    for (int mark = 0; mark < 2; mark++)
    {
        const int mx = mark * 3;                     // two marks, 3 texture pixels apart
        fill(mx, 0, 4, 7, RGB(60,8,8));              // outline of the bar
        fill(mx, 6, 4, 4, RGB(60,8,8));              // outline of the dot
        fill(mx + 1, 1, 2, 4, RGB(240,60,55));       // bar
        fill(mx + 1, 1, 1, 4, RGB(255,120,110));     // light edge
        fill(mx + 1, 7, 2, 2, RGB(240,60,55));       // dot
    }
}

void DrawCounterRowBackground(HDC hdc, HudElementId id, int x, int y, int contentW, int h, float s, bool filled, bool translucent);

void DrawArmor(HDC hdc)
{
    if (!armorHudEnabled)
        return;

    const float s = armorHud.scale;
    int x = armorHud.x;
    int y = armorHud.y;
    const int icon = std::max(8, (int)(kArmorIcon * s));
    const int gap = std::max(2, (int)(ArmorGap() * s));
    const int textSize = std::max(9, (int)(13 * s));

    const std::wstring gameDir = MinecraftDataProvider::GameTextureDirectory();

    const HudPen pen(hdc, HudElementId::Armor, s);
    if (HudMinecraftLook())
    {
        int w = 0, h = 0;
        ArmorHudSize(w, h);
        const int padX = pen.px(5), padY = pen.px(4);
        const HudPlace p = PlaceHud(HudElementId::Armor, armorHud, (int)(w * s) + 2 * padX, (int)(h * s) + 2 * padY, padX, padY);
        DrawTooltipBox(hdc, HudElementId::Armor, p.x, p.y, p.w, p.h, pen.dot());
        x = p.x + padX;
        y = p.y + padY;
    }
    else
    {
        int w = 0, h = 0;
        ArmorHudSize(w, h);
        DrawCounterRowBackground(hdc, HudElementId::Armor, x, y, (int)(w * s), (int)(h * s), s, HudBoxOn(HudElementId::Armor),
                                 HudSeeThrough(HudElementId::Armor));
    }

    const char* emptySlots[4] = {"empty_armor_slot_helmet", "empty_armor_slot_chestplate", "empty_armor_slot_leggings", "empty_armor_slot_boots"};
    const wchar_t* labels[4] = {L"HEAD", L"CHEST", L"LEGS", L"FEET"};
    for (unsigned slot = 0; slot < 4; slot++)
    {
        const int ix = armorHorizontal ? x + (int)slot * (icon + gap) : x;
        const int iy = armorHorizontal ? y : y + (int)slot * (icon + gap);
        const auto armor = MinecraftDataProvider::GetArmor(slot);
        std::string item = MinecraftDataProvider::GetArmorItem(slot);
        if (item.empty()) item = emptySlots[slot];
        // No word ("HEAD", ...) when the picture is missing (r57-test12 request): the slot just stays empty.
        const ItemIcons::Icon* found = HudItemPicture(item, icon);
        HudIconDiag(gameDir, item, found);
        if (found)
            ItemIcons::Draw(hdc, *found, ix, iy, icon);
        (void)labels;

        if (!armorShowDurability || armor.state != MyClientFeatures::Durable)
            continue;
        if (armor.maximum > 0 && armor.remaining * 5 < armor.maximum)   // under 20% left
            DrawLowDurabilityMark(hdc, ix, iy, icon);
        if (HudMinecraftLook())
        {
            const COLORREF ink = HudColor(HudElementId::Armor, HudText, ArmorColor(armor));
            const std::wstring left = std::to_wstring(armor.remaining);
            if (armorHorizontal) pen.write(left, ix + (icon - pen.width(left)) / 2, iy + icon + pen.px(1), ink);
            else pen.write(left + L"/" + std::to_wstring(armor.maximum), ix + icon + pen.px(4), iy + (icon - pen.px(7)) / 2, ink);
        }
        else if (armorHorizontal)
        {
            // One digit per cell of the font's own digit width, so every number spaces like "555" (author
            // 2026-12-15: "40" and "48" touched while the next digit stood apart).
            const std::wstring text = std::to_wstring(armor.remaining);
            const int cell = std::max(1, TextWidth(hdc, L"0", textSize));
            int tx = ix + (icon - cell * (int)text.size()) / 2;
            for (const wchar_t digit : text)
            {
                const std::wstring one(1, digit);
                DrawShadowText(hdc, tx + (cell - TextWidth(hdc, one, textSize)) / 2, iy + icon, one,
                               HudColor(HudElementId::Armor, HudText, ArmorColor(armor)), textSize);
                tx += cell;
            }
        }
        else
        {
            DrawShadowText(hdc, ix + icon + (int)(8 * s), iy + (icon - textSize) / 2 - 1,
                           std::to_wstring(armor.remaining) + L"/" + std::to_wstring(armor.maximum),
                           HudColor(HudElementId::Armor, HudText, ArmorColor(armor)), textSize);
        }
    }

    OutlineHud(hdc, HudElementId::Armor);
}

// Resource Counter size before scaling, for drawing and for the HUD editor's hit test.
constexpr int kResourceIcon = 24, kResourceGap = 4;
int ResourceHudWidth() { return kResourceIcon + 8 + 96; }
int ResourceHudHeight() { return 4 * kResourceIcon + 3 * kResourceGap; }

// Optional dark box behind one counter row (icon + text), so it reads on bright ground.
// Optional dark box behind one counter row (icon + text), so it reads on bright ground. `translucent`:
// the box lets the game show through (about 60% dark); its icon and text stay solid.
constexpr COLORREF kCounterBoxColor = RGB(14,14,18);
constexpr uint8_t kCounterBoxAlpha = 150;
// `filled` false: the frame (Frame only) or only the clear ground under the text (None).
HudElement* GetHudElement(HudElementId id);
void DrawCounterRowBackground(HDC hdc, HudElementId id, int x, int y, int contentW, int h, float s, bool filled, bool translucent)
{
    const int padX = std::max(2, (int)(5 * s)), padY = std::max(1, (int)(2 * s));
    const int bx = x - padX, by = y - padY, bw = contentW + 2 * padX + 1, bh = h + 2 * padY + 1;
    const int radius = HudRadius(s);
    if (const HudElement* at = GetHudElement(id)) NoteHudPart(id, *at, bx, by, bw, bh, y == at->y);
    if (filled)
        HudSmoothBox(hdc, bx, by, bw, bh, radius, HudColor(id, HudBox, kCounterBoxColor), translucent ? kCounterBoxAlpha : 255);
    else if (HudFrameOnly(id))
        DrawHudBorder(hdc, id, bx, by, bw, bh, radius);
    else
        HudSmoothBox(hdc, bx, by, bw, bh, 0, kHudClear, 0);
}

// True while any translucent box is switched on: the overlay then uses per-pixel alpha
// (UpdateLayeredWindow) instead of the colour key. Off = the lighter colour-key path, as before.
bool GlassModsShown();   // the Mods page (glass panel); defined with it
bool GlassPageShown();   // any glass page (Mods, Closet)

// Health Warning: "3.5 hearts" for health points (1 = half a heart).
std::wstring HeartsText(int points)
{
    const std::wstring hearts = std::to_wstring(points / 2) + (points % 2 ? L".5" : L"");
    return Lang::English() ? hearts + (points == 2 ? L" heart" : L" hearts") : L"ハート " + hearts + L" 個";
}

ULONGLONG healthWarningPreviewUntil = 0;   // the Preview button shows the glow until then

// How strong the edge glow is this frame (0 = none): stronger the lower your health, beating if Pulse is on.
uint8_t HealthWarningAlpha()
{
    const ULONGLONG now = GetTickCount64();
    float low = 0;   // 0..1: just at the threshold .. half a heart
    if (now < healthWarningPreviewUntil)
        low = 0.5f;
    else
    {
        int points = 0;
        if (!healthWarningEnabled || hudEditMode || !MinecraftDataProvider::IsInWorld() ||
            !MinecraftDataProvider::GetPlayerHealth(points) || points <= 0 || points > healthWarningAt)
            return 0;
        low = healthWarningAt > 1 ? (float)(healthWarningAt - points) / (healthWarningAt - 1) : 1.0f;
    }
    float level = healthWarningStrength / 100.0f * (0.6f + 0.4f * low);
    if (healthWarningPulse)
    {
        const float period = 1100.0f - 550.0f * low;   // ms per beat
        const float phase = std::fmod((float)now, period) / period;
        level *= 0.65f + 0.35f * (0.5f + 0.5f * std::cos(phase * 6.2831853f));
    }
    const int alpha = (int)(level * 230.0f) / 6 * 6;   // in steps: fewer whole-picture updates while it beats
    return (uint8_t)std::clamp(alpha, 0, 255);
}

bool OverlayAlphaWanted()
{
    if (overlayAlphaError)   // refused once: stay on the colour key (solid boxes) until the HUD restarts
        return false;
    if (menuOpen && !hudEditMode && selectedCategory == MenuCategory::Home)
        return true;   // the home screen's ring and dim
    if (menuOpen && GlassPageShown())
        return true;   // the glass pages
    // The HUD's boxes and frames: their round corners are smoothed and the ground under text without a
    // box is clear (HudSmoothBox), which needs per-pixel alpha.
    if (!hudEditMode && !MinecraftDataProvider::IsInWorld())
        return false;   // no HUD outside a world
    return comboEnabled || keystrokesEnabled || cpsEnabled || fpsEnabled || pingEnabled || armorHudEnabled || arrowCounterEnabled ||
           resourceCounterEnabled || featureListEnabled || (tabListEnabled && tabListShown) || HiveStatsShown() || dayTimerEnabled || blockDetailsEnabled || coordinatesEnabled || potionEffectsEnabled || inventoryHudEnabled || timerEnabled || packDisplayEnabled || javaChatEnabled ||
           (debugMenuEnabled && debugScreenShown) || healthWarningEnabled || GetTickCount64() < healthWarningPreviewUntil;
}

// One row per resource straight over the game (no box): the item's own icon (active texture packs first,
// then the game's), its name and how many you carry. Without an icon only the text is shown.
void DrawResources(HDC hdc)
{
    if (!resourceCounterEnabled)
        return;

    MyClientResources::Counts counts{};
    const bool known = MinecraftDataProvider::GetResources(counts);

    struct Row { const wchar_t* name; const char* item; uint32_t value; COLORREF color; };
    const Row rows[] =
    {
        { L"Iron",    "iron_ingot", counts.iron,    RGB(215,215,215) },
        { L"Gold",    "gold_ingot", counts.gold,    RGB(255,205,70)  },
        { L"Diamond", "diamond",    counts.diamond, RGB(90,235,235)  },
        { L"Emerald", "emerald",    counts.emerald, RGB(85,225,110)  }
    };

    if (HudMinecraftLook())
    {
        std::vector<HudCounterRow> lines;
        for (const Row& row : rows)
            lines.push_back({row.item, std::wstring(row.name) + L"  " + (known ? std::to_wstring(row.value) : std::wstring(L"---")),
                             HudColor(HudElementId::Resources, HudText, row.color)});
        DrawHudCounters(hdc, HudElementId::Resources, resourceHud, lines, resourceBackground, resourceTranslucent);
        return;
    }

    const float s = resourceHud.scale;
    const int x = resourceHud.x;
    const int y = resourceHud.y;
    const int icon = std::max(8, (int)(kResourceIcon * s));
    const int gap = std::max(1, (int)(kResourceGap * s));
    const int textSize = std::max(9, (int)(15 * s));
    const std::wstring gameDir = MinecraftDataProvider::GameTextureDirectory();

    for (int i = 0; i < 4; i++)
    {
        const int rowY = y + i * (icon + gap);
        const ItemIcons::Icon* found = HudItemPicture(rows[i].item, icon);
        HudIconDiag(gameDir, rows[i].item, found);
        int textX = found ? x + icon + (int)(8 * s) : x;
        const std::wstring label = std::wstring(rows[i].name) + L"  " +
            (known ? std::to_wstring(rows[i].value) : std::wstring(L"---"));
        DrawCounterRowBackground(hdc, HudElementId::Resources, x, rowY, textX - x + TextWidth(hdc, label, textSize), icon, s,
                                     resourceBackground, resourceTranslucent);
        if (found)
            ItemIcons::Draw(hdc, *found, x, rowY, icon);
        DrawShadowText(hdc, textX, rowY + (icon - textSize) / 2 - 1, label, HudColor(HudElementId::Resources, HudText, rows[i].color),
                       textSize);
    }

    OutlineHud(hdc, HudElementId::Resources);
}


std::vector<std::wstring> EnabledFeatureNames();   // defined with the feature list below

void DrawFeatureList(HDC hdc)
{
    if (!featureListEnabled)
        return;

    const auto names = EnabledFeatureNames();
    if (HudMinecraftLook())
    {
        std::vector<HudLine> lines;
        for (const auto& name : names) lines.push_back({{name, HudColor(HudElementId::FeatureList, HudText, RGB(255,255,255))}});
        if (lines.empty()) lines.push_back({{L"(no features on)", HudColor(HudElementId::FeatureList, HudText, RGB(168,168,168))}});
        DrawHudLines(hdc, HudElementId::FeatureList, featureListHud, lines);
        return;
    }

    const float s = featureListHud.scale;
    const int x = featureListHud.x;
    const int y = featureListHud.y;
    const int rowH = std::max(18, (int)(26 * s));
    const int w = std::max(110, (int)(170 * s));
    const int count = std::max(1, (int)names.size());
    const int h = rowH * count;
    DrawHudBox(hdc, HudElementId::FeatureList, x, y, w, h, HudRadius(s), RGB(20,20,20));

    if (names.empty())
    {
        DrawHudText(hdc, HudElementId::FeatureList, x + (int)(10 * s), y + (int)(4 * s), L"(no features on)", HudColor(HudElementId::FeatureList, HudText, RGB(170,170,170)), std::max(10, (int)(15 * s)));
    }

    for (size_t i = 0; i < names.size(); i++)
    {
        const int ry = y + (int)i * rowH;
        DrawHudText(hdc, HudElementId::FeatureList, x + (int)(10 * s), ry + (int)(4 * s), names[i], HudColor(HudElementId::FeatureList, HudText, CurrentTheme().text), std::max(10, (int)(15 * s)));
    }

    if (hudEditMode && selectedHud == HudElementId::FeatureList)
        DrawOutline(hdc, x, y, w, h, RGB(80,180,255));
}


// Shulker Preview: only the hover popup below (no panel on the HUD; it stays hidden until a shulker box is hovered).

// The box's dye colour (0xRRGGBB); an undyed box is the shulker's own purple.
uint32_t ShulkerColor(const std::string& box)
{
    static const std::pair<const char*, uint32_t> dyes[] = {
        {"light_blue", 0x3AB3DA}, {"light_gray", 0x9D9D97}, {"silver", 0x9D9D97}, {"white", 0xF9FFFE},
        {"orange", 0xF9801D}, {"magenta", 0xC74EBD}, {"yellow", 0xFED83D}, {"lime", 0x80C71F},
        {"pink", 0xF38BAA}, {"gray", 0x474F52}, {"cyan", 0x169C9C}, {"purple", 0x8932B8},
        {"blue", 0x3C44AA}, {"brown", 0x835432}, {"green", 0x5E7C16}, {"red", 0xB02E26}, {"black", 0x1D1D21},
    };
    for (const auto& [name, rgb] : dyes)
        if (box.rfind(name, 0) == 0)
            return rgb;
    return 0x976997;
}

// `rgb` mixed into a vanilla GUI grey: amount 0 = grey, 1 = the dye colour.
COLORREF ShulkerMix(uint32_t rgb, int grey, float amount)
{
    const uint32_t mixed = MyClientShulker::MixRgb(rgb, grey, amount);
    return RGB((mixed >> 16) & 0xFF, (mixed >> 8) & 0xFF, mixed & 0xFF);
}

std::string WideToUtf8(const std::wstring& text);
// Items / blocks the icon lookup found no picture for, and the packs it looked in (icons_scan.txt next to the HUD),
// rewritten when the list grows. `who` names the feature.
void WriteIconScan(const SlotIcons::Cache& cache, const wchar_t* who, size_t& written)
{
    const auto& misses = cache.Misses();
    if (misses.size() == written) return;
    written = misses.size();
    static std::map<std::wstring, std::string> parts;
    std::string text = cache.Notes() + "Looked in:\r\n";
    for (const auto& root : cache.Roots()) text += "  " + WideToUtf8(root.wstring()) + "\r\n";
    text += "No picture (" + std::to_string(misses.size()) + "):\r\n";
    for (const auto& line : misses) text += "  " + line + "\r\n";
    parts[who] = text;
    if (FILE* f = _wfopen((GetExecutableDirectory() + L"\\icons_scan.txt").c_str(), L"wb"))
    {
        for (const auto& [name, body] : parts)
        {
            const std::string head = "== " + WideToUtf8(name) + " ==\r\n";
            fwrite(head.data(), 1, head.size(), f);
            fwrite(body.data(), 1, body.size(), f);
        }
        fclose(f);
    }
}

// Shulker hover popup: while the mouse rests on a shulker box in an inventory / container screen,
// the box is drawn next to the cursor the way the game shows it when opened: its 9x3 slots with the
// item icons (the game's own textures, blocks as 3D cubes) and stack counts. Part of Shulker Preview.
// Item Counter: while Alt is held over an item in an inventory / container screen, a tooltip like the game's:
// the item's name, then "64 [inventory] + 64 [shulker boxes] + 512 [chest] = 640 (10 stacks)".
void DrawItemCounterBox(HDC hdc, const MyClientItemCount::Shared& data, POINT cursor, int width, int height);
void DrawItemCounter(HDC hdc, int width, int height)
{
    if (!itemCounterEnabled || menuOpen || hudEditMode || !overlayWindow)
        return;
    MyClientItemCount::Shared data{};
    if (!MinecraftDataProvider::GetItemCount(data))
        return;
    POINT cursor{};
    if (!GetCursorPos(&cursor) || !ScreenToClient(overlayWindow, &cursor))
        return;
    DrawItemCounterBox(hdc, data, cursor, width, height);
}

void DrawItemCounterBox(HDC hdc, const MyClientItemCount::Shared& data, POINT cursor, int width, int height)
{
    const int p = std::max(1, (int)std::lround(2 * shulkerHud.scale));   // one GUI pixel, like Shulker Preview
    const bool minecraft = HudMinecraftLook();
    const int font = minecraft ? 7 * p : 10 * p, icon = 9 * p, pad = minecraft ? 5 * p : 4 * p;
    const auto textWidth = [&](const std::wstring& str)
    {
        if (minecraft) return str.empty() ? 0 : DrawJavaChatLine(hdc, str, 0, 0, INT_MAX, 0, (float)p, 255, false);
        HFONT old = (HFONT)SelectObject(hdc, UiFont(font));
        SIZE extent{};
        GetTextExtentPoint32W(hdc, str.c_str(), (int)str.size(), &extent);
        SelectObject(hdc, old);
        return (int)extent.cx;
    };
    const auto text = [&](int x, int y, const std::wstring& str, COLORREF color)
    {
        if (minecraft) return GameText(hdc, x, y, str, color, (float)p);
        HFONT old = (HFONT)SelectObject(hdc, UiFont(font));
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(40,40,40));
        TextOutW(hdc, x + p / 2 + 1, y + p / 2 + 1, str.c_str(), (int)str.size());   // the game's text shadow
        SetTextColor(hdc, color);
        TextOutW(hdc, x, y, str.c_str(), (int)str.size());
        SelectObject(hdc, old);
    };

    // The second line as pieces: a number / sign, or an icon (item id without "minecraft:").
    struct Piece { std::wstring text; const char* icon; };
    std::vector<Piece> pieces;
    const auto number = [](uint64_t n) { return std::to_wstring(n); };
    pieces.push_back({number(data.inventory), nullptr});
    pieces.push_back({L"", "bundle"});
    pieces.push_back({L" + " + number(data.shulkers), nullptr});
    pieces.push_back({L"", "purple_shulker_box"});
    if (data.hasContainer)
    {
        pieces.push_back({L" + " + number(data.container), nullptr});
        pieces.push_back({L"", "chest"});
    }
    const uint64_t total = (uint64_t)data.inventory + data.shulkers + (data.hasContainer ? data.container : 0);
    std::wstring tail = L" = " + number(total);
    if (itemCounterStacks)
    {
        const uint32_t stacks = MyClientItemCount::Stacks(total, data.maxStack);
        tail += L" (" + std::to_wstring(stacks) + (stacks == 1 ? L" stack)" : L" stacks)");
    }
    pieces.push_back({tail, nullptr});

    const int gap = p;
    int lineW = 0;
    for (const auto& piece : pieces) lineW += piece.icon ? icon + 2 * gap : textWidth(piece.text);
    const std::wstring title = Utf8ToWide(data.name);
    const int w = std::max(lineW, textWidth(title)) + 2 * pad;
    const int lineH = font + (minecraft ? 4 : 2) * p;
    const int h = minecraft ? lineH + font + 2 * pad : 2 * lineH + 2 * pad;

    int x = cursor.x + 18, y = cursor.y - h - 6;   // above-right of the pointer, like the game's tooltip
    if (x + w > width) x = cursor.x - 18 - w;
    if (y < 0) y = cursor.y + 22;
    x = std::max(0, std::min(x, width - w));
    y = std::max(0, std::min(y, height - h));

    // The game's tooltip: near-black purple with a purple frame.
    const auto fill = [&](int fx, int fy, int fw, int fh, COLORREF color)
    {
        const RECT r{fx, fy, fx + fw, fy + fh};
        HBRUSH brush = CreateSolidBrush(color);
        FillRect(hdc, &r, brush);
        DeleteObject(brush);
    };
    if (minecraft) DrawTooltipShape(hdc, x, y, w, h, p, kTooltipGround, kTooltipFrame, kTooltipAlpha);
    else
    {
        fill(x, y, w, h, RGB(16,1,16));
        fill(x + p, y + p, w - 2 * p, p, RGB(56,10,110));
        fill(x + p, y + h - 2 * p, w - 2 * p, p, RGB(40,4,80));
        fill(x + p, y + p, p, h - 2 * p, RGB(56,10,110));
        fill(x + w - 2 * p, y + p, p, h - 2 * p, RGB(40,4,80));
    }

    text(x + pad, y + pad, title, RGB(255,255,255));

    const std::wstring gameDir = MinecraftDataProvider::GameTextureDirectory();
    auto& icons = HudIcons();
    static SlotIcons::Cache slotIcons;
    static uint64_t revision = 0;
    RefreshGameTextureCache(slotIcons, revision);
    const auto& activePacks = ActiveTexturePacks();
    int cx = x + pad;
    const int ly = y + pad + lineH;
    for (const auto& piece : pieces)
    {
        if (!piece.icon)
        {
            text(cx, ly, piece.text, RGB(255,255,255));
            cx += textWidth(piece.text);
            continue;
        }
        const int ix = cx + gap, iy = ly + (font - icon) / 2 + (minecraft ? 0 : p);
        if (const ItemIcons::Icon* found = slotIcons.Get(gameDir, activePacks, piece.icon, icon))
            ItemIcons::Draw(hdc, *found, ix, iy, icon);
        else if (const ItemIcons::Icon* other = icons.Get(gameDir, activePacks, piece.icon))
            ItemIcons::Draw(hdc, *other, ix, iy, icon);
        else
            text(ix, ly, std::wstring(1, (wchar_t)std::toupper((unsigned char)piece.icon[0])), RGB(200,200,200));
        cx += icon + 2 * gap;
    }
}

// Shulker Preview's popup, 176 x 79 GUI pixels of p pixels each, with its top-left at (x, y).
// Width of a line in the game's pixel font (textures/font/default8.png) at `scale`, from the first lit pixel to the last.
const PixelFont::Letter& PixelLetterOf(const ItemIcons::Image& atlas, wchar_t ch);
int PixelFontWidth(std::wstring_view line, float scale)
{
    const auto& atlas = JavaChatFont();
    if (!atlas.w) return 0;
    int width = 0;
    for (const wchar_t ch : line)
        width += std::max(1, int((ch < 33 || ch >= 127 ? 4 : PixelLetterOf(atlas, ch).width + 1) * scale));
    return std::max(0, width - std::max(1, int(scale)));
}

// One stack in its slot as the game draws it, 16 x 16 game pixels at (x, y), `unit` screen pixels each: the item's picture
// (enchanted: the moving purple glint, one sweep every 3 seconds) or the first letters of its id, and the count.
// `pending`: do not wait for a picture that is not read yet; the slot stays empty and it is set.
void DrawStack(HDC hdc, const char* name, int count, bool glint, int x, int y, float unit, COLORREF letters, COLORREF ink,
               bool* pending = nullptr)
{
    const auto px = [unit](int n) { return (int)std::lround(n * unit); };
    const auto text = [hdc](int tx, int ty, const std::wstring& str, COLORREF color, int size)
    {
        HFONT old = (HFONT)SelectObject(hdc, UiFont(size));
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, color);
        TextOutW(hdc, tx, ty, str.c_str(), (int)str.size());
        SelectObject(hdc, old);
    };
    const int size = px(16);
    bool later = false;
    const ItemIcons::Icon* picture = pending ? HudItemPictureLater(name, size, true, later) : HudItemPicture(name, size);
    static size_t scanned = 0;
    WriteIconScan(HudSlotIcons(), L"Shulker Preview, Inventory HUD", scanned);
    if (later)
    {
        *pending = true;
        return;
    }
    if (picture && glint)
        ItemIcons::DrawGlinted(hdc, *picture, x, y, size, (float)(GetTickCount64() % 3000) / 3000.0f);
    else if (picture)
        ItemIcons::Draw(hdc, *picture, x, y, size);
    else
    {
        // No picture in the game's files: the first letters of the id.
        std::wstring shortName;
        for (const char* c = name; *c && shortName.size() < 3; ++c)
            if (*c != '_') shortName += (wchar_t)std::toupper((unsigned char)*c);
        text(x + px(1), y + px(4), shortName, letters, std::max(7, px(7)));
    }
    if (count <= 1) return;
    // The game's stack count: with a dark shadow, in the slot's bottom-right corner, in the game's font for its language
    // (user, 2026-12-12): its pixel font, or its smooth one in Japanese, Korean and Chinese.
    const std::wstring number = Utf8ToWide(BlockLook::CountText((uint32_t)count));   // over 999 only for a chest added up
    if (MyClientGameLanguage::PixelDigits(MinecraftDataProvider::GameLanguageCurrent()) && JavaChatFont().w)
    {
        // The digits end on the item's last column and row, their shadow on the slot's edge (measured on the game's own screen,
        // 2026-12-23: one pixel further right and down they were cut off by the next slot).
        const int tx = x + size - PixelFontWidth(number, unit);
        DrawJavaChatLine(hdc, number, tx, y + size - px(7), tx + size * 2, px(9), unit, 255, true, ink);
        return;
    }
    const int font = std::max(8, px(8));
    HFONT old = (HFONT)SelectObject(hdc, UiFont(font));
    SIZE extent{};
    GetTextExtentPoint32W(hdc, number.c_str(), (int)number.size(), &extent);
    SelectObject(hdc, old);
    const int tx = x + size + px(1) - (int)extent.cx, ty = y + size + px(2) - font;
    text(tx + px(1), ty + px(1), number, RGB(63,63,63), font);
    text(tx, ty, number, ink, font);
}

// True when pictures are still being read (their slots are empty until then).
bool PaintShulkerPopup(HDC hdc, int x, int y, int p, const MyClientShulker::HoverBox& box)
{
    bool pending = false;
    // "light_blue_shulker_box" -> "Light Blue Shulker Box"
    std::wstring title;
    bool wordStart = true;
    for (const char* c = box.name; *c; ++c)
    {
        wchar_t ch = (*c == '_') ? L' ' : (wchar_t)(unsigned char)*c;
        if (wordStart && ch >= L'a' && ch <= L'z') ch = (wchar_t)(ch - L'a' + L'A');
        wordStart = ch == L' ';
        title += ch;
    }
    if (title == L"Undyed Shulker Box") title = L"Shulker Box";

    const auto fill = [&](int gx, int gy, int gw, int gh, COLORREF color)
    {
        const RECT r{x + gx * p, y + gy * p, x + (gx + gw) * p, y + (gy + gh) * p};
        HBRUSH brush = CreateSolidBrush(color);
        FillRect(hdc, &r, brush);
        DeleteObject(brush);
    };
    const auto text = [&](int px, int py, const std::wstring& str, COLORREF color, int size)
    {
        HFONT old = (HFONT)SelectObject(hdc, UiFont(size));
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, color);
        TextOutW(hdc, px, py, str.c_str(), (int)str.size());
        SelectObject(hdc, old);
    };
    // Panel: the game's bevelled window (black rim with cut corners, light top-left, dark bottom-right),
    // tinted with the box's colour.
    const uint32_t dye = ShulkerColor(box.name);
    const COLORREF face = ShulkerMix(dye, 0xC6, 0.30f);
    const COLORREF light = ShulkerMix(dye, 0xFF, 0.15f);
    const COLORREF dark = ShulkerMix(dye, 0x55, 0.35f);
    fill(2, 0, 172, 1, RGB(0,0,0));            // rim
    fill(2, 78, 172, 1, RGB(0,0,0));
    fill(0, 2, 1, 75, RGB(0,0,0));
    fill(175, 2, 1, 75, RGB(0,0,0));
    fill(1, 1, 1, 1, RGB(0,0,0));
    fill(174, 1, 1, 1, RGB(0,0,0));
    fill(1, 77, 1, 1, RGB(0,0,0));
    fill(174, 77, 1, 1, RGB(0,0,0));
    fill(2, 1, 172, 77, face);
    fill(1, 2, 174, 75, face);
    fill(2, 1, 171, 2, light);                 // light top / left edge
    fill(1, 2, 2, 74, light);
    fill(3, 76, 171, 2, dark);                 // dark bottom / right edge
    fill(173, 3, 2, 74, dark);
    fill(173, 1, 1, 2, face);                  // the corners where the two edges meet stay plain
    fill(2, 76, 1, 1, face);

    if (HudMinecraftLook()) GameText(hdc, x + 8 * p, y + 6 * p, title, RGB(64,64,64), (float)p, false);
    else text(x + 8 * p, y + 5 * p, title, RGB(64,64,64), 9 * p);

    for (uint32_t i = 0; i < MyClientShulker::Slots; i++)
    {
        const int gx = 7 + (int)(i % 9) * 18;
        const int gy = 17 + (int)(i / 9) * 18;
        fill(gx, gy, 18, 18, RGB(139,139,139));     // slot: dark top-left, white bottom-right
        fill(gx, gy, 17, 1, RGB(55,55,55));
        fill(gx, gy, 1, 17, RGB(55,55,55));
        fill(gx + 1, gy + 17, 17, 1, RGB(255,255,255));
        fill(gx + 17, gy + 1, 1, 17, RGB(255,255,255));
        fill(gx + 17, gy, 1, 1, RGB(139,139,139));
        fill(gx, gy + 17, 1, 1, RGB(139,139,139));
    }
    for (uint32_t i = 0; i < MyClientShulker::Slots; i++)   // over all slots, like the game's own layers
    {
        const int gx = 7 + (int)(i % 9) * 18;
        const int gy = 17 + (int)(i / 9) * 18;
        const auto& slot = box.slots[i];
        if (!slot.count)
            continue;
        char name[sizeof(slot.name) + 1] = {};
        std::memcpy(name, slot.name, sizeof(slot.name));
        DrawStack(hdc, name, slot.count, MyClientShulker::Glints(box, (int)i), x + (gx + 1) * p, y + (gy + 1) * p, (float)p,
                  RGB(40,40,40), RGB(255,255,255), &pending);
    }
    return pending;
}



bool InGameDrawingUsable(int width, int height);

// The DLL's cursor picture (CursorSpriteChannel.h) for the current game, nullptr when that DLL does not offer it.
MyClientCursorSprite::Header* CursorSprite()
{
    static MyClientCursorSprite::Channel channel;
    static DWORD openedFor = 0;
    static ULONGLONG lastTry = 0;
    const DWORD pid = MinecraftDataProvider::GamePid();
    if (!pid) return nullptr;
    if (!channel.Data() || openedFor != pid)
    {
        const ULONGLONG now = GetTickCount64();
        if (now - lastTry < 2000) return nullptr;
        lastTry = now;
        if (!channel.Open(pid, false)) return nullptr;
        openedFor = pid;
    }
    return channel.Data();
}

// The hovered box and its size, when Shulker Preview should show one now.
struct ShulkerHoverNow { MyClientShulker::HoverBox box{}; int p = 1, w = 0, h = 0; };
int shulkerPixel = 0;                 // the last popup's p, 0 = none yet (PrepareShulkerPictures)
uint64_t shulkerPicturesCame = 0;     // counts the passes that brought pictures made on the other thread
bool CurrentShulkerHover(ShulkerHoverNow& now)
{
    if (!shulkerEnabled || menuOpen || hudEditMode || !overlayWindow) return false;
    uint32_t gameGuiScale100 = 0;
    if (!MinecraftDataProvider::GetShulkerHover(now.box, &gameGuiScale100)) return false;
    // One GUI pixel of the game's container screen; the layout below is in those pixels (chest/shulker screen).
    // The game's own GUI scale when the DLL sends it, so the slots are as big as the game's.
    // The game's scale is in physical pixels; this DPI-unaware HUD is stretched by the display scale (125% -> 1.25).
    double displayScale = 1.0;
    if (POINT unused{}; !OverlayClientFromPhysical(POINT{0, 0}, unused, &displayScale)) displayScale = 1.0;
    now.p = MyClientShulker::GuiPixel(gameGuiScale100, shulkerHud.scale, static_cast<float>(displayScale));
    now.w = 176 * now.p;
    now.h = 79 * now.p;
    shulkerPixel = now.p;
    return true;
}

// In-game drawing: the popup goes to the DLL as its own picture, which the DLL puts at the cursor on every game
// frame (2026-12-12 author report: drawn into the HUD picture it trailed the mouse at the HUD's ~60 pictures a
// second; Odersō's follows smoothly). Drawn again when the box or the size changes, for the moving glint, when a picture it
// waits for has been read, and every 250 ms (a texture pack switched). False when the DLL cannot show it (the HUD draws it).
bool UpdateShulkerSprite(const ShulkerHoverNow& hover, int width, int height)
{
    MyClientCursorSprite::Header* sprite = CursorSprite();
    if (!sprite || !InGameDrawingUsable(width, height) || (uint32_t)hover.w > MyClientCursorSprite::MaxWidth ||
        (uint32_t)hover.h > MyClientCursorSprite::MaxHeight)
        return false;
    static uint64_t drawnKey = 0;
    static int drawnP = 0;
    static ULONGLONG drawnAt = 0;
    static bool drawnPending = false;
    static uint64_t drawnCame = 0;
    const ULONGLONG now = GetTickCount64();
    const uint64_t key = MyClientCursorSprite::Key(&hover.box, sizeof(hover.box));
    if (key == drawnKey && hover.p == drawnP && !(drawnPending && drawnCame != shulkerPicturesCame) && now - drawnAt < (hover.box.glint ? 16u : 250u) && sprite->hudAt != 0)
    {
        MyClientCursorSprite::Touch(sprite, now);
        return true;
    }
    const int w = hover.w, h = hover.h;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap = dc ? CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    const bool ok = dc && bitmap && bits;
    if (ok)
    {
        HGDIOBJ old = SelectObject(dc, bitmap);
        const RECT all{0, 0, w, h};
        HBRUSH transparent = CreateSolidBrush(RGB(255,0,255));
        FillRect(dc, &all, transparent);
        DeleteObject(transparent);
        drawnPending = PaintShulkerPopup(dc, 0, 0, hover.p, hover.box);
        drawnCame = shulkerPicturesCame;
        GdiFlush();
        auto* px = static_cast<uint32_t*>(bits);
        OverlayAlpha::Convert(px, w, h, {});
        MyClientCursorSprite::Write(sprite, px, (uint32_t)w, (uint32_t)h, (uint32_t)hover.p, key, now);
        SelectObject(dc, old);
        drawnKey = key; drawnP = hover.p; drawnAt = now;
    }
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
    return ok;
}

// Every pass of the main loop, right after the game's data is read: a newly hovered box gets its picture at once (the
// DLL wakes the loop for it), not after the next full repaint of the HUD. The repaint below does the rest (hiding it).
void PrepareShulkerPictures();
void PrepareModulePictures();
void TickShulkerSprite()
{
    if (HudSlotIcons().Collect())
    {
        ++shulkerPicturesCame;
        if (menuOpen && overlayWindow) InvalidateRect(overlayWindow, nullptr, FALSE);   // the modules' pictures
    }
    PrepareModulePictures();
    PrepareShulkerPictures();
    if (hideAllUi || !overlayWindow) return;
    ShulkerHoverNow hover;
    if (!CurrentShulkerHover(hover)) return;
    RECT client{};
    if (!GetClientRect(overlayWindow, &client)) return;
    UpdateShulkerSprite(hover, client.right, client.bottom);
}

// While you play: the pictures of what is in the shulker boxes you carry are made before one is hovered (2026-12-24 author
// report: only the first popup came late). The DLL lists up to 12 kinds of item for each of 6 boxes; the rest, and boxes
// in a chest, are read when hovered, with the packs' lists already there.
void PrepareShulkerPictures()
{
    static ULONGLONG checkedAt = 0;
    const ULONGLONG now = GetTickCount64();
    if (!shulkerEnabled || !MinecraftDataProvider::IsInWorld() || now - checkedAt < 250) return;
    checkedAt = now;
    JavaChatFont();
    const int size = 16 * (shulkerPixel ? shulkerPixel : MyClientShulker::GuiPixel(0, shulkerHud.scale));
    bool pending = false;
    for (const char* any : {"stone", "apple"}) HudItemPictureLater(any, size, false, pending);
    MyClientShulker::Shared carried;
    if (!MinecraftDataProvider::GetShulkers(carried)) return;
    for (uint32_t b = 0; b < carried.boxCount && b < MyClientShulker::MaxBoxes; ++b)
        for (uint32_t i = 0; i < carried.boxes[b].typeCount && i < MyClientShulker::MaxTypes; ++i)
        {
            const char* name = carried.boxes[b].items[i].name;
            constexpr size_t room = sizeof(carried.boxes[b].items[i].name);
            const size_t length = strnlen(name, room);
            if (length && length + 1 < room) HudItemPictureLater(std::string(name, length), size, false, pending);   // longer names are cut
        }
}

void DrawShulkerHover(HDC hdc, int width, int height)
{
    ShulkerHoverNow hover;
    if (!CurrentShulkerHover(hover))
    {
        MyClientCursorSprite::Hide(CursorSprite());
        return;
    }
    if (UpdateShulkerSprite(hover, width, height)) return;
    MyClientCursorSprite::Hide(CursorSprite());

    POINT cursor{};
    if (!GetCursorPos(&cursor) || !ScreenToClient(overlayWindow, &cursor))
        return;
    // Where the game's tooltip goes (it is hidden for a shulker box): right of the cursor, or left when it won't fit.
    const auto origin = MyClientShulker::PopupOrigin(cursor.x, cursor.y, hover.w, hover.h, hover.p, width, height);
    PaintShulkerPopup(hdc, origin.x, origin.y, hover.p, hover.box);
}


// Tab List: the names of the players in this world / server, one per line.
struct TabListLine { std::wstring text; bool header; };

std::vector<TabListLine> TabListLines()
{
    std::vector<TabListLine> lines;

    MyClientTabList::Shared data{};
    if (!MinecraftDataProvider::GetTabList(data))
    {
        lines.push_back({ Lang::T(L"プレイヤーの一覧を待っています", L"Waiting for the player list"), true });
        return lines;
    }

    lines.push_back({ L"Players  " + std::to_wstring(data.total), true });

    if (data.count == 0)
    {
        lines.push_back({ L"(nobody)", false });
        return lines;
    }

    std::vector<std::wstring> names;
    for (uint32_t i = 0; i < data.count; i++)
    {
        const char* raw = data.names[i];
        const int need = MultiByteToWideChar(CP_UTF8, 0, raw, -1, nullptr, 0);
        std::wstring w(need > 0 ? need - 1 : 0, L'\0');
        if (need > 1)
            MultiByteToWideChar(CP_UTF8, 0, raw, -1, &w[0], need);
        names.push_back(w);
    }

    std::sort(names.begin(), names.end(), [](const std::wstring& a, const std::wstring& b)
    {
        return _wcsicmp(a.c_str(), b.c_str()) < 0;
    });

    const size_t shown = std::min<size_t>(names.size(), 20);
    for (size_t i = 0; i < shown; i++)
        lines.push_back({ names[i], false });

    if (data.total > shown)
        lines.push_back({ L"+" + std::to_wstring(data.total - shown) + L" more", false });

    return lines;
}

void DrawTabList(HDC hdc)
{
    if (!tabListEnabled || (!tabListShown && !hudEditMode))
        return;

    const auto lines = TabListLines();
    if (HudMinecraftLook())
    {
        std::vector<HudLine> names;
        for (const auto& line : lines)
            names.push_back({{line.text, HudColor(HudElementId::TabList, HudText, line.header ? CurrentTheme().accentHi : RGB(255,255,255))}});
        DrawHudLines(hdc, HudElementId::TabList, tabListHud, names, 60);
        return;
    }

    const float s = tabListHud.scale;
    const int x = tabListHud.x;
    const int y = tabListHud.y;
    const int rowH = std::max(16, (int)(22 * s));
    const int w = std::max(120, (int)(190 * s));
    const int h = rowH * (int)lines.size();
    DrawHudBox(hdc, HudElementId::TabList, x, y, w, h, HudRadius(s), RGB(20,20,20));

    for (size_t i = 0; i < lines.size(); i++)
    {
        const int ry = y + (int)i * rowH;
        DrawHudText(hdc, HudElementId::TabList, x + (int)(10 * s), ry + (int)(3 * s),
            lines[i].text,
            HudColor(HudElementId::TabList, HudText, lines[i].header ? CurrentTheme().accentHi : CurrentTheme().text),
            std::max(10, (int)(14 * s))
        );
    }

    if (hudEditMode && selectedHud == HudElementId::TabList)
        DrawOutline(hdc, x, y, w, h, RGB(80,180,255));
}


// Hive Statistic: a table of the players in this match (Player Name / KDR / Win% / Lvl).
HiveStats::Fetcher hiveFetcher;

struct HiveStatsRow
{
    std::wstring name;
    bool known = false;       // stats arrived
    bool missing = false;     // no stats in this game (never played it)
    bool hasKdr = false, hasLevel = false;   // false: the column shows "-"
    double kdr = 0, win = 0, level = 0;
    uint32_t played = 0;      // All Games: the Games column
    uint32_t prestige = 0;    // shown as a coin left of the level
};

std::wstring AsciiToWide(const char* text);   // defined with the settings pages

// The game the table shows: the detected one, else the pick (kAllGames = totals over every game).
int HiveStatsShownGame()
{
    return (hiveStatsAuto && hiveDetectedGame >= 0) ? hiveDetectedGame : hiveStatsGame;
}

std::wstring HiveStatsGameName(int game)
{
    return game >= 0 && game < HiveStats::kGameCount ? AsciiToWide(HiveStats::kGames[game].name)
         : game == HiveStats::kHidden ? L"Hide" : L"All Games";
}

std::vector<HiveStatsRow> HiveStatsRows(bool& haveData, bool& onHive, int& total)
{
    std::vector<HiveStatsRow> rows;
    total = 0;
    onHive = false;

    MyClientTabList::Shared data{};
    haveData = MinecraftDataProvider::GetTabList(data);

    if (!haveData)
        return rows;

    total = (int)data.total;
    onHive = data.hive != 0;
    if (!onHive)
        return rows;

    hiveDetectedTitle = data.title;
    hiveDetectedGame = HiveStats::DetectGame(hiveDetectedTitle);
    if (HiveStatsShownGame() == HiveStats::kHidden)
        return rows;
    const int gameIndex = std::clamp(HiveStatsShownGame(), HiveStats::kAllGames, HiveStats::kGameCount - 1);
    static int lastGame = INT_MIN;
    if (gameIndex != lastGame)
    {
        if (lastGame != INT_MIN) hiveFetcher.GameChanged();   // a new game: refresh everyone once
        lastGame = gameIndex;
    }

    for (uint32_t i = 0; i < data.count; i++)
    {
        const std::string utf8 = data.names[i];
        HiveStatsRow row;

        const int need = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
        row.name.assign(need > 0 ? need - 1 : 0, L'\0');
        if (need > 1)
            MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, &row.name[0], need);

        const HiveStats::Entry e = hiveFetcher.Get(utf8);

        if (e.state == HiveStats::State::Done && (gameIndex < 0 || e.profile.played[gameIndex]))
        {
            const HiveStats::Stats st = gameIndex < 0 ? HiveStats::Total(e.profile) : e.profile.game[gameIndex];
            row.known = true;
            row.hasKdr = st.hasKd && (gameIndex < 0 || HiveStats::kGames[gameIndex].kdr);
            row.hasLevel = gameIndex >= 0 && HiveStats::kGames[gameIndex].level;
            row.kdr = HiveStats::Kdr(st);
            row.win = HiveStats::WinPercent(st);
            row.played = st.played;
            if (row.hasLevel)
            {
                row.level = HiveStats::Level(HiveStats::kGames[gameIndex], st.xp);
                row.prestige = st.prestige;
            }
        }
        else if (e.state == HiveStats::State::Done || e.state == HiveStats::State::Missing)
            row.missing = true;

        rows.push_back(row);
    }

    // Highest level first; players still loading or without stats go to the bottom.
    std::stable_sort(rows.begin(), rows.end(), [](const HiveStatsRow& a, const HiveStatsRow& b)
    {
        if (a.known != b.known)
            return a.known;
        if (a.known && a.hasLevel && b.hasLevel && (a.prestige != b.prestige || a.level != b.level))
            return HiveStats::Higher(a.prestige, a.level, b.prestige, b.level);
        if (a.known && !a.hasLevel && a.played != b.played)
            return a.played > b.played;
        return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0;
    });

    if (rows.size() > 16)
        rows.resize(16);

    return rows;
}

std::wstring FormatDecimal(double v, int decimals)
{
    wchar_t buffer[32];
    swprintf(buffer, 32, decimals == 2 ? L"%.2f" : L"%.0f", v);
    return buffer;
}

// Hive's prestige coin, drawn as pixel art like the game's own (I white, II gold, III blue, IV green, V purple).
constexpr int kCoinW = 11, kCoinH = 10;

void DrawPrestigeCoin(HDC hdc, int left, int top, float cell, uint32_t prestige)
{
    static const char* shape[kCoinH] = {
        " ######### ",
        "###########",
        "###########",
        "###########",
        "###########",
        "###########",
        "###########",
        "###########",
        "###########",
        " ######### ",
    };
    // numerals in the dark shade, 6 rows tall (rows 2..7), centred
    static const char* glyphs[5][6] = {
        {"#", "#", "#", "#", "#", "#"},
        {"#.#", "#.#", "#.#", "#.#", "#.#", "#.#"},
        {"#.#.#", "#.#.#", "#.#.#", "#.#.#", "#.#.#", "#.#.#"},
        {"#.#...#", "#.#...#", "#.#...#", "#..#.#.", "#..#.#.", "#...#.."},
        {"#...#", "#...#", "#...#", ".#.#.", ".#.#.", "..#.."},
    };
    struct Look { COLORREF light, fill, shadow, glyph; };
    static const Look looks[5] = {
        {RGB(248,250,252), RGB(218,224,230), RGB(165,174,188), RGB(118,130,150)},
        {RGB(255,236,120), RGB(255,204,48),  RGB(226,150,28),  RGB(205,118,18)},
        {RGB(196,232,255), RGB(132,196,250), RGB(78,148,228),  RGB(48,108,208)},
        {RGB(196,242,146), RGB(122,214,60),  RGB(70,168,40),   RGB(52,138,34)},
        {RGB(234,146,246), RGB(204,62,230),  RGB(150,32,180),  RGB(108,18,138)},
    };
    const int tier = (int)std::clamp<uint32_t>(prestige, 1, 5) - 1;
    const Look& look = looks[tier];
    const auto inside = [&](int cx, int cy) { return cx >= 0 && cy >= 0 && cx < kCoinW && cy < kCoinH && shape[cy][cx] == '#'; };
    const int glyphW = (int)std::strlen(glyphs[tier][0]);
    const int glyphX = (kCoinW - glyphW) / 2;

    for (int cy = 0; cy < kCoinH; cy++)
    {
        // one FillRect per run of the same colour
        int runStart = -1;
        COLORREF runColor = 0;
        for (int cx = 0; cx <= kCoinW; cx++)
        {
            bool on = cx < kCoinW && inside(cx, cy);
            COLORREF c = look.fill;
            if (on)
            {
                const bool top = !inside(cx, cy - 1), leftEdge = !inside(cx - 1, cy);
                const bool bottom = !inside(cx, cy + 1), rightEdge = !inside(cx + 1, cy);
                if (bottom || rightEdge) c = look.shadow;
                else if (top || leftEdge) c = look.light;
                if ((cx == 1 && cy == 1) || (cx == 9 && cy == 8)) c = RGB(255,255,255);   // the shine pixels
                const int gx = cx - glyphX, gy = cy - 2;
                if (gx >= 0 && gx < glyphW && gy >= 0 && gy < 6 && glyphs[tier][gy][gx] == '#') c = look.glyph;
            }
            if (runStart >= 0 && (!on || c != runColor))
            {
                // cells may be fractional (small coins): round each edge so the cells still tile
                const auto at = [cell](int base, int i) { return base + (int)std::lround(i * cell); };
                RECT r{at(left, runStart), at(top, cy), at(left, cx), at(top, cy + 1)};
                HBRUSH b = CreateSolidBrush(runColor);
                FillRect(hdc, &r, b);
                DeleteObject(b);
                runStart = -1;
            }
            if (on && runStart < 0) { runStart = cx; runColor = c; }
        }
    }
}

void DrawHiveStats(HDC hdc)
{
    if (!HiveStatsShown())
        return;

    bool haveData = false, onHive = false;
    int total = 0;
    const auto rows = HiveStatsRows(haveData, onHive, total);
    const int shownGame = HiveStatsShownGame();
    if ((!onHive || shownGame == HiveStats::kHidden) && !hudEditMode)
        return;   // only on The Hive, and not when "Hide" is picked for an unknown game (the HUD editor still shows the box)
    const bool allGames = shownGame < 0;

    const float s = hiveStatsHud.scale;
    const int x = hiveStatsHud.x;
    const int y = hiveStatsHud.y;
    const int rowH = std::max(16, (int)(22 * s));
    const bool minecraft = HudMinecraftLook();
    const int nameW = (int)((minecraft ? 206 : 170) * s), kdrW = (int)(58 * s), winW = (int)(74 * s), lvlW = (int)(70 * s);
    const int w = nameW + kdrW + winW + lvlW;
    const int fs = std::max(10, (int)((minecraft ? 16 : 14) * s));
    const ThemeColors t = CurrentTheme();
    const auto ink = [](COLORREF c) { return HudColor(HudElementId::HiveStats, HudText, c); };

    const bool listed = haveData && onHive;
    int lineCount = 1 + (listed ? 1 + std::max<int>(1, (int)rows.size()) : 2);
    if (minecraft)
    {
        NoteHud(HudElementId::HiveStats, x, y, w, rowH * lineCount);
        DrawTooltipBox(hdc, HudElementId::HiveStats, x, y, w, rowH * lineCount, std::max(1, (int)std::lround(2 * s)));
    }
    else DrawHudBox(hdc, HudElementId::HiveStats, x, y, w, rowH * lineCount, HudRadius(s), RGB(20,20,20));

    // the game's name, then the column header
    DrawHudText(hdc, HudElementId::HiveStats, x + (int)(8 * s), y + (int)(3 * s), HiveStatsGameName(shownGame), ink(t.text), fs);
    const int hy = y + rowH;
    DrawHudText(hdc, HudElementId::HiveStats, x + (int)(8 * s), hy + (int)(3 * s), L"Player Name", ink(t.accentHi), fs);
    DrawHudTextCentered(hdc, HudElementId::HiveStats, x + nameW, hy, kdrW, rowH, L"KDR", ink(t.accentHi), fs);
    DrawHudTextCentered(hdc, HudElementId::HiveStats, x + nameW + kdrW, hy, winW, rowH, L"Win%", ink(t.accentHi), fs);
    DrawHudTextCentered(hdc, HudElementId::HiveStats, x + nameW + kdrW + winW, hy, lvlW, rowH, allGames ? L"Games" : L"Lvl", ink(t.accentHi), fs);

    if (!listed)
    {
        DrawHudText(hdc, HudElementId::HiveStats, x + (int)(8 * s), hy + rowH + (int)(3 * s),
                       haveData ? Lang::T(L"The Hive でだけ表示します", L"Only on The Hive") : Lang::T(L"プレイヤーの一覧を待っています", L"Waiting for the player list"), ink(t.muted), fs);
    }
    else
    {
        for (size_t i = 0; i < rows.size(); i++)
        {
            const HiveStatsRow& r = rows[i];
            const int ry = hy + (int)(i + 1) * rowH;

            DrawHudText(hdc, HudElementId::HiveStats, x + (int)(8 * s), ry + (int)(3 * s), r.name, ink(t.text), fs);

            if (r.known)
            {
                const COLORREF kdrColor = r.kdr >= 3 ? RGB(255,100,90) : (r.kdr >= 1.5 ? RGB(255,205,70) : RGB(230,230,230));
                const COLORREF winColor = r.win >= 50 ? RGB(100,220,130) : (r.win >= 25 ? RGB(200,235,200) : RGB(170,170,170));
                const COLORREF lvlColor = r.level >= 50 ? RGB(190,120,255) : (r.level >= 20 ? RGB(255,205,70) : RGB(230,230,230));

                DrawHudTextCentered(hdc, HudElementId::HiveStats, x + nameW, ry, kdrW, rowH, r.hasKdr ? FormatDecimal(r.kdr, 2) : L"-",
                                    ink(r.hasKdr ? kdrColor : t.muted), fs);
                DrawHudTextCentered(hdc, HudElementId::HiveStats, x + nameW + kdrW, ry, winW, rowH, FormatDecimal(r.win, 2) + L"%", ink(winColor), fs);
                if (allGames || !r.hasLevel)
                {
                    DrawHudTextCentered(hdc, HudElementId::HiveStats, x + nameW + kdrW + winW, ry, lvlW, rowH,
                                        allGames ? std::to_wstring(r.played) : L"-", ink(allGames ? RGB(230,230,230) : t.muted), fs);
                    continue;
                }
                const std::wstring lvl = FormatDecimal(std::floor(r.level), 0);
                // the level stays centred like everyone else's; the coin sits small just left of it
                DrawHudTextCentered(hdc, HudElementId::HiveStats, x + nameW + kdrW + winW, ry, lvlW, rowH, lvl, ink(lvlColor), fs);
                if (r.prestige > 0)
                {
                    // whole-pixel cells only: fractional ones make the numeral bars uneven
                    const int cell = std::max(1, (int)std::lround(s));
                    const int coinW = kCoinW * cell, coinH = kCoinH * cell;
                    // one column for every coin: just left of where a 3-digit level starts
                    const int widest = x + nameW + kdrW + winW + (lvlW - TextWidth(hdc, L"100", fs)) / 2;
                    DrawPrestigeCoin(hdc, widest - (int)(4 * s) - coinW, ry + (rowH - coinH) / 2, (float)cell, r.prestige);
                }
            }
            else
            {
                DrawHudTextCentered(hdc, HudElementId::HiveStats, x + nameW, ry, kdrW + winW + lvlW, rowH,
                                 r.missing ? L"no stats" : L"...", ink(t.muted), fs);
            }
        }


        if (rows.empty())
        {
            DrawHudText(hdc, HudElementId::HiveStats, x + (int)(8 * s), hy + rowH + (int)(3 * s), L"(nobody)", ink(t.muted), fs);
        }
    }

    if (hudEditMode && selectedHud == HudElementId::HiveStats)
        DrawOutline(hdc, x, y, w, rowH * lineCount, RGB(80,180,255));
}


// Day Timer: "m:ss" (minutes are not padded: 20:00 at most).
std::wstring FormatMinSec(int seconds)
{
    seconds = std::max(0, seconds);
    wchar_t buffer[16];
    swprintf(buffer, 16, L"%d:%02d", seconds / 60, seconds % 60);
    return buffer;
}

// The Day Timer lines: the next change first (night in the day, morning at night), then the other one
// when "Show both" is on. Empty when the world has no running day cycle (nothing is drawn then).
std::vector<std::wstring> DayTimerLines()
{
    int32_t time = 0;
    bool moving = false;
    if (!MinecraftDataProvider::GetWorldClock(time, moving) || !moving)
    {
        if (!hudEditMode) return {};
        return dayTimerBoth ? std::vector<std::wstring>{L"Night in --:--", L"Morning in --:--"}
                            : std::vector<std::wstring>{L"Night in --:--"};
    }
    const std::wstring night = L"Night in " + FormatMinSec(MyClientFeatures::SecondsUntilNight(time));
    const std::wstring morning = L"Morning in " + FormatMinSec(MyClientFeatures::SecondsUntilMorning(time));
    const bool isNight = MyClientFeatures::IsNight(time);
    if (!dayTimerBoth) return {isNight ? morning : night};
    return isNight ? std::vector<std::wstring>{morning, night} : std::vector<std::wstring>{night, morning};
}

int DayTimerHudHeight(size_t lines) { return 10 + 24 * (int)std::max<size_t>(1, lines); }

void DrawDayTimer(HDC hdc)
{
    if (!dayTimerEnabled)
        return;
    const std::vector<std::wstring> lines = DayTimerLines();
    if (lines.empty())
        return;
    if (HudMinecraftLook())
    {
        std::vector<HudLine> rows;
        for (size_t i = 0; i < lines.size(); i++)
            rows.push_back({{lines[i], HudColor(HudElementId::DayTimer, HudText, i == 0 ? RGB(255,255,255) : RGB(168,168,168))}});
        DrawHudLines(hdc, HudElementId::DayTimer, dayTimerHud, rows);
        return;
    }

    const float s = dayTimerHud.scale;
    const int x = dayTimerHud.x;
    const int y = dayTimerHud.y;
    const int w = std::max(110, (int)(170 * s));
    const int h = std::max(24, (int)(DayTimerHudHeight(lines.size()) * s));

    DrawHudBox(hdc, HudElementId::DayTimer, x, y, w, h, HudRadius(s), RGB(20,20,20));
    for (size_t i = 0; i < lines.size(); i++)
        DrawHudText(hdc, HudElementId::DayTimer, x + (int)(12 * s), y + (int)((6 + 24 * i) * s), lines[i],
                    HudColor(HudElementId::DayTimer, HudText, i == 0 ? RGB(255,255,255) : RGB(190,190,190)),
                    std::max(10, (int)(18 * s)));

    if (hudEditMode && selectedHud == HudElementId::DayTimer)
        DrawOutline(hdc, x, y, w, h, RGB(80,180,255));
}


// ------------------------- Coordinates --------------------
// Your position (feet) and, optionally, the way you face. The camera is only sent while nothing covers the
// world (chat, inventory): the last one is kept a few seconds so the box does not blink.
int CoordinatesHudWidth() { return coordinatesDecimals ? 250 : 210; }

bool CoordinatesNow(MinecraftDataProvider::Camera& out)
{
    static MinecraftDataProvider::Camera last{};
    static ULONGLONG lastAt = 0;
    MinecraftDataProvider::Camera cam{};
    if (MinecraftDataProvider::GetCamera(cam)) { last = cam; lastAt = GetTickCount64(); }
    out = last;
    return lastAt && GetTickCount64() - lastAt < 10000;
}

void DrawCoordinates(HDC hdc)
{
    if (!coordinatesEnabled)
        return;
    MinecraftDataProvider::Camera cam{};
    std::vector<std::wstring> lines;
    if (CoordinatesNow(cam))
        lines = DebugScreen::CoordinateLines(cam.x, cam.y, cam.z, cam.yaw, coordinatesDecimals, coordinatesFacing);
    else if (hudEditMode)
        lines = coordinatesFacing ? std::vector<std::wstring>{L"X: ---  Y: ---  Z: ---", L"Facing: ---"}
                                  : std::vector<std::wstring>{L"X: ---  Y: ---  Z: ---"};
    if (lines.empty())
        return;
    if (HudMinecraftLook())
    {
        std::vector<HudLine> rows;
        for (size_t i = 0; i < lines.size(); i++)
            rows.push_back({{lines[i], HudColor(HudElementId::Coordinates, HudText, i == 0 ? RGB(255,255,255) : RGB(168,168,168))}});
        DrawHudLines(hdc, HudElementId::Coordinates, coordinatesHud, rows);
        return;
    }

    const float s = coordinatesHud.scale;
    const int x = coordinatesHud.x;
    const int y = coordinatesHud.y;
    const int w = std::max(120, (int)(CoordinatesHudWidth() * s));
    const int h = std::max(24, (int)(DayTimerHudHeight(lines.size()) * s));

    DrawHudBox(hdc, HudElementId::Coordinates, x, y, w, h, HudRadius(s), RGB(20,20,20));
    for (size_t i = 0; i < lines.size(); i++)
        DrawHudText(hdc, HudElementId::Coordinates, x + (int)(12 * s), y + (int)((6 + 24 * i) * s), lines[i],
                    HudColor(HudElementId::Coordinates, HudText, i == 0 ? RGB(255,255,255) : RGB(190,190,190)),
                    std::max(10, (int)(18 * s)));

    if (hudEditMode && selectedHud == HudElementId::Coordinates)
        DrawOutline(hdc, x, y, w, h, RGB(80,180,255));
}


// ------------------------- Timer --------------------------
// One clock, two modes: Timer counts down from Minutes:Seconds, Stopwatch counts up. Started, paused and
// reset with its keys while playing or with the page's buttons; it keeps running with the menu open.
int TimerHudWidth() { return 190; }
uint64_t TimerLengthMs() { return std::max<uint64_t>(1, (uint64_t)timerMinutes * 60 + timerSeconds) * 1000; }

void TimerStartPause()
{
    const ULONGLONG now = GetTickCount64();
    if (timerMode == 0 && ClientTimer::Remaining(timerClock, TimerLengthMs(), now) == 0)
        timerClock.Reset();   // ran out: start the countdown again
    timerDoneAt = 0;
    timerClock.Toggle(now);
}

void TimerReset()
{
    timerClock.Reset();
    timerDoneAt = 0;
}

// The countdown running out: stops at 0:00, blinks and beeps (once).
void TickTimer()
{
    if (timerMode != 0 || !timerClock.running)
        return;
    const ULONGLONG now = GetTickCount64();
    if (ClientTimer::Remaining(timerClock, TimerLengthMs(), now) > 0)
        return;
    timerClock.Pause(now);
    timerClock.banked = TimerLengthMs();
    timerDoneAt = now;
    if (timerSound)
    {
        static const std::vector<unsigned char> alarm = ClientTimer::AlarmWav();
        PlaySoundW((LPCWSTR)alarm.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
    }
}

std::wstring TimerText()
{
    const ULONGLONG now = GetTickCount64();
    return timerMode == 0 ? ClientTimer::FormatCountdown(ClientTimer::Remaining(timerClock, TimerLengthMs(), now))
                          : ClientTimer::FormatStopwatch(timerClock.Elapsed(now));
}

void DrawTimer(HDC hdc)
{
    if (!timerEnabled)
        return;

    const float s = timerHud.scale;
    const int x = timerHud.x;
    const int y = timerHud.y;
    const int w = std::max(110, (int)(TimerHudWidth() * s));
    const int h = std::max(24, (int)(DayTimerHudHeight(1) * s));
    const ULONGLONG now = GetTickCount64();

    COLORREF ink = HudColor(HudElementId::Timer, HudText, RGB(255,255,255));
    if (!timerClock.running && !timerClock.Fresh() && !timerDoneAt)
        ink = HudColor(HudElementId::Timer, HudText, RGB(190,190,190));   // paused
    bool showTime = true;
    if (timerDoneAt && timerMode == 0)
    {
        ink = RGB(255, 70, 70);
        if (timerFlash && now - timerDoneAt < 10000)
            showTime = (now - timerDoneAt) / 300 % 2 == 0;   // blinks for 10 s, then stays red
    }
    if (HudMinecraftLook())
    {
        DrawHudLines(hdc, HudElementId::Timer, timerHud,
                     {{{timerMode == 0 ? L"Timer  " : L"Stopwatch  ", HudColor(HudElementId::Timer, HudText, RGB(168,168,168))}, {TimerText(), ink, !showTime}}});
        return;
    }

    DrawHudBox(hdc, HudElementId::Timer, x, y, w, h, HudRadius(s), RGB(20,20,20));
    const int size = std::max(10, (int)(18 * s));
    DrawHudText(hdc, HudElementId::Timer, x + (int)(12 * s), y + (int)(6 * s), timerMode == 0 ? L"Timer" : L"Stopwatch",
                HudColor(HudElementId::Timer, HudText, RGB(190,190,190)), size);
    if (showTime)
    {
        const std::wstring text = TimerText();
        DrawHudText(hdc, HudElementId::Timer, x + w - (int)(12 * s) - TextWidth(hdc, text, size), y + (int)(6 * s), text, ink, size);
    }

    if (hudEditMode && selectedHud == HudElementId::Timer)
        DrawOutline(hdc, x, y, w, h, RGB(80,180,255));
}


// ------------------------- Pack Display -------------------
// The texture packs you have on (the game's global list, highest priority first), each with its picture.
// The list file is checked every 1.5 s, so switching in the game's own screen shows up too.
struct PackDisplayRow { std::wstring name, subpack; std::filesystem::path icon; bool isDefault = false; };
ItemIcons::FileCache& TexPackIcons();
std::filesystem::path VanillaPackIcon();
int packDisplayW = 0, packDisplayH = 0;   // the last box drawn, unscaled (for Edit HUD's hit test)

const std::vector<PackDisplayRow>& PackDisplayRows()
{
    static std::vector<PackDisplayRow> rows;
    static ULONGLONG checkedAt = 0;
    static std::filesystem::file_time_type seen = std::filesystem::file_time_type::min();
    static std::filesystem::path seenFile;
    static size_t seenPacks = (size_t)-1;
    const ULONGLONG now = GetTickCount64();
    if (!rows.empty() && now - checkedAt < 1500)
        return rows;
    checkedAt = now;
    if (!texScanned) RefreshTextures();
    const auto time = TexturePacks::WriteTime(texState.globalFile);
    if (!rows.empty() && time == seen && texState.globalFile == seenFile && texState.packs.size() == seenPacks)
        return rows;
    seen = time;
    seenFile = texState.globalFile;
    seenPacks = texState.packs.size();

    rows.clear();
    const std::vector<TexturePacks::Entry> entries = texState.found
        ? TexturePacks::ParseEntries(TexturePacks::ReadFile(texState.globalFile)) : std::vector<TexturePacks::Entry>{};
    for (const auto& e : entries)
    {
        if (e.uuid == LitePack::kPackUuid) continue;   // MyClient's own generated pack
        for (const auto& pack : texState.packs)
        {
            if (pack.uuid != e.uuid) continue;
            PackDisplayRow row;
            row.name = Utf8ToWide(TexturePacks::StripFormatting(pack.name));
            row.icon = pack.folder / L"pack_icon.png";
            if (const std::string sub = TexturePacks::SubpackOf(e); !sub.empty())
            {
                row.subpack = Utf8ToWide(sub);
                for (const auto& sp : pack.subpacks)
                    if (sp.folder == sub && !sp.name.empty()) row.subpack = Utf8ToWide(TexturePacks::StripFormatting(sp.name));
            }
            rows.push_back(row);
            break;
        }
        if (rows.size() >= 12) break;
    }
    if (rows.empty())
    {
        PackDisplayRow row;
        row.name = L"Default textures";
        row.icon = VanillaPackIcon();
        row.isDefault = true;
        rows.push_back(row);
    }
    return rows;
}

void DrawPackDisplay(HDC hdc)
{
    if (!packDisplayEnabled)
        return;
    const auto& rows = PackDisplayRows();
    if (HudMinecraftLook())
    {
        constexpr HudElementId id = HudElementId::PackDisplay;
        const HudPen pen(hdc, id, packDisplayHud.scale);
        const COLORREF ink = HudColor(id, HudText, RGB(255,255,255)), grey = HudColor(id, HudText, RGB(168,168,168));
        const int icon = packDisplayIcons ? pen.px(12) : 0, step = pen.px(packDisplayIcons ? 15.0f : (float)kHudLineStep);
        const int pad = pen.px(kHudPad), words = icon ? icon + pen.px(4) : 0, high = icon ? icon : pen.px(7);
        int wide = 0;
        for (const auto& row : rows)
            wide = std::max(wide, pen.width(row.name) + (row.subpack.empty() ? 0 : pen.px(5) + pen.width(row.subpack)));
        const HudPlace box = PlaceHud(id, packDisplayHud, 2 * pad + words + wide, 2 * pad + step * (std::max(1, (int)rows.size()) - 1) + high);
        DrawTooltipBox(hdc, id, box.x, box.y, box.w, box.h, pen.dot());
        for (size_t i = 0; i < rows.size(); i++)
        {
            const auto& row = rows[i];
            const int x = box.x + pad, y = box.y + pad + step * (int)i, ty = y + (high - pen.px(7)) / 2;
            if (icon)
            {
                if (const ItemIcons::Icon* found = row.icon.empty() ? nullptr : TexPackIcons().Get(row.icon, std::max(16, icon)))
                    ItemIcons::Draw(hdc, *found, x, y, icon);
                else
                {
                    HudSmoothBox(hdc, x, y, icon, icon, 0, RGB(60,60,66), 255);
                    const std::wstring letter = row.name.empty() ? L"?" : std::wstring(1, (wchar_t)towupper(row.name[0]));
                    pen.write(letter, x + (icon - pen.width(letter)) / 2, ty, RGB(200,200,200));
                }
            }
            const int after = pen.write(row.name, x + words, ty, row.isDefault ? grey : ink);
            if (!row.subpack.empty()) pen.write(row.subpack, after + pen.px(4), ty, grey);
        }
        OutlineHud(hdc, id);
        return;
    }
    const float s = packDisplayHud.scale;
    const int size = std::max(10, (int)(16 * s));
    const int subSize = std::max(9, (int)(13 * s));
    const int pitch = packDisplayIcons ? 30 : 22;
    const int icon = std::max(8, (int)(24 * s));
    const int pad = (int)(10 * s);
    const int textOffset = pad + (packDisplayIcons ? icon + (int)(8 * s) : 0);

    int textW = 0;
    for (const auto& row : rows)
    {
        int rw = TextWidth(hdc, row.name, size);
        if (!row.subpack.empty()) rw += (int)(6 * s) + TextWidth(hdc, row.subpack, subSize);
        textW = std::max(textW, rw);
    }
    const int w = std::max((int)(120 * s), textOffset + textW + pad);
    const int h = (int)((8 + pitch * (int)rows.size()) * s);
    // The default place is at the right (kHudPlaces): on a narrower game window the whole box was outside the
    // screen and nothing showed. Keep it inside the window (the saved place follows, so Edit HUD can grab it).
    RECT client{};
    if (overlayWindow && GetClientRect(overlayWindow, &client) && client.right > 0 && client.bottom > 0)
    {
        packDisplayHud.x = std::clamp(packDisplayHud.x, 0, std::max(0, (int)client.right - w));
        packDisplayHud.y = std::clamp(packDisplayHud.y, 0, std::max(0, (int)client.bottom - h));
    }
    const int x = packDisplayHud.x;
    const int y = packDisplayHud.y;
    const int textX = x + textOffset;
    packDisplayW = std::max(1, (int)(w / std::max(0.1f, s)));
    packDisplayH = std::max(1, (int)(h / std::max(0.1f, s)));

    DrawHudBox(hdc, HudElementId::PackDisplay, x, y, w, h, HudRadius(s), RGB(20,20,20));
    const COLORREF ink = HudColor(HudElementId::PackDisplay, HudText, RGB(255,255,255));
    const COLORREF grey = HudColor(HudElementId::PackDisplay, HudText, RGB(170,170,170));
    for (size_t i = 0; i < rows.size(); i++)
    {
        const auto& row = rows[i];
        const int rowY = y + (int)((4 + pitch * (int)i) * s);
        const int rowH = (int)(pitch * s);
        if (packDisplayIcons)
        {
            const int iy = rowY + (rowH - icon) / 2;
            if (const ItemIcons::Icon* found = row.icon.empty() ? nullptr : TexPackIcons().Get(row.icon, std::max(16, icon)))
                ItemIcons::Draw(hdc, *found, x + pad, iy, icon);
            else
            {
                DrawRoundBox(hdc, x + pad, iy, icon, icon, std::max(2, icon / 5), RGB(60,60,66));
                const std::wstring letter = row.name.empty() ? L"?" : std::wstring(1, (wchar_t)towupper(row.name[0]));
                DrawTextCentered(hdc, x + pad, iy, icon, icon, letter, RGB(200,200,200), std::max(9, icon / 2));
            }
        }
        const int ty = rowY + (rowH - (int)(size * 1.25f)) / 2;
        DrawHudText(hdc, HudElementId::PackDisplay, textX, ty, row.name, row.isDefault ? grey : ink, size);
        if (!row.subpack.empty())
            DrawHudText(hdc, HudElementId::PackDisplay, textX + TextWidth(hdc, row.name, size) + (int)(6 * s),
                        ty + (size - subSize) / 2 + 1, row.subpack, grey, subSize);
    }

    if (hudEditMode && selectedHud == HudElementId::PackDisplay)
        DrawOutline(hdc, x, y, w, h, RGB(80,180,255));
}


// ------------------------- Block Details ------------------
// The box at the top about the block under the crosshair: its picture and name, where it comes from, and the tool.
std::wstring Utf8ToWide(const std::string& text);
constexpr int kBlockDetailsAreaW = 300;   // the box is centred in this width (HudElement x / y = its top-left)

struct BlockDetailsInfo
{
    std::string id, held;
    std::wstring name, source;
    BlockDetails::ToolInfo tool;
    int verdict = 0;   // BlockDetails::Verdict
    MyClientFeatures::LookMore more{};
};

// The add-on names (namespace -> pack name) and the game's .lang, read once on a worker thread; read again when a
// block's namespace is unknown and the last read is a minute old (an add-on installed while the HUD runs).
struct BlockDetailsNames
{
    std::mutex mutex;
    std::map<std::string, std::string> addons, lang;
    std::atomic<bool> busy{false};
    ULONGLONG scannedAt = 0;
    std::wstring scannedRoot; // only accessed by the HUD thread
    uint64_t scannedRevision = 0;
};
BlockDetailsNames& BlockNames()
{
    static BlockDetailsNames names;
    return names;
}
void ScanBlockNames(const std::wstring& gameDir, bool unknownNamespace)
{
    BlockDetailsNames& names = BlockNames();
    const ULONGLONG now = GetTickCount64();
    if (names.busy.load()) return;
    const auto revision = MinecraftDataProvider::GameTextureRevision();
    if (names.scannedRoot == gameDir && names.scannedRevision == revision && names.scannedAt &&
        !(unknownNamespace && now - names.scannedAt > 60000)) return;
    names.scannedAt = now;
    names.scannedRoot = gameDir;
    names.scannedRevision = revision;
    names.busy.store(true);
    std::thread([gameDir]()
    {
        const auto roots = SkinLibrary::MojangRoots();
        auto addons = BlockDetails::ScanAddons(roots);
        // The game's own words for "@tile.x" names: its language's .lang in every vanilla pack, newest first.
        std::map<std::string, std::string> lang;
        if (!gameDir.empty())
        {
            const std::string language = BlockDetails::GameLanguage(roots);
            std::vector<std::filesystem::path> packs;
            std::error_code ec;
            for (std::filesystem::directory_iterator it(std::filesystem::path(gameDir) / L"data" / L"resource_packs", ec), end;
                 !ec && it != end; it.increment(ec))
                if (it->path().filename().wstring().rfind(L"vanilla", 0) == 0) packs.push_back(it->path());
            std::sort(packs.rbegin(), packs.rend());
            for (const auto& pack : packs)
                for (const auto& [key, value] : SkinLibrary::ParseLang(BlockDetails::ReadText(pack / "texts" / (language + ".lang"))))
                    lang.emplace(key, value);
        }
        BlockDetailsNames& n = BlockNames();
        {
            std::lock_guard guard(n.mutex);
            n.addons = std::move(addons);
            n.lang = std::move(lang);
        }
        n.busy.store(false);
    }).detach();
}

bool OnTheHive();   // PlayerToolsUi.h
bool CurrentBlockDetails(BlockDetailsInfo& info)
{
    MyClientFeatures::Debug debug{};
    MyClientFeatures::Look look{};
    // On The Hive blocks only: no mobs or players (hidden ones would be told) and no chests.
    if (MinecraftDataProvider::GetLookMore(info.more))
    {
        if (OnTheHive() || !blockDetailsMobs) info.more.entity = info.more.health = info.more.maxHealth = 0;
        if (OnTheHive() || !blockDetailsChests) info.more.chest = 0;
    }
    if (const char* kind = BlockLook::EntityId(info.more.entity))
    {
        BlockDetailsNames& names = BlockNames();
        {
            std::lock_guard guard(names.mutex);
            const auto word = names.lang.find(std::string("entity.") + kind + ".name");
            info.name = Utf8ToWide(word != names.lang.end() && !word->second.empty() ? word->second : BlockDetails::Pretty(kind));
        }
        const std::string own(info.more.mob, std::find(info.more.mob, std::end(info.more.mob), '\n'));   // a name tag, a player's name
        if (own[0]) info.name = Utf8ToWide(own.c_str());
        info.source = L"Minecraft";
        ScanBlockNames(MinecraftDataProvider::GameTextureDirectory(), false);
        return true;
    }
    if (!MinecraftDataProvider::GetDebug(debug) || debug.lookFace == MyClientFeatures::NoLook || !debug.lookBlock[0]) return false;
    debug.lookBlock[sizeof(debug.lookBlock) - 1] = 0;
    info.id = debug.lookBlock;
    if (info.id == "minecraft:air" || info.id.empty()) return false;
    const bool lookKnown = MinecraftDataProvider::GetLook(look);
    BlockDetailsNames& names = BlockNames();
    const std::string ns = BlockDetails::Namespace(info.id);
    bool unknown = false;
    {
        std::lock_guard guard(names.mutex);
        unknown = ns != "minecraft" && !names.addons.count(ns);
        info.name = Utf8ToWide(BlockDetails::DisplayName(lookKnown ? look.name : "", info.id, names.lang));
        if (const auto word = names.lang.find(BlockLook::ItemName(info.id)); word != names.lang.end() && !word->second.empty()) info.name = Utf8ToWide(word->second);
        info.source = Utf8ToWide(BlockDetails::SourceName(info.id, names.addons));
    }
    ScanBlockNames(MinecraftDataProvider::GameTextureDirectory(), unknown);
    if (lookKnown)
    {
        info.held = look.held;
        info.tool = BlockDetails::ToolFor(look.tags);
        info.verdict = BlockDetails::Verdict(info.tool, info.held, look.requiresTool != 0, look.canHarvest != 0);
    }
    return true;
}

#include "BlockDetailsHud.h"

void DrawPing(HDC hdc)
{
    if (!pingEnabled)
        return;

    int ms = 0;
    const bool known = PingMonitor::Get(ms);

    const COLORREF color = HudColor(HudElementId::Ping, HudText,
        !known ? RGB(170,170,170)
               : (ms < 60 ? RGB(100,220,130)
                          : (ms < 120 ? RGB(255,205,70)
                                      : RGB(255,100,90))));

    if (HudMinecraftLook())
    {
        DrawHudLines(hdc, HudElementId::Ping, pingHud, {{{known ? L"Ping: " + std::to_wstring(ms) + L" ms" : std::wstring(L"Ping: ---"), color}}});
        return;
    }

    const float s = pingHud.scale;
    const int x = pingHud.x;
    const int y = pingHud.y;
    const int w = std::max(90, (int)(120 * s));
    const int h = std::max(24, (int)(34 * s));

    DrawHudBox(hdc, HudElementId::Ping, x, y, w, h, HudRadius(s), RGB(20,20,20));

    DrawHudText(hdc, HudElementId::Ping,
        x + (int)(12 * s),
        y + (int)(7 * s),
        known ? L"Ping: " + std::to_wstring(ms) + L" ms"
              : std::wstring(L"Ping: ---"),
        color,
        std::max(10, (int)(18 * s))
    );

    if (hudEditMode && selectedHud == HudElementId::Ping)
        DrawOutline(hdc, x, y, w, h, RGB(80,180,255));
}


// Arrow Counter size before scaling, for drawing and for the HUD editor's hit test.
int ArrowHudWidth() { return kResourceIcon + 8 + 96; }
int ArrowHudHeight() { return kResourceIcon; }

// Same look as the Resource Counter: the arrow's own icon (texture packs first), then "Arrow <count>", no box.
void DrawArrows(HDC hdc)
{
    if (!arrowCounterEnabled)
        return;

    uint32_t count = 0;
    const std::wstring label = MinecraftDataProvider::GetArrowCount(count)
        ? L"Arrow  " + std::to_wstring(count)
        : L"Arrow  ---";
    if (HudMinecraftLook())
    {
        DrawHudCounters(hdc, HudElementId::Arrows, arrowHud, {{"arrow", label, HudColor(HudElementId::Arrows, HudText, RGB(255,255,255))}},
                        arrowBackground, arrowTranslucent);
        return;
    }

    const float s = arrowHud.scale;
    const int x = arrowHud.x;
    const int y = arrowHud.y;
    const int icon = std::max(8, (int)(kResourceIcon * s));
    const int textSize = std::max(9, (int)(15 * s));
    const auto gameDir = MinecraftDataProvider::GameTextureDirectory();
    const ItemIcons::Icon* found = HudItemPicture("arrow", icon);
    HudIconDiag(gameDir, "arrow", found);
    const int textX = found ? x + icon + (int)(8 * s) : x;
    DrawCounterRowBackground(hdc, HudElementId::Arrows, x, y, textX - x + TextWidth(hdc, label, textSize), icon, s,
                                 arrowBackground, arrowTranslucent);
    if (found)
        ItemIcons::Draw(hdc, *found, x, y, icon);
    DrawShadowText(hdc, textX, y + (icon - textSize) / 2 - 1, label, HudColor(HudElementId::Arrows, HudText, RGB(255,255,255)), textSize);

    OutlineHud(hdc, HudElementId::Arrows);
}


namespace CapeService { bool Owns(uint32_t cape); }
// "Real FPS" on the FPS page: only for who has the Moderator cape (the Worker says so; worn or not).
bool RealFpsShown() { return fpsReal && CapeService::Owns(5); }

void DrawFPS(HDC hdc)
{
    float gameFps = 0;
    const bool knownFps = MinecraftDataProvider::GetFps(gameFps);
    if (!fpsEnabled)
        return;
    // Not over the game's screens (inventory, pause, chat...) or this client's menu: only over play.
    // The HUD position editor still shows it.
    if (!hudEditMode && (menuOpen || MinecraftDataProvider::IsGameMenuOpen()))
        return;
    // test344 (author 2026-12-24): with FG on, the game's FPS plus what FG could add on this PC; "Real FPS" (moderators
    // only) shows the real one instead (FpsDisplay.h).
    float addedFps = 0; uint32_t frameGen = 0;
    const bool fgKnown = knownFps && MinecraftDataProvider::GetFrameGen(addedFps, frameGen);
    const std::wstring fpsLabel = !knownFps ? L"FPS: ---"
        : L"FPS: " + std::to_wstring(MyClientFpsDisplay::Shown(gameFps, addedFps, MinecraftDataProvider::FrameGenRealFps(),
                                                              frameGenEnabled && fgKnown, frameGen, RealFpsShown()));
    if (HudMinecraftLook())
    {
        DrawHudLines(hdc, HudElementId::FPS, fpsHud, {{{fpsLabel, HudColor(HudElementId::FPS, HudText, RGB(255,255,255))}}});
        return;
    }

    float s =
        fpsHud.scale;

    int x =
        fpsHud.x;

    int y =
        fpsHud.y;

    // The same width with Frame Generation on (2026-11-28 author report: it grew wider; the 180 was left from when
    // the game's own count followed in brackets, removed 2026-11-14). The editor's hit box is 120 too.
    int w =
        std::max(
            70,
            (int)(120 * s)
        );

    int h =
        std::max(
            25,
            (int)(38 * s)
        );

    DrawHudBox(hdc, HudElementId::FPS, x, y, w, h, HudRadius(s), RGB(20,20,20));

    DrawHudText(hdc, HudElementId::FPS,
        x + (int)(10 * s),
        y + (int)(8 * s),
        fpsLabel,
        HudColor(HudElementId::FPS, HudText, RGB(255,255,255)),
        std::max(
            10,
            (int)(16 * s)
        )
    );

    if (hudEditMode &&
        selectedHud ==
            HudElementId::FPS)
    {
        DrawOutline(
            hdc,
            x,
            y,
            w,
            h,
            RGB(80,180,255)
        );
    }
}


// The block outline colour is now changed inside the game (DLL hook on the game's own outline
// rendering). Nothing is drawn over the game any more: the old "Block: x, y, z" label and the
// projected lines were never connected to real game data.
void DrawBlockOutline(HDC)
{
}


// Debug Menu: what the screen shows about the computer. CPU and GPU names never change; the display,
// window and memory are looked at once a second.
DebugScreen::Info DebugSystemInfo()
{
    static DebugScreen::Info cached;
    static ULONGLONG at = 0;
    static bool named = false;
    if (!named)
    {
        named = true;
        HKEY key = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &key) == ERROR_SUCCESS)
        {
            wchar_t name[128] = {};
            DWORD size = sizeof(name) - sizeof(wchar_t), type = 0;
            if (RegQueryValueExW(key, L"ProcessorNameString", nullptr, &type, (BYTE*)name, &size) == ERROR_SUCCESS && type == REG_SZ)
            {
                std::wstring cpu = name;
                while (!cpu.empty() && cpu.back() == L' ') cpu.pop_back();
                while (!cpu.empty() && cpu.front() == L' ') cpu.erase(0, 1);
                cached.cpu = cpu;
            }
            RegCloseKey(key);
        }
        SYSTEM_INFO system{};
        GetNativeSystemInfo(&system);
        cached.cores = (int)system.dwNumberOfProcessors;
        DISPLAY_DEVICEW device{};
        device.cb = sizeof(device);
        for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &device, 0); i++, device.cb = sizeof(device))
            if (device.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) { cached.gpu = device.DeviceString; break; }
    }
    const ULONGLONG now = GetTickCount64();
    if (at && now - at < 1000) return cached;
    at = now;
    cached.windowW = cached.windowH = cached.displayW = cached.displayH = cached.displayHz = 0;
    cached.gameMemory = 0;
    if (minecraftWindow && IsWindow(minecraftWindow))
    {
        RECT client{};
        if (GetClientRect(minecraftWindow, &client)) { cached.windowW = client.right; cached.windowH = client.bottom; }
        MONITORINFOEXW monitor{};
        monitor.cbSize = sizeof(monitor);
        if (GetMonitorInfoW(MonitorFromWindow(minecraftWindow, MONITOR_DEFAULTTONEAREST), &monitor))
        {
            DEVMODEW mode{};
            mode.dmSize = sizeof(mode);
            if (EnumDisplaySettingsW(monitor.szDevice, ENUM_CURRENT_SETTINGS, &mode))
            {
                cached.displayW = (int)mode.dmPelsWidth; cached.displayH = (int)mode.dmPelsHeight; cached.displayHz = (int)mode.dmDisplayFrequency;
            }
        }
        DWORD pid = 0;
        GetWindowThreadProcessId(minecraftWindow, &pid);
        if (HANDLE process = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr)
        {
            PROCESS_MEMORY_COUNTERS memory{};
            if (GetProcessMemoryInfo(process, &memory, sizeof(memory))) cached.gameMemory = memory.WorkingSetSize;
            CloseHandle(process);
        }
    }
    MEMORYSTATUSEX ram{};
    ram.dwLength = sizeof(ram);
    if (GlobalMemoryStatusEx(&ram)) { cached.ramTotal = ram.ullTotalPhys; cached.ramFree = ram.ullAvailPhys; }
    return cached;
}

// Debug Menu: the Java-style F3 screen, text on grey see-through strips at the top left (the game and the
// world) and the top right (the computer). Only in a world, while its key has switched it on. In the letters of
// the HUD style (author, 2026-12-26: they were still the old ones).
void DrawDebugScreen(HDC hdc, int width, int)
{
    if (!debugMenuEnabled || !debugScreenShown || hudEditMode || menuOpen ||
        MinecraftDataProvider::IsGameMenuOpen() || !MinecraftDataProvider::IsInWorld())
        return;
    DebugScreen::Info info = DebugSystemInfo();
    info.title = clientName + L" (Minecraft Bedrock)";
    float fps = 0, shown = 0;
    uint32_t frameGen = 0;
    info.fpsKnown = MinecraftDataProvider::GetFps(fps);
    info.fps = fps;
    info.frameGen = info.fpsKnown && MinecraftDataProvider::GetFrameGen(shown, frameGen) &&
                    frameGen == MyClientFeatures::FrameGenRunning && shown > 0;
    info.shownFps = fps + shown;
    // The camera is only sent while nothing covers the world (chat, inventory): keep the last one a while.
    static MinecraftDataProvider::Camera lastCam{};
    static ULONGLONG lastCamAt = 0;
    MinecraftDataProvider::Camera cam{};
    if (MinecraftDataProvider::GetCamera(cam)) { lastCam = cam; lastCamAt = GetTickCount64(); }
    info.camKnown = lastCamAt && GetTickCount64() - lastCamAt < 10000;
    info.eyeX = lastCam.x; info.eyeY = lastCam.y; info.eyeZ = lastCam.z; info.yaw = lastCam.yaw; info.pitch = lastCam.pitch;
    info.serverKnown = MinecraftDataProvider::GetPingTarget(info.host, info.port);
    info.pingKnown = info.serverKnown && PingMonitor::Get(info.pingMs);
    info.clockKnown = MinecraftDataProvider::GetWorldClock(info.time, info.clockMoving);
    info.debugKnown = MinecraftDataProvider::GetDebug(info.debug);
    if (MinecraftDataProvider::Gpu gpu{}; MinecraftDataProvider::GetGpu(gpu))
    {
        info.gameGpu = gpu.name; info.directX = gpu.directX; info.featureLevel = gpu.featureLevel;
        info.videoMb = gpu.videoMb; info.vendor = gpu.vendor; info.driver = gpu.driver;
    }

    const COLORREF strip = RGB(80,80,80), ink = RGB(224,224,224);
    const bool was = inkTracking;
    if (HudMinecraftLook())
    {
        // As Java draws it: the game's own letters without a shadow, 9 pixels a line, the strip one pixel round the words.
        const float unit = std::max(1.0f, 2.0f * guiScale * debugTextSize / 100.0f);
        const auto px = [unit](int n) { return (int)std::lround(n * unit); };
        const auto column = [&](const std::vector<std::wstring>& lines, bool right)
        {
            for (size_t i = 0; i < lines.size(); i++)
            {
                if (lines[i].empty()) continue;
                const int y = px(2 + 9 * (int)i), bottom = px(2 + 9 * ((int)i + 1));
                inkTracking = true;   // letters the pixel font does not have (a pack's own name) are smooth ones
                const int words = DrawJavaChatLine(hdc, lines[i], 0, 0, INT_MAX, px(9), unit, 255, false);
                const int x = right ? width - px(2) - words : px(2);
                HudSmoothBox(hdc, x - px(1), y - px(1), words + px(1), bottom - y, 0, strip, 144);
                DrawJavaChatLine(hdc, lines[i], x, y, INT_MAX, px(9), unit, 255, true, ink, false, false);
            }
        };
        column(DebugScreen::LeftLines(info), false);
        column(DebugScreen::RightLines(info), true);
        inkTracking = was;
        return;
    }
    const int size = std::max(10, (int)std::lround(24 * guiScale * debugTextSize / 100.0));
    const int lineH = size + std::max(3, size / 4), pad = std::max(2, size / 6);
    inkTracking = true;   // the strips are see-through: so are the text's soft edges
    const auto column = [&](const std::vector<std::wstring>& lines, bool right)
    {
        int y = pad;
        for (const auto& line : lines)
        {
            if (!line.empty())
            {
                const int tw = TextWidth(hdc, line, size);
                const int x = right ? width - pad - tw - 2 * pad : pad;
                HudSmoothBox(hdc, x, y, tw + 2 * pad, lineH, 0, strip, 144);
                DrawTextSimple(hdc, x + pad, y + (lineH - size) / 2, line, ink, size);
            }
            y += lineH;
        }
    };
    column(DebugScreen::LeftLines(info), false);
    column(DebugScreen::RightLines(info), true);
    inkTracking = was;
}


constexpr int JavaChatWidth = 320, JavaChatHeight = 108;
std::array<uint8_t, MyClientJavaChat::MaxLines> javaChatLineAlpha{};
void DrawLegacyJavaChat(HDC hdc)
{
    MyClientJavaChat::Snapshot snapshot{};
    // The applied JSON profile can remain ON until title reload even after the requested toggle is OFF.
    const bool connected = MinecraftDataProvider::JavaChatSnapshot(javaChatEnabled, snapshot);
    const float scale = javaChatHud.scale;
    if (javaChatHud.y < 0) {
        RECT client{};
        const int height = overlayWindow && GetClientRect(overlayWindow, &client) ? client.bottom : 1080;
        javaChatHud.y = std::max(8, height - int(200 * scale) - 60);
    }
    const int width = int(420 * scale), height = int(200 * scale);
    const int fontSize = std::max(10, int(15 * scale)), lineHeight = std::max(14, int(20 * scale));
    const bool ready = connected && snapshot.ready && MyClientJavaChat::Fresh(snapshot.at, GetTickCount64());
    // No applied-profile acknowledgment: do not render the replacement. Actual JSON visibility is verified on the game.
    if (!ready && !hudEditMode) return;
    static MyClientJavaChat::Snapshot previous{};
    static int oldWidth = 0, oldFont = 0;
    static std::vector<std::wstring> wrapped;
    const uint32_t count = std::min(snapshot.count, MyClientJavaChat::MaxLines);
    if (count != previous.count || oldWidth != width || oldFont != fontSize ||
        std::memcmp(snapshot.lines, previous.lines, sizeof(snapshot.lines)) != 0) {
        previous = snapshot; oldWidth = width; oldFont = fontSize;
        wrapped.clear();
        for (uint32_t i = 0; i < count; ++i) {
            const char* begin = snapshot.lines[i];
            const std::string bytes(begin, std::find(begin, begin + MyClientJavaChat::MaxBytes, '\0'));
            const std::wstring text = Utf8ToWide(bytes);
            std::wstring line;
            for (size_t at = 0; at < text.size(); ++at) {
                const wchar_t ch = text[at];
                if (ch == 0xa7 && at + 1 < text.size()) { ++at; continue; }
                if (ch == L'\n') { wrapped.push_back(line); line.clear(); continue; }
                if (ch < 32) continue;
                line += ch;
                if (TextWidth(hdc, line, fontSize) <= width - int(16 * scale)) continue;
                size_t split = line.find_last_of(L' ');
                if (split == std::wstring::npos || split == 0) split = line.size() - 1;
                if (split && line[split - 1] >= 0xd800 && line[split - 1] <= 0xdbff) --split;
                if (!split) continue;
                wrapped.push_back(line.substr(0, split));
                line.erase(0, split);
                if (!line.empty() && line.front() == L' ') line.erase(0, 1);
            }
            if (!line.empty()) wrapped.push_back(line);
        }
    }
    std::vector<std::wstring> lines = ready ? wrapped : std::vector<std::wstring>{};
    // When the module is OFF, HUD Edit shows no placeholder or frame: the box cannot be grabbed then (hit test needs javaChatEnabled).
    if (hudEditMode && javaChatEnabled && lines.empty()) lines = {L"Java Chat", Lang::T(L"HUD調整でこの欄をドラッグして移動できます。", L"Drag this box in HUD Edit to move it."), L"<Player> Hello, OriginX!"};
    const size_t maxLines = std::max(1, (height - int(12 * scale)) / lineHeight);
    if (lines.size() > maxLines) lines.erase(lines.begin(), lines.end() - maxLines);
    if (!lines.empty()) {
        const int shownHeight = int(lines.size()) * lineHeight + int(12 * scale);
        const int y = javaChatHud.y + height - shownHeight;
        DrawHudBox(hdc, HudElementId::JavaChat, javaChatHud.x, y, width, shownHeight, 0, RGB(14,14,18));
        for (size_t i = 0; i < lines.size(); ++i)
            DrawHudText(hdc, HudElementId::JavaChat, javaChatHud.x + int(8 * scale), y + int(6 * scale) + int(i) * lineHeight,
                lines[i], HudColor(HudElementId::JavaChat, HudText, RGB(255,255,255)), fontSize);
    }
    if (hudEditMode && javaChatEnabled) DrawOutline(hdc, javaChatHud.x, javaChatHud.y, width, height,
        selectedHud == HudElementId::JavaChat ? RGB(80,180,255) : RGB(130,140,160));
}

const ItemIcons::Image& JavaChatFont()
{
    static uint64_t loadedRevision = 0;
    static ItemIcons::Image atlas;
    const auto revision = MinecraftDataProvider::GameTextureRevision();
    if (revision != loadedRevision) {
        loadedRevision = revision;
        atlas = {};
        const auto root = MinecraftDataProvider::GameTextureDirectory();
        if (!root.empty()) {
            for (const auto& base : {std::filesystem::path(root) / L"textures/font",
                 std::filesystem::path(root) / L"data/resource_packs/vanilla/textures/font",
                 std::filesystem::path(root) / L"data/resource_packs/vanilla/font"}) {
                for (const auto* file : {L"default8.png", L"ascii.png"}) {
                    ItemIcons::Image candidate;
                    if (ItemIcons::DecodeWic((base / file).wstring(), candidate) &&
                        PixelFont::Find(candidate.bgra.data(), candidate.w, candidate.h).pitch) {
                        atlas = std::move(candidate);
                        return atlas;
                    }
                }
            }
        }
    }
    return atlas;
}

// Its letters (PixelFont.h). Read once for each font.
using PixelLetter = PixelFont::Letter;
const PixelLetter& PixelLetterOf(const ItemIcons::Image& atlas, wchar_t ch)
{
    static std::array<PixelLetter, 128> letters{};
    static uint64_t readFor = ~0ull;
    static int readWidth = 0;
    if (const auto revision = MinecraftDataProvider::GameTextureRevision(); revision != readFor || atlas.w != readWidth) {
        readFor = revision;
        readWidth = atlas.w;
        letters = PixelFont::Read(atlas.bgra.data(), atlas.w, atlas.h, PixelFont::Find(atlas.bgra.data(), atlas.w, atlas.h));
    }
    return letters[ch & 127];
}

// Where a line's squares go: straight into the back buffer (a whole HUD in these letters is thousands of them, and GDI takes one
// call for each), or through GDI when the picture is not ours or its clip is not a plain rectangle.
struct PixelInk
{
    HDC dc;
    uint32_t* px = nullptr;
    int stride = 0;
    POINT origin{};
    RECT clip{};
    explicit PixelInk(HDC hdc) : dc(hdc)
    {
        int width = 0, height = 0;
        uint32_t* bits = DibPixels(hdc, width, height);
        const int kind = bits ? GetClipBox(hdc, &clip) : ERROR;
        if (kind != SIMPLEREGION && kind != NULLREGION) return;
        LPtoDP(hdc, reinterpret_cast<POINT*>(&clip), 2);
        LPtoDP(hdc, &origin, 1);
        clip = {std::max<LONG>(clip.left, 0), std::max<LONG>(clip.top, 0), std::min<LONG>(clip.right, width), std::min<LONG>(clip.bottom, height)};
        px = bits;
        stride = width;
        GdiFlush();
    }
    void Fill(const RECT& r, COLORREF color) const
    {
        if (!px) {
            SetDCBrushColor(dc, color);
            FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
            return;
        }
        const uint32_t rgb = (uint32_t(GetRValue(color)) << 16) | (uint32_t(GetGValue(color)) << 8) | GetBValue(color);
        const LONG left = std::max(r.left + origin.x, clip.left), right = std::min(r.right + origin.x, clip.right);
        const LONG top = std::max(r.top + origin.y, clip.top), bottom = std::min(r.bottom + origin.y, clip.bottom);
        for (LONG y = top; y < bottom; ++y) for (LONG x = left; x < right; ++x) px[size_t(y) * stride + x] = rgb;
    }
};

// In the game's own letters, with its colour codes and shadow. Returns where the line ends; `draw` false only measures.
int DrawJavaChatLine(HDC dc, std::wstring_view line, int x, int y, int right, int height, float scale, uint8_t alpha, bool draw, COLORREF base, bool italic, bool shaded)
{
    const auto& atlas = JavaChatFont();
    const int cell = atlas.w / 16;
    const int font = std::max(1, int(9 * scale)), dot = std::max(1, int(scale));
    constexpr COLORREF colours[] = {
        RGB(0,0,0), RGB(0,0,170), RGB(0,170,0), RGB(0,170,170),
        RGB(170,0,0), RGB(170,0,170), RGB(255,170,0), RGB(170,170,170),
        RGB(85,85,85), RGB(85,85,255), RGB(85,255,85), RGB(85,255,255),
        RGB(255,85,85), RGB(255,85,255), RGB(255,255,85), RGB(255,255,255)
    };
    COLORREF colour = base;
    bool bold = false;
    std::optional<PixelInk> squares;
    for (size_t i = 0; i < line.size() && x < right; ++i) {
        const wchar_t ch = line[i];
        if (ch == 0xa7 && i + 1 < line.size()) {
            const wchar_t code = static_cast<wchar_t>(std::towlower(line[++i]));
            const auto index = std::wstring_view(L"0123456789abcdef").find(code);
            if (index != std::wstring_view::npos) { colour = colours[index]; bold = false; }
            else if (code == L'l') bold = true;
            else if (code == L'r') { colour = base; bold = false; }
            continue;
        }
        if (ch < 32) continue;
        const bool bitmap = cell && ch < 127;
        std::wstring glyph;
        int advance = std::max(1, int((ch == L' ' ? 4 : 8) * scale));
        const PixelLetter* const letter = bitmap && ch != L' ' ? &PixelLetterOf(atlas, ch) : nullptr;
        if (letter) {
            advance = std::max(1, int((letter->width + 1) * scale));
        } else if (!bitmap) {
            glyph.assign(1, ch);
            if (ch >= 0xd800 && ch <= 0xdbff && i + 1 < line.size() &&
                line[i + 1] >= 0xdc00 && line[i + 1] <= 0xdfff) glyph += line[++i];
            advance = std::max(1, TextWidth(dc, glyph, font));
        }
        if (draw && ch != L' ') {
            for (int shadow = shaded ? 1 : 0; shadow >= 0; --shadow) {
                const COLORREF tint = shadow ? RGB(GetRValue(colour)/4, GetGValue(colour)/4, GetBValue(colour)/4) : colour;
                const int dx = x + shadow * dot, dy = y + shadow * dot;
                if (letter) {
                    if (!squares) squares.emplace(dc);
                    for (int sy = 0; sy < 8; ++sy) for (int sx = 0; sx < letter->width; ++sx) {
                        if (!(letter->rows[sy] >> sx & 1)) continue;
                        const int lean = italic ? int((7 - sy) * scale / 4) : 0;
                        const RECT pixel{dx + lean + int(sx * scale), dy + int(sy * scale),
                            dx + lean + int((sx + 1) * scale) + (bold ? dot : 0), dy + int((sy + 1) * scale)};
                        squares->Fill(pixel, tint);
                    }
                } else {
                    DrawTextSimple(dc, dx, dy, glyph, tint, font);
                    if (bold) DrawTextSimple(dc, dx + dot, dy, glyph, tint, font);
                    squares.reset();   // GDI drew: flushed again before the next squares
                }
                if (alpha != 255 && tint != RGB(0,0,0)) {
                    POINT origin{dx, dy};
                    LPtoDP(dc, &origin, 1);
                    const uint32_t rgb = (GetRValue(tint) << 16) | (GetGValue(tint) << 8) | GetBValue(tint);
                    translucentRects.push_back({origin.x, origin.y, origin.x + advance + dot, origin.y + height, rgb, alpha});
                }
            }
        }
        x += advance + (bold ? dot : 0);
    }
    return x;
}

void DrawJavaChat(HDC dc)
{
    const int chatState = MinecraftDataProvider::GameChatState();
    if (chatState < 0) { DrawLegacyJavaChat(dc); return; }
    MyClientJavaChat::Snapshot snapshot{};
    const auto now = GetTickCount64();
    const bool connected = MinecraftDataProvider::JavaChatSnapshot(javaChatEnabled, snapshot);
    const bool ready = connected && snapshot.ready && MyClientJavaChat::Fresh(snapshot.at, now);
    static JavaChatDisplay::History history;
    if (ready) history.Update(snapshot, now);
    else if (!connected) history = {};
    if (!ready && !(hudEditMode && javaChatEnabled)) return;
    const float scale = javaChatHud.scale;
    const int width = int(JavaChatWidth * scale), lineHeight = std::max(1, int(9 * scale));
    const int height = lineHeight * MyClientJavaChat::MaxLines;
    if (javaChatHud.y < 0) {
        RECT client{};
        if (overlayWindow) GetClientRect(overlayWindow, &client);
        javaChatHud.y = std::max(8, int(client.bottom) - height - 60);
    }
    constexpr HudElementId look = HudElementId::JavaChat;
    const COLORREF ink = HudColor(look, HudText, RGB(255,255,255));
    const int x = javaChatHud.x, padding = int(2 * scale);
    int y = javaChatHud.y + height;
    const int saved = SaveDC(dc);
    if (!saved) return;
    if (!HudBoxOn(look))
    {
        // Without a box: the frame, or the clear ground letters need, first (both clear what is under them).
        int lines = 0;
        if (ready) for (unsigned i = 0; i < std::min(snapshot.count, MyClientJavaChat::MaxLines); i++)
            lines += static_cast<uint8_t>(255 * JavaChatDisplay::Opacity(now - history.born[i], chatState == 1)) != 0;
        if (!lines && hudEditMode) lines = 1;
        if (lines && HudFrameOnly(look)) DrawHudBorder(dc, look, x - 4, y - lines * lineHeight - 4, width + 8, lines * lineHeight + 8, 0);
        else if (lines) HudSmoothBox(dc, x, y - lines * lineHeight, width, lines * lineHeight, 0, kHudClear, 0);
    }
    IntersectClipRect(dc, x, javaChatHud.y, x + width, y);
    if (ready) for (unsigned i = std::min(snapshot.count, MyClientJavaChat::MaxLines); i-- > 0;) {
        const auto alpha = static_cast<uint8_t>(255 * JavaChatDisplay::Opacity(now - history.born[i], chatState == 1));
        if (!alpha) continue;
        javaChatLineAlpha[i] = alpha;
        y -= lineHeight;
        if (HudBoxOn(look)) HudSmoothBox(dc, x, y, width, lineHeight, 0, HudColor(look, HudBox, RGB(0,0,0)), HudSeeThrough(look) ? alpha / 2 : alpha);
        const char* begin = snapshot.lines[i];
        DrawJavaChatLine(dc, Utf8ToWide(std::string(begin, std::find(begin, begin + MyClientJavaChat::MaxBytes, '\0'))),
                         x + padding, y, x + width - padding, lineHeight, scale, alpha, true, ink);
    }
    if (hudEditMode && javaChatEnabled && y == javaChatHud.y + height)
        DrawJavaChatLine(dc, L"<Player> Hello, OriginX!", x + padding, y - lineHeight, x + width - padding, lineHeight, scale, 255, true, ink);
    RestoreDC(dc, saved);
    if (hudEditMode && javaChatEnabled) DrawOutline(dc, x, javaChatHud.y, width, height,
        selectedHud == HudElementId::JavaChat ? RGB(80,180,255) : RGB(130,140,160));
}

#include "MapHud.h"
bool WorldMapOpen() { return MinimapHud::open; }
RECT WorldMapChunksButton(int w);
// ------------------------- Waypoints (design 2026-12-02 map features §2) -------------------------
// The list of the world the map is showing, its file maps\<world>\waypoints.txt, the death point, and drawing on the
// minimap, the world map and the screen. Only in your own world and on Realms. Log: logs\hud-map.log.
#include "Waypoints.h"
void MapDiag(const char* format, ...)
{
    static FILE* file = nullptr;
    static bool opened = false;
    if (!opened) {
        opened = true;
        wchar_t local[MAX_PATH]{};
        const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
        if (size && size < MAX_PATH) {
            const std::wstring folder = std::wstring(local) + L"\\MyClient\\logs";
            CreateDirectoryW((std::wstring(local) + L"\\MyClient").c_str(), nullptr);
            CreateDirectoryW(folder.c_str(), nullptr);
            file = _wfopen((folder + L"\\hud-map.log").c_str(), L"wb");
        }
    }
    if (!file) return;
    SYSTEMTIME now{};
    GetLocalTime(&now);
    std::fprintf(file, "%02u:%02u:%02u.%03u INFO [OriginX] ", now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
    char text[2048];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof text, format, args);
    va_end(args);
    std::fprintf(file, "%s\r\n", text);
    std::fflush(file);
}
namespace WaypointHud {
using MyClientWaypoints::Waypoint;
std::vector<Waypoint> list;
std::filesystem::path folder;   // the world folder `list` belongs to
MyClientWaypoints::DeathTracker death;
int allowedLogged = -1;
// World map: the right-click popup, the editor and the list panel.
bool popup = false; POINT popupAt{}; int popupTarget = -1; int popupX = 0, popupZ = 0;
int editing = -1;               // -1 closed, -2 a new one, else the index being edited
std::wstring editName; int editColor = 0; Waypoint editAt{};
bool listOpen = false; int listScroll = 0;

const char* DimName(int d) { return d == 0 ? "overworld" : d == 1 ? "nether" : d == 2 ? "end" : "other"; }
bool Allowed() { return MinimapHud::ready && MyClientMap::AutoMobs(MinimapHud::snapshot.locality, MinimapHud::snapshot.realm != 0); }
int Dim() { return MinimapHud::snapshot.dimension; }
COLORREF Color(int i) { const uint32_t c = MyClientWaypoints::kColorRgb[std::clamp(i, 0, MyClientWaypoints::kColors - 1)]; return RGB((c >> 16) & 255, (c >> 8) & 255, c & 255); }
void Close() { popup = false; editing = -1; }

void Save()
{
    if (folder.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    const auto path = folder / L"waypoints.txt", temp = folder / L"waypoints.txt.tmp";
    bool ok = false;
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        const std::string text = MyClientWaypoints::Serialize(list);
        out << text;
        ok = static_cast<bool>(out);
    }
    if (ok) {
        if (!MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) { MapDiag("Waypoints: save failed (rename error %lu)", GetLastError()); return; }
        MapDiag("Waypoints: saved %zu", list.size());
    } else MapDiag("Waypoints: save failed (write error %d)", errno);
}

void Load()
{
    list.clear();
    std::ifstream in(folder / L"waypoints.txt", std::ios::binary);
    if (!in) { MapDiag("Waypoints: none saved for this world yet"); return; }
    std::stringstream text;
    text << in.rdbuf();
    int skipped = 0;
    list = MyClientWaypoints::Parse(text.str(), &skipped);
    MapDiag("Waypoints: loaded %zu from waypoints.txt", list.size());
    if (skipped) MapDiag("Waypoints: skipped %d broken line(s)", skipped);
}

// Every GUI tick, after MinimapHud::Tick.
void Tick()
{
    if (!MinimapHud::ready) return;
    const auto& world = MinimapHud::Maps().WorldFolder();
    if (world != folder) { Close(); folder = world; Load(); }
    const bool allowed = Allowed();
    if (int(allowed) != allowedLogged) {
        allowedLogged = int(allowed);
        MapDiag(allowed ? "Waypoints: shown here (own world or Realms)" : "Waypoints: hidden here (server)");
        if (!allowed) Close();
    }
    if (!allowed) return;
    const auto& at = MinimapHud::snapshot;
    int health = 0;
    const bool known = MinecraftDataProvider::GetPlayerHealth(health);
    if (death.Update(known, health) && deathPointEnabled) {
        list.erase(std::remove_if(list.begin(), list.end(), [](const Waypoint& w) { return w.death; }), list.end());
        Waypoint w{"Death", 0, int(std::floor(at.x)), int(std::floor(at.y)), int(std::floor(at.z)), Dim()};
        w.death = true;
        if (MyClientWaypoints::Add(list, w)) {
            MapDiag("Death point: health -> 0 at %d %d %d (%s)", w.x, w.y, w.z, DimName(w.dim));
            Save();
        } else MapDiag("Death point: not added (the list is full)");
    }
    for (size_t i = 0; i < list.size(); ++i) {
        const auto& w = list[i];
        if (w.death && w.dim == Dim() && MyClientWaypoints::Reached(w, at.x, at.y, at.z)) {
            MapDiag("Death point: reached at %d %d %d, removed", w.x, w.y, w.z);
            list.erase(list.begin() + i);
            Save();
            break;
        }
    }
}

void Diamond(HDC dc, float x, float y, float r, COLORREF color)
{
    const float ox[4] = {x, x + r + 1.5f, x, x - r - 1.5f}, oy[4] = {y - r - 1.5f, y, y + r + 1.5f, y};
    FillPolygonSmooth(dc, ox, oy, 4, RGB(10, 10, 14));
    const float xs[4] = {x, x + r, x, x - r}, ys[4] = {y - r, y, y + r, y};
    FillPolygonSmooth(dc, xs, ys, 4, color);
}

// On the round minimap: inside, or held on the rim when farther away.
void DrawOnMinimap(HDC dc, int x, int y, int size, const MyClientMap::View& view)
{
    if (!Allowed()) return;
    const double cx = x + size / 2.0, cy = y + size / 2.0, rim = size / 2.0 - 9;
    for (const auto& w : list) {
        if (!w.shown || w.dim != Dim()) continue;
        auto p = view.Project(w.x + 0.5, w.z + 0.5);
        const double d = std::hypot(p.first, p.second);
        if (d > rim) { p.first *= rim / d; p.second *= rim / d; }
        Diamond(dc, float(cx + p.first), float(cy + p.second), 4.5f, Color(w.color));
    }
}

// The world-map marker under (sx, sy), or -1.
int HitOnWorld(int width, int height, int sx, int sy)
{
    for (int i = int(list.size()) - 1; i >= 0; --i) {
        const auto& w = list[i];
        if (w.dim != Dim()) continue;
        const auto p = MinimapHud::worldView.Project(w.x + 0.5, w.z + 0.5);
        if (std::abs(width / 2 + p.first - sx) <= 8 && std::abs(height / 2 + p.second - sy) <= 8) return i;
    }
    return -1;
}

void DrawOnWorld(HDC dc, int width, int height)
{
    if (!Allowed()) return;
    for (const auto& w : list) {
        if (w.dim != Dim()) continue;
        const auto p = MinimapHud::worldView.Project(w.x + 0.5, w.z + 0.5);
        const int px = width / 2 + int(p.first), py = height / 2 + int(p.second);
        if (px < -20 || py < 30 || px > width + 20 || py > height - 30) continue;
        Diamond(dc, float(px), float(py), 6.f, w.shown ? Color(w.color) : RGB(110, 110, 120));
        const std::wstring name = Utf8ToWide(w.name);
        const int tw = TextWidth(dc, name, 13);
        DrawRoundBox(dc, px + 10, py - 10, tw + 10, 20, 5, RGB(14, 14, 18));
        DrawTextSimple(dc, px + 15, py - 8, name, w.shown ? RGB(255, 255, 255) : RGB(150, 150, 160), 13);
    }
}

void DrawOnScreenWith(HDC dc, int width, int height, const MyClientWaypoints::Camera& c);
// Name and distance where the waypoint is in the world (Chunk Border's camera).
void DrawOnScreen(HDC dc, int width, int height)
{
    if (!Allowed() || !waypointsOnScreen || list.empty()) return;
    MinecraftDataProvider::Camera c{};
    if (!MinecraftDataProvider::GetCamera(c)) return;
    DrawOnScreenWith(dc, width, height, MyClientWaypoints::Camera{c.x, c.y, c.z, c.yaw, c.pitch, c.fov});
}
void DrawOnScreenWith(HDC dc, int width, int height, const MyClientWaypoints::Camera& c)
{
    const auto& cam = c;
    for (const auto& w : list) {
        if (!w.shown || w.dim != Dim()) continue;
        double sx = 0, sy = 0;
        if (!MyClientWaypoints::ToScreen(cam, w.x + 0.5, w.y + 1.0, w.z + 0.5, width, height, sx, sy)) continue;
        const int meters = int(std::lround(std::sqrt((w.x + 0.5 - c.x) * (w.x + 0.5 - c.x) + (w.y + 1.0 - c.y) * (w.y + 1.0 - c.y) + (w.z + 0.5 - c.z) * (w.z + 0.5 - c.z))));
        const std::wstring text = Utf8ToWide(w.name) + L"  " + std::to_wstring(meters) + L"m";
        Diamond(dc, float(sx), float(sy), 5.f, Color(w.color));
        if (HudMinecraftLook()) {   // like the name over a player
            const int tw = GameTextWidth(dc, text, 2.f);
            HudSmoothBox(dc, int(sx) - tw / 2 - 4, int(sy) - 34, tw + 8, 22, 0, RGB(0, 0, 0), 110);
            GameText(dc, int(sx) - tw / 2, int(sy) - 30, text, RGB(255, 255, 255), 2.f);
            continue;
        }
        const int tw = TextWidth(dc, text, 13);
        DrawRoundBox(dc, int(sx) - tw / 2 - 6, int(sy) - 32, tw + 12, 20, 5, RGB(14, 14, 18));
        DrawTextCentered(dc, int(sx) - tw / 2 - 6, int(sy) - 32, tw + 12, 20, text, RGB(255, 255, 255), 13);
    }
}

// ---- world-map popup, editor and list ----
RECT PopupItem(int i) { return RECT{popupAt.x, popupAt.y + i * 28, popupAt.x + 170, popupAt.y + (i + 1) * 28}; }
std::vector<std::wstring> PopupItems()
{
    if (popupTarget >= 0) return {L"Edit", list[popupTarget].shown ? L"Hide" : L"Show", L"Delete"};
    return {L"Add waypoint here"};
}
RECT EditorBox(int w, int h) { return RECT{w / 2 - 170, h / 2 - 105, w / 2 + 170, h / 2 + 105}; }
RECT EditorSwatch(int w, int h, int i) { const RECT b = EditorBox(w, h); return RECT{b.left + 20 + i * 38, b.top + 104, b.left + 48 + i * 38, b.top + 132}; }
RECT EditorButton(int w, int h, int i) { const RECT b = EditorBox(w, h); return RECT{b.right - 20 - (2 - i) * 100 + 10, b.bottom - 44, b.right - 20 - (1 - i) * 100, b.bottom - 14}; }
RECT ListButton(int w) { const RECT c = WorldMapChunksButton(w); return RECT{c.left - 116, c.top, c.left - 10, c.bottom}; }
RECT ListPanel(int w, int h) { return RECT{w - 380, 40, w - 90, h - 40}; }   // left of the close button
RECT ListRow(int w, int h, int i) { const RECT p = ListPanel(w, h); return RECT{p.left + 8, p.top + 44 + i * 34, p.right - 8, p.top + 44 + i * 34 + 30}; }
RECT ListHere(int w, int h) { const RECT p = ListPanel(w, h); return RECT{p.right - 98, p.top + 8, p.right - 8, p.top + 34}; }

// The ground's Y where the live map has it, else your own Y (the saved map keeps no heights).
int HeightAt(int x, int z)
{
    const auto& s = MinimapHud::snapshot;
    const int ix = x - s.originX, iz = z - s.originZ, n = MyClientMap::Window;
    if (ix >= 0 && iz >= 0 && ix < n && iz < n && (s.cells[iz * n + ix] & 0x80000000u)) return s.heights[iz * n + ix] + 1;
    return int(std::floor(s.y));
}

void OpenEditor(int index, Waypoint at)
{
    popup = false;
    editing = index;
    editAt = at;
    editName = index >= 0 ? Utf8ToWide(list[index].name) : L"";
    editColor = index >= 0 ? list[index].color : int((list.size() + 2) % MyClientWaypoints::kColors);
    if (index < 0 && editColor == 0) editColor = 1;   // red is the death point's
}

void SaveEditor()
{
    Waypoint w = editAt;
    w.name = WideToUtf8(editName);
    w.color = editColor;
    if (editing >= 0 && editing < int(list.size())) {
        w.shown = list[editing].shown;
        w.death = list[editing].death;
        w.name = MyClientWaypoints::CleanName(w.name);
        if (w.name.empty()) return;
        list[editing] = w;
        MapDiag("Waypoints: edited \"%s\" at %d %d %d (%s)", w.name.c_str(), w.x, w.y, w.z, DimName(w.dim));
    } else {
        if (!MyClientWaypoints::Add(list, w)) { MapDiag("Waypoints: not added (empty name or %d already)", MyClientWaypoints::kMaxWaypoints); return; }
        MapDiag("Waypoints: added \"%s\" at %d %d %d (%s)", list.back().name.c_str(), w.x, w.y, w.z, DimName(w.dim));
    }
    editing = -1;
    Save();
}

void DrawEditor(HDC dc, int w, int h)
{
    const RECT b = EditorBox(w, h);
    DrawRoundBox(dc, b.left, b.top, b.right - b.left, b.bottom - b.top, 10, RGB(22, 24, 34));
    DrawTextSimple(dc, b.left + 20, b.top + 14, editing >= 0 ? L"Edit waypoint" : L"New waypoint", RGB(255, 255, 255), 15);
    DrawTextSimple(dc, b.right - 150, b.top + 16, L"X " + std::to_wstring(editAt.x) + L"  Y " + std::to_wstring(editAt.y) + L"  Z " + std::to_wstring(editAt.z), RGB(170, 170, 185), 12);
    DrawRoundBox(dc, b.left + 20, b.top + 48, b.right - b.left - 40, 36, 6, RGB(40, 42, 56));
    const bool blink = (GetTickCount64() / 500) % 2 == 0;
    const std::wstring typed = editName + imeComposing;   // with the Japanese text still being converted
    DrawTextSimple(dc, b.left + 32, b.top + 56, typed.empty() ? std::wstring(L"Name") : typed + (blink ? L"|" : L""), typed.empty() ? RGB(120, 120, 135) : RGB(255, 255, 255), 14);
    imeAnchor = {b.left + 32 + TextWidth(dc, typed, 14), b.top + 84};
    for (int i = 0; i < MyClientWaypoints::kColors; ++i) {
        const RECT s = EditorSwatch(w, h, i);
        if (i == editColor) DrawRoundBox(dc, s.left - 3, s.top - 3, s.right - s.left + 6, s.bottom - s.top + 6, 8, RGB(255, 255, 255));
        DrawRoundBox(dc, s.left, s.top, s.right - s.left, s.bottom - s.top, 6, Color(i));
    }
    const wchar_t* labels[2] = {L"Cancel", L"Save"};
    for (int i = 0; i < 2; ++i) {
        const RECT r = EditorButton(w, h, i);
        DrawRoundBox(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, 6, i == 1 ? CurrentTheme().accent : RGB(44, 46, 60));
        DrawTextCentered(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, labels[i], RGB(255, 255, 255), 13);
    }
}

void DrawList(HDC dc, int w, int h)
{
    const RECT p = ListPanel(w, h);
    DrawRoundBox(dc, p.left, p.top, p.right - p.left, p.bottom - p.top, 10, RGB(20, 22, 30));
    DrawTextSimple(dc, p.left + 14, p.top + 12, L"Waypoints", RGB(255, 255, 255), 15);
    const RECT here = ListHere(w, h);
    DrawRoundBox(dc, here.left, here.top, here.right - here.left, here.bottom - here.top, 6, CurrentTheme().accent);
    DrawTextCentered(dc, here.left, here.top, here.right - here.left, here.bottom - here.top, L"+ Here", RGB(255, 255, 255), 13);
    const auto& at = MinimapHud::snapshot;
    int row = 0;
    for (const auto& wp : list) {
        if (wp.dim != Dim()) continue;
        const RECT r = ListRow(w, h, row++);
        if (r.bottom > p.bottom - 8) break;
        DrawRoundBox(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, 6, RGB(32, 34, 46));
        Diamond(dc, float(r.left + 16), float(r.top + 15), 5.f, wp.shown ? Color(wp.color) : RGB(110, 110, 120));
        DrawTextSimple(dc, r.left + 30, r.top + 7, Utf8ToWide(wp.name), wp.shown ? RGB(255, 255, 255) : RGB(150, 150, 160), 13);
        const int meters = int(std::lround(std::hypot(wp.x + 0.5 - at.x, wp.z + 0.5 - at.z)));
        const std::wstring dist = std::to_wstring(meters) + L"m";
        DrawTextSimple(dc, r.right - 12 - TextWidth(dc, dist, 12), r.top + 8, dist, RGB(170, 170, 185), 12);
    }
    if (!row) DrawTextSimple(dc, p.left + 14, p.top + 52, Lang::T(L"地図を右クリックすると足せます", L"Right-click the map to add one"), RGB(150, 150, 165), 12);
}

void DrawWorldOverlays(HDC dc, int w, int h)
{
    if (!Allowed()) return;
    {   const RECT b = ListButton(w);
        DrawRoundBox(dc, b.left, b.top, b.right - b.left, b.bottom - b.top, 6, listOpen ? CurrentTheme().accent : RGB(40, 40, 52));
        DrawTextCentered(dc, b.left, b.top, b.right - b.left, b.bottom - b.top, L"Waypoints", RGB(255, 255, 255), 13); }
    if (listOpen) DrawList(dc, w, h);
    if (popup) {
        const auto items = PopupItems();
        DrawRoundBox(dc, popupAt.x - 4, popupAt.y - 4, 178, int(items.size()) * 28 + 8, 8, RGB(22, 24, 34));
        for (size_t i = 0; i < items.size(); ++i) {
            const RECT r = PopupItem(int(i));
            const bool hover = PtInRect(&r, MinimapHud::cursor);
            if (hover) DrawRoundBox(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, 5, RGB(48, 50, 66));
            DrawTextSimple(dc, r.left + 10, r.top + 6, items[i], items[i] == L"Delete" ? RGB(255, 110, 110) : RGB(255, 255, 255), 13);
        }
    }
    if (editing != -1) DrawEditor(dc, w, h);
}

// A left press on the world map; true when it was ours (no drag starts).
bool WorldClick(int w, int h, POINT p)
{
    if (!Allowed()) return false;
    if (editing != -1) {
        for (int i = 0; i < MyClientWaypoints::kColors; ++i) { const RECT s = EditorSwatch(w, h, i); if (PtInRect(&s, p)) { editColor = i; return true; } }
        { const RECT r = EditorButton(w, h, 0); if (PtInRect(&r, p)) { editing = -1; return true; } }
        { const RECT r = EditorButton(w, h, 1); if (PtInRect(&r, p)) { SaveEditor(); return true; } }
        return true;   // the editor keeps the clicks
    }
    if (popup) {
        const auto items = PopupItems();
        for (size_t i = 0; i < items.size(); ++i) {
            const RECT r = PopupItem(int(i));
            if (!PtInRect(&r, p)) continue;
            popup = false;
            if (popupTarget < 0) OpenEditor(-2, Waypoint{"", 0, popupX, HeightAt(popupX, popupZ), popupZ, Dim()});
            else if (items[i] == L"Edit") OpenEditor(popupTarget, list[popupTarget]);
            else if (items[i] == L"Delete") { MapDiag("Waypoints: deleted \"%s\"", list[popupTarget].name.c_str()); list.erase(list.begin() + popupTarget); Save(); }
            else { list[popupTarget].shown = !list[popupTarget].shown; MapDiag("Waypoints: \"%s\" %s", list[popupTarget].name.c_str(), list[popupTarget].shown ? "shown" : "hidden"); Save(); }
            return true;
        }
        popup = false;
        return true;
    }
    { const RECT b = ListButton(w); if (PtInRect(&b, p)) { listOpen = !listOpen; return true; } }
    if (listOpen) {
        const RECT panel = ListPanel(w, h);
        if (!PtInRect(&panel, p)) return false;
        const RECT here = ListHere(w, h);
        if (PtInRect(&here, p)) {
            const auto& at = MinimapHud::snapshot;
            OpenEditor(-2, Waypoint{"", 0, int(std::floor(at.x)), int(std::floor(at.y)), int(std::floor(at.z)), Dim()});
            return true;
        }
        int row = 0;
        for (const auto& wp : list) {
            if (wp.dim != Dim()) continue;
            const RECT r = ListRow(w, h, row++);
            if (PtInRect(&r, p)) { MinimapHud::worldView.x = wp.x + 0.5; MinimapHud::worldView.z = wp.z + 0.5; return true; }
        }
        return true;
    }
    return false;
}

void WorldRightClick(int w, int h, POINT p)
{
    if (!Allowed() || editing != -1) return;
    popupTarget = HitOnWorld(w, h, p.x, p.y);
    const auto at = MinimapHud::worldView.Unproject(p.x - w / 2.0, p.y - h / 2.0);
    popupX = int(std::floor(at.first));
    popupZ = int(std::floor(at.second));
    popupAt = POINT{std::min<LONG>(p.x, w - 180), std::min<LONG>(p.y, h - 120)};
    popup = true;
}

// Typing in the editor; true when the key was ours.
bool Char(wchar_t c)
{
    if (editing == -1) return false;
    if (c == L'\r') SaveEditor();
    else if (c == 27) editing = -1;
    else if (c == L'\b') { if (!editName.empty()) editName.pop_back(); }
    else if (c >= 32 && c != 127 && editName.size() < MyClientWaypoints::kMaxName) editName.push_back(c);
    return true;
}
bool Escape() { if (editing != -1) { editing = -1; return true; } if (popup) { popup = false; return true; } return false; }

// The matching place in the other dimension, as a line of text ("" in the End or when off).
std::wstring OtherDimension(double x, double z)
{
    if (!netherCoords || (Dim() != 0 && Dim() != 1)) return L"";
    const auto c = MyClientWaypoints::Convert(int(std::floor(x)), int(std::floor(z)), Dim());
    return std::wstring(Dim() == 0 ? L"Nether X " : L"Overworld X ") + std::to_wstring(c.first) + L" / Z " + std::to_wstring(c.second);
}
} // namespace WaypointHud

// A waypoint's name is being typed on the world map (the keys are text, not the HUD's shortcuts).
bool WaypointTyping() { return MinimapHud::open && WaypointHud::editing != -1; }

int MinimapDiameter(){return int((128+64*minimapSize)*minimapHud.scale);}
// Text on the bare overlay: smoothed edges mix with the colour key (magenta) and look pink, so this text is drawn
// without smoothing, with a 1-pixel black outline around it (2026-12-07, minimap coordinates).
void DrawTextOutlined(HDC dc,int x,int y,int w,int h,const std::wstring& text,COLORREF color,int size){
 static std::map<std::pair<int,int>,HFONT> fonts;
 HFONT& font=fonts[{size,uiFontWeight}];
 if(!font)font=CreateFontW(size,0,0,0,uiFontWeight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,NONANTIALIASED_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Segoe UI");
 HFONT old=(HFONT)SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);
 auto put=[&](int dx,int dy,COLORREF c){SetTextColor(dc,c);RECT r{x+dx,y+dy,x+dx+w,y+dy+h};DrawTextW(dc,text.c_str(),-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);};
 for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)if(dx||dy)put(dx,dy,RGB(0,0,0));
 put(0,0,color);
 SelectObject(dc,old);
}
COLORREF MinimapBorderColor(){return minimapBorderIndex<kMinimapBorderCount?kMinimapBorders[minimapBorderIndex]:HsvToRgb(minimapBorderHsv);}
void DrawMinimap(HDC dc){
 if(!minimapEnabled)return;
 RECT r{};GetClientRect(overlayWindow,&r);int size=MinimapDiameter();
 if(minimapHud.x<0)minimapHud.x=std::max(8,int(r.right)-size-20);
 if(MinimapHud::hive || !MinimapHud::ready){   // nothing at all on The Hive (its rules deny minimaps); or no map from the game yet
  if(!hudEditMode)return;
  NoteHud(HudElementId::Minimap,minimapHud.x,minimapHud.y,size,size);   // its place can still be chosen
  DrawOutline(dc,minimapHud.x,minimapHud.y,size,size,selectedHud==HudElementId::Minimap?RGB(80,180,255):RGB(150,160,185));
  const float unit=std::max(1.f,std::floor(2*minimapHud.scale));
  if(HudMinecraftLook())GameText(dc,minimapHud.x+(size-GameTextWidth(dc,L"Minimap",unit))/2,minimapHud.y+(size-int(7*unit))/2,L"Minimap",RGB(255,255,255),unit);
  else DrawTextOutlined(dc,minimapHud.x,minimapHud.y,size,size,L"Minimap",RGB(255,255,255),14);
  return;
 }
 MyClientMap::View view{MinimapHud::snapshot.x,MinimapHud::snapshot.z,double(1<<minimapZoom),minimapRotate?MinimapHud::snapshot.yaw*3.141592653589793/180+3.141592653589793:0};
 MinimapHud::Draw(dc,minimapHud.x,minimapHud.y,size,size,view,true,minimapMobs && minimapWorldMobs,minimapBorder,MinimapBorderColor(),minimapSlime);
 WaypointHud::DrawOnMinimap(dc,minimapHud.x,minimapHud.y,size,view);
 const float unit=2*minimapHud.scale;
 const std::wstring otherPlace=minimapCoordinates?WaypointHud::OtherDimension(MinimapHud::snapshot.x,MinimapHud::snapshot.z):std::wstring();
 const int below=!minimapCoordinates?0:HudMinecraftLook()?int((otherPlace.empty()?10:20)*unit):otherPlace.empty()?24:40;
 NoteHud(HudElementId::Minimap,minimapHud.x,minimapHud.y,size,size+below);
 if(hudEditMode)OutlineHud(dc,HudElementId::Minimap);
 if(!minimapCoordinates)return;
 const auto& d=MinimapHud::snapshot;
 const std::wstring px=std::to_wstring(int(d.x)),py=std::to_wstring(int(d.y)),pz=std::to_wstring(int(d.z));
 std::wstring other=otherPlace;
 if(HudMinecraftLook()){
  const auto line=[&](const std::wstring& text,int y,COLORREF color){
   const int width=GameTextWidth(dc,text,unit);
   GameText(dc,MyClientTools::InsideWindow(minimapHud.x+(size-width)/2,width,r.right),y,text,color,unit);
  };
  for(const wchar_t* axis:{L"X ",L"Z "})if(const size_t at=other.find(axis);at!=std::wstring::npos)other.erase(at,2);
  line(px+L" / "+py+L" / "+pz,minimapHud.y+size+int(3*unit),RGB(255,255,255));   // the numbers alone, as on the game's F3 screen: they fit under the map
  if(!other.empty())line(other,minimapHud.y+size+int(13*unit),RGB(170,170,170));
  return;
 }
 DrawTextOutlined(dc,minimapHud.x,minimapHud.y+size+4,size,20,L"X "+px+L" / Y "+py+L" / Z "+pz,RGB(255,255,255),12);
 if(!other.empty())DrawTextOutlined(dc,minimapHud.x,minimapHud.y+size+22,size,18,other,RGB(200,200,215),11);
}
// Windows' own mouse pointer is on screen (the game hides it while it has the mouse; over the map it may show).
bool SystemCursorVisible(){
 CURSORINFO info{};info.cbSize=sizeof(info);
 return GetCursorInfo(&info) && (info.flags&CURSOR_SHOWING) && info.hCursor;
}
// The world map's Chunks switch, in the top bar left of the cursor text.
RECT WorldMapChunksButton(int w){const int r=std::max(16,w-380)-12;return RECT{r-86,5,r,29};}
// Top-right close button (author 2026-12-01: "右上に❌、押して閉じれるように").
RECT WorldMapCloseButton(int w){return RECT{w-76,46,w-20,102};}   // large, below the top bar, clear of the edge
// Map stage 3: left of the Waypoints button; only where waypoints are (own world / Realms).
RECT WorldMapBiomesButton(int w){const RECT l=WaypointHud::ListButton(w);return RECT{l.left-96,l.top,l.left-10,l.bottom};}
bool WorldMapBiomesOn(){return worldMapBiomes && WaypointHud::Allowed();}
// Left of these, in the overworld only: slime chunks (test355).
RECT WorldMapSlimeButton(int w){const RECT n=WaypointHud::Allowed()?WorldMapBiomesButton(w):WorldMapChunksButton(w);return RECT{n.left-96,n.top,n.left-10,n.bottom};}
bool WorldMapSlimeUsable(){return MinimapHud::snapshot.dimension==0;}
std::wstring MapTitle(int dimension)
{
    if (dimension == 0) return Lang::T(L"オーバーワールド", L"Overworld");
    if (dimension == 1) return Lang::T(L"ネザー", L"Nether");
    if (dimension == 2) return Lang::T(L"エンド", L"The End");
    return Lang::T(L"地図", L"Map");
}
void DrawWorldMap(HDC dc,int w,int h){
 if(!MinimapHud::open)return;
 MinimapHud::DrawWorld(dc,w,h,MinimapHud::worldView,worldMapChunks,WorldMapBiomesOn(),worldMapSlime);
 WaypointHud::DrawOnWorld(dc,w,h);
 const auto at=MinimapHud::worldView.Unproject(MinimapHud::cursor.x-w/2,MinimapHud::cursor.y-h/2);
 DrawRoundBox(dc,0,0,w,34,0,RGB(14,14,18));DrawRoundBox(dc,0,h-34,w,34,0,RGB(14,14,18));
 DrawTextSimple(dc,16,8,MapTitle(MinimapHud::snapshot.dimension),RGB(255,255,255),14);
 std::wstring cursorText=L"Cursor X "+std::to_wstring(int(at.first))+L" / Z "+std::to_wstring(int(at.second));
 if(worldMapChunks)cursorText+=L"   Chunk "+std::to_wstring(MyClientMap::ChunkCoord(int(std::floor(at.first))))+L", "+std::to_wstring(MyClientMap::ChunkCoord(int(std::floor(at.second))));
 DrawTextSimple(dc,std::max(16,w-380),8,cursorText,RGB(255,255,255),13);
 {const RECT b=WorldMapChunksButton(w);const COLORREF accent=CurrentTheme().accent;
  DrawRoundBox(dc,b.left,b.top,b.right-b.left,b.bottom-b.top,6,worldMapChunks?accent:RGB(40,40,52));
  DrawTextCentered(dc,b.left,b.top,b.right-b.left,b.bottom-b.top,L"Chunks",RGB(255,255,255),13);
  if(const RECT g=WorldMapSlimeButton(w);WorldMapSlimeUsable()){
   DrawRoundBox(dc,g.left,g.top,g.right-g.left,g.bottom-g.top,6,worldMapSlime?accent:RGB(40,40,52));
   DrawTextCentered(dc,g.left,g.top,g.right-g.left,g.bottom-g.top,L"Slime",RGB(255,255,255),13);}}
 {std::wstring bottom=Lang::T(L"ドラッグ：動かす   ホイール：拡大   右クリック：ウェイポイント   ", L"Drag: move   Wheel: zoom   Right-click: waypoint   ")+(shortcuts.minimap?KeyName(shortcuts.minimap)+L" / ":std::wstring())+Lang::T(L"Esc：閉じる     自分：X ", L"Esc: close     You: X ")+std::to_wstring(int(MinimapHud::snapshot.x))+L" / Z "+std::to_wstring(int(MinimapHud::snapshot.z));
  const std::wstring other=WaypointHud::OtherDimension(MinimapHud::snapshot.x,MinimapHud::snapshot.z);if(!other.empty())bottom+=L"   ("+other+L")";
  DrawTextSimple(dc,16,h-26,bottom,RGB(255,255,255),13);
  // Cursor and player lines in the middle (author 2026-12-01 reference: "x: 470, z: 275 Taiga" under the map,
  // the player's "x, z, y Biome" under the top bar).
  {const bool allowed=WaypointHud::Allowed();
   auto label=[&](int x,int z)->std::wstring{std::wstring t=L"x: "+std::to_wstring(x)+L", z: "+std::to_wstring(z);
    if(allowed){const uint8_t b=MinimapHud::BiomeAtBlock(x,z);
     static bool loggedUnknown=false;if(b==MyClientMap::BiomeUnknown && !loggedUnknown){loggedUnknown=true;MapDiag("Biomes: an unknown biome on the map (name in the DLL log)");}
     if(b)t+=L"  "+MyClientMap::BiomeName(b);}
    return t;};
   auto box=[&](const std::wstring& text,int y){const int tw=TextWidth(dc,text,28),bw=tw+40,bh=46;
    DrawRoundBox(dc,(w-bw)/2,y,bw,bh,6,RGB(14,14,18));DrawTextCentered(dc,(w-bw)/2,y,bw,bh,text,RGB(255,255,255),28);};
   const int px=int(std::floor(MinimapHud::snapshot.x)),pz=int(std::floor(MinimapHud::snapshot.z));
   std::wstring you=label(px,pz);you.insert(you.find(L"  ")==std::wstring::npos?you.size():you.find(L"  "),L", y: "+std::to_wstring(int(std::floor(MinimapHud::snapshot.y))));
   box(L"You  "+you,44);
   box(label(int(std::floor(at.first)),int(std::floor(at.second))),h-34-46-10);}}
 {const RECT c=WorldMapCloseButton(w);DrawRoundBox(dc,c.left,c.top,c.right-c.left,c.bottom-c.top,10,CurrentTheme().accent);
  DrawLineSmooth(dc,float(c.left+16),float(c.top+16),float(c.right-16),float(c.bottom-16),5.f,RGB(255,255,255));
  DrawLineSmooth(dc,float(c.right-16),float(c.top+16),float(c.left+16),float(c.bottom-16),5.f,RGB(255,255,255));}
 if(WaypointHud::Allowed()){const RECT b=WorldMapBiomesButton(w);
  DrawRoundBox(dc,b.left,b.top,b.right-b.left,b.bottom-b.top,6,worldMapBiomes?CurrentTheme().accent:RGB(40,40,52));
  DrawTextCentered(dc,b.left,b.top,b.right-b.left,b.bottom-b.top,L"Biomes",RGB(255,255,255),13);}
 WaypointHud::DrawWorldOverlays(dc,w,h);
 // Ours only while Windows shows none (2026-11-29 author photo: both arrows at once when Windows' was up too).
 if(!SystemCursorVisible())MinimapHud::Pointer(dc,MinimapHud::cursor.x,MinimapHud::cursor.y);
}



bool GameOwnsKeyboard(), OnHomeScreen();   // below
namespace SchematicUi { void DrawControls(HDC hdc); }   // SchematicUi.h
#include "PlayerToolsUi.h"
#include "SchematicFile.h"
#include "SchematicList.h"
#include "SchematicKeys.h"
#include "client/SchemPlan.h"
#include "SchemMaterials.h"

void DrawHud(HDC hdc)
{
    // Show the HUD only inside a world/server. The position editor still shows it.
    if (!hudEditMode && (menuOpen || MinecraftDataProvider::IsGameMenuOpen() || !MinecraftDataProvider::IsInWorld())) {
        if (!menuOpen && MinecraftDataProvider::GameChatState() == 1) DrawJavaChat(hdc);
        return;
    }
    if(MinimapHud::open)return;
    if(!hudEditMode && minimapEnabled){RECT area{};GetClientRect(overlayWindow,&area);WaypointHud::DrawOnScreen(hdc,area.right,area.bottom);}
    DrawMinimap(hdc);
    DrawBlockOutline(hdc);
    DrawKeystrokes(hdc);
    DrawCPS(hdc);
    DrawCombo(hdc);
    DrawArmor(hdc);
    DrawArrows(hdc);
    DrawFPS(hdc);
    DrawResources(hdc);
    DrawPing(hdc);
    DrawDayTimer(hdc);
    DrawCoordinates(hdc);
    DrawPotionEffects(hdc);
    DrawInventoryHud(hdc);
    DrawPaperDollBox(hdc);
    DrawTimer(hdc);
    DrawPackDisplay(hdc);
    DrawJavaChat(hdc);
    DrawBlockDetails(hdc);
    DrawFeatureList(hdc);
    DrawTabList(hdc);
    DrawHiveStats(hdc);
    SchematicUi::DrawControls(hdc);
}


// ------------------------- HUD hit testing ------------------

HudElement* GetHudElement(
    HudElementId id)
{
    switch (id)
    {
    case HudElementId::Keystrokes:
        return &keystrokesHud;

    case HudElementId::Combo: return &comboHud;
    case HudElementId::PotionEffects: return &potionEffectsHud;
    case HudElementId::PaperDoll: return &paperDollHud;
    case HudElementId::InventoryHud: return &inventoryHudPlace;
    case HudElementId::CPS:
        return &cpsHud;

    case HudElementId::Armor:
        return &armorHud;

    case HudElementId::Arrows:
        return &arrowHud;

    case HudElementId::FPS:
        return &fpsHud;

    case HudElementId::Resources:
        return &resourceHud;

    case HudElementId::Ping:
        return &pingHud;

    case HudElementId::DayTimer:
        return &dayTimerHud;

    case HudElementId::Coordinates:
        return &coordinatesHud;

    case HudElementId::Timer:
        return &timerHud;

    case HudElementId::PackDisplay:
        return &packDisplayHud;
    case HudElementId::Minimap: return &minimapHud;
    case HudElementId::JavaChat:
        return &javaChatHud;

    case HudElementId::BlockDetails:
        return &blockDetailsHud;

    case HudElementId::FeatureList:
        return &featureListHud;

    case HudElementId::ShulkerPreview:
        return &shulkerHud;

    case HudElementId::TabList:
        return &tabListHud;

    case HudElementId::HiveStats:
        return &hiveStatsHud;

    default:
        return nullptr;
    }
}


HudElementId GetHudAt(
    int mx,
    int my)
{
    auto hit =
        [&](HudElementId id,
            HudElement& e,
            int w,
            int h)
        {
            if (const HudPlace* place = HudPlaceOf(id))   // where its box really is
                return IsInside(mx, my, place->x, place->y, place->w, place->h) ? id : HudElementId::None;

            int ww =
                std::max(
                    1,
                    (int)(w * e.scale)
                );

            int hh =
                std::max(
                    1,
                    (int)(h * e.scale)
                );

            return IsInside(
                mx,
                my,
                e.x,
                e.y,
                ww,
                hh
            )
                ? id
                : HudElementId::None;
        };

    if (keystrokesEnabled)
    {
        auto r = hit(HudElementId::Keystrokes, keystrokesHud, 130, keystrokesMouse ? 169 : 116);   // Keystrokes::Place at 100 %

        if (r !=
            HudElementId::None)
        {
            return r;
        }
    }

    if (ComboVisible())
    {
        HDC dc = GetDC(overlayWindow);
        const int width = dc ? ComboHudWidth(dc) : (int)(165 * comboHud.scale);
        if (dc) ReleaseDC(overlayWindow, dc);
        auto r = hit(HudElementId::Combo, comboHud, (int)std::ceil(width / comboHud.scale),
            (int)std::ceil(std::max(20, (int)(32 * comboHud.scale)) / comboHud.scale));
        if (r != HudElementId::None) return r;
    }

    if (cpsEnabled)
    {
        HDC dc = GetDC(overlayWindow);
        const SIZE size = dc ? CpsHudSize(dc) : SIZE{(int)(140 * cpsHud.scale), (int)(24 * cpsHud.scale)};
        if (dc) ReleaseDC(overlayWindow, dc);
        auto r = hit(HudElementId::CPS, cpsHud, (int)std::ceil(size.cx / cpsHud.scale), (int)std::ceil(size.cy / cpsHud.scale));

        if (r !=
            HudElementId::None)
        {
            return r;
        }
    }

    if (armorHudEnabled)
    {
        auto r =
            hit(
                HudElementId::Armor,
                armorHud,
                ArmorHudWidth(),
                ArmorHudHeight()
            );

        if (r !=
            HudElementId::None)
        {
            return r;
        }
    }

    if (arrowCounterEnabled)
    {
        auto r =
            hit(
                HudElementId::Arrows,
                arrowHud,
                ArrowHudWidth(),
                ArrowHudHeight()
            );

        if (r !=
            HudElementId::None)
        {
            return r;
        }
    }

    if (fpsEnabled)
    {
        auto r =
            hit(
                HudElementId::FPS,
                fpsHud,
                120,
                38
            );

        if (r !=
            HudElementId::None)
        {
            return r;
        }
    }

    if (featureListEnabled)
    {
        auto r =
            hit(
                HudElementId::FeatureList,
                featureListHud,
                170,
                (int)std::max<size_t>(1, EnabledFeatureNames().size()) * 26
            );

        if (r !=
            HudElementId::None)
        {
            return r;
        }
    }

    if (HiveStatsShown())
    {
        auto r =
            hit(
                HudElementId::HiveStats,
                hiveStatsHud,
                372,   // 170 + 58 + 74 + 70
                22 * 12
            );

        if (r !=
            HudElementId::None)
        {
            return r;
        }
    }

    if (tabListEnabled)
    {
        auto r =
            hit(
                HudElementId::TabList,
                tabListHud,
                190,
                (int)std::max<size_t>(1, TabListLines().size()) * 22
            );

        if (r !=
            HudElementId::None)
        {
            return r;
        }
    }

    if (pingEnabled)
    {
        auto r =
            hit(
                HudElementId::Ping,
                pingHud,
                120,
                34
            );

        if (r !=
            HudElementId::None)
        {
            return r;
        }
    }

    if (blockDetailsEnabled)
    {
        auto r = hit(HudElementId::BlockDetails, blockDetailsHud, kBlockDetailsAreaW, blockDetailsShownH);
        if (r != HudElementId::None)
            return r;
    }

    if (dayTimerEnabled)
    {
        auto r = hit(HudElementId::DayTimer, dayTimerHud, 170, DayTimerHudHeight(dayTimerBoth ? 2 : 1));
        if (r != HudElementId::None)
            return r;
    }

    if (timerEnabled)
    {
        auto r = hit(HudElementId::Timer, timerHud, TimerHudWidth(), DayTimerHudHeight(1));
        if (r != HudElementId::None)
            return r;
    }

    if(minimapEnabled){auto r=hit(HudElementId::Minimap,minimapHud,128+64*minimapSize,156+64*minimapSize);if(r!=HudElementId::None)return r;}
    if (javaChatEnabled) {
        const bool legacyChat = MinecraftDataProvider::GameChatState() < 0;
        const auto r = hit(HudElementId::JavaChat, javaChatHud, legacyChat ? 420 : JavaChatWidth, legacyChat ? 200 : JavaChatHeight);
        if (r != HudElementId::None) return r;
    }
    if (packDisplayEnabled)
    {
        auto r = hit(HudElementId::PackDisplay, packDisplayHud, packDisplayW, packDisplayH);
        if (r != HudElementId::None)
            return r;
    }

    if (potionEffectsEnabled)
        if (const auto r = hit(HudElementId::PotionEffects, effectsHudShown, effectsHudW, effectsHudH); r != HudElementId::None) return r;

    if (inventoryHudEnabled)
        if (const auto r = hit(HudElementId::InventoryHud, inventoryHudPlace, kInventoryHudW, kInventoryHudH); r != HudElementId::None) return r;

    if (coordinatesEnabled)
    {
        auto r = hit(HudElementId::Coordinates, coordinatesHud, CoordinatesHudWidth(), DayTimerHudHeight(coordinatesFacing ? 2 : 1));
        if (r != HudElementId::None)
            return r;
    }

    if (resourceCounterEnabled)
    {
        auto r =
            hit(
                HudElementId::Resources,
                resourceHud,
                ResourceHudWidth(),
                ResourceHudHeight()
            );

        if (r !=
            HudElementId::None)
        {
            return r;
        }
    }

    // Last: the biggest box, usually with others over it.
    if (paperDollEnabled) return hit(HudElementId::PaperDoll, paperDollHud, kDollW, kDollH);
    return HudElementId::None;
}


// ------------------------- Feature UI -----------------------

std::wstring FeatureTitle(
    DetailFeature f)
{
    switch (f)
    {
    case DetailFeature::Minimap: return L"Minimap";
    case DetailFeature::Keystrokes:
        return L"Keystrokes";

    case DetailFeature::Combo: return L"Combo Counter";
    case DetailFeature::BlockAnimation: return L"Block Animation";
    case DetailFeature::GameLanguage: return L"Game Language";
    case DetailFeature::FloatingPanels: return L"Floating Panels";
    case DetailFeature::MotionBlur: return L"Motion Blur";
    case DetailFeature::AutoJump: return L"Auto Jump";
    case DetailFeature::AutoSneak: return L"Auto Sneak";
    case DetailFeature::AutoSprint: return L"Auto Sprint";
    case DetailFeature::DeathCoords: return L"Death Coordinates";
    case DetailFeature::PotionEffects: return L"Potion Effects";
    case DetailFeature::FovChanger: return L"FOV Changer";
    case DetailFeature::PaperDoll: return L"Paper Doll";
    case DetailFeature::FogColor: return L"Fog Color";
    case DetailFeature::Freelook: return L"Freelook";
    case DetailFeature::CustomInventory: return L"Custom Inventory";
    case DetailFeature::CameraTilt: return L"Camera Tilt";
    case DetailFeature::Schematic: return L"Schematic";
    case DetailFeature::InventoryHud: return L"Inventory HUD";
    case DetailFeature::ConnectedGlass: return L"Connected Glass";
    case DetailFeature::HomeScreen: return L"Home Screen";
    case DetailFeature::CPS:
        return L"CPS Counter";

    case DetailFeature::Armor:
        return L"Armor HUD";

    case DetailFeature::Arrows:
        return L"Arrow Counter";

    case DetailFeature::FPS:
        return L"FPS";

    case DetailFeature::PartyAutoAccept:
        return L"Party Auto Accept";

    case DetailFeature::BlockOutline:
        return L"Block Outline";

    case DetailFeature::Zoom:
        return L"Zoom";

    case DetailFeature::Resources:
        return L"Resource Counter";

    case DetailFeature::Fullbright:
        return L"Full Bright";

    case DetailFeature::Nametag:
        return L"Third Person Nametag";

    case DetailFeature::Ping:
        return L"Ping";

    case DetailFeature::Textures:
        return L"Textures";

    case DetailFeature::AutoRq:
        return L"Auto RQ";

    case DetailFeature::FeatureList:
        return L"Feature List";

    case DetailFeature::ShulkerPreview:
        return L"Shulker Preview";

    case DetailFeature::HiveUtils:
        return L"Hive Utils";

    case DetailFeature::TabList:
        return L"Tab List";

    case DetailFeature::ChunkBorder:
        return L"Chunk Border";

    case DetailFeature::Hitbox:
        return L"Hitbox";

    case DetailFeature::Nick:
        return L"Nick";

    case DetailFeature::Replay:
        return L"Replay Mod";

    case DetailFeature::Lite:
        return L"Optimization";

    case DetailFeature::FastInventory:
        return L"Fast Inventory";

    case DetailFeature::LeftHand:
        return L"Left Hand";

    case DetailFeature::HitEffect:
        return L"Hit Effect";

    case DetailFeature::FrameGen:
        return L"Frame Generation";

    case DetailFeature::MenuOpen:
        return L"Menu Open";

    case DetailFeature::DayTimer:
        return L"Day Timer";

    case DetailFeature::DebugMenu:
        return L"Debug Menu";

    case DetailFeature::BlockDetails:
        return L"Block Details";

    case DetailFeature::HealthWarning:
        return L"Health Warning";

    case DetailFeature::Coordinates:
        return L"Coordinates";

    case DetailFeature::CommandHotkeys:
        return L"Command Hotkeys";

    case DetailFeature::Timer:
        return L"Timer";

    case DetailFeature::CpsLimiter:
        return L"CPS Limiter";

    case DetailFeature::ItemCounter:
        return L"Item Counter";

    case DetailFeature::PackDisplay:
        return L"Pack Display";
    case DetailFeature::JavaChat:
        return L"Java Chat";

    case DetailFeature::HiveStats:
        return L"Hive Statistic";

    default:
        return L"";
    }
}


bool FeatureEnabled(
    DetailFeature f)
{
    switch (f)
    {
    case DetailFeature::Minimap: return minimapEnabled;
    case DetailFeature::Keystrokes:
        return keystrokesEnabled;

    case DetailFeature::Combo: return comboEnabled;
    case DetailFeature::BlockAnimation: return blockAnimationEnabled;
    case DetailFeature::GameLanguage: return gameLanguageEnabled;
    case DetailFeature::FloatingPanels: return floatPanelsEnabled;
    case DetailFeature::MotionBlur: return motionBlurEnabled;
    case DetailFeature::AutoJump: return autoJumpEnabled;
    case DetailFeature::AutoSneak: return autoSneakEnabled;
    case DetailFeature::AutoSprint: return autoSprintEnabled;
    case DetailFeature::DeathCoords: return deathCoordsEnabled;
    case DetailFeature::PotionEffects: return potionEffectsEnabled;
    case DetailFeature::FovChanger: return fovEnabled;
    case DetailFeature::PaperDoll: return paperDollEnabled;
    case DetailFeature::FogColor: return fogColorEnabled;
    case DetailFeature::Freelook: return freelookEnabled;
    case DetailFeature::CustomInventory: return customInventoryEnabled;
    case DetailFeature::CameraTilt: return cameraTiltEnabled;
    case DetailFeature::Schematic: return schematicEnabled;
    case DetailFeature::InventoryHud: return inventoryHudEnabled;
    case DetailFeature::ConnectedGlass: return connectedGlassEnabled;
    case DetailFeature::HomeScreen: return homeScreenEnabled;
    case DetailFeature::CPS:
        return cpsEnabled;

    case DetailFeature::Armor:
        return armorHudEnabled;

    case DetailFeature::Arrows:
        return arrowCounterEnabled;

    case DetailFeature::FPS:
        return fpsEnabled;

    case DetailFeature::PartyAutoAccept:
        return partyAutoAcceptEnabled;

    case DetailFeature::BlockOutline:
        return blockOutlineEnabled;

    case DetailFeature::Zoom:
        return zoomEnabled;

    case DetailFeature::Resources:
        return resourceCounterEnabled;

    case DetailFeature::Fullbright:
        return fullbrightEnabled;

    case DetailFeature::Nametag:
        return nametagEnabled;

    case DetailFeature::Ping:
        return pingEnabled;

    case DetailFeature::Textures:
        return texturesEnabled;

    case DetailFeature::AutoRq:
        return autoRqEnabled;

    case DetailFeature::FeatureList:
        return featureListEnabled;

    case DetailFeature::ShulkerPreview:
        return shulkerEnabled;

    case DetailFeature::TabList:
        return tabListEnabled;

    case DetailFeature::ChunkBorder:
        return chunkBorderEnabled;

    case DetailFeature::Hitbox:
        return hitboxEnabled;

    case DetailFeature::Nick:
        return nickEnabled;

    case DetailFeature::Replay:
        return replayEnabled;


    case DetailFeature::Lite:
        return liteEnabled;

    case DetailFeature::FastInventory:
        return fastInventoryEnabled;

    case DetailFeature::LeftHand:
        return leftHandEnabled;
    case DetailFeature::HitEffect:
        return hitEffectEnabled;
    case DetailFeature::FrameGen:
        return frameGenEnabled;
    case DetailFeature::DayTimer:
        return dayTimerEnabled;
    case DetailFeature::DebugMenu:
        return debugMenuEnabled;
    case DetailFeature::BlockDetails:
        return blockDetailsEnabled;
    case DetailFeature::HealthWarning:
        return healthWarningEnabled;
    case DetailFeature::Coordinates:
        return coordinatesEnabled;
    case DetailFeature::CommandHotkeys:
        return commandHotkeysEnabled;

    case DetailFeature::Timer:
        return timerEnabled;

    case DetailFeature::CpsLimiter:
        return cpsLimiterEnabled;

    case DetailFeature::ItemCounter:
        return itemCounterEnabled;

    case DetailFeature::PackDisplay:
        return packDisplayEnabled;
    case DetailFeature::JavaChat:
        return javaChatEnabled;

    case DetailFeature::HiveStats:
        return kHiveStatsAvailable && hiveStatsEnabled;

    case DetailFeature::HiveUtils:
        return hiveEnabled;

    default:
        return false;
    }
}


// ---- Toggle notifications (bottom-right): "Module Enabled / Disabled", the name, a draining bar ----
struct Toast
{
    std::wstring name;
    bool on;
    double at;   // ToastClockMs() when shown or last switched
    std::wstring header;   // the top line; empty = "Module Enabled" / "Module Disabled" (no [√]/[x] mark, author 2026-12-11)
};

std::vector<Toast> toasts;
constexpr double kToastMs = 2000;
constexpr int kToastW = 320, kToastH = 64, kToastGap = 8, kToastMargin = 24, kToastMax = 4;

// The rows the toasts can cover (all kToastMax of them), clipped to the picture.
void ToastBand(int height, int& top, int& bottom)
{
    bottom = std::clamp(height - kToastMargin, 0, height);
    top = std::clamp(height - kToastMargin - kToastH - (kToastMax - 1) * (kToastH + kToastGap), 0, bottom);
}

// Menu open and only a toast bar moving: the main loop asks for a toast-only frame (the menu's last picture is
// kept and only the toasts' rows are drawn again). Any input, or a module switched, asks for a full one.
bool toastOnlyPaint = false;
bool fullPaintWanted = false;


// Sub-millisecond clock for the toast bars: GetTickCount64 only moves in ~16 ms steps, which made the
// bar advance unevenly.
double ToastClockMs()
{
    static LARGE_INTEGER frequency{};
    if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart * 1000.0 / (double)frequency.QuadPart;
}

void PushToast(const std::wstring& name, bool on, const std::wstring& header = {})
{
    // Every switch gets its own toast on top of the ones shown, the same module included.
    toasts.push_back({name, on, ToastClockMs(), header});
    fullPaintWanted = true;   // a switch changed too: the next frame draws the menu

    if (toasts.size() > (size_t)kToastMax)
        toasts.erase(toasts.begin());
}

void NotifySaveFailed(const std::wstring& path)
{
    // Reuse the existing toast and save-error wording; the old file remains intact.
    PushToast(path, false, Lang::T(L"保存できませんでした：", L"Not saved:"));
}

// Game Language (docs/superpowers/specs/2026-11-28-game-language-design.md): asks the DLL to switch the game's language.
// The language left becomes the one the Switch key goes back to. The toast comes from the game's answer
// (TickGameLanguagePress), not from the press: a refused or lost switch says so.
MyClientGameLanguage::Press gameLanguagePress;
void GameLanguageToast(const std::wstring& line, bool ok)
{
    PushToast(line, ok, ok ? L"Game Language" : L"[!] Game Language");
}
void SwitchGameLanguage(const std::string& code)
{
    using namespace MyClientGameLanguage;
    const int state = MinecraftDataProvider::GameLanguageState();
    if (!CanSwitch(state)) { GameLanguageToast(HudJapanese::Note(StateNote(state), !Lang::English()), false); return; }
    if (code.empty()) { GameLanguageToast(Lang::T(L"先に一覧から言語を選んでください", L"Pick a language in the list first"), false); return; }
    const std::string current = MinecraftDataProvider::GameLanguageCurrent();
    if (Find(code) < 0 || code == current) return;
    gameLanguagePress = {code, gameLanguagePrevious, GetTickCount64(), MinecraftDataProvider::RequestGameLanguage(code.c_str())};
    // At once, so a second quick press of the Switch key goes back (GameLanguageCurrent shows the code asked for).
    if (ValidCode(current) && gameLanguagePress.seq) { gameLanguagePrevious = current; SaveConfig(); }
}
void GameLanguageQuickSwitch()
{
    SwitchGameLanguage(MyClientGameLanguage::QuickSwitchTarget(MinecraftDataProvider::GameLanguageCurrent(), gameLanguagePrevious));
}
// Every HUD loop: sends a press the channel's lock kept out (for up to 1 s), and toasts the game's answer.
void TickGameLanguagePress()
{
    using namespace MyClientGameLanguage;
    auto& p = gameLanguagePress;
    uint32_t applied = 0, flags = 0;
    MinecraftDataProvider::GameLanguageAnswer(applied, flags);
    const int target = Find(p.code);
    const std::wstring name = target >= 0 ? kLanguages[target].native : std::wstring();
    switch (Step(p, applied, flags, GetTickCount64()))
    {
    case PressStep::Idle: case PressStep::Wait: return;
    case PressStep::Send:
    {
        const std::string current = MinecraftDataProvider::GameLanguageCurrent();   // before: afterwards it shows p.code
        if ((p.seq = MinecraftDataProvider::RequestGameLanguage(p.code.c_str())) != 0 && ValidCode(current) && current != p.code)
        { gameLanguagePrevious = current; SaveConfig(); }
        return;
    }
    case PressStep::Switched: GameLanguageToast(name, true); break;
    case PressStep::Refused:
        GameLanguageToast(Lang::T(L"ゲームが切り替えませんでした：", L"The game refused ") + name, false);
        gameLanguagePrevious = p.previousBefore; SaveConfig();
        break;
    case PressStep::NoAnswer: GameLanguageToast(Lang::T(L"ゲームから返事がありません", L"No answer from the game yet"), false); break;
    case PressStep::Busy:
        GameLanguageToast(Lang::T(L"もう一度押してください", L"The game was busy, try again"), false);
        gameLanguagePrevious = p.previousBefore; SaveConfig();
        break;
    }
    p = {};
}

void DrawToasts(HDC hdc, int width, int height)
{
    const double now = ToastClockMs();

    toasts.erase(std::remove_if(toasts.begin(), toasts.end(),
                                [now](const Toast& t) { return now - t.at >= kToastMs; }),
                 toasts.end());

    const int w = kToastW, h = kToastH, gap = kToastGap, margin = kToastMargin;

    for (size_t i = 0; i < toasts.size(); i++)
    {
        // Oldest at the bottom, each new toast above the ones already shown (they keep their place).
        const Toast& t = toasts[i];
        const int x = width - w - margin;
        const int y = height - margin - h - (int)i * (h + gap);

        const double left = std::clamp(1.0 - (now - t.at) / kToastMs, 0.0, 1.0);
        const COLORREF accent = t.on ? RGB(64,164,255) : RGB(38,84,150);

        DrawRoundBox(hdc, x, y, w, h, 10, RGB(26,28,34));

        DrawTextSimple(hdc, x + 12, y + 8,
                       !t.header.empty() ? t.header.c_str() : t.on ? L"Module Enabled" : L"Module Disabled",
                       accent, 15);

        wchar_t secs[16];
        swprintf(secs, 16, L"%.1f", left * kToastMs / 1000.0);
        DrawTextSimple(hdc, x + w - 44, y + 8, secs, RGB(230,230,230), 15);

        DrawTextSimple(hdc, x + 12, y + 32, t.name, RGB(255,255,255), 15);

        // time bar along the bottom edge, filling from left to right until the toast closes
        // The end of the bar is drawn with a partly covered last pixel column, so it glides instead of
        // jumping a whole pixel at a time.
        DrawBox(hdc, x + 6, y + h - 8, w - 12, 4, RGB(0,0,0));
        const double filled = (w - 12) * (1.0 - left);
        const int whole = std::clamp((int)filled, 0, w - 12);
        if (whole > 0)
            DrawBox(hdc, x + 6, y + h - 8, whole, 4, accent);
        if (smoothBits && whole < w - 12)
        {
            const uint32_t cover = (uint32_t)std::lround((filled - whole) * 255.0);
            for (int row = 0; row < 4 && cover > 0; row++)
                BlendPixel(smoothBits, smoothW, smoothH, x + 6 + whole, y + h - 8 + row, accent, cover);
        }
    }

    (void)height;
}

// ------------------------- Lines over the picture ------------------------------------------------
std::wstring Utf8ToWide(const std::string& text);
std::string WideToUtf8(const std::wstring& text);

struct CamV { double x, y, z; };

// Projects world points with the game's camera (eye, yaw/pitch, vertical FOV) onto the overlay.
struct CamProjector
{
    MinecraftDataProvider::Camera cam{};
    int width = 0, height = 0;
    double rx = 0, ry = 0, rz = 0, ux = 0, uy = 0, uz = 0, fx = 0, fy = 0, fz = 0, focal = 1;

    CamProjector(const MinecraftDataProvider::Camera& c, int w, int h) : cam(c), width(w), height(h)
    {
        const double rad = 3.14159265358979323846 / 180.0;
        const double yaw = cam.yaw * rad, pitch = cam.pitch * rad;
        // Bedrock: yaw 0 looks along +Z, yaw 90 along -X; positive pitch looks down.
        fx = -std::sin(yaw) * std::cos(pitch); fy = -std::sin(pitch); fz = std::cos(yaw) * std::cos(pitch);
        rx = -std::cos(yaw); ry = 0.0; rz = -std::sin(yaw);
        ux = ry * fz - rz * fy; uy = rz * fx - rx * fz; uz = rx * fy - ry * fx;
        focal = (height / 2.0) / std::tan(cam.fov * rad / 2.0);
    }

    CamV ToCam(const CamV& p) const
    {
        const double dx = p.x - cam.x, dy = p.y - cam.y, dz = p.z - cam.z;
        return CamV{dx * rx + dy * ry + dz * rz, dx * ux + dy * uy + dz * uz, dx * fx + dy * fy + dz * fz};
    }

    void Line(HDC hdc, CamV a, CamV b, HPEN pen) const
    {
        const double kNear = 0.05;
        CamV ca = ToCam(a), cb = ToCam(b);
        if (ca.z < kNear && cb.z < kNear) return;
        if (ca.z < kNear) { const double t = (kNear - ca.z) / (cb.z - ca.z); ca = CamV{ca.x + (cb.x - ca.x) * t, ca.y + (cb.y - ca.y) * t, kNear}; }
        if (cb.z < kNear) { const double t = (kNear - cb.z) / (ca.z - cb.z); cb = CamV{cb.x + (ca.x - cb.x) * t, cb.y + (ca.y - cb.y) * t, kNear}; }
        const double x0 = width / 2.0 + ca.x / ca.z * focal, y0 = height / 2.0 - ca.y / ca.z * focal;
        const double x1 = width / 2.0 + cb.x / cb.z * focal, y1 = height / 2.0 - cb.y / cb.z * focal;
        const double lim = 20000.0;   // GDI misbehaves with huge coordinates
        if (std::fabs(x0) > lim || std::fabs(x1) > lim || std::fabs(y0) > lim || std::fabs(y1) > lim) return;
        SelectObject(hdc, pen);
        MoveToEx(hdc, (int)std::lround(x0), (int)std::lround(y0), nullptr);
        LineTo(hdc, (int)std::lround(x1), (int)std::lround(y1));
    }
};

// Hitboxes of other players. The DLL cuts every edge into 8 segments and marks the ones a block-ray from
// our eye reaches; only those are drawn, so a hitbox is never shown through a wall.
// ---- In-game drawing (HudFrameChannel.h, client/Compositor.cpp) ----
MyClientHudFrame::Channel hudFrame;
bool inGameDrawing = false;   // the picture currently goes to the game, the window is blank
bool overlayMenuInput = false; // the G menu is drawn into the game; the window holds it at alpha 1/255 for the mouse
bool overlayFocus = false;     // ActivateOverlay: the window (or its catcher) has the mouse and the keys
bool overlayCloaked = false;   // off the screen while it shows nothing (OverlayCloak.h)
unsigned overlayPaints = 0;    // WM_PAINTs drawn
void CloakOverlay(bool hide)
{
    static bool refused = false;
    if (hide == overlayCloaked || !overlayWindow || (hide && refused)) return;
    using SetFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    static const auto set = reinterpret_cast<SetFn>(reinterpret_cast<void*>(GetProcAddress(LoadLibraryW(L"dwmapi.dll"), "DwmSetWindowAttribute")));
    const BOOL value = hide ? TRUE : FALSE;
    constexpr DWORD kCloak = 13;   // DWMWA_CLOAK
    if (set && SUCCEEDED(set(overlayWindow, kCloak, &value, sizeof value))) overlayCloaked = hide;
    else if (hide) refused = true;
}

// True when the game DLL draws into the game's frame: the HUD picture when handed over, and always the 3D lines
// (Hitbox, Block Outline) itself.
bool GameFrameReady(int width, int height)
{
    if (width <= 0 || height <= 0 || (uint32_t)width > MyClientHudFrame::MaxWidth || (uint32_t)height > MyClientHudFrame::MaxHeight)
        return false;
    const DWORD pid = MinecraftDataProvider::GamePid();
    static DWORD openedFor = 0;
    static ULONGLONG lastTry = 0;
    const ULONGLONG now = GetTickCount64();
    if (!hudFrame.Data() || openedFor != pid)
    {
        if (!pid || now - lastTry < 2000) return false;
        lastTry = now;
        if (!hudFrame.Open(pid, false)) return false;
        openedFor = pid;
    }
    const auto* h = hudFrame.Data();
    if (h->dllState == MyClientHudFrame::Unsupported) return false;
    return MyClientHudFrame::DllThere(h->dllAt, now, inGameDrawing);
}

// True when the game DLL is ready to draw the HUD into the game's frame and the HUD should hand it over.
// While playing, and on the home screen (r57-test12: the window showed nothing there, the Replays button and the
// OriginX tag never appeared; the Replays button reads the mouse by polling, so it works either way). The G menu is
// drawn into the game too (2026-11-27: so OBS's game capture shows it; the window only takes the mouse), also while
// it is put away behind another app (2026-12-09: switching to the window there was a visible redraw). The HUD editor
// stays in the window.
bool OnHomeScreen();
bool InGameDrawingUsable(int width, int height)
{
    if (!showInRecordings || hudEditMode || !(MinecraftDataProvider::IsInWorld() || OnHomeScreen())) return false;
    return GameFrameReady(width, height);
}

void DrawHitboxes(HDC hdc, int width, int height)
{
    if (!hitboxEnabled || menuOpen || hudEditMode || width < 50 || height < 50)
        return;

    MinecraftDataProvider::Camera cam{};
    MyClientTabList::Shared data{};
    // The DLL draws the boxes in the game's own frame whenever it can, also with Show in recordings off (the author
    // wants them in recordings, like the block outline): only draw them here when it cannot.
    if (inGameDrawing || GameFrameReady(width, height) || !MinecraftDataProvider::GetCamera(cam) || !MinecraftDataProvider::GetTabList(data) ||
        data.boxCount == 0)
        return;

    const CamProjector proj(cam, width, height);
    HPEN pens[4];
    for (int k = 0; k < 4; k++)
        pens[k] = CreatePen(PS_SOLID, 2, HitboxColor(k));

    for (uint32_t i = 0; i < data.boxCount && i < MyClientTabList::MaxBoxes; i++)
    {
        const auto& box = data.boxes[i];
        if (!((hitboxFilter >> (box.kind & 3)) & 1))
            continue;
        HPEN pen = pens[box.kind & 3];
        for (int e = 0; e < 12; e++)
        {
            float a[3], b[3];
            MyClientTabList::Corner(box, MyClientTabList::kEdges[e][0], a);
            MyClientTabList::Corner(box, MyClientTabList::kEdges[e][1], b);
            const int n = MyClientTabList::BoxSegments;
            for (int s = 0; s < n; s++)
            {
                if (!((box.visible[e] >> s) & 1))
                    continue;
                const double t0 = (double)s / n, t1 = (double)(s + 1) / n;
                proj.Line(hdc,
                          CamV{a[0] + (b[0] - a[0]) * t0, a[1] + (b[1] - a[1]) * t0, a[2] + (b[2] - a[2]) * t0},
                          CamV{a[0] + (b[0] - a[0]) * t1, a[1] + (b[1] - a[1]) * t1, a[2] + (b[2] - a[2]) * t1},
                          pen);
            }
        }
    }

    SelectObject(hdc, GetStockObject(BLACK_PEN));
    for (HPEN p : pens)
        DeleteObject(p);
}

void ToggleFeature(
    DetailFeature f)
{
    switch (f)
    {
    case DetailFeature::Minimap: minimapEnabled=!minimapEnabled; break;
    case DetailFeature::Keystrokes:
        keystrokesEnabled =
            !keystrokesEnabled;
        break;

    case DetailFeature::Combo: comboEnabled = !comboEnabled; break;
    case DetailFeature::BlockAnimation: blockAnimationEnabled = !blockAnimationEnabled; break;
    case DetailFeature::MotionBlur: motionBlurEnabled = !motionBlurEnabled; break;
    case DetailFeature::AutoJump: autoJumpEnabled = !autoJumpEnabled; break;
    case DetailFeature::AutoSneak: autoSneakEnabled = !autoSneakEnabled; break;
    case DetailFeature::AutoSprint: autoSprintEnabled = !autoSprintEnabled; break;
    case DetailFeature::DeathCoords: deathCoordsEnabled = !deathCoordsEnabled; break;
    case DetailFeature::PotionEffects: potionEffectsEnabled = !potionEffectsEnabled; break;
    case DetailFeature::FovChanger: fovEnabled = !fovEnabled; break;
    case DetailFeature::PaperDoll: paperDollEnabled = !paperDollEnabled; break;
    case DetailFeature::FogColor: fogColorEnabled = !fogColorEnabled; break;
    case DetailFeature::Freelook: freelookEnabled = !freelookEnabled; break;
    case DetailFeature::CameraTilt: cameraTiltEnabled = !cameraTiltEnabled; break;
    case DetailFeature::Schematic: schematicEnabled = !schematicEnabled; break;
    case DetailFeature::InventoryHud: inventoryHudEnabled = !inventoryHudEnabled; break;
    case DetailFeature::ConnectedGlass: connectedGlassEnabled = !connectedGlassEnabled; break;
    case DetailFeature::HomeScreen:
        homeScreenEnabled = !homeScreenEnabled;
        if (deferLiteApply) liteApplyPending = true; else ApplyLite();
        break;
    case DetailFeature::CustomInventory:
        customInventoryEnabled = !customInventoryEnabled;
        if (deferLiteApply) liteApplyPending = true; else ApplyLite();
        break;
    case DetailFeature::GameLanguage: gameLanguageEnabled = !gameLanguageEnabled; break;
    case DetailFeature::FloatingPanels:
        floatPanelsEnabled = !floatPanelsEnabled;
        if (deferLiteApply) liteApplyPending = true; else ApplyLite();   // its own pack on the stack
        break;
    case DetailFeature::CPS:
        cpsEnabled =
            !cpsEnabled;
        break;

    case DetailFeature::Armor:
        armorHudEnabled =
            !armorHudEnabled;
        break;

    case DetailFeature::Arrows:
        arrowCounterEnabled =
            !arrowCounterEnabled;
        break;

    case DetailFeature::FPS:
        fpsEnabled =
            !fpsEnabled;
        break;

    case DetailFeature::PartyAutoAccept:
        partyAutoAcceptEnabled =
            !partyAutoAcceptEnabled;
        break;

    case DetailFeature::BlockOutline:
        blockOutlineEnabled =
            !blockOutlineEnabled;
        break;

    case DetailFeature::Zoom:
        zoomEnabled = !zoomEnabled;

        if (!zoomEnabled)
        {
            zoomActive = false;
        }

        break;

    case DetailFeature::Resources:
        resourceCounterEnabled =
            !resourceCounterEnabled;
        break;

    case DetailFeature::Fullbright:
        fullbrightEnabled =
            !fullbrightEnabled;
        break;

    case DetailFeature::Nametag:
        nametagEnabled =
            !nametagEnabled;
        break;

    case DetailFeature::Ping:
        pingEnabled =
            !pingEnabled;
        break;

    case DetailFeature::Textures:
        texturesEnabled =
            !texturesEnabled;
        break;

    case DetailFeature::AutoRq:
        autoRqEnabled =
            !autoRqEnabled;
        break;

    case DetailFeature::FeatureList:
        featureListEnabled =
            !featureListEnabled;
        break;

    case DetailFeature::ShulkerPreview:
        shulkerEnabled =
            !shulkerEnabled;
        if (deferLiteApply) liteApplyPending = true; else ApplyLite();   // the pack keeps the slot highlight
        break;

    case DetailFeature::TabList:
        tabListEnabled =
            !tabListEnabled;
        if (!tabListEnabled) tabListShown = false;
        break;

    case DetailFeature::ChunkBorder:
        chunkBorderEnabled =
            !chunkBorderEnabled;
        break;

    case DetailFeature::Hitbox:
        hitboxEnabled =
            !hitboxEnabled;
        break;

    case DetailFeature::Nick:
        nickEnabled =
            !nickEnabled;
        break;

    case DetailFeature::Replay:
        replayEnabled =
            HudRelease::kReplay && !replayEnabled;
        break;


    case DetailFeature::Lite:
        liteEnabled =
            !liteEnabled;
        if (deferLiteApply) liteApplyPending = true; else ApplyLite();
        RequestRenderDistance();   // ON with the Render Distance row already on: apply it now (OFF: nothing)
        break;

    case DetailFeature::FastInventory:
        fastInventoryEnabled =
            !fastInventoryEnabled;
        if (fastInventoryByPack) { if (deferLiteApply) liteApplyPending = true; else ApplyLite(); }   // else at once, by the DLL
        break;

    case DetailFeature::HitEffect:
        hitEffectEnabled = !hitEffectEnabled;
        if (hitEffectMagic) { if (deferLiteApply) liteApplyPending = true; else ApplyLite(); }   // the pack carries the enchanted-hit particle
        break;

    case DetailFeature::FrameGen:
        frameGenEnabled = !frameGenEnabled;
        break;

    case DetailFeature::DayTimer:
        dayTimerEnabled = !dayTimerEnabled;
        break;

    case DetailFeature::HealthWarning:
        healthWarningEnabled = !healthWarningEnabled;
        break;

    case DetailFeature::Coordinates:
        coordinatesEnabled = !coordinatesEnabled;
        break;

    case DetailFeature::CommandHotkeys:
        commandHotkeysEnabled = !commandHotkeysEnabled;
        break;

    case DetailFeature::Timer:
        timerEnabled = !timerEnabled;
        break;

    case DetailFeature::CpsLimiter:
        cpsLimiterEnabled = !cpsLimiterEnabled;
        break;

    case DetailFeature::ItemCounter:
        itemCounterEnabled = !itemCounterEnabled;
        if (deferLiteApply) liteApplyPending = true; else ApplyLite();   // the pack keeps the slot highlight
        break;

    case DetailFeature::PackDisplay:
        packDisplayEnabled = !packDisplayEnabled;
        break;
    case DetailFeature::JavaChat:
        javaChatEnabled = !javaChatEnabled;
        if (deferLiteApply) liteApplyPending = true; else ApplyLite();   // session-only chat profile; in-world changes wait for title reload
        break;

    case DetailFeature::DebugMenu:
        debugMenuEnabled = !debugMenuEnabled;
        if (!debugMenuEnabled) debugScreenShown = false;
        break;

    case DetailFeature::BlockDetails:
        blockDetailsEnabled = !blockDetailsEnabled;
        break;

    case DetailFeature::LeftHand:
        leftHandEnabled =
            !leftHandEnabled;
        if (deferLiteApply) liteApplyPending = true; else ApplyLite();   // same generated pack
        break;

    case DetailFeature::HiveStats:
        if (kHiveStatsAvailable)
            hiveStatsEnabled = !hiveStatsEnabled;
        break;

    case DetailFeature::HiveUtils:
        // The master switch is independent of which child modules are selected.
        hiveEnabled = !hiveEnabled;
        break;

    default:
        break;
    }

    if (applyingPreset)
        return;   // the preset saves once and shows one toast for all of its modules

    SaveConfig();   // no toast and no sound on a switch, from the menu or a key (author, 2026-12-16)
}


// Feature keys must not fire while the player types in chat or has a game screen (inventory, pause)
// open. In those screens the game shows the mouse cursor; during play it hides it. If the cursor
// has never been seen hidden on this PC, the detection is not usable and keys work as before.
bool GameOwnsKeyboard()
{
    if(MinimapHud::open)return false;
    static bool everHidden = false;

    CURSORINFO info{};
    info.cbSize = sizeof(info);

    if (!GetCursorInfo(&info))
        return true;

    const bool hidden =
        (info.flags & CURSOR_SHOWING) == 0 ||
        info.hCursor == nullptr;

    if (hidden)
        everHidden = true;

    return !everHidden || hidden;
}


void CheckShortcut(
    int vk,
    bool& previousState,
    DetailFeature f)
{
    if (vk == 0 ||
        vk == shortcuts.menuKey ||
        vk == VK_ESCAPE)
    {
        previousState = false;
        return;
    }

    bool down =
        IsKeyDown(vk);

    if (down &&
        !previousState &&
        gameActive &&
        !menuOpen &&
        !waitingForShortcut &&
        GameOwnsKeyboard())
    {
        if (f == DetailFeature::GameLanguage) { if (gameLanguageEnabled) GameLanguageQuickSwitch(); }
        else ToggleFeature(f);
    }

    previousState = down;
}


// Command Hotkeys: a line's key, pressed while playing (not in the chat or a menu), hands its text to the
// DLL, which sends it on the next tick. At most one line every 400 ms (the server may kick for spam).
void PollCommandHotkeys(bool gameActive)
{
    static bool previous[kCommandHotkeyCount + QuickCommands::kCount] = {};
    static ULONGLONG lastSentAt = 0;
    static std::wstring waitingFor;
    for (int i = 0; i < kCommandHotkeyCount + QuickCommands::kCount; i++)
    {
        const bool own = i < kCommandHotkeyCount;   // the player's own line, else a ready-made command
        const int vk = own ? commandHotkeys[i].key : quickCommandKeys[i - kCommandHotkeyCount];
        const bool down = commandHotkeysEnabled && vk != 0 && vk != shortcuts.menuKey && vk != VK_ESCAPE && IsKeyDown(vk);
        if (down && !previous[i] && gameActive && !menuOpen && !waitingForShortcut && GameOwnsKeyboard() &&
            MinecraftDataProvider::IsInWorld() && (!own || !commandHotkeys[i].text.empty()) && GetTickCount64() - lastSentAt >= 400)
        {
            lastSentAt = GetTickCount64();
            waitingFor = own ? commandHotkeys[i].text : std::wstring(QuickCommands::kAll[i - kCommandHotkeyCount].line);
            const auto state = MinecraftDataProvider::SendChatLine(WideToUtf8(waitingFor));
            if (state == MinecraftDataProvider::ChatRequestState::Waiting) { commandHotkeyStatus = Lang::T(L"送っています：", L"Sending: ") + waitingFor; commandHotkeyTone = 2; }
            else
            {
                commandHotkeyStatus = state == MinecraftDataProvider::ChatRequestState::OldDll ? L"Restart Minecraft to use this"
                    : state == MinecraftDataProvider::ChatRequestState::Busy ? L"Still sending the last line"
                    : state == MinecraftDataProvider::ChatRequestState::NoGame ? L"The game is not connected" : L"Not sent";
                commandHotkeyTone = 3;
                waitingFor.clear();
            }
        }
        previous[i] = down;
    }
    if (!waitingFor.empty())
    {
        switch (MinecraftDataProvider::ChatLineAnswer())
        {
        case MinecraftDataProvider::ChatRequestState::Sent: commandHotkeyStatus = Lang::T(L"送りました：", L"Sent: ") + waitingFor; commandHotkeyTone = 1; waitingFor.clear(); break;
        case MinecraftDataProvider::ChatRequestState::NoPlayer: commandHotkeyStatus = L"Not in a world"; commandHotkeyTone = 3; waitingFor.clear(); break;
        case MinecraftDataProvider::ChatRequestState::Failed: commandHotkeyStatus = L"The game could not send it"; commandHotkeyTone = 3; waitingFor.clear(); break;
        case MinecraftDataProvider::ChatRequestState::Empty: commandHotkeyStatus = L"Empty line"; commandHotkeyTone = 3; waitingFor.clear(); break;
        default: break;
        }
    }
}

// Ends typing a Command Hotkeys line (Enter, Esc, a click elsewhere, the menu closing) and saves it.
void StopCommandHotkeyEditing()
{
    if (commandHotkeyEditing < 0) return;
    commandHotkeyEditing = -1;
    SaveConfig();
}


namespace SchematicUi { bool HasMaterials(); void OpenMaterials(); }   // SchematicUi.h
// Schematic: the key of its list of materials, while playing with a schematic shown (it closes the list in WM_KEYDOWN).
bool SchematicKeyTaken(int vk);   // by another module: with OpenMaterials
bool materialsKeyDown = false;   // as last seen
void PollMaterialsKey(bool gameActive)
{
    bool& previous = materialsKeyDown;
    const int vk = schematicMaterialsKey;
    const bool down = schematicEnabled && vk != 0 && vk != shortcuts.menuKey && vk != VK_ESCAPE && IsKeyDown(vk);
    if (down && !previous && gameActive && !menuOpen && !waitingForShortcut && GameOwnsKeyboard() && SchematicUi::HasMaterials() &&
        !SchematicKeyTaken(vk))
        SchematicUi::OpenMaterials();
    previous = down;
}


// Timer: its start / pause and reset keys, while playing (not in the chat or a menu).
void PollTimerKeys(bool gameActive)
{
    static bool previous[2] = {};
    const int keys[2] = { timerStartKey, timerResetKey };
    for (int i = 0; i < 2; i++)
    {
        const int vk = keys[i];
        const bool down = timerEnabled && vk != 0 && vk != shortcuts.menuKey && vk != VK_ESCAPE && IsKeyDown(vk);
        if (down && !previous[i] && gameActive && !menuOpen && !waitingForShortcut && GameOwnsKeyboard())
        {
            if (i == 0) TimerStartPause();
            else TimerReset();
        }
        previous[i] = down;
    }
    TickTimer();
}


// ------------------------- Navigation / menu ----------------



// Module cards: 3 columns x N rows while no details panel is open
// (Flarial-style grid); a single compact column while details are open.
const DetailFeature kFeatureList[] =
{
    DetailFeature::Keystrokes,
    DetailFeature::CPS,
    DetailFeature::Armor,
    DetailFeature::Arrows,
    DetailFeature::FPS,
    DetailFeature::BlockOutline,
    DetailFeature::Zoom,
    DetailFeature::Resources,
    DetailFeature::Fullbright,
    DetailFeature::Nametag,
    DetailFeature::Ping,
    DetailFeature::Textures,
    DetailFeature::HiveUtils,
    DetailFeature::FeatureList,
    DetailFeature::ShulkerPreview,
    DetailFeature::TabList,
    DetailFeature::ChunkBorder,
    DetailFeature::Hitbox,
    DetailFeature::Nick,
    DetailFeature::Lite,
    DetailFeature::FastInventory,
    DetailFeature::LeftHand,
    DetailFeature::HitEffect,
    DetailFeature::FrameGen,
    DetailFeature::MenuOpen,
    DetailFeature::DayTimer,
    DetailFeature::DebugMenu,
    DetailFeature::BlockDetails,
    DetailFeature::HealthWarning,
    DetailFeature::Coordinates,
    DetailFeature::CommandHotkeys,
    DetailFeature::Timer,
    DetailFeature::CpsLimiter,
    DetailFeature::ItemCounter,
    DetailFeature::PackDisplay,
    DetailFeature::Minimap,
    DetailFeature::JavaChat,
    DetailFeature::Combo,
    DetailFeature::BlockAnimation,
    DetailFeature::GameLanguage,
    DetailFeature::MotionBlur,
    DetailFeature::AutoJump,
    DetailFeature::AutoSneak,
    DetailFeature::AutoSprint,
    DetailFeature::DeathCoords,
    DetailFeature::PotionEffects,
    DetailFeature::FovChanger,
    DetailFeature::PaperDoll,
    DetailFeature::FogColor,
    DetailFeature::Freelook,
    DetailFeature::CustomInventory,
    DetailFeature::CameraTilt,
    DetailFeature::Schematic,
    DetailFeature::InventoryHud,
    DetailFeature::ConnectedGlass,
    DetailFeature::HomeScreen,
    // DetailFeature::FloatingPanels: hidden for now (author 2026-12-15, "一旦消して"); its code and saved settings stay.
    DetailFeature::Replay   // stays last: the general release does not count it (HudRelease.h)
};

const int kFeatureCount = sizeof(kFeatureList) / sizeof(kFeatureList[0]) - (HudRelease::kReplay ? 0 : 1);

// Modules that are only settings (no on / off): Menu Open. Their Mods row has no switch and opens the page.
bool FeatureHasSwitch(DetailFeature f) { return f != DetailFeature::MenuOpen; }

// Names of the switched-on features (the list itself excluded), longest name first.
std::vector<std::wstring> EnabledFeatureNames()
{
    std::vector<std::wstring> names;

    for (int i = 0; i < kFeatureCount; i++)
    {
        const DetailFeature f = kFeatureList[i];

        if (f != DetailFeature::FeatureList && FeatureEnabled(f))
            names.push_back(FeatureTitle(f));
    }

    std::stable_sort(names.begin(), names.end(),
        [](const std::wstring& a, const std::wstring& b) { return a.size() > b.size(); });

    return names;
}

bool ContainsNoCase(
    const std::wstring& text,
    const std::wstring& part)
{
    if (part.empty())
        return true;

    auto lower =
        [](std::wstring v)
        {
            for (auto& c : v)
                c = (wchar_t)towlower(c);

            return v;
        };

    return lower(text).find(lower(part)) !=
           std::wstring::npos;
}




// Indices into kFeatureList that match the search text.
// HUD modules draw something on screen; the rest are utilities.
bool FeatureIsHud(DetailFeature f)
{
    switch (f)
    {
    case DetailFeature::Combo:
    case DetailFeature::PotionEffects:
    case DetailFeature::InventoryHud:
    case DetailFeature::PaperDoll:
    case DetailFeature::Keystrokes:
    case DetailFeature::CPS:
    case DetailFeature::Armor:
    case DetailFeature::Arrows:
    case DetailFeature::FPS:
    case DetailFeature::Resources:
    case DetailFeature::Ping:
    case DetailFeature::FeatureList:
    case DetailFeature::ShulkerPreview:
    case DetailFeature::TabList:
    case DetailFeature::DayTimer:
    case DetailFeature::BlockDetails:
    case DetailFeature::Coordinates:
    case DetailFeature::Timer:
    case DetailFeature::PackDisplay:
    case DetailFeature::JavaChat:
    case DetailFeature::Minimap:
        return true;

    default:
        return false;
    }
}


// The card grid scrolls by whole rows (mouse wheel): the cards keep their size, however many
// features there are. 4 rows fit inside the menu panel.
int featureScrollRow = 0;
// Smooth scrolling of the module list and the settings pages (2026-12-22, SmoothScroll.h): featureScrollRow /
// glassRowScroll is the row the wheel asked for; what shows follows it by a spring. While it moves, the rows are
// drawn once into a strip and only that is moved (DrawMenuScrollFrame). Anything else that sets the row jumps.
enum class ScrollPage { None, List, Rows };
struct MenuScroll
{
    ScrollPage page = ScrollPage::None;
    SmoothScroll::Spring spring;
    double at = 0;      // when the spring last moved (ToastClockMs)
    double next = 0;    // when the next frame is due
    double period = 16; // the monitor's frame time
} menuScroll;
SmoothScroll::Wheel menuWheel;
bool scrollStripDrawing = false;   // rows are being drawn for the strip: switches at rest
void StopMenuScroll();
bool MenuScrolling() { return menuScroll.page != ScrollPage::None; }

// The module's own line icon (ModuleIcons.h, from tools/module_icons.json).
const ModuleIcons::Icon* ModuleIconOf(DetailFeature f)
{
    switch (f)
    {
#define MODULE_ICON(name, index) case DetailFeature::name: return &ModuleIcons::kIcons[index];
    MODULE_ICON_LIST(MODULE_ICON)
#undef MODULE_ICON
    default: return nullptr;
    }
}

// ... in the size x size square whose corner is (x, y); `tint` = its second colour.
void DrawModuleIcon(HDC hdc, DetailFeature f, int x, int y, int size, COLORREF color, COLORREF tint)
{
    const ModuleIcons::Icon* const icon = ModuleIconOf(f);
    if (!icon || size < 4) return;
    int width = 0, height = 0;
    uint32_t* const px = DibPixels(hdc, width, height);
    if (!px)   // not our picture: plain lines
    {
        const float k = size / 24.0f / 64.0f;
        for (int l = icon->firstLine; l < icon->firstLine + icon->lines; l++)
        {
            const ModuleIcons::Line& line = ModuleIcons::kLines[l];
            const int16_t (*const p)[2] = ModuleIcons::kPoints + line.first;
            for (int i = 0; i + 1 < line.count; i++)
                DrawLineSmooth(hdc, x + p[i][0] * k, y + p[i][1] * k, x + p[i + 1][0] * k, y + p[i + 1][1] * k, size / 12.0f,
                               line.tone ? tint : color);
        }
        return;
    }
    // Painted once per size: the list draws about twenty of them in every frame of its scrolling.
    static std::map<std::pair<const ModuleIcons::Icon*, int>, std::array<std::vector<uint8_t>, 2>> painted;
    const std::pair<const ModuleIcons::Icon*, int> key{icon, size};
    auto it = painted.find(key);
    if (it == painted.end())
    {
        if (painted.size() >= 512) painted.clear();   // the menu grows as it opens: a few sizes of each
        it = painted.emplace(key, std::array<std::vector<uint8_t>, 2>{ModuleIcons::Raster(*icon, size, 0), ModuleIcons::Raster(*icon, size, 1)}).first;
    }
    GdiFlush();
    POINT o{x, y};
    LPtoDP(hdc, &o, 1);
    for (int tone = 0; tone < 2; tone++)
        for (int row = 0; row < size; row++)
            for (int col = 0; col < size; col++)
                BlendPixel(px, width, height, o.x + col, o.y + row, tone ? tint : color, it->second[tone][(size_t)row * size + col]);
}

const ModulePictures::Picture* ModulePictureOf(DetailFeature f)
{
    switch (f)
    {
#define MODULE_PICTURE(name, index) case DetailFeature::name: return &ModulePictures::kPictures[index];
    MODULE_PICTURE_LIST(MODULE_PICTURE)
#undef MODULE_PICTURE
    default: return nullptr;
    }
}

// The game's pictures one module's picture needs, in order: read on another thread, the menu does not wait for them.
// False = the game has not all of them (`pending`: not yet).
bool ModulePictureLayers(const ModulePictures::Picture& p, int size, bool first, bool& pending, std::vector<const ItemIcons::Image*>& layers)
{
    bool all = true;
    for (int l = p.firstLayer; l < p.firstLayer + p.layers; l++)
    {
        const int side = (int)std::lround((double)ModulePictures::kLayers[l].size * size / ModulePictures::kGrid);
        const ItemIcons::Icon* const icon = HudItemPictureLater(ModulePictures::kLayers[l].item, side, first, pending);
        if (icon) layers.push_back(&icon->image);
        else all = false;
    }
    return all;
}

// The module's picture in the list (2026-12-27, the author chose Minecraft's look): `size` square with its middle at
// (cx, cy). False = there is none to draw now; `pending`: it is on its way.
bool DrawModulePicture(HDC hdc, DetailFeature f, int cx, int cy, int size, bool on, bool& pending)
{
    const ModulePictures::Picture* const picture = ModulePictureOf(f);
    if (!picture || size < 8) return false;
    static std::map<std::tuple<const ModulePictures::Picture*, int, bool>, ItemIcons::Icon> made;
    static std::vector<std::filesystem::path> madeWith;
    static uint64_t madeAt = 0;
    const auto& packs = ActiveTexturePacks();
    const uint64_t revision = MinecraftDataProvider::GameTextureRevision();
    if (madeWith != packs || madeAt != revision || made.size() >= 512)   // another texture pack, or many window sizes
    {
        for (auto& [key, icon] : made) if (icon.bitmap) DeleteObject(icon.bitmap);
        made.clear();
        madeWith = packs;
        madeAt = revision;
    }
    ItemIcons::Icon& icon = made[{picture, size, on}];
    if (!icon.tried)
    {
        std::vector<const ItemIcons::Image*> layers;
        if (!ModulePictureLayers(*picture, size, true, pending, layers)) return false;
        icon.tried = true;
        icon.image = ModulePictures::Compose(*picture, size, on, layers);
    }
    if (!ItemIcons::MakeBitmap(icon)) return false;
    ItemIcons::Draw(hdc, icon, cx - size / 2, cy - size / 2, size);
    return true;
}

// ON / OFF pill (same look as the feature list); (x, y) is its top-left corner.
void DrawGlassSwitch(HDC hdc, const RECT& r, bool on, const GlassColors& c, bool onAccentRow = true, int module = -1);   // with the glass pages

// ---- Replay list (inside the menu, so the folder never has to be opened) ----
struct ReplayFile { std::wstring name, path; unsigned long long size; unsigned seconds; };
std::vector<ReplayFile> replayFiles;
ULONGLONG replayFilesAt = 0;

std::wstring ReplayDir()
{
    MinecraftDataProvider::ReplayStatus st{};
    if (MinecraftDataProvider::GetReplayStatus(st) && st.path[0])
    {
        std::wstring dir = Utf8ToWide(st.path);
        const size_t cut = dir.find_last_of(L"\\/");
        if (cut != std::wstring::npos)
        {
            dir.resize(cut);
            return dir;
        }
    }

    wchar_t base[MAX_PATH]{};
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (n > 0 && n < MAX_PATH)
        return std::wstring(base) + L"\\MyClient\\Replays";

    return L"";
}

void RefreshReplayFiles(bool force)
{
    const ULONGLONG now = GetTickCount64();
    if (!force && replayFilesAt && now - replayFilesAt < 2000)
        return;

    replayFilesAt = now;
    replayFiles.clear();

    const std::wstring dir = ReplayDir();
    if (dir.empty())
        return;

    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*.mcrec").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return;

    do
    {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;

        ReplayFile f;
        f.name = fd.cFileName;
        f.path = dir + L"\\" + f.name;
        f.size = ((unsigned long long)fd.nFileSizeHigh << 32) | fd.nFileSizeLow;
        f.seconds = 0;

        // The recorder writes the length into the header when it closes the file.
        FILE* file = _wfopen(f.path.c_str(), L"rb");
        if (file)
        {
            char header[40];
            if (std::fread(header, 1, sizeof header, file) == sizeof header &&
                std::memcmp(header, "MCREC001", 8) == 0)
                std::memcpy(&f.seconds, header + 12, 4);
            std::fclose(file);
        }

        replayFiles.push_back(f);
    }
    while (FindNextFileW(h, &fd));

    FindClose(h);

    // Newest first (the names start with the date).
    std::sort(replayFiles.begin(), replayFiles.end(),
              [](const ReplayFile& a, const ReplayFile& b) { return a.name > b.name; });
}

std::wstring replayNotice;
ULONGLONG replayNoticeAt = 0;

void SetReplayNotice(const std::wstring& text)
{
    replayNotice = text;
    replayNoticeAt = GetTickCount64();
}

// A file name from a title: characters Windows does not allow become '_', trailing dots/spaces go.
std::wstring SafeFileName(std::wstring name)
{
    for (auto& c : name)
        if (c < 32 || wcschr(L"\\/:*?\"<>|", c)) c = L'_';
    while (!name.empty() && (name.back() == L'.' || name.back() == L' ')) name.pop_back();
    return name;
}

// Copies a recording to the PC's Downloads folder (Downloads\MyClient-Replays), named `title`.mcrec
// (the original file name when `title` is empty). Returns the new path or "".
std::wstring DownloadReplay(const ReplayFile& f, const std::wstring& title = L"")
{
    wchar_t profile[MAX_PATH]{};
    const DWORD n = GetEnvironmentVariableW(L"USERPROFILE", profile, MAX_PATH);
    if (n == 0 || n >= MAX_PATH)
        return L"";

    std::wstring dir = std::wstring(profile) + L"\\Downloads";
    CreateDirectoryW(dir.c_str(), nullptr);
    dir += L"\\MyClient-Replays";
    CreateDirectoryW(dir.c_str(), nullptr);

    const std::wstring safe = SafeFileName(title);
    const std::wstring stem = safe.empty() ? f.name.substr(0, f.name.size() - 6) : safe;
    std::wstring target = dir + L"\\" + stem + L".mcrec";
    for (int k = 2; k < 100 && GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES; k++)
        target = dir + L"\\" + stem + L" (" + std::to_wstring(k) + L").mcrec";

    return CopyFileW(f.path.c_str(), target.c_str(), TRUE) ? target : L"";
}

void DrawReplayIconButton(HDC hdc, const RECT& r, int kind, COLORREF fill, COLORREF ink)
{
    // kind: 0 trash, 1 download, 2 play, 3 star (filled), 4 star (outline), 5 folder, 6 pencil, 7 magnifier
    DrawRoundBox(hdc, r.left, r.top, r.right - r.left, r.bottom - r.top, 7, fill);

    const int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
    HPEN pen = CreatePen(PS_SOLID, 2, ink);
    HBRUSH brush = CreateSolidBrush(ink);
    HGDIOBJ oldPen = SelectObject(hdc, pen);
    HGDIOBJ oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));

    // Centre of the button as a float (an even-sized button has its middle between two pixels).
    const float fx = (r.left + r.right) / 2.0f, fy = (r.top + r.bottom) / 2.0f;
    if (kind == 2)
    {
        // Equal top / bottom slopes; shifted right a little so it looks centred (optical centre of a triangle).
        const float h = std::min(r.right - r.left, r.bottom - r.top) * 0.42f;
        FillTriangleSmooth(hdc, fx - h * 0.40f, fy - h / 2, fx - h * 0.40f, fy + h / 2, fx + h * 0.60f, fy, ink);
    }
    else if (kind == 3 || kind == 4)
    {
        // Five-pointed star (inner radius 0.382 of the outer = the regular star), slightly below centre
        // so it looks centred. Filled when on, a smooth outline when off.
        float xs[10], ys[10];
        const float outer = 7.5f, inner = outer * 0.382f;
        for (int k = 0; k < 10; k++)
        {
            const float a = -3.14159265f / 2 + k * 3.14159265f / 5;
            const float rad = k % 2 ? inner : outer;
            xs[k] = fx + rad * std::cos(a);
            ys[k] = fy + 0.8f + rad * std::sin(a);
        }
        // The filled star gets the same outline too, so both have exactly the same outer size.
        if (kind == 3)
            FillPolygonSmooth(hdc, xs, ys, 10, ink);
        for (int k = 0; k < 10; k++)
            DrawLineSmooth(hdc, xs[k], ys[k], xs[(k + 1) % 10], ys[(k + 1) % 10], 1.4f, ink);
    }
    else if (kind == 5)
    {
        POINT folder[6] = {{cx - 8, cy - 6}, {cx - 3, cy - 6}, {cx - 1, cy - 4}, {cx + 8, cy - 4}, {cx + 8, cy + 6}, {cx - 8, cy + 6}};
        SelectObject(hdc, brush);
        Polygon(hdc, folder, 6);
    }
    else if (kind == 6)
    {
        // Pencil, 45 degrees, tip at the bottom left: thick body, a gap before the eraser, a pointed tip.
        const float ux = 0.7071f, uy = -0.7071f;              // along the pencil (towards the eraser)
        const float tx = fx - 6.5f, ty = fy + 6.5f;            // tip
        const auto at = [&](float d, float& x, float& y) { x = tx + ux * d; y = ty + uy * d; };
        float ax, ay, bx, by;
        at(4.5f, ax, ay); at(13.0f, bx, by);
        DrawLineSmooth(hdc, ax, ay, bx, by, 4.2f, ink);       // body
        at(14.6f, ax, ay); at(16.6f, bx, by);
        DrawLineSmooth(hdc, ax, ay, bx, by, 4.2f, ink);       // eraser
        const float nx = 0.7071f, ny = 0.7071f;                // across the pencil
        float wx, wy;
        at(3.6f, wx, wy);
        FillTriangleSmooth(hdc, tx, ty, wx + nx * 2.1f, wy + ny * 2.1f, wx - nx * 2.1f, wy - ny * 2.1f, ink);   // tip
    }
    else if (kind == 7)
    {
        Ellipse(hdc, cx - 7, cy - 7, cx + 3, cy + 3);
        MoveToEx(hdc, cx + 2, cy + 2, nullptr); LineTo(hdc, cx + 7, cy + 7);
    }
    else if (kind == 1)
    {
        // Down arrow into a tray, mirror-symmetric about the centre line.
        DrawLineSmooth(hdc, fx, fy - 7, fx, fy + 3, 2.0f, ink);
        DrawLineSmooth(hdc, fx - 5, fy - 2, fx, fy + 3, 2.0f, ink);
        DrawLineSmooth(hdc, fx + 5, fy - 2, fx, fy + 3, 2.0f, ink);
        DrawLineSmooth(hdc, fx - 7, fy + 7, fx + 7, fy + 7, 2.0f, ink);
    }
    else
    {
        MoveToEx(hdc, cx - 7, cy - 4, nullptr); LineTo(hdc, cx + 8, cy - 4);      // lid
        MoveToEx(hdc, cx - 2, cy - 7, nullptr); LineTo(hdc, cx + 3, cy - 7);      // handle
        MoveToEx(hdc, cx - 5, cy - 2, nullptr); LineTo(hdc, cx - 4, cy + 7);      // body
        LineTo(hdc, cx + 5, cy + 7); LineTo(hdc, cx + 6, cy - 2);
    }

    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);
}

// ---- Replays panel (opened from the home screen's top-left button or the Replay Mod page) ----
// Flarial-style list: Favorites / Today / Yesterday / This week / Older, each recording with
// play, favourite, delete, show in folder, download and rename. Titles and favourites: replays.txt.
void OpenMenu();
void CloseMenu(bool backToGame = true);
void ToggleFeature(DetailFeature f);
bool replaysOpen = false;
bool replaysFromHome = false;            // Close goes back to the game instead of the Replay Mod page
ReplayLibrary::Sort replaySort = ReplayLibrary::Sort::Date;
bool replayCollapsed[ReplayLibrary::kGroupCount] = {};
int replayScroll = 0;                    // first visible list line
bool replaySearching = false;
std::wstring replaySearchText;
std::string replayRenaming;              // file being renamed ("" = none)
std::wstring replayRenameText;
std::string replayDeleteFile;            // file waiting for the second click on the trash
ULONGLONG replayDeleteFileAt = 0;
ReplayLibrary::MetaMap replayMeta;
bool replayMetaLoaded = false;
std::vector<ReplayLibrary::Entry> replayEntries;
std::vector<ReplayLibrary::Row> replayRows;

const RECT kReplaysHeader{28, 26, 912, 86};
const RECT kReplaysSearchButton{862, 38, 898, 74};
const RECT kReplaysSearchBox{560, 38, 852, 74};
const RECT kReplaysClose{28, 540, 148, 578};
const RECT kReplaysSort{560, 540, 730, 578};
const RECT kReplaysAuto{742, 540, 912, 578};
// While a replay plays back: its controls in the header.
const RECT kReplaysPause{220, 42, 300, 72};
const RECT kReplaysSpeed{308, 42, 368, 72};
const RECT kReplaysStop{376, 42, 436, 72};
constexpr int kReplaysListTop = 100, kReplaysListBottom = 528;
constexpr int kReplaysHeaderH = 34, kReplaysRowH = 64, kReplaysGap = 8;

std::wstring ReplayMetaPath() { const std::wstring d = ReplayDir(); return d.empty() ? d : d + L"\\replays.txt"; }

void LoadReplayMeta()
{
    replayMetaLoaded = true;
    std::ifstream in(std::filesystem::path(ReplayMetaPath()), std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    replayMeta = ReplayLibrary::ParseMeta(text);
}

void SaveReplayMeta()
{
    const std::wstring path = ReplayMetaPath();
    if (path.empty()) return;
    ReplaceFileBytes(path, ReplayLibrary::SerializeMeta(replayMeta));   // a failed save keeps the old list (2026-11-20)
}

long ReplayToday()
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    return ReplayLibrary::DayNumber(st.wYear, st.wMonth, st.wDay);
}

// Rebuilds the entries and the visible lines (called before drawing and before handling a click).
void BuildReplayRows()
{
    if (!replayMetaLoaded) LoadReplayMeta();
    RefreshReplayFiles(false);
    replayEntries.clear();
    for (const ReplayFile& f : replayFiles)
    {
        ReplayLibrary::Entry e;
        e.file = WideToUtf8(f.name);
        e.size = f.size;
        e.seconds = f.seconds;
        ReplayLibrary::ParseName(e);
        if (const auto it = replayMeta.find(e.file); it != replayMeta.end()) e.meta = it->second;
        replayEntries.push_back(e);
    }
    replayRows = ReplayLibrary::Layout(replayEntries, replaySort, WideToUtf8(replaySearchText), ReplayToday(), replayCollapsed);
    replayScroll = std::clamp(replayScroll, 0, std::max(0, (int)replayRows.size() - 1));
}

int ReplayLineHeight(const ReplayLibrary::Row& row) { return row.header ? kReplaysHeaderH : kReplaysRowH + kReplaysGap; }

// Top of each visible line (-1 = not shown), in list order.
std::vector<int> ReplayLineTops()
{
    std::vector<int> tops(replayRows.size(), -1);
    int y = kReplaysListTop;
    for (int i = replayScroll; i < (int)replayRows.size(); i++)
    {
        const int h = ReplayLineHeight(replayRows[i]);
        if (y + (replayRows[i].header ? h : kReplaysRowH) > kReplaysListBottom) break;
        tops[i] = y;
        y += h;
    }
    return tops;
}

// Row buttons, left to right: favourite, delete, show in folder, download, rename.
constexpr int kReplayIconCount = 5;
RECT ReplayIconRect(int top, int k) { const int left = 896 - kReplayIconCount * 30 - (kReplayIconCount - 1) * 6 + k * 36; return RECT{left, top + 17, left + 30, top + 47}; }
RECT ReplayPlayButtonRect(int top) { return RECT{44, top + 14, 80, top + 50}; }

ReplayFile ReplayFileOf(const ReplayLibrary::Entry& e)
{
    ReplayFile f{};
    f.name = Utf8ToWide(e.file);
    f.path = ReplayDir() + L"\\" + f.name;
    f.size = e.size;
    f.seconds = e.seconds;
    return f;
}

void OpenReplays(bool fromHome)
{
    if (!HudRelease::kReplay) return;
    if (!menuOpen) OpenMenu();
    replaysOpen = true;
    replaysFromHome = fromHome;
    replayScroll = 0;
    replaySearching = false;
    replayRenaming.clear();
    replayMetaLoaded = false;
    RefreshReplayFiles(true);
}

void CloseReplays()
{
    replaysOpen = false;
    replaySearching = false;
    replayRenaming.clear();
    if (replaysFromHome) CloseMenu();
}

void DrawReplayControls(HDC hdc);   // defined below
RECT HomeReplaysButtonRect();
POINT OverlayClientOrigin();
bool OnHomeScreen();

void DrawReplaysPanel(HDC hdc)
{
    const ThemeColors t = CurrentTheme();
    BuildReplayRows();

    // Header: logo, title, search
    DrawRoundBox(hdc, kReplaysHeader.left, kReplaysHeader.top, kReplaysHeader.right - kReplaysHeader.left,
                 kReplaysHeader.bottom - kReplaysHeader.top, 14, t.card);
    // The client's logo mark, as at the top left of the menu.
    DrawLogo(hdc, 42, 38, 36);
    DrawTextSimple(hdc, 90, 40, L"Replays", RGB(255,255,255), 26);
    if (replaySearching || !replaySearchText.empty())
    {
        const RECT b = kReplaysSearchBox;
        DrawRoundBox(hdc, b.left, b.top, b.right - b.left, b.bottom - b.top, 9, t.button);
        const std::wstring shown = replaySearchText.empty() && !replaySearching ? L"Search..." : replaySearchText;
        DrawTextSimple(hdc, b.left + 12, b.top + 9, shown + ImeTail(replaySearching, (GetTickCount64() / 500) % 2),
                       replaySearchText.empty() ? t.muted : t.text, 14);
    }
    DrawReplayIconButton(hdc, kReplaysSearchButton, 7, t.accent, t.onAccent);
    DrawReplayControls(hdc);

    // List
    const std::vector<int> tops = ReplayLineTops();
    if (replayRows.empty())
        DrawTextSimple(hdc, 44, kReplaysListTop + 10,
                       replaySearchText.empty() ? L"No recordings yet. Turn on Auto recording below, then play."
                                                : L"No recording matches the search.", t.muted, 14);
    if (!replayDeleteFile.empty() && GetTickCount64() - replayDeleteFileAt > 4000)
        replayDeleteFile.clear();
    for (int i = 0; i < (int)replayRows.size(); i++)
    {
        const int top = tops[i];
        if (top < 0) continue;
        const ReplayLibrary::Row& row = replayRows[i];
        if (row.header)
        {
            const bool closed = replayCollapsed[(int)row.group];
            // Same-size triangles centred on (38, top + 17): pointing right when folded, down when open.
            const float tx = 38.0f, ty = top + 17.0f;
            if (closed)
                FillTriangleSmooth(hdc, tx - 3.5f, ty - 6, tx - 3.5f, ty + 6, tx + 5.5f, ty, t.text);
            else
                FillTriangleSmooth(hdc, tx - 6, ty - 3.5f, tx + 6, ty - 3.5f, tx, ty + 5.5f, t.text);
            DrawTextSimple(hdc, 54, top + 7, Utf8ToWide(ReplayLibrary::GroupName(row.group)), t.text, 16);
            continue;
        }
        const ReplayLibrary::Entry& e = replayEntries[row.entry];
        DrawRoundBox(hdc, 28, top, 884, kReplaysRowH, 12, t.card);
        DrawReplayIconButton(hdc, ReplayPlayButtonRect(top), 2, t.accent, t.onAccent);
        if (replayRenaming == e.file)
        {
            DrawRoundBox(hdc, 92, top + 8, 460, 28, 7, t.button);
            DrawTextSimple(hdc, 100, top + 13, replayRenameText + ImeTail(true, (GetTickCount64() / 500) % 2), t.text, 15);
        }
        else
            DrawTextSimple(hdc, 96, top + 12, Utf8ToWide(ReplayLibrary::Title(e)), t.text, 16);
        DrawTextSimple(hdc, 96, top + 39, L"(" + Utf8ToWide(ReplayLibrary::Details(e)) + L")", t.muted, 12);

        const bool armed = replayDeleteFile == e.file;
        DrawReplayIconButton(hdc, ReplayIconRect(top, 0), e.meta.favorite ? 3 : 4, t.button,
                             e.meta.favorite ? RGB(245,200,70) : t.text);
        DrawReplayIconButton(hdc, ReplayIconRect(top, 1), 0, armed ? RGB(190,60,60) : t.button, t.text);
        DrawReplayIconButton(hdc, ReplayIconRect(top, 2), 5, t.button, t.text);
        DrawReplayIconButton(hdc, ReplayIconRect(top, 3), 1, t.button, t.text);
        DrawReplayIconButton(hdc, ReplayIconRect(top, 4), 6, t.button, t.text);
    }
    if (replayScroll > 0 || (!tops.empty() && tops.back() < 0))
        DrawTextSimple(hdc, 760, kReplaysListBottom - 2, L"Scroll: mouse wheel", t.muted, 11);

    // Footer
    DrawButton(hdc, kReplaysClose.left, kReplaysClose.top, kReplaysClose.right - kReplaysClose.left,
               kReplaysClose.bottom - kReplaysClose.top, L"Close", false);
    DrawButton(hdc, kReplaysSort.left, kReplaysSort.top, kReplaysSort.right - kReplaysSort.left,
               kReplaysSort.bottom - kReplaysSort.top, L"Sort: " + Utf8ToWide(ReplayLibrary::SortName(replaySort)), false);
    DrawButton(hdc, kReplaysAuto.left, kReplaysAuto.top, kReplaysAuto.right - kReplaysAuto.left,
               kReplaysAuto.bottom - kReplaysAuto.top, replayEnabled ? L"Auto recording: on" : L"Auto recording: off", replayEnabled);
    std::wstring notice;
    if (!replayNotice.empty() && GetTickCount64() - replayNoticeAt < 8000) notice = replayNotice;
    else if (!replayDeleteFile.empty()) notice = Lang::T(L"もう一度ごみ箱を押すと消えます", L"Click the trash again to delete");
    else if (!replayRenaming.empty()) notice = Lang::T(L"名前を入れて Enter で保存、Esc でやめる", L"Type a name, Enter to save, Esc to cancel");
    if (!notice.empty())
        DrawTextSimple(hdc, 160, 552, notice, !replayDeleteFile.empty() && replayNotice != notice ? RGB(230,150,150) : RGB(170,200,255), 12);
}

std::wstring ReplayClock(uint64_t ms)
{
    const uint64_t sec = ms / 1000;
    wchar_t text[32];
    swprintf(text, 32, L"%llu:%02llu", (unsigned long long)(sec / 60), (unsigned long long)(sec % 60));
    return text;
}

// A line in the replay bar at the top left of the game for a few seconds (why a playback did not start / ended).
std::wstring replayBarMessage;
uint64_t replayBarMessageAt = 0;
void SetReplayBarMessage(const std::wstring& text)
{
    replayBarMessage = text;
    replayBarMessageAt = GetTickCount64();
}

// The DLL takes the game to the replay server (MinecraftDataProvider::RequestReplayJoin): answered in
// PollReplayJoin. With an older DLL (or when it cannot) the minecraft:// link is opened instead.
bool replayJoinWaiting = false;
uint64_t replayJoinAskedAt = 0;

void ReplayStartFailed(const std::wstring& text)
{
    SetReplayNotice(text);
    SetReplayBarMessage(text);
}

void OpenReplayLinkInstead(bool inWorld)
{
    replayJoinWaiting = false;
    if (inWorld)
    {
        // The DLL could not leave the world by itself (older DLL, or the game function was not found).
        ReplayPlayer::Fail(L"Leave the world first (home screen), then press play.");
        ReplayStartFailed(Lang::T(L"先にワールドから出て（ホーム画面）、もう一度再生を押してください", L"Leave the world first (home screen), then press play"));
        return;
    }
    std::wstring error;
    if (!ReplayPlayer::OpenJoinLink(error)) ReplayStartFailed(Lang::T(L"再生できません：", L"Cannot play: ") + error);
}

// Plays a recording in the game: a local server on 127.0.0.1 that the game joins (ReplayPlayer.h).
// From a world too: the DLL leaves it first.
void StartReplayPlayback(const ReplayLibrary::Entry& e, const ReplayFile& f)
{
    std::wstring error;
    if (!ReplayPlayer::Start(f.path, error, MinecraftDataProvider::GamePid()))
    {
        ReplayStartFailed(Lang::T(L"再生できません：", L"Cannot play: ") + error);
        return;
    }
    const bool inWorld = MinecraftDataProvider::IsInWorld();
    switch (MinecraftDataProvider::RequestReplayJoin(ReplayPlayer::Port()))
    {
    case MinecraftDataProvider::ReplayJoinState::Waiting:
        replayJoinWaiting = true;
        replayJoinAskedAt = GetTickCount64();
        break;
    case MinecraftDataProvider::ReplayJoinState::NoGame:
        ReplayPlayer::Fail(L"Minecraft is not running.");
        ReplayStartFailed(Lang::T(L"再生できません：Minecraft が起動していません", L"Cannot play: Minecraft is not running"));
        return;
    default:
        OpenReplayLinkInstead(inWorld);
        if (!ReplayPlayer::Active()) return;
        break;
    }
    std::wstring notice = (inWorld ? Lang::T(L"ワールドから出て、リプレイに入ります：", L"Leaving the world, then joining the replay: ") : Lang::T(L"リプレイに入ります：", L"Joining the replay: ")) + Utf8ToWide(ReplayLibrary::Title(e));
    const std::wstring warning = ReplayPlayer::Get().warning;
    if (!warning.empty()) {
        notice += L" Warning: " + warning;
        SetReplayBarMessage(L"Replay warning: " + warning);
        HomeReplayDiag("Replay warning: %s", WideToUtf8(warning).c_str());
    }
    SetReplayNotice(notice);
    CloseReplays();
    if (menuOpen) CloseMenu();
}

// Once per HUD tick: the DLL's answer to the join request, and why a playback ended early.
void PollReplayJoin()
{
    static bool wasActive = false;
    const bool activeNow = ReplayPlayer::Active();
    if (replayJoinWaiting)
    {
        if (!activeNow) replayJoinWaiting = false;
        else switch (MinecraftDataProvider::ReplayJoinAnswer())
        {
        case MinecraftDataProvider::ReplayJoinState::Joining: replayJoinWaiting = false; break;
        case MinecraftDataProvider::ReplayJoinState::Failed:  OpenReplayLinkInstead(MinecraftDataProvider::IsInWorld()); break;
        case MinecraftDataProvider::ReplayJoinState::Waiting:
            // The DLL answers within 25 s (it waits while the world is left); no answer at all = an old or stuck DLL.
            if (GetTickCount64() - replayJoinAskedAt > 30000) OpenReplayLinkInstead(MinecraftDataProvider::IsInWorld());
            break;
        default: OpenReplayLinkInstead(MinecraftDataProvider::IsInWorld()); break;
        }
    }
    // 2026-12-09 author report (test213): after the game's Terracotta error the game was back on its title screen,
    // the bar stayed on "Joining..." and no "Replay ended" line came. Say how far it got at that moment.
    static int lastTitle = -1;
    const int title = MinecraftDataProvider::IsOnTitleScreen();
    if (activeNow && wasActive && title == 1 && lastTitle == 0)
        HomeReplayDiag("Replay: the game is back on its title screen: %s", ReplayPlayer::DiagnosticsNow().c_str());
    lastTitle = title;
    if (activeNow)
    {
        static ReplayLeave leave;
        const ReplayPlayer::Status st = ReplayPlayer::Get();
        const bool showing = st.phase == ReplayPlayer::Phase::Playing || st.phase == ReplayPlayer::Phase::Finished;
        if (leave.Left(true, showing, st.rewinding, MinecraftDataProvider::IsInWorld(), MinecraftDataProvider::IsOutOfWorld(), title == 1, GetTickCount64()))
        {
            HomeReplayDiag("Replay: the game is out of the replay's world, stopped");
            ReplayPlayer::Stop();
        }
    }
    if (wasActive && !ReplayPlayer::Active())
    {
        const ReplayPlayer::Status ended = ReplayPlayer::Get();
        HomeReplayDiag("Replay ended: %s", ended.diagnostics.c_str());
        const std::wstring error = ended.error;
        if (!error.empty()) ReplayStartFailed(L"Replay: " + error);
    }
    wasActive = ReplayPlayer::Active();
}

const float kReplaySpeeds[] = {0.25f, 0.5f, 1.f, 2.f, 4.f};

std::wstring ReplaySpeedText(float speed)
{
    wchar_t text[16];
    swprintf(text, 16, speed < 1.f ? L"x%.2g" : L"x%.0f", speed);
    return text;
}

void DrawReplayControls(HDC hdc)
{
    if (!ReplayPlayer::Active()) return;
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    DrawButton(hdc, kReplaysPause.left, kReplaysPause.top, kReplaysPause.right - kReplaysPause.left,
               kReplaysPause.bottom - kReplaysPause.top, st.paused ? L"Resume" : L"Pause", st.paused);
    DrawButton(hdc, kReplaysSpeed.left, kReplaysSpeed.top, kReplaysSpeed.right - kReplaysSpeed.left,
               kReplaysSpeed.bottom - kReplaysSpeed.top, ReplaySpeedText(st.speed), false);
    DrawButton(hdc, kReplaysStop.left, kReplaysStop.top, kReplaysStop.right - kReplaysStop.left,
               kReplaysStop.bottom - kReplaysStop.top, L"Stop", false);
    std::wstring state = st.phase == ReplayPlayer::Phase::Playing ? ReplayClock(st.positionMs) + L" / " + ReplayClock(st.lengthMs)
                       : st.phase == ReplayPlayer::Phase::Finished ? L"Finished"
                       : L"Joining...";
    DrawTextSimple(hdc, 446, 50, state, RGB(220,220,220), 13);
}

// The controls' clicks; true when one was hit.
bool HandleReplayControlsClick(int mx, int my)
{
    if (!ReplayPlayer::Active()) return false;
    const POINT p{mx, my};
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    if (PtInRect(&kReplaysPause, p)) { ReplayPlayer::SetPaused(!st.paused); return true; }
    if (PtInRect(&kReplaysSpeed, p))
    {
        size_t next = 0;
        for (size_t i = 0; i < std::size(kReplaySpeeds); ++i)
            if (kReplaySpeeds[i] > st.speed + 0.01f) { next = i; break; }
        ReplayPlayer::SetSpeed(kReplaySpeeds[next]);
        return true;
    }
    if (PtInRect(&kReplaysStop, p)) { ReplayPlayer::Stop(); SetReplayNotice(Lang::T(L"再生を止めました", L"Playback stopped")); return true; }
    return false;
}

// ---- The replay bar at the bottom of the game while a recording plays (2026-11-11) ----
// Like a video player: progress (click to jump), pause, 15 s / 5 s back and on, the time, the speed, the camera and
// Exit. The keys work at any time (replayPauseKey, K by default: pause, Left/Right 5 s, with Shift 15 s, Up/Down speed); the mouse while the
// HUD menu is open (G), which is when the game lets go of the cursor.
struct ReplayBarLayout { RECT bar, track, pause, back15, back5, time, fwd5, fwd15, speed, camera, edit, exit; };
ReplayBarLayout ReplayBarRects(int w, int h)
{
    ReplayBarLayout l{};
    const int bw = std::min(820, std::max(560, w - 40)), bh = 70, hint = 26;   // hint: the keys, inside the box (on the bare game their soft edges were pink)
    const int x = (w - bw) / 2, y = h - bh - 32;
    l.bar = {x, y, x + bw, y + bh + hint};
    l.track = {x + 16, y + 10, x + bw - 16, y + 18};
    int cx = x + 12;
    const int top = y + 26, bottom = y + 62;
    auto next = [&](int width) { RECT r{cx, top, cx + width, bottom}; cx += width + 8; return r; };
    l.pause = next(48); l.back15 = next(48); l.back5 = next(48);
    l.time = next(std::max(120, bw - 12 - 8 * 11 - 48 * 5 - 64 - 92 - 56 - 76));
    l.fwd5 = next(48); l.fwd15 = next(48); l.speed = next(64); l.camera = next(92); l.edit = next(56); l.exit = next(76);
    return l;
}
std::array<RECT, 9> ReplayBarButtons(const ReplayBarLayout& l) { return {l.pause, l.back15, l.back5, l.fwd5, l.fwd15, l.speed, l.camera, l.edit, l.exit}; }

std::wstring ReplaySpeedText(float speed);

void StepReplaySpeed(int direction)
{
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    int at = 2;
    for (int i = 0; i < (int)std::size(kReplaySpeeds); ++i)
        if (std::fabs(kReplaySpeeds[i] - st.speed) < 0.01f) at = i;
    at = std::clamp(at + direction, 0, (int)std::size(kReplaySpeeds) - 1);
    ReplayPlayer::SetSpeed(kReplaySpeeds[at]);
}

void JumpReplay(int64_t deltaMs)
{
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    const int64_t to = std::clamp<int64_t>((int64_t)st.positionMs + deltaMs, 0, (int64_t)st.lengthMs);
    ReplayPlayer::SeekTo((uint64_t)to);
}

bool ReplayEditorShown();
void DrawReplayTimeline(HDC hdc, int w, int h)
{
    if (!ReplayPlayer::Active() || ReplayEditorShown()) return;
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    const ReplayBarLayout l = ReplayBarRects(w, h);
    DrawRoundBox(hdc, l.bar.left, l.bar.top, l.bar.right - l.bar.left, l.bar.bottom - l.bar.top, 14, RGB(28,26,32));
    // progress
    const int tw = l.track.right - l.track.left;
    DrawRoundBox(hdc, l.track.left, l.track.top, tw, l.track.bottom - l.track.top, 4, RGB(70,70,80));
    const uint64_t at = replayScrubMs >= 0 ? (uint64_t)replayScrubMs : st.positionMs;
    const double f = st.lengthMs ? std::min(1.0, (double)at / (double)st.lengthMs) : 0.0;
    if (f > 0) DrawRoundBox(hdc, l.track.left, l.track.top, std::max(8, (int)(tw * f)), l.track.bottom - l.track.top, 4, RGB(230,64,72));
    const auto buttons = ReplayBarButtons(l);
    const auto button = [&](const RECT& r, const std::wstring& text, bool accent) {
        const bool hot = replayBarHot >= 0 && EqualRect(&r, &buttons[replayBarHot]);
        DrawRoundBox(hdc, r.left, r.top, r.right - r.left, r.bottom - r.top, 10,
                     accent ? (hot ? RGB(250,98,105) : RGB(230,64,72)) : hot ? RGB(84,81,95) : RGB(52,50,58));
        DrawTextCentered(hdc, r.left, r.top, r.right - r.left, r.bottom - r.top, text, RGB(240,240,240), 13);
    };
    button(l.pause, st.paused ? L"\u25B6" : L"II", true);
    button(l.back15, L"-15", false); button(l.back5, L"-5", false);
    std::wstring clock = st.phase == ReplayPlayer::Phase::Playing || st.phase == ReplayPlayer::Phase::Finished
        ? ReplayClock(at) + L" - " + ReplayClock(st.lengthMs) : std::wstring(L"Joining...");
    if (st.rewinding) clock = L"Rewinding...";
    else if (st.phase == ReplayPlayer::Phase::Finished) clock += L"  end";
    button(l.time, clock, false);
    button(l.fwd5, L"+5", false); button(l.fwd15, L"+15", false);
    button(l.speed, ReplaySpeedText(st.speed), false);
    button(l.camera, st.freeCamera ? L"Free cam" : L"Eyes view", false);
    button(l.edit, L"Edit", false);
    button(l.exit, L"Exit", true);
    DrawTextSimple(hdc, l.bar.left + 16, l.bar.bottom - 24,
                   menuOpen ? L"Click the bar     " + KeyName(shortcuts.menuKey) + L": close the menu"
                   : !st.freeCamera ? L"Click the bar     " + KeyName(replayPauseKey) + L": pause     Left/Right: 5 s     F1: hide"
                   : replayBarMode ? L"Click the bar     Alt: back to the camera     " + KeyName(replayPauseKey) + L": pause"
                                   : L"Alt: click the bar     " + KeyName(replayPauseKey) + L": pause     " + KeyName(replayPointKey) +
                                         L": camera point (" + KeyName(replayUndoKey) + L": undo)     F1: hide",
                   RGB(214,214,224), 13);
}

// A click on the bar (overlay coordinates, the menu open); true when it was on it.
bool HandleReplayTimelineClick(int mx, int my)
{
    if (!ReplayPlayer::Active() || !overlayWindow) return false;
    RECT client{};
    if (!GetClientRect(overlayWindow, &client)) return false;
    const ReplayBarLayout l = ReplayBarRects(client.right, client.bottom);
    const POINT p{mx, my};
    if (!PtInRect(&l.bar, p)) return false;
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    RECT track = l.track; InflateRect(&track, 0, 6);
    if (PtInRect(&track, p) && st.lengthMs)
        replayScrubMs = (int64_t)ReplayMouse::TrackMs(mx, l.track.left, l.track.right, st.lengthMs);   // PollReplayBarMouse jumps once it is let go
    else if (PtInRect(&l.pause, p)) ReplayPlayer::SetPaused(!st.paused);
    else if (PtInRect(&l.back15, p)) JumpReplay(-15000);
    else if (PtInRect(&l.back5, p)) JumpReplay(-5000);
    else if (PtInRect(&l.fwd5, p)) JumpReplay(5000);
    else if (PtInRect(&l.fwd15, p)) JumpReplay(15000);
    else if (PtInRect(&l.speed, p)) StepReplaySpeed(st.speed >= 4.f ? -4 : +1);
    else if (PtInRect(&l.camera, p)) ReplayPlayer::SetFreeCamera(!st.freeCamera);
    else if (PtInRect(&l.edit, p)) { void OpenReplayEditor(); OpenReplayEditor(); }
    else if (PtInRect(&l.exit, p)) { ReplayPlayer::Stop(); SetReplayNotice(Lang::T(L"再生を止めました", L"Playback stopped")); }
    return true;
}

// ---- Replay camera points (docs/superpowers/specs/2026-11-12-replay-camera-editor-design.md, parts 1-2) ----
// The points of the recording being played; loaded from (and saved to) <recording>.camera-default.json beside it.
std::vector<MyClientReplayCamera::Keyframe> replayPath;
std::vector<uint64_t> replayPathPlaced;    // times of the points placed with the key, newest last (the undo key)
std::wstring replayPathFile;               // the recording the points belong to
bool replayPathAuto = false;               // the camera follows the points (stops when you move yourself)
MyClientReplayCamera::CameraFile replayCameraFile;   // never writes over a file it could not read

void SaveReplayPath()
{
    if (replayPathFile.empty()) return;
    std::string error;
    if (!replayCameraFile.Save(replayPath, error))
        SetReplayNotice(Lang::T(L"カメラの点を保存できませんでした：", L"Camera points not saved: ") + Utf8ToWide(error));
}

// A new recording plays: its saved points, if any. A file that cannot be read is reported and left as it is.
void LoadReplayPathFor(const std::wstring& recording)
{
    replayPathFile = recording;
    replayPath.clear();
    replayPathPlaced.clear();
    replayPathAuto = false;
    if (recording.empty()) return;
    std::string error;
    if (!replayCameraFile.Load(std::filesystem::path(recording), replayPath, error))
    {
        SetReplayNotice(Lang::T(L"カメラの点を読めませんでした（", L"Camera points not loaded (") + Utf8ToWide(error) + Lang::T(L"）：", L"): ") + replayCameraFile.Path().filename().wstring());
        return;
    }
    replayPathAuto = replayPath.size() >= 2;
}

// Once per HUD tick: the point keys (free camera only), moving yourself stops the camera path, resuming restarts it.
void PollReplayCameraKeys(bool usable)
{
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    const bool playing = ReplayPlayer::Active() && (st.phase == ReplayPlayer::Phase::Playing || st.phase == ReplayPlayer::Phase::Finished);
    if (!ReplayPlayer::Active()) { if (!replayPathFile.empty()) LoadReplayPathFor(L""); return; }
    if (st.file != replayPathFile) LoadReplayPathFor(st.file);

    static bool prevPoint = false, prevUndo = false, wasPaused = false;
    const bool ready = usable && playing && st.freeCamera && !st.rewinding;
    const bool point = ready && replayPointKey && IsKeyDown(replayPointKey);
    const bool undo = ready && replayUndoKey && IsKeyDown(replayUndoKey);
    if (point && !prevPoint)
    {
        MinecraftDataProvider::Camera cam{};
        if (!MinecraftDataProvider::GetCamera(cam))
            SetReplayNotice(Lang::T(L"カメラの点を足せませんでした（まだカメラの場所が分かりません）", L"Camera point not added: the camera is not known yet"));
        else
        {
            const MyClientReplayCamera::Keyframe k{st.positionMs, MyClientReplayCamera::Pose{cam.x, cam.y, cam.z, cam.pitch, cam.yaw},
                                                   MyClientReplayCamera::Ease::InOut};
            if (!MyClientReplayCamera::AddOrReplace(replayPath, k))
                SetReplayNotice(Lang::T(L"カメラの点は 64 個までです", L"Camera point not added: at most 64 points"));
            else
            {
                replayPathPlaced.push_back(k.t);
                SaveReplayPath();
                SetReplayNotice(Lang::T(L"カメラの点を足しました：", L"Camera point added: ") + std::to_wstring(replayPath.size()) + L" - " + ReplayClock(k.t));
            }
        }
    }
    if (undo && !prevUndo)
    {
        bool removed = false;
        while (!removed && !replayPathPlaced.empty())
        {
            const uint64_t t = replayPathPlaced.back();
            replayPathPlaced.pop_back();
            for (auto it = replayPath.begin(); it != replayPath.end(); ++it)
                if ((it->t > t ? it->t - t : t - it->t) <= MyClientReplayCamera::ReplaceWithinMs) { replayPath.erase(it); removed = true; break; }
        }
        if (removed) { SaveReplayPath(); SetReplayNotice(Lang::T(L"最後のカメラの点を消しました。残り ", L"Last camera point removed. Left: ") + std::to_wstring(replayPath.size())); }
        else SetReplayNotice(Lang::T(L"消せるカメラの点がありません", L"No camera point to remove"));
        if (replayPath.size() < 2) replayPathAuto = false;
    }
    prevPoint = point;
    prevUndo = undo;

    // Moving yourself (the game's movement keys) hands the camera back to you; resuming the playback gives it to the path.
    if (ready && replayPathAuto)
        for (int vk : {int('W'), int('A'), int('S'), int('D'), int(VK_SPACE), int(VK_LSHIFT)})
            if (IsKeyDown(vk)) { replayPathAuto = false; break; }
    if (wasPaused && !st.paused && replayPath.size() >= 2) replayPathAuto = true;
    wasPaused = st.paused;
}

// Every HUD tick: the path and the replay clock for the DLL, which moves the free camera along it while active.
void PublishReplayCameraPath()
{
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    const bool playing = ReplayPlayer::Active() && (st.phase == ReplayPlayer::Phase::Playing || st.phase == ReplayPlayer::Phase::Finished);
    // Only in the replay's world: a game that left it without a word must not have its next server's player moved.
    const bool active = playing && MinecraftDataProvider::IsInWorld() && replayPathAuto && st.freeCamera && !st.rewinding &&
                        replayPath.size() >= 2;
    // During an export the camera is put at the frame's exact time (positionMs is whole milliseconds: 16/17 ms steps).
    double exportTime = -1.0;
    bool ExportFrameTime(double& t);
    const double timeMs = ExportFrameTime(exportTime) ? exportTime : static_cast<double>(st.positionMs);
    MinecraftDataProvider::PublishReplayCamera(replayPath, active, timeMs, st.speed,
                                               st.paused || st.phase == ReplayPlayer::Phase::Finished, st.positionAtMicros);
}

// The points as see-through heads (a 0.5 block cube at the eye position) with a line where each one looks.
void DrawReplayMarkers(HDC hdc, int width, int height)
{
    if (ReplayEditorShown()) return;   // the editor covers the picture (the preview shows the game only)
    if (replayPath.empty() || menuOpen || hideAllUi || width < 50 || height < 50 || !ReplayPlayer::Active()) return;
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    if (!st.freeCamera) return;
    MinecraftDataProvider::Camera cam{};
    if (!MinecraftDataProvider::GetCamera(cam)) return;
    const CamProjector proj(cam, width, height);
    HPEN pen = CreatePen(PS_SOLID, 2, RGB(235, 235, 245));
    HPEN look = CreatePen(PS_SOLID, 2, RGB(230, 64, 72));
    const double rad = 3.14159265358979323846 / 180.0;
    for (const auto& k : replayPath)
    {
        const double h = 0.25;
        const CamV c[8] = {{k.pose.x - h, k.pose.y - h, k.pose.z - h}, {k.pose.x + h, k.pose.y - h, k.pose.z - h},
                           {k.pose.x + h, k.pose.y - h, k.pose.z + h}, {k.pose.x - h, k.pose.y - h, k.pose.z + h},
                           {k.pose.x - h, k.pose.y + h, k.pose.z - h}, {k.pose.x + h, k.pose.y + h, k.pose.z - h},
                           {k.pose.x + h, k.pose.y + h, k.pose.z + h}, {k.pose.x - h, k.pose.y + h, k.pose.z + h}};
        static const int edges[12][2] = {{0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7}};
        for (const auto& e : edges) proj.Line(hdc, c[e[0]], c[e[1]], pen);
        const double yaw = k.pose.yaw * rad, pitch = k.pose.pitch * rad;
        const CamV from{k.pose.x, k.pose.y, k.pose.z};
        const CamV to{k.pose.x - std::sin(yaw) * std::cos(pitch), k.pose.y - std::sin(pitch), k.pose.z + std::cos(yaw) * std::cos(pitch)};
        proj.Line(hdc, from, to, look);
    }
    DeleteObject(pen);
    DeleteObject(look);
}

// ---- Replay editor and video export (2026-12-01 layout like YMM4: docs/superpowers/specs/2026-12-01-replay-editor-timeline-design.md) ----
// "Edit" on the replay bar opens it: the preview top left (the game picture shrunk into the box by the DLL with in-game
// drawing; otherwise the box is left clear and the game shows through), the chosen item's settings top right, the
// layered timeline below. Layer 1 is the recording as clips (Split cuts at the red line, Delete removes a clip: the
// video joins what is left), layer 2 the camera points. Export runs the kept clips one frame at a time; the DLL writes
// the .mp4.
bool replayEditorOpen = false;
int editorPressX = 0;                    // where a point was pressed (a click without moving keeps its time)
bool ExportRunning();
bool ReplayEditorShown() { return replayEditorOpen && !menuOpen && !hideAllUi; }
enum class EditorPick { None, Clip, Point, Effect };
EditorPick editorPick = EditorPick::None;
int editorSelected = -1;                 // index in replayPath (EditorPick::Point)
int editorClip = -1;                     // index in editTimeline.clips (EditorPick::Clip)
int editorEffect = -1;                   // index in editTimeline.effects (EditorPick::Effect)
bool editorDragging = false;
uint64_t editorDragFrom = 0;             // the dragged point's time when the drag began
bool editorHaveFreePose = false;         // where the free camera was when the editor opened
MyClientReplayCamera::Pose editorFreePose{};
bool editorExportPanel = false;          // the settings side shows Export video
std::wstring editorNotice;
double editorZoom = 0.0;                 // 0: the whole recording, 1: 10 seconds
uint64_t editorViewFrom = 0;             // the timeline's left edge (recording ms)
bool editorZoomDragging = false;

MyClientReplayEdit::Timeline editTimeline;   // the recording's clips (layer 1)
std::wstring editTimelineFor;                // the recording they belong to

int exportResolution = 1;                // MyClientReplayExport::Resolution (1080p)
int exportFps = 60;
int exportQuality = 1;                   // MyClientReplayExport::Quality (medium)

struct ExportRun {
    enum class Phase { Off, Seeking, Capturing, Stepping, Finishing, Done, Failed } phase = Phase::Off;
    uint32_t id = 0;
    bool sawRewind = false;           // the seek to the part's start reconnected (the world loads again)
    ULONGLONG settledSince = 0;       // when the playback was first seen at the start, settled
    MyClientReplayEdit::JoinedPlan plan;
    size_t part = 0;                  // the clip being written
    uint32_t inPart = 0;              // the frame's number inside it
    uint32_t frame = 0, total = 0;    // numbered on through all the clips
    ULONGLONG startedAt = 0, waitingSince = 0;
    std::wstring path, message;
    const MyClientReplayExport::Plan& Part() const { return plan.parts[part]; }
} exportRun;

// The clips of the playing recording: from <recording>.edit.json, else the whole recording.
void EnsureEditTimeline()
{
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    if (replayPathFile.empty()) { editTimeline = {}; editTimelineFor.clear(); return; }
    if (editTimelineFor == replayPathFile && editTimeline.lengthMs == st.lengthMs) return;
    editTimelineFor = replayPathFile;
    editorClip = editorEffect = -1;
    if (!MyClientReplayEdit::Load(std::filesystem::path(replayPathFile), st.lengthMs, editTimeline))
        editTimeline = MyClientReplayEdit::Timeline::Whole(st.lengthMs);
}
void SaveEditTimeline()
{
    if (editTimelineFor.empty()) return;
    if (!MyClientReplayEdit::Save(std::filesystem::path(editTimelineFor), editTimeline)) editorNotice = L"The cuts were not saved";
}

struct EditorLayout {
    RECT preview, transport, panel, timeline;
    RECT toStart, back5, play, fwd5, toEnd, exportButton, close;
    RECT split, remove, addPoint, addEffect, zoom;
    RECT ruler, layer1, layer2, layer3, lanes;   // lanes: where items are drawn (left of it: the layer names)
};
EditorLayout EditorRects(int w, int h)
{
    EditorLayout l{};
    // the preview: 62% of the width, the game's shape, at most 55% of the height
    int pw = w * 62 / 100;
    int ph = h > 0 ? pw * h / std::max(1, w) : 0;
    const int maxH = std::max(120, h * 55 / 100);
    if (ph > maxH) { ph = maxH; pw = ph * w / std::max(1, h); }
    l.preview = {12, 12, 12 + pw, 12 + ph};
    l.transport = {12, l.preview.bottom + 8, l.preview.right, l.preview.bottom + 40};
    l.panel = {l.preview.right + 12, 12, w - 12, l.transport.bottom};
    l.timeline = {12, l.transport.bottom + 10, w - 12, h - 12};
    int x = l.transport.left;
    const auto next = [&](int width) { RECT r{x, l.transport.top, x + width, l.transport.bottom}; x += width + 5; return r; };
    l.toStart = next(40); l.back5 = next(40); l.play = next(52); l.fwd5 = next(40); l.toEnd = next(40);
    l.close = {l.transport.right - 70, l.transport.top, l.transport.right, l.transport.bottom};
    l.exportButton = {l.close.left - 8 - 130, l.transport.top, l.close.left - 8, l.transport.bottom};
    x = l.timeline.left + 10;
    const auto tool = [&](int width) { RECT r{x, l.timeline.top + 8, x + width, l.timeline.top + 36}; x += width + 6; return r; };
    l.split = tool(60); l.remove = tool(64); l.addPoint = tool(130); l.addEffect = tool(90);
    l.zoom = {l.timeline.right - 170, l.timeline.top + 14, l.timeline.right - 16, l.timeline.top + 30};
    const int names = l.timeline.left + 90;
    l.ruler = {names, l.timeline.top + 44, l.timeline.right - 10, l.timeline.top + 62};
    l.layer1 = {l.timeline.left + 6, l.ruler.bottom + 4, l.timeline.right - 10, l.ruler.bottom + 48};
    l.layer2 = {l.timeline.left + 6, l.layer1.bottom + 4, l.timeline.right - 10, l.layer1.bottom + 48};
    l.layer3 = {l.timeline.left + 6, l.layer2.bottom + 4, l.timeline.right - 10, l.layer2.bottom + 48};
    l.lanes = {names, l.layer1.top, l.timeline.right - 10, l.layer3.bottom};
    return l;
}

MyClientReplayEdit::View EditorView(const EditorLayout& l, uint64_t length)
{
    MyClientReplayEdit::View v = MyClientReplayEdit::View::Zoomed(editorZoom, 0, l.lanes.left, length, l.lanes.left, l.lanes.right - l.lanes.left);
    v.fromMs = std::min(editorViewFrom, length > v.spanMs ? length - v.spanMs : 0);
    return v;
}
// Zoom to z keeping the red line where it is (or the middle when it is off screen).
void EditorSetZoom(double z, const EditorLayout& l, uint64_t length, uint64_t position)
{
    const MyClientReplayEdit::View before = EditorView(l, length);
    int anchorX = before.X(position);
    if (anchorX < l.lanes.left || anchorX > l.lanes.right) anchorX = (l.lanes.left + l.lanes.right) / 2;
    const uint64_t anchor = before.T(anchorX, length);
    editorZoom = std::clamp(z, 0.0, 1.0);
    editorViewFrom = MyClientReplayEdit::View::Zoomed(editorZoom, anchor, anchorX, length, l.lanes.left, l.lanes.right - l.lanes.left).fromMs;
}

RECT ExportCancelRect(const EditorLayout& l) { return RECT{l.panel.left + 16, l.panel.top + 150, l.panel.left + 136, l.panel.top + 182}; }

bool In(const RECT& r, int x, int y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }

const wchar_t* EaseLabel(MyClientReplayCamera::Ease e)
{
    switch (e)
    {
    case MyClientReplayCamera::Ease::Linear: return L"Constant";
    case MyClientReplayCamera::Ease::In: return L"Speed up";
    case MyClientReplayCamera::Ease::Out: return L"Slow down";
    case MyClientReplayCamera::Ease::InOut: return L"Smooth";
    case MyClientReplayCamera::Ease::Hold: return L"Hold";
    case MyClientReplayCamera::Ease::Cut: return L"Cut";
    }
    return L"Smooth";
}

void OpenReplayEditor()
{
    if (!ReplayPlayer::Active()) return;
    replayEditorOpen = true;
    editorExportPanel = false;
    editorPick = EditorPick::None;
    editorSelected = editorClip = editorEffect = -1;
    editorNotice.clear();
    EnsureEditTimeline();
    MinecraftDataProvider::Camera cam{};
    editorHaveFreePose = ReplayPlayer::Get().freeCamera && MinecraftDataProvider::GetCamera(cam);
    if (editorHaveFreePose) editorFreePose = MyClientReplayCamera::Pose{cam.x, cam.y, cam.z, cam.pitch, cam.yaw};
}

void CloseReplayEditor()
{
    if (exportRun.phase != ExportRun::Phase::Off && exportRun.phase != ExportRun::Phase::Done && exportRun.phase != ExportRun::Phase::Failed)
        return;   // an export runs: Cancel first
    replayEditorOpen = false;
    editorDragging = editorZoomDragging = false;
    exportRun.phase = ExportRun::Phase::Off;
}

// After a change to the points: keep them in time order, save, keep the selection on the same point.
void EditorPointsChanged(uint64_t selectedTime)
{
    std::sort(replayPath.begin(), replayPath.end(), [](const auto& a, const auto& b) { return a.t < b.t; });
    editorSelected = -1;
    for (size_t i = 0; i < replayPath.size(); ++i)
        if (replayPath[i].t == selectedTime) editorSelected = static_cast<int>(i);
    editorPick = editorSelected >= 0 ? EditorPick::Point : EditorPick::None;
    SaveReplayPath();
    if (replayPath.size() < 2) replayPathAuto = false;
}

// Moves the selected point to time t; refused when another point is within 50 ms (they would merge).
bool EditorMovePoint(int index, uint64_t t)
{
    if (index < 0 || index >= static_cast<int>(replayPath.size())) return false;
    for (size_t i = 0; i < replayPath.size(); ++i)
        if (static_cast<int>(i) != index && (replayPath[i].t > t ? replayPath[i].t - t : t - replayPath[i].t) <= MyClientReplayCamera::ReplaceWithinMs)
            return false;
    replayPath[index].t = t;
    EditorPointsChanged(t);
    return true;
}

// "+ Camera point": the free camera's place and view at the red line (the same as the point key).
void EditorAddPoint()
{
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    MinecraftDataProvider::Camera cam{};
    if (!st.freeCamera) { editorNotice = L"Turn on Free look first (the camera points move the free camera)"; return; }
    if (!MinecraftDataProvider::GetCamera(cam)) { editorNotice = L"The camera is not known yet"; return; }
    const MyClientReplayCamera::Keyframe k{st.positionMs, MyClientReplayCamera::Pose{cam.x, cam.y, cam.z, cam.pitch, cam.yaw},
                                           MyClientReplayCamera::Ease::InOut};
    if (!MyClientReplayCamera::AddOrReplace(replayPath, k)) { editorNotice = L"At most 64 camera points"; return; }
    replayPathPlaced.push_back(k.t);
    EditorPointsChanged(k.t);
    editorExportPanel = false;
}

// "+ Effect": a new Effect item at the red line (5 s), chosen.
void EditorAddEffect()
{
    const int i = editTimeline.AddEffect(ReplayPlayer::Get().positionMs);
    if (i < 0) { editorNotice = L"Too close to the end for an effect"; return; }
    editorPick = EditorPick::Effect;
    editorEffect = i;
    editorExportPanel = false;
    SaveEditTimeline();
}

// Delete (the button or the key): the chosen clip, effect or camera point.
void EditorDeleteSelected()
{
    if (editorPick == EditorPick::Effect)
    {
        if (!editTimeline.RemoveEffect(editorEffect)) return;
        editorEffect = -1;
        editorPick = EditorPick::None;
        SaveEditTimeline();
        return;
    }
    if (editorPick == EditorPick::Clip)
    {
        if (!editTimeline.Remove(editorClip)) return;
        editorClip = -1;
        editorPick = EditorPick::None;
        SaveEditTimeline();
        if (editTimeline.clips.empty()) editorNotice = L"Nothing is left to export";
        return;
    }
    if (editorPick != EditorPick::Point || editorSelected < 0 || editorSelected >= static_cast<int>(replayPath.size())) return;
    replayPath.erase(replayPath.begin() + editorSelected);
    editorSelected = -1;
    editorPick = EditorPick::None;
    SaveReplayPath();
    if (replayPath.size() < 2) replayPathAuto = false;
}

void EditorSplit()
{
    const uint64_t t = ReplayPlayer::Get().positionMs;
    const int at = editTimeline.ClipAt(t);
    if (!editTimeline.Split(t)) { editorNotice = at < 0 ? L"Move the red line onto a clip to split it" : L"Too close to the clip's edge"; return; }
    editorClip = at + 1;   // the part after the cut
    editorPick = EditorPick::Clip;
    editorExportPanel = false;
    SaveEditTimeline();
}

// The camera files of the playing recording, one after another ("Open" cycles through them).
void EditorOpenNextCamera()
{
    if (replayPathFile.empty()) return;
    const std::filesystem::path recording(replayPathFile);
    const auto names = MyClientReplayCamera::CameraNames(recording);
    if (names.empty()) { editorNotice = L"No saved cameras for this recording yet"; return; }
    size_t at = 0;
    for (size_t i = 0; i < names.size(); ++i)
        if (names[i] == replayCameraFile.Name()) at = (i + 1) % names.size();
    std::string error;
    std::vector<MyClientReplayCamera::Keyframe> loaded;
    if (!replayCameraFile.Load(recording, names[at], loaded, error))
        editorNotice = L"Camera \"" + Utf8ToWide(names[at]) + L"\" not opened: " + Utf8ToWide(error);
    else
    {
        replayPath = std::move(loaded);
        replayPathPlaced.clear();
        editorSelected = -1;
        editorPick = EditorPick::None;
        replayPathAuto = replayPath.size() >= 2;
        editorNotice = L"Opened camera \"" + Utf8ToWide(names[at]) + L"\" (" + std::to_wstring(replayPath.size()) + L" points)";
    }
}

// "Save copy": the points as a new camera file with the next free number; editing goes on in the copy.
void EditorSaveCopy()
{
    if (replayPathFile.empty()) return;
    const std::filesystem::path recording(replayPathFile);
    const std::string name = MyClientReplayCamera::NextCameraName(recording);
    std::vector<MyClientReplayCamera::Keyframe> none;
    std::string error;
    MyClientReplayCamera::CameraFile copy;
    if (!copy.Load(recording, name, none, error) || !copy.Save(replayPath, error))
    {
        editorNotice = L"Not saved: " + Utf8ToWide(error);
        return;
    }
    replayCameraFile = copy;
    editorNotice = L"Saved as camera \"" + Utf8ToWide(name) + L"\"";
}

std::filesystem::path DefaultVideoFolder()
{
    PWSTR videos = nullptr;
    std::filesystem::path folder;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Videos, 0, nullptr, &videos)) && videos) folder = std::filesystem::path(videos) / L"OriginX";
    if (videos) CoTaskMemFree(videos);
    if (folder.empty())
    {
        wchar_t profile[MAX_PATH]{};
        const DWORD n = GetEnvironmentVariableW(L"USERPROFILE", profile, MAX_PATH);
        folder = std::filesystem::path(n && n < MAX_PATH ? profile : L".") / L"Videos" / L"OriginX";
    }
    return folder;
}

int ClientWidth() { RECT r{}; return overlayWindow && GetClientRect(overlayWindow, &r) ? r.right : 0; }
int ClientHeight() { RECT r{}; return overlayWindow && GetClientRect(overlayWindow, &r) ? r.bottom : 0; }

bool ExportRunning()
{
    return exportRun.phase != ExportRun::Phase::Off && exportRun.phase != ExportRun::Phase::Done && exportRun.phase != ExportRun::Phase::Failed;
}

// Stops the export: the DLL is told to cancel (again every tick while it still says Running, see TickExport), and the
// half-written file goes (the DLL deletes it; if the DLL is gone, the HUD tries).
void ExportFail(const std::wstring& why)
{
    exportRun.phase = ExportRun::Phase::Failed;
    exportRun.message = why;
    MinecraftDataProvider::ReplayVideo([](MyClientReplayVideo::Shared& s) { s.finish = MyClientReplayVideo::Cancel; });
    std::error_code ec;
    if (!exportRun.path.empty()) std::filesystem::remove(std::filesystem::path(exportRun.path), ec);   // fails while the DLL holds it: fine
}

// Goes to the start of clip `part` (the frame numbers go on).
void ExportSeekPart(size_t part)
{
    exportRun.part = part;
    exportRun.inPart = 0;
    exportRun.sawRewind = false;
    exportRun.settledSince = 0;
    exportRun.phase = ExportRun::Phase::Seeking;
    exportRun.waitingSince = GetTickCount64();
    ReplayPlayer::SeekTo(exportRun.Part().startMs);
}

void StartExport()
{
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    EnsureEditTimeline();
    const MyClientReplayEdit::JoinedPlan plan = MyClientReplayEdit::JoinedPlan::From(editTimeline, exportFps);
    if (!plan.Total()) { editorNotice = L"Nothing to export: every clip was deleted"; return; }
    int width = 0, height = 0;
    MyClientReplayExport::OutputSize(static_cast<MyClientReplayExport::Resolution>(exportResolution), ClientWidth(), ClientHeight(), width, height);
    if (width < 16 || height < 16) { editorNotice = L"The game window size is not known"; return; }
    std::filesystem::path recording(replayPathFile);
    recording.replace_extension();
    const std::filesystem::path path = MyClientReplayExport::UniqueVideoPath(DefaultVideoFolder(),
        WideToUtf8(recording.filename().wstring()) + "_" + replayCameraFile.Name());
    exportRun = ExportRun{};
    exportRun.id = static_cast<uint32_t>(GetTickCount64() & 0x7FFFFFFF) | 1u;
    exportRun.plan = plan;
    exportRun.total = plan.Total();
    exportRun.path = path.wstring();
    exportRun.startedAt = GetTickCount64();
    const uint32_t bitrate = MyClientReplayExport::Bitrate(static_cast<MyClientReplayExport::Quality>(exportQuality), width, height, exportFps);
    MinecraftDataProvider::ReplayVideo([&](MyClientReplayVideo::Shared& s) {
        s.exportId = exportRun.id;
        s.exportWidth = static_cast<uint32_t>(width); s.exportHeight = static_cast<uint32_t>(height);
        s.exportFps = static_cast<uint32_t>(exportFps); s.exportBitrate = bitrate;
        s.requestFrame = MyClientReplayVideo::NoFrame;
        s.waitFrames = 3;
        s.finish = MyClientReplayVideo::KeepGoing;
        MyClientReplayVideo::SetPath(s, exportRun.path);
    });
    ReplayPlayer::SetPaused(true);
    if (!st.freeCamera && replayPath.size() >= 2) ReplayPlayer::SetFreeCamera(true);   // the path moves the free camera
    replayPathAuto = replayPath.size() >= 2;
    ExportSeekPart(0);
}

// Once per HUD tick while an export runs: seek to a clip's start, then frame by frame: ask the DLL, wait for it, step;
// at a clip's end, seek to the next clip.
void TickExport()
{
    using Phase = ExportRun::Phase;
    if (exportRun.phase == Phase::Failed && exportRun.id)
    {
        // until the DLL has let go of the file (a cancel can be missed when the lock is busy)
        MinecraftDataProvider::ReplayVideo([](MyClientReplayVideo::Shared& s) {
            if (s.dllExportId == s.exportId && s.state == MyClientReplayVideo::Running) s.finish = MyClientReplayVideo::Cancel;
            s.hudAt = GetTickCount64();
        });
        return;
    }
    if (exportRun.phase == Phase::Off || exportRun.phase == Phase::Done || exportRun.phase == Phase::Failed) return;
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    if (!ReplayPlayer::Active()) { ExportFail(L"the playback stopped"); return; }
    MyClientReplayVideo::Shared s{};
    if (!MinecraftDataProvider::ReplayVideo([&](MyClientReplayVideo::Shared& live) { live.hudAt = GetTickCount64(); s = live; })) return;
    const ULONGLONG now = GetTickCount64();
    if (s.dllExportId == exportRun.id && s.state == MyClientReplayVideo::Failed) { ExportFail(Utf8ToWide(s.error)); return; }
    if (now - exportRun.waitingSince > 15000) { ExportFail(L"the game did not answer for 15 s"); return; }
    if (!st.paused) ReplayPlayer::SetPaused(true);
    const bool settled = !st.rewinding && (st.phase == ReplayPlayer::Phase::Playing || st.phase == ReplayPlayer::Phase::Finished) &&
                         (st.freeCamera || replayPath.size() < 2);
    const MyClientReplayExport::Plan& part = exportRun.Part();
    switch (exportRun.phase)
    {
    case Phase::Seeking:
    {
        if (st.rewinding) { exportRun.sawRewind = true; exportRun.settledSince = 0; exportRun.waitingSince = now; return; }
        const bool atStart = settled && (st.positionMs > part.startMs ? st.positionMs - part.startMs : part.startMs - st.positionMs) <= 1;
        if (!atStart) { exportRun.settledSince = 0; return; }
        if (!exportRun.settledSince) exportRun.settledSince = now;
        // After a reconnect the world loads again: give it time before the first frame (review 2026-11-12).
        if (now - exportRun.settledSince < (exportRun.sawRewind ? 3000u : 200u)) { exportRun.waitingSince = now; return; }
        if (s.dllExportId != exportRun.id || s.state != MyClientReplayVideo::Running) return;   // the DLL has not opened the file yet
    }
        exportRun.phase = Phase::Capturing;
        exportRun.waitingSince = now;
        MinecraftDataProvider::ReplayVideo([&](MyClientReplayVideo::Shared& live) { live.requestFrame = exportRun.frame; });
        return;
    case Phase::Capturing:
    {
        if (s.doneFrame != exportRun.frame) return;
        if (exportRun.frame + 1 >= exportRun.total)
        {
            exportRun.phase = Phase::Finishing;
            exportRun.waitingSince = now;
            MinecraftDataProvider::ReplayVideo([](MyClientReplayVideo::Shared& live) { live.finish = MyClientReplayVideo::Close; });
            return;
        }
        ++exportRun.frame;
        size_t nextPart = 0;
        uint32_t nextIn = 0;
        exportRun.plan.Locate(exportRun.frame, nextPart, nextIn);
        if (nextPart != exportRun.part) { ExportSeekPart(nextPart); return; }
        exportRun.inPart = nextIn;
        exportRun.phase = Phase::Stepping;
        exportRun.waitingSince = now;
        ReplayPlayer::Step(part.StepMs());
        return;
    }
    case Phase::Stepping:
        if (static_cast<double>(st.positionMs) > part.TimeOf(exportRun.inPart) + part.StepMs() + 1.0 || st.rewinding)
        {
            ExportFail(L"the playback jumped during the export");
            return;
        }
        if (static_cast<double>(st.positionMs) + 1.0 < std::floor(part.TimeOf(exportRun.inPart))) return;
        exportRun.phase = Phase::Capturing;
        exportRun.waitingSince = now;
        MinecraftDataProvider::ReplayVideo([&](MyClientReplayVideo::Shared& live) { live.requestFrame = exportRun.frame; });
        return;
    case Phase::Finishing:
        if (s.dllExportId == exportRun.id && s.state == MyClientReplayVideo::Done)
        {
            exportRun.phase = Phase::Done;
            exportRun.message = L"Saved: " + exportRun.path;
        }
        return;
    default:
        return;
    }
}

// The time the frame being exported shows (false when no export is capturing).
bool ExportFrameTime(double& t)
{
    if (exportRun.phase != ExportRun::Phase::Capturing && exportRun.phase != ExportRun::Phase::Stepping && exportRun.phase != ExportRun::Phase::Seeking)
        return false;
    t = exportRun.Part().TimeOf(exportRun.phase == ExportRun::Phase::Seeking ? 0 : exportRun.inPart);
    return true;
}

void CancelExport()
{
    if (exportRun.phase == ExportRun::Phase::Off || exportRun.phase == ExportRun::Phase::Done || exportRun.phase == ExportRun::Phase::Failed) return;
    ExportFail(L"cancelled");
}

// Every HUD tick: the preview box for the DLL (only with in-game drawing; the box is then clear in this picture).
void PublishEditorPreview()
{
    const int w = ClientWidth(), h = ClientHeight();
    const bool on = replayEditorOpen && inGameDrawing && w > 0 && h > 0 && !hideAllUi && !menuOpen;
    const EditorLayout l = EditorRects(w, h);
    // The Look of the clip at the red line (during an export: at the frame being written); none outside the editor.
    const MyClientReplayEdit::Clip* look = nullptr;
    const MyClientReplayEdit::Effect* fx = nullptr;
    if (ReplayPlayer::Active() && (replayEditorOpen || ExportRunning()))
    {
        double t = 0;
        const uint64_t at = ExportFrameTime(t) ? static_cast<uint64_t>(t) : ReplayPlayer::Get().positionMs;
        const int c = editTimeline.ClipAt(at);
        if (c >= 0) look = &editTimeline.clips[c];
        const int e = editTimeline.EffectAt(at);
        if (e >= 0) fx = &editTimeline.effects[e];
    }
    MinecraftDataProvider::ReplayVideo([&](MyClientReplayVideo::Shared& s) {
        s.hudAt = GetTickCount64();
        s.previewW = on ? static_cast<float>(l.preview.right - l.preview.left) / w : 0.f;
        s.previewH = on ? static_cast<float>(l.preview.bottom - l.preview.top) / h : 0.f;
        s.previewX = on ? static_cast<float>(l.preview.left) / w : 0.f;
        s.previewY = on ? static_cast<float>(l.preview.top) / h : 0.f;
        s.lookFov = look ? static_cast<float>(look->fov) : 0.f;
        s.lookHideGui = look && look->hideHud ? 1u : 0u;
        s.fxColor = fx ? static_cast<uint32_t>(fx->color) : 0u;
        s.fxBrightness = fx ? fx->brightness / 100.f : 0.f;
        s.fxSaturation = fx ? fx->saturation / 100.f : 1.f;
        s.fxVignette = fx ? fx->vignette / 100.f : 0.f;
    });
    ReplayPlayer::SetTimeOverride(look ? look->timeOfDay : -1);
}

// The point and zoom drags: polled (the button may be let go anywhere).
void PollEditorDrag()
{
    const bool down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    POINT cursor{};
    const bool haveCursor = GetCursorPos(&cursor) && ScreenToClient(overlayWindow, &cursor);
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    const EditorLayout l = EditorRects(ClientWidth(), ClientHeight());
    if (editorZoomDragging)
    {
        if (haveCursor)
            EditorSetZoom(static_cast<double>(cursor.x - l.zoom.left) / std::max(1L, l.zoom.right - l.zoom.left), l, st.lengthMs, st.positionMs);
        if (!down) editorZoomDragging = false;
        return;
    }
    if (!editorDragging || down) return;
    editorDragging = false;
    if (!haveCursor || std::abs(cursor.x - editorPressX) < 3) return;   // a click: select only, the time stays
    const uint64_t t = EditorView(l, st.lengthMs).T(cursor.x, st.lengthMs);
    if (editorSelected >= 0 && t != editorDragFrom && !EditorMovePoint(editorSelected, t))
        editorNotice = L"Too close to another point";
}

// While editing and playing: a deleted part is skipped (the video will not have it either); after the last clip, pause.
// Each clip plays at its own speed; closing the editor gives back the speed from before.
float editorSpeedBefore = 0.f;   // 0: the editor has not changed the speed
void EditorSkipGaps()
{
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    if (!replayEditorOpen)
    {
        if (editorSpeedBefore > 0.f) { if (ReplayPlayer::Active()) ReplayPlayer::SetSpeed(editorSpeedBefore); editorSpeedBefore = 0.f; }
        return;
    }
    if (ExportRunning() || st.rewinding || !st.lengthMs || editTimeline.clips.empty()) return;
    const int c = editTimeline.ClipAt(st.positionMs);
    if (c >= 0)
    {
        const float want = editTimeline.clips[c].speedPct / 100.f;
        if (std::fabs(st.speed - want) > 0.01f)
        {
            if (editorSpeedBefore <= 0.f) editorSpeedBefore = st.speed;
            ReplayPlayer::SetSpeed(want);
        }
    }
    if (st.paused) return;
    const uint64_t next = editTimeline.NextPlayable(st.positionMs);
    if (next == st.positionMs) return;
    if (next >= st.lengthMs) ReplayPlayer::SetPaused(true);
    else ReplayPlayer::SeekTo(next);
}

void TickReplayEditor()
{
    if (!ReplayPlayer::Active())
    {
        if (ExportRunning()) ExportFail(L"the playback stopped");
        replayEditorOpen = false;
        editorDragging = editorZoomDragging = false;
    }
    if (replayEditorOpen) EnsureEditTimeline();
    PollEditorDrag();
    EditorSkipGaps();
    TickExport();
    PublishEditorPreview();
}

// The settings side's rows (shared by the drawing and the clicks).
int EditorRow(const EditorLayout& l, int i) { return l.panel.top + 44 + i * 34; }
RECT EditorMinus(const EditorLayout& l, int i) { return RECT{l.panel.right - 92, EditorRow(l, i), l.panel.right - 56, EditorRow(l, i) + 28}; }
RECT EditorPlus(const EditorLayout& l, int i) { return RECT{l.panel.right - 50, EditorRow(l, i), l.panel.right - 14, EditorRow(l, i) + 28}; }
RECT EditorPanelButton(const EditorLayout& l, int row, int column, int width = 130)
{
    const int x = l.panel.left + 16 + column * (width + 8);
    return RECT{x, EditorRow(l, row), x + width, EditorRow(l, row) + 30};
}

// A clip's choice buttons (Speed, FOV, Time, Game HUD) sit right of their label.
RECT EditorChoice(const EditorLayout& l, int row, int i, int width = 62) { RECT r = EditorPanelButton(l, row, i, width); OffsetRect(&r, 110, 0); return r; }
RECT EditorSpeedButton(const EditorLayout& l, int i) { return EditorChoice(l, 4, i); }
const wchar_t* const kTimeNames[] = {L"Recorded", L"Morning", L"Noon", L"Sunset", L"Night"};
std::wstring FovName(int fov) { return fov ? std::to_wstring(fov) : std::wstring(L"Game"); }

// A click in the editor (overlay coordinates). Always taken while it is open.
void HandleEditorClickAt(int mx, int my)
{
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    const EditorLayout l = EditorRects(ClientWidth(), ClientHeight());
    const bool shift = IsKeyDown(VK_SHIFT);
    editorNotice.clear();
    const bool running = ExportRunning();
    const bool finished = exportRun.phase == ExportRun::Phase::Done || exportRun.phase == ExportRun::Phase::Failed;
    if (In(l.close, mx, my)) { if (running) CancelExport(); else CloseReplayEditor(); return; }
    if (running)
    {
        if (In(ExportCancelRect(l), mx, my)) CancelExport();
        return;
    }
    // transport
    if (In(l.play, mx, my)) { ReplayPlayer::SetPaused(!st.paused); if (st.paused && replayPath.size() >= 2) replayPathAuto = true; return; }
    if (In(l.back5, mx, my)) { JumpReplay(shift ? -15000 : -5000); return; }
    if (In(l.fwd5, mx, my)) { JumpReplay(shift ? 15000 : 5000); return; }
    if (In(l.toStart, mx, my)) { ReplayPlayer::SeekTo(editTimeline.clips.empty() ? 0 : editTimeline.clips.front().from); return; }
    if (In(l.toEnd, mx, my))
    {
        const uint64_t end = editTimeline.clips.empty() ? st.lengthMs : editTimeline.clips.back().to;
        ReplayPlayer::SeekTo(end > 100 ? end - 100 : 0);
        return;
    }
    if (In(l.exportButton, mx, my))
    {
        if (finished) { exportRun.phase = ExportRun::Phase::Off; editorExportPanel = true; return; }   // back to the settings
        editorExportPanel = !editorExportPanel;
        return;
    }
    // timeline tools
    if (In(l.split, mx, my)) { EditorSplit(); return; }
    if (In(l.remove, mx, my)) { EditorDeleteSelected(); return; }
    if (In(l.addPoint, mx, my)) { EditorAddPoint(); return; }
    if (In(l.addEffect, mx, my)) { EditorAddEffect(); return; }
    RECT zoomBand = l.zoom; InflateRect(&zoomBand, 6, 8);
    if (In(zoomBand, mx, my) && st.lengthMs)
    {
        editorZoomDragging = true;
        EditorSetZoom(static_cast<double>(mx - l.zoom.left) / std::max(1L, l.zoom.right - l.zoom.left), l, st.lengthMs, st.positionMs);
        return;
    }
    const MyClientReplayEdit::View view = EditorView(l, st.lengthMs);
    if (st.lengthMs && mx >= l.lanes.left && mx < l.lanes.right)
    {
        // layer 2: a camera point (select / drag)
        if (In(l.layer2, mx, my))
            for (size_t i = 0; i < replayPath.size(); ++i)
                if (std::abs(view.X(replayPath[i].t) - mx) <= 8)
                {
                    editorPick = EditorPick::Point;
                    editorSelected = static_cast<int>(i);
                    editorDragging = true;
                    editorDragFrom = replayPath[i].t;
                    editorPressX = mx;
                    editorExportPanel = false;
                    return;
                }
        // layer 1: a clip (select it; the red line goes there too)
        if (In(l.layer1, mx, my))
        {
            const uint64_t t = view.T(mx, st.lengthMs);
            const int c = editTimeline.ClipAt(t);
            if (c >= 0) { editorPick = EditorPick::Clip; editorClip = c; editorExportPanel = false; }
            ReplayPlayer::SeekTo(t);
            return;
        }
        // layer 3: an effect (select it; the red line goes there too)
        if (In(l.layer3, mx, my))
        {
            const uint64_t t = view.T(mx, st.lengthMs);
            const int e = editTimeline.EffectAt(t);
            if (e >= 0) { editorPick = EditorPick::Effect; editorEffect = e; editorExportPanel = false; }
            ReplayPlayer::SeekTo(t);
            return;
        }
        // the ruler or an empty spot: move the red line
        if (In(l.ruler, mx, my) || In(l.layer2, mx, my)) { ReplayPlayer::SeekTo(view.T(mx, st.lengthMs)); return; }
    }

    // the settings side
    if (!In(l.panel, mx, my) || finished) return;
    if (editorExportPanel)
    {
        for (int i = 0; i < 4; ++i) if (In(EditorPanelButton(l, 1, i, 70), mx, my)) exportResolution = i;
        for (int i = 0; i < 2; ++i) if (In(EditorPanelButton(l, 2, i, 70), mx, my)) exportFps = i ? 60 : 30;
        for (int i = 0; i < 3; ++i) if (In(EditorPanelButton(l, 3, i, 70), mx, my)) exportQuality = i;
        if (In(EditorPanelButton(l, 5, 0), mx, my)) StartExport();
        if (In(EditorPanelButton(l, 5, 1), mx, my)) ShellExecuteW(nullptr, L"open", DefaultVideoFolder().wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    if (editorPick == EditorPick::Effect && editorEffect >= 0 && editorEffect < static_cast<int>(editTimeline.effects.size()))
    {
        auto& e = editTimeline.effects[editorEffect];
        const uint64_t step = shift ? 10000 : 1000;
        if (In(EditorMinus(l, 0), mx, my)) e.from = e.from > step ? e.from - step : 0;
        else if (In(EditorPlus(l, 0), mx, my)) e.from = std::min(e.from + step, e.to > MyClientReplayEdit::MinClipMs ? e.to - MyClientReplayEdit::MinClipMs : 0);
        else if (In(EditorMinus(l, 1), mx, my)) e.to = std::max(e.to > step ? e.to - step : 0, e.from + MyClientReplayEdit::MinClipMs);
        else if (In(EditorPlus(l, 1), mx, my)) e.to = std::min(st.lengthMs, e.to + step);
        for (int i = 0; i < 3; ++i) if (In(EditorChoice(l, 2, i, 92), mx, my)) e.color = i;
        for (int i = 0; i < 5; ++i) if (In(EditorChoice(l, 3, i, 62), mx, my)) e.brightness = MyClientReplayEdit::kBrightness[i];
        for (int i = 0; i < 5; ++i) if (In(EditorChoice(l, 4, i, 62), mx, my)) e.saturation = MyClientReplayEdit::kSaturation[i];
        for (int i = 0; i < 3; ++i) if (In(EditorChoice(l, 5, i, 72), mx, my)) e.vignette = MyClientReplayEdit::kVignette[i];
        if (In(EditorPanelButton(l, 6, 0), mx, my)) { EditorDeleteSelected(); return; }
        SaveEditTimeline();
        return;
    }
    if (editorPick == EditorPick::Clip)
    {
        for (int i = 0; i < 5; ++i)
            if (editorClip >= 0 && editorClip < static_cast<int>(editTimeline.clips.size()) && In(EditorSpeedButton(l, i), mx, my))
            { editTimeline.clips[editorClip].speedPct = MyClientReplayEdit::kSpeeds[i]; SaveEditTimeline(); return; }
        if (editorClip >= 0 && editorClip < static_cast<int>(editTimeline.clips.size()))
        {
            auto& clip = editTimeline.clips[editorClip];
            for (int i = 0; i < 6; ++i) if (In(EditorChoice(l, 5, i, 52), mx, my)) { clip.fov = MyClientReplayEdit::kFovs[i]; SaveEditTimeline(); return; }
            for (int i = 0; i < 5; ++i) if (In(EditorChoice(l, 6, i, 72), mx, my)) { clip.timeOfDay = MyClientReplayEdit::kTimes[i]; SaveEditTimeline(); return; }
            for (int i = 0; i < 2; ++i) if (In(EditorChoice(l, 7, i, 72), mx, my)) { clip.hideHud = i == 1; SaveEditTimeline(); return; }
        }
        if (In(EditorPanelButton(l, 8, 0), mx, my)) { EditorSplit(); return; }
        if (In(EditorPanelButton(l, 8, 1), mx, my)) { EditorDeleteSelected(); return; }
        return;
    }
    if (editorPick != EditorPick::Point || editorSelected < 0 || editorSelected >= static_cast<int>(replayPath.size()))
    {
        // the camera item (nothing chosen): its files
        if (In(EditorPanelButton(l, 3, 0), mx, my)) EditorSaveCopy();
        else if (In(EditorPanelButton(l, 3, 1), mx, my)) EditorOpenNextCamera();
        return;
    }
    auto& k = replayPath[editorSelected];
    const float block = shift ? 1.f : 0.1f, degree = shift ? 10.f : 1.f;
    const int64_t ms = shift ? 1000 : 100;
    if (In(EditorMinus(l, 0), mx, my)) { EditorMovePoint(editorSelected, k.t > static_cast<uint64_t>(ms) ? k.t - ms : 0) || (editorNotice = L"Too close to another point", true); return; }
    if (In(EditorPlus(l, 0), mx, my)) { EditorMovePoint(editorSelected, std::min(st.lengthMs, k.t + ms)) || (editorNotice = L"Too close to another point", true); return; }
    float* values[5] = {&k.pose.x, &k.pose.y, &k.pose.z, &k.pose.yaw, &k.pose.pitch};
    for (int i = 0; i < 5; ++i)
    {
        const float step = i < 3 ? block : degree;
        if (In(EditorMinus(l, i + 1), mx, my)) { *values[i] -= step; break; }
        if (In(EditorPlus(l, i + 1), mx, my)) { *values[i] += step; break; }
    }
    k.pose.pitch = std::clamp(k.pose.pitch, -90.f, 90.f);
    for (int i = 0; i < 6; ++i)
        if (In(EditorPanelButton(l, 7 + i / 3, i % 3, 96), mx, my)) k.ease = static_cast<MyClientReplayCamera::Ease>(i);
    if (editorHaveFreePose && In(EditorPanelButton(l, 9, 0, 200), mx, my)) k.pose = editorFreePose;
    if (In(EditorPanelButton(l, 10, 0, 200), mx, my)) { EditorDeleteSelected(); return; }
    SaveReplayPath();
}

void DrawReplayEditor(HDC hdc, int w, int h)
{
    if (!replayEditorOpen || w < 400 || h < 300) return;
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    const EditorLayout l = EditorRects(w, h);
    const GlassColors c = GlassTheme();
    const COLORREF bg = c.panel, card = c.fill, button = c.chip, accent = GlassAccent(), text = c.text, dim = c.muted;
    // background everywhere but the preview box (left clear: the DLL draws the shrunk picture there)
    const auto fill = [&](int x0, int y0, int x1, int y1) { if (x1 > x0 && y1 > y0) DrawRoundBox(hdc, x0, y0, x1 - x0, y1 - y0, 0, bg); };
    fill(0, 0, w, l.preview.top);
    fill(0, l.preview.top, l.preview.left, l.preview.bottom);
    fill(l.preview.right, l.preview.top, w, l.preview.bottom);
    fill(0, l.preview.bottom, w, h);
    const auto button_ = [&](const RECT& r, const std::wstring& label, bool on) {
        DrawRoundBox(hdc, r.left, r.top, r.right - r.left, r.bottom - r.top, 6, on ? accent : button);
        DrawTextCentered(hdc, r.left, r.top, r.right - r.left, r.bottom - r.top, label, text, 12);
    };
    const bool running = ExportRunning();
    const bool finished = exportRun.phase == ExportRun::Phase::Done || exportRun.phase == ExportRun::Phase::Failed;

    // preview frame
    HBRUSH frame = CreateSolidBrush(c.line);
    RECT outline = l.preview; InflateRect(&outline, 1, 1);
    FrameRect(hdc, &outline, frame);
    DeleteObject(frame);
    if (!inGameDrawing) DrawTextSimple(hdc, l.preview.left + 8, l.preview.top + 8, L"Preview: the game shows through (in-game drawing is off)", dim, 12);

    // transport
    button_(l.toStart, L"|◀", false); button_(l.back5, L"◀◀", false);
    button_(l.play, st.paused ? L"▶" : L"II", true);
    button_(l.fwd5, L"▶▶", false); button_(l.toEnd, L"▶|", false);
    DrawTextSimple(hdc, l.toEnd.right + 14, l.transport.top + 8, ReplayClock(st.positionMs) + L" / " + ReplayClock(st.lengthMs) +
                   L"     video " + ReplayClock(editTimeline.VideoMs()), text, 13);
    button_(l.exportButton, L"Export video", editorExportPanel || running || finished);
    button_(l.close, running ? L"Cancel" : L"Close", false);

    // the settings side
    DrawRoundBox(hdc, l.panel.left, l.panel.top, l.panel.right - l.panel.left, l.panel.bottom - l.panel.top, 10, card);
    const int x = l.panel.left + 16;
    const auto title = [&](const std::wstring& s) { DrawTextSimple(hdc, x, l.panel.top + 14, s, text, 15); };
    const auto label = [&](int i, const std::wstring& name, const std::wstring& value) {
        DrawTextSimple(hdc, x, EditorRow(l, i) + 6, name, dim, 13);
        DrawTextSimple(hdc, x + 110, EditorRow(l, i) + 6, value, text, 13);
    };
    const auto stepper = [&](int i, const std::wstring& name, const std::wstring& value) {
        label(i, name, value);
        button_(EditorMinus(l, i), L"-", false);
        button_(EditorPlus(l, i), L"+", false);
    };
    wchar_t buf[160];
    if (running || finished)
    {
        title(L"Export video");
        const double elapsed = (GetTickCount64() - exportRun.startedAt) / 1000.0;
        const uint32_t done = exportRun.phase == ExportRun::Phase::Done ? exportRun.total : exportRun.frame;
        const double left = MyClientReplayExport::RemainingSeconds(done, exportRun.total, elapsed);
        const int bw = l.panel.right - l.panel.left - 32;
        DrawRoundBox(hdc, x, l.panel.top + 50, bw, 10, 4, button);
        if (exportRun.total) DrawRoundBox(hdc, x, l.panel.top + 50, std::max(8, static_cast<int>(bw * static_cast<double>(done) / exportRun.total)), 10, 4, accent);
        swprintf(buf, 160, L"Frame %u / %u    %.0f s so far    %ls", done, exportRun.total, elapsed,
                 left < 0 ? L"time left: ..." : (L"about " + std::to_wstring(static_cast<int>(left + 0.5)) + L" s left").c_str());
        DrawTextSimple(hdc, x, l.panel.top + 72, buf, text, 13);
        if (running)
        {
            swprintf(buf, 160, L"Clip %zu of %zu", exportRun.part + 1, exportRun.plan.parts.size());
            DrawTextSimple(hdc, x, l.panel.top + 100, (exportRun.phase == ExportRun::Phase::Seeking ? L"Going to the clip's start...   " : L"Writing the video...   ") + std::wstring(buf), dim, 12);
            button_(ExportCancelRect(l), L"Cancel", true);
        }
        else
        {
            DrawTextSimple(hdc, x, l.panel.top + 100, (exportRun.phase == ExportRun::Phase::Done ? L"" : L"Stopped: ") + exportRun.message,
                           exportRun.phase == ExportRun::Phase::Done ? RGB(150, 230, 150) : RGB(255, 150, 150), 12);
            DrawTextSimple(hdc, x, l.panel.top + 124, L"Export video: back to the settings.  Close: leave the editor.", dim, 12);
        }
    }
    else if (editorExportPanel)
    {
        title(L"Export video (picture only, .mp4)");
        label(0, L"Length", ReplayClock(editTimeline.VideoMs()) + L"  (" + std::to_wstring(editTimeline.clips.size()) + L" clips joined)");
        const wchar_t* res[4] = {L"720p", L"1080p", L"1440p", L"Window"};
        for (int i = 0; i < 4; ++i) button_(EditorPanelButton(l, 1, i, 70), res[i], exportResolution == i);
        button_(EditorPanelButton(l, 2, 0, 70), L"30 fps", exportFps == 30);
        button_(EditorPanelButton(l, 2, 1, 70), L"60 fps", exportFps == 60);
        const wchar_t* quality[3] = {L"Low", L"Medium", L"High"};
        for (int i = 0; i < 3; ++i) button_(EditorPanelButton(l, 3, i, 70), quality[i], exportQuality == i);
        DrawTextSimple(hdc, x, EditorRow(l, 4) + 6, L"To: " + DefaultVideoFolder().wstring(), dim, 12);
        button_(EditorPanelButton(l, 5, 0), L"Start", true);
        button_(EditorPanelButton(l, 5, 1), L"Open folder", false);
        DrawTextSimple(hdc, x, EditorRow(l, 6) + 6, L"Frame Generation pauses during the export. It takes longer than the video.", dim, 11);
    }
    else if (editorPick == EditorPick::Effect && editorEffect >= 0 && editorEffect < static_cast<int>(editTimeline.effects.size()))
    {
        const auto& e = editTimeline.effects[editorEffect];
        title(L"Effect  (layer 3)");
        stepper(0, L"Start", ReplayClock(e.from));
        stepper(1, L"End", ReplayClock(e.to));
        const wchar_t* colors[3] = {L"Normal", L"Black & white", L"Sepia"};
        DrawTextSimple(hdc, x, EditorRow(l, 2) + 6, L"Color", dim, 13);
        for (int i = 0; i < 3; ++i) button_(EditorChoice(l, 2, i, 92), colors[i], e.color == i);
        DrawTextSimple(hdc, x, EditorRow(l, 3) + 6, L"Brightness", dim, 13);
        for (int i = 0; i < 5; ++i)
        {
            const int v = MyClientReplayEdit::kBrightness[i];
            button_(EditorChoice(l, 3, i, 62), (v > 0 ? L"+" : L"") + std::to_wstring(v), e.brightness == v);
        }
        DrawTextSimple(hdc, x, EditorRow(l, 4) + 6, L"Saturation", dim, 13);
        for (int i = 0; i < 5; ++i)
            button_(EditorChoice(l, 4, i, 62), std::to_wstring(MyClientReplayEdit::kSaturation[i]) + L"%", e.saturation == MyClientReplayEdit::kSaturation[i]);
        const wchar_t* vignettes[3] = {L"Off", L"Low", L"High"};
        DrawTextSimple(hdc, x, EditorRow(l, 5) + 6, L"Vignette", dim, 13);
        for (int i = 0; i < 3; ++i) button_(EditorChoice(l, 5, i, 72), vignettes[i], e.vignette == MyClientReplayEdit::kVignette[i]);
        button_(EditorPanelButton(l, 6, 0), L"Delete effect", false);
        DrawTextSimple(hdc, x, EditorRow(l, 7) + 6, L"Shown on the preview and in the video while the red line is inside it.", dim, 12);
    }
    else if (editorPick == EditorPick::Clip && editorClip >= 0 && editorClip < static_cast<int>(editTimeline.clips.size()))
    {
        const auto& clip = editTimeline.clips[editorClip];
        title(L"Recording  (layer 1)");
        label(0, L"Clip", std::to_wstring(editorClip + 1) + L" of " + std::to_wstring(editTimeline.clips.size()));
        label(1, L"Start", ReplayClock(clip.from));
        label(2, L"End", ReplayClock(clip.to));
        label(3, L"Length", ReplayClock(clip.to - clip.from) + L"  (in the video " +
              ReplayClock(static_cast<uint64_t>((clip.to - clip.from) * 100.0 / clip.speedPct + 0.5)) + L")");
        DrawTextSimple(hdc, x, EditorRow(l, 4) + 6, L"Speed", dim, 13);
        for (int i = 0; i < 5; ++i)
            button_(EditorSpeedButton(l, i), std::to_wstring(MyClientReplayEdit::kSpeeds[i]) + L"%", clip.speedPct == MyClientReplayEdit::kSpeeds[i]);
        DrawTextSimple(hdc, x, EditorRow(l, 5) + 6, L"FOV", dim, 13);
        for (int i = 0; i < 6; ++i) button_(EditorChoice(l, 5, i, 52), FovName(MyClientReplayEdit::kFovs[i]), clip.fov == MyClientReplayEdit::kFovs[i]);
        DrawTextSimple(hdc, x, EditorRow(l, 6) + 6, L"Time of day", dim, 13);
        for (int i = 0; i < 5; ++i) button_(EditorChoice(l, 6, i, 72), kTimeNames[i], clip.timeOfDay == MyClientReplayEdit::kTimes[i]);
        DrawTextSimple(hdc, x, EditorRow(l, 7) + 6, L"Game HUD", dim, 13);
        button_(EditorChoice(l, 7, 0, 72), L"Show", !clip.hideHud);
        button_(EditorChoice(l, 7, 1, 72), L"Hide", clip.hideHud);
        button_(EditorPanelButton(l, 8, 0), L"Split here", false);
        button_(EditorPanelButton(l, 8, 1), L"Delete clip", false);
        DrawTextSimple(hdc, x, EditorRow(l, 9) + 6, L"Split cuts at the red line (both parts keep these settings). The video joins the clips that are left.", dim, 12);
    }
    else if (editorPick == EditorPick::Point && editorSelected >= 0 && editorSelected < static_cast<int>(replayPath.size()))
    {
        const auto& k = replayPath[editorSelected];
        title(L"Camera point " + std::to_wstring(editorSelected + 1) + L" of " + std::to_wstring(replayPath.size()) + L"  (layer 2)");
        const auto f = [&](float v) { swprintf(buf, 160, L"%.2f", v); return std::wstring(buf); };
        stepper(0, L"Time", ReplayClock(k.t));
        stepper(1, L"X", f(k.pose.x)); stepper(2, L"Y", f(k.pose.y)); stepper(3, L"Z", f(k.pose.z));
        stepper(4, L"Yaw", f(k.pose.yaw)); stepper(5, L"Pitch", f(k.pose.pitch));
        DrawTextSimple(hdc, x, EditorRow(l, 6) + 8, L"Motion to the next point   (Shift: bigger steps)", dim, 13);
        for (int i = 0; i < 6; ++i)
            button_(EditorPanelButton(l, 7 + i / 3, i % 3, 96), EaseLabel(static_cast<MyClientReplayCamera::Ease>(i)), static_cast<int>(k.ease) == i);
        if (editorHaveFreePose) button_(EditorPanelButton(l, 9, 0, 200), L"Use the free camera's view", false);
        button_(EditorPanelButton(l, 10, 0, 200), L"Delete point", false);
    }
    else
    {
        title(L"Camera  \"" + Utf8ToWide(replayCameraFile.Name()) + L"\"  (layer 2)");
        label(0, L"Points", std::to_wstring(replayPath.size()));
        DrawTextSimple(hdc, x, EditorRow(l, 1) + 6, L"Click a clip or a point on the timeline to change it.", dim, 12);
        DrawTextSimple(hdc, x, EditorRow(l, 2) + 6, L"+ Camera point adds the free camera's view at the red line.", dim, 12);
        button_(EditorPanelButton(l, 3, 0), L"Save copy", false);
        button_(EditorPanelButton(l, 3, 1), L"Next camera", false);
    }
    if (!editorNotice.empty()) DrawTextSimple(hdc, l.panel.left + 16, l.panel.bottom - 24, editorNotice, RGB(255, 210, 120), 12);

    // timeline
    DrawRoundBox(hdc, l.timeline.left, l.timeline.top, l.timeline.right - l.timeline.left, l.timeline.bottom - l.timeline.top, 10, card);
    button_(l.split, L"Split", false);
    button_(l.remove, L"Delete", false);
    button_(l.addPoint, L"+ Camera point", false);
    button_(l.addEffect, L"+ Effect", false);
    DrawTextSimple(hdc, l.zoom.left - 44, l.zoom.top, L"zoom", dim, 12);
    DrawRoundBox(hdc, l.zoom.left, (l.zoom.top + l.zoom.bottom) / 2 - 2, l.zoom.right - l.zoom.left, 4, 2, button);
    const int knob = l.zoom.left + static_cast<int>(editorZoom * (l.zoom.right - l.zoom.left));
    DrawRoundBox(hdc, knob - 7, (l.zoom.top + l.zoom.bottom) / 2 - 7, 14, 14, 7, accent);
    const auto layerName = [&](const RECT& r, const wchar_t* name) {
        DrawRoundBox(hdc, r.left, r.top, l.lanes.left - r.left - 4, r.bottom - r.top, 4, button);
        DrawTextCentered(hdc, r.left, r.top, l.lanes.left - r.left - 4, r.bottom - r.top, name, dim, 12);
        DrawRoundBox(hdc, l.lanes.left, r.bottom, l.lanes.right - l.lanes.left, 1, 0, c.line);
    };
    layerName(l.layer1, L"Layer 1");
    layerName(l.layer2, L"Layer 2");
    layerName(l.layer3, L"Layer 3");
    if (!st.lengthMs) return;
    const MyClientReplayEdit::View view = EditorView(l, st.lengthMs);
    const auto clampX = [&](int px) { return std::clamp<int>(px, l.lanes.left, l.lanes.right); };
    // the ruler: about one mark per 90 pixels, on round times
    {
        const uint64_t steps[] = {1000, 2000, 5000, 10000, 15000, 30000, 60000, 120000, 300000, 600000};
        uint64_t step = steps[9];
        for (uint64_t s : steps) if (static_cast<double>(s) / view.spanMs * view.width >= 90) { step = s; break; }
        for (uint64_t s = view.fromMs / step * step; s <= view.fromMs + view.spanMs; s += step)
        {
            const int tx = view.X(s);
            if (tx < l.lanes.left || tx > l.lanes.right) continue;
            DrawRoundBox(hdc, tx, l.ruler.top, 1, 8, 0, dim);
            DrawTextSimple(hdc, tx + 3, l.ruler.top, ReplayClock(s), dim, 10);
        }
    }
    // layer 1: the clips
    for (size_t i = 0; i < editTimeline.clips.size(); ++i)
    {
        const auto& clip = editTimeline.clips[i];
        const int a = clampX(view.X(clip.from)), b = clampX(view.X(clip.to));
        if (b - a < 2) continue;
        const bool chosen = editorPick == EditorPick::Clip && static_cast<int>(i) == editorClip;
        const RECT r{a + 1, l.layer1.top + 4, b - 1, l.layer1.bottom - 4};
        if (chosen) DrawRoundBox(hdc, r.left - 2, r.top - 2, r.right - r.left + 4, r.bottom - r.top + 4, 7, text);
        DrawRoundBox(hdc, r.left, r.top, r.right - r.left, r.bottom - r.top, 5, MixRgb(c.chip, accent, chosen ? 75 : 50));
        if (r.right - r.left > 80)
            DrawTextSimple(hdc, r.left + 8, r.top + 11, clip.speedPct == 100 ? std::wstring(L"Recording") : L"Recording  " + std::to_wstring(clip.speedPct) + L"%", text, 12);
    }
    // layer 2: the camera item from the first to the last point, the points on it
    if (!replayPath.empty())
    {
        const int a = clampX(view.X(replayPath.front().t)), b = clampX(view.X(replayPath.back().t));
        const COLORREF purple = RGB(120, 80, 170);
        if (b - a >= 2) DrawRoundBox(hdc, a, l.layer2.top + 4, b - a, l.layer2.bottom - l.layer2.top - 8, 5, purple);
        if (b - a > 90) DrawTextSimple(hdc, a + 14, l.layer2.top + 5, L"Camera", text, 11);
        const int my = (l.layer2.top + l.layer2.bottom) / 2 + 4;
        for (size_t i = 0; i < replayPath.size(); ++i)
        {
            int px = view.X(replayPath[i].t);
            if (editorDragging && static_cast<int>(i) == editorSelected)
            {
                POINT cursor{};
                if (GetCursorPos(&cursor) && ScreenToClient(overlayWindow, &cursor)) px = cursor.x;
            }
            if (px < l.lanes.left || px > l.lanes.right) continue;
            const bool chosen = editorPick == EditorPick::Point && static_cast<int>(i) == editorSelected;
            const COLORREF col = chosen ? RGB(255, 210, 120) : RGB(240, 240, 250);
            const float xs[4] = {float(px), float(px + 8), float(px), float(px - 8)};
            const float ys[4] = {float(my - 8), float(my), float(my + 8), float(my)};
            FillPolygonSmooth(hdc, xs, ys, 4, col);
        }
    }
    // layer 3: the effects
    for (size_t i = 0; i < editTimeline.effects.size(); ++i)
    {
        const auto& e = editTimeline.effects[i];
        const int a = clampX(view.X(e.from)), b = clampX(view.X(e.to));
        if (b - a < 2) continue;
        const bool chosen = editorPick == EditorPick::Effect && static_cast<int>(i) == editorEffect;
        const RECT r{a + 1, l.layer3.top + 4, b - 1, l.layer3.bottom - 4};
        if (chosen) DrawRoundBox(hdc, r.left - 2, r.top - 2, r.right - r.left + 4, r.bottom - r.top + 4, 7, text);
        DrawRoundBox(hdc, r.left, r.top, r.right - r.left, r.bottom - r.top, 5, RGB(150, 110, 40));
        const wchar_t* names[3] = {L"Effect", L"Black & white", L"Sepia"};
        if (r.right - r.left > 70) DrawTextSimple(hdc, r.left + 8, r.top + 11, names[std::clamp(e.color, 0, 2)], text, 12);
    }
    // the red line
    const int now = view.X(st.positionMs);
    if (now >= l.lanes.left && now <= l.lanes.right) DrawRoundBox(hdc, now - 1, l.ruler.top, 2, l.lanes.bottom - l.ruler.top, 0, RGB(255, 90, 90));
}

// The bar's keys, once per HUD tick while a recording plays and the game has the focus.
void PollReplayKeys(bool usable)
{
    // K, not Space (the free camera's fly-up key) and not Enter (opens the chat in the game).
    static bool prev[5] = {};
    const int keys[5] = {replayPauseKey, VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN};
    for (int i = 0; i < 5; ++i)
    {
        const bool down = usable && ReplayPlayer::Active() && keys[i] != 0 && IsKeyDown(keys[i]);
        if (down && !prev[i])
        {
            const bool shift = IsKeyDown(VK_SHIFT);
            switch (i)
            {
            case 0: ReplayPlayer::SetPaused(!ReplayPlayer::Get().paused); break;
            case 1: JumpReplay(shift ? -15000 : -5000); break;
            case 2: JumpReplay(shift ? 15000 : 5000); break;
            case 3: StepReplaySpeed(+1); break;
            case 4: StepReplaySpeed(-1); break;
            }
        }
        prev[i] = down;
    }
}

// While playing, top left of the game: position, speed, and where the controls are.
void DrawReplayPlaybackBar(HDC hdc)
{
    if (menuOpen) return;
    const bool active = ReplayPlayer::Active();
    const std::wstring warning = active ? ReplayPlayer::Get().warning : std::wstring{};
    if (!active || !warning.empty())
    {
        // Playback warnings remain visible through joining, playing, pause and Finished.
        // An inactive playback retains the existing 10-second error message policy.
        const std::wstring message = active ? L"Replay warning: " + warning : replayBarMessage;
        if (message.empty() || (!active && GetTickCount64() - replayBarMessageAt > 10000)) return;
        RECT r{OverlayClientOrigin().x + 4, OverlayClientOrigin().y + 1, 0, 0};
        if (OnHomeScreen()) { const RECT b = HomeReplaysButtonRect(); r.left = b.left; r.top = b.bottom + 8; }   // under the Replays button
        HFONT old = static_cast<HFONT>(SelectObject(hdc, UiFont(13)));
        RECT text{r.left + 10, r.top + 6, r.left + 550, r.top + 6};
        DrawTextW(hdc, message.c_str(), -1, &text, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        DrawRoundBox(hdc, r.left, r.top, 560, text.bottom - text.top + 12, 7, RGB(28,24,28));
        SetTextColor(hdc, RGB(255,150,150)); SetBkMode(hdc, TRANSPARENT);
        DrawTextW(hdc, message.c_str(), -1, &text, DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(hdc, old);
        return;
    }
    return;   // while playing: the bar at the bottom (DrawReplayTimeline)
    const ReplayPlayer::Status st = ReplayPlayer::Get();
    std::wstring text = L"REPLAY  ";
    if (st.phase == ReplayPlayer::Phase::Playing)
        text += ReplayClock(st.positionMs) + L" / " + ReplayClock(st.lengthMs) + L"  " + ReplaySpeedText(st.speed) + (st.paused ? L"  (paused)" : L"");
    else if (st.phase == ReplayPlayer::Phase::Finished)
        text += L"finished - leave the world to stop";
    else
        text += L"joining...";
    if (st.packsRequested) text += L"  (some packs missing)";
    const RECT r{OverlayClientOrigin().x + 4, OverlayClientOrigin().y + 1, 0, 0};
    DrawRoundBox(hdc, r.left, r.top, 430, 44, 7, RGB(28,24,28));
    DrawTextSimple(hdc, r.left + 10, r.top + 5, text, RGB(255,120,120), 13);
    DrawTextSimple(hdc, r.left + 10, r.top + 24, L"Menu > Replay Mod > Open Replays: pause, speed, stop", RGB(170,170,170), 11);
}

void FinishReplayRename(bool save)
{
    if (save && !replayRenaming.empty())
    {
        auto& m = replayMeta[replayRenaming];
        m.title = ReplayLibrary::CleanTitle(WideToUtf8(replayRenameText));
        SaveReplayMeta();
    }
    replayRenaming.clear();
}

// Click inside the Replays panel (menu coordinates). Always handled while the panel is open.
void HandleReplaysClick(int mx, int my)
{
    const auto in = [&](const RECT& r) { return mx >= r.left && mx < r.right && my >= r.top && my < r.bottom; };
    if (!replayRenaming.empty()) FinishReplayRename(true);   // a click elsewhere keeps the typed name
    BuildReplayRows();

    if (in(kReplaysClose)) { CloseReplays(); return; }
    if (HandleReplayControlsClick(mx, my)) return;
    if (in(kReplaysSort)) { replaySort = (ReplayLibrary::Sort)(((int)replaySort + 1) % ReplayLibrary::kSortCount); replayScroll = 0; return; }
    if (in(kReplaysAuto)) { ToggleFeature(DetailFeature::Replay); SaveConfig(); return; }
    if (in(kReplaysSearchButton)) { replaySearching = !replaySearching || !replaySearchText.empty() ? !replaySearching : false; if (!replaySearching) replaySearchText.clear(); replayScroll = 0; return; }
    if (in(kReplaysSearchBox) && (replaySearching || !replaySearchText.empty())) { replaySearching = true; return; }
    replaySearching = false;

    const std::vector<int> tops = ReplayLineTops();
    for (int i = 0; i < (int)replayRows.size(); i++)
    {
        const int top = tops[i];
        if (top < 0) continue;
        const ReplayLibrary::Row& row = replayRows[i];
        if (row.header)
        {
            if (my >= top && my < top + kReplaysHeaderH && mx >= 28 && mx < 912)
                replayCollapsed[(int)row.group] = !replayCollapsed[(int)row.group];
            if (my >= top && my < top + kReplaysHeaderH) return;
            continue;
        }
        if (my < top || my >= top + kReplaysRowH) continue;
        const ReplayLibrary::Entry e = replayEntries[row.entry];
        const ReplayFile f = ReplayFileOf(e);
        if (in(ReplayPlayButtonRect(top)))
            StartReplayPlayback(e, f);
        else if (in(ReplayIconRect(top, 0)))
        {
            replayMeta[e.file].favorite = !e.meta.favorite;
            SaveReplayMeta();
        }
        else if (in(ReplayIconRect(top, 1)))
        {
            if (replayDeleteFile == e.file && GetTickCount64() - replayDeleteFileAt <= 4000)
            {
                replayDeleteFile.clear();
                if (DeleteFileW(f.path.c_str()))
                {
                    replayMeta.erase(e.file);
                    SaveReplayMeta();
                    SetReplayNotice(Lang::T(L"消しました：", L"Deleted: ") + Utf8ToWide(ReplayLibrary::Title(e)));
                }
                else
                    SetReplayNotice(Lang::T(L"消せませんでした（まだ録画中かもしれません）", L"Could not delete the file (is it still being written?)"));
                RefreshReplayFiles(true);
            }
            else
            {
                replayDeleteFile = e.file;
                replayDeleteFileAt = GetTickCount64();
            }
        }
        else if (in(ReplayIconRect(top, 2)))
        {
            const std::wstring args = L"/select,\"" + f.path + L"\"";
            ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
        }
        else if (in(ReplayIconRect(top, 3)))
        {
            // A renamed recording is saved under its new name; otherwise under the original file name.
            const std::wstring saved = DownloadReplay(f, e.meta.title.empty() ? L"" : Utf8ToWide(e.meta.title));
            SetReplayNotice(saved.empty() ? std::wstring(Lang::T(L"ダウンロードにコピーできませんでした", L"Could not copy the file to Downloads")) : Lang::T(L"保存しました：", L"Saved to: ") + saved);
        }
        else if (in(ReplayIconRect(top, 4)))
        {
            replayRenaming = e.file;
            replayRenameText = Utf8ToWide(ReplayLibrary::Title(e));
        }
        return;
    }
}

// Home screen (the game's title screen, no world loaded): a small "Replays" button at the top left.
// Not on the Play / Settings / Marketplace screens opened from it, and not while the DLL has not said yet (or an
// older DLL cannot say) whether this is the title screen. No world ticks there, so the frame channel goes stale; the DLL's
// per-frame heartbeat says the game runs.
bool OnHomeScreen()
{
    if (!MinecraftDataProvider::IsGameRunning() || MinecraftDataProvider::IsInWorld()) return false;
    // -1 (not known yet, e.g. right after start) no longer counts as home: the button flashed there (test59).
    return MinecraftDataProvider::IsOnTitleScreen() == 1;
}

// The Replays button waits for the game's own buttons: going back from PLAY the home page is there before its picture, and ours
// stood alone on the bare background (author 2026-12-30). 0 = not yet, 1 = fully there.
ULONGLONG homeShownSince = 0;   // the main loop's: 0 while not on the home screen
float HomeReplaysShown()
{
    constexpr float wait = 450.0f, fade = 180.0f;
    return homeShownSince ? std::clamp((GetTickCount64() - homeShownSince - wait) / fade, 0.0f, 1.0f) : 0.0f;
}

// The game's picture's top left in overlay coordinates.
POINT OverlayClientOrigin()
{
    POINT client{0, 0};
    if (!minecraftWindow || !overlayWindow || !ClientToScreen(minecraftWindow, &client) ||
        !ScreenToClient(overlayWindow, &client)) client = {0, 0};
    return client;
}

// One of the game's GUI pixels in overlay pixels: the button has the size of the game's own beside it.
float HomeReplaysUnit()
{
    double stretch = 1.0;   // Windows enlarges the overlay on a scaled screen; the game's scale is in real pixels
    if (POINT unused{}; !OverlayClientFromPhysical(POINT{0, 0}, unused, &stretch) || stretch < 1.0 || stretch > 4.0) stretch = 1.0;
    if (const uint32_t scale = MinecraftDataProvider::GameGuiScale100()) return std::max(1.0f, scale / 100.0f / (float)stretch);
    RECT client{};
    if (minecraftWindow) GetClientRect(minecraftWindow, &client);
    return (float)std::clamp((int)client.bottom / 270, 2, 8);
}

// The button in overlay coordinates: the game's Social button mirrored (Home Screen, HomeLook.h): 5 from the edges, 24 high.
constexpr int kHomeReplaysWidth = 72, kHomeReplaysHeight = 24;
RECT HomeReplaysButtonRect()
{
    const POINT o = OverlayClientOrigin();
    const float unit = HomeReplaysUnit();
    const auto at = [unit](int n) { return (LONG)std::lround(n * unit); };
    return RECT{o.x + at(5), o.y + at(5), o.x + at(5 + kHomeReplaysWidth), o.y + at(5 + kHomeReplaysHeight)};
}

// Where a press counts. 2026-11-19 (test60, 125%): presses on the drawn button's top and middle mapped to y 52 and 58,
// its bottom edge to 66, below the 31-59 rectangle: the button is seen lower than it is drawn (see below).
extern bool inGameDrawing;
bool homeReplaysOver = false;   // the cursor is over the button
RECT HomeReplaysHitRect()
{
    // The drawn rectangle and a few pixels around it, in the same pixels as the cursor (OverlayCursorLogical).
    RECT r = HomeReplaysButtonRect();
    // 2026-11-20 author report: the button showed below where it reacted. With in-game drawing the whole overlay
    // picture (the game window, title bar and borders included) is stretched by the DLL onto the game's back buffer
    // (the client area only), so in a window the button is seen lower than the overlay rectangle it was drawn at.
    // Where it is seen: overlay point -> client area, by the same stretch. Since 2026-11-28 the overlay covers the client
    // area only (the main loop), so this maps a point to itself; kept for a frame where the two still differ.
    RECT window{}, client{};
    POINT origin{0, 0};
    if (inGameDrawing && overlayWindow && minecraftWindow && GetClientRect(overlayWindow, &window) && GetClientRect(minecraftWindow, &client) &&
        window.right > 0 && window.bottom > 0 && ClientToScreen(minecraftWindow, &origin) && ScreenToClient(overlayWindow, &origin)) {
        const double sx = double(client.right) / window.right, sy = double(client.bottom) / window.bottom;
        r = RECT{origin.x + LONG(std::lround(r.left * sx)), origin.y + LONG(std::lround(r.top * sy)),
                 origin.x + LONG(std::lround(r.right * sx)), origin.y + LONG(std::lround(r.bottom * sy))};
    }
    InflateRect(&r, 3, 3);
    return r;
}

void DrawHomeReplaysButton(HDC hdc)
{
    const float shown = HomeReplaysShown();
    if (!HudRelease::kReplay || menuOpen || !OnHomeScreen() || shown <= 0)
        return;
    const auto faded = [shown](int alpha) { return (uint8_t)std::lround(alpha * shown); };
    // Home Screen's button (HomeLook.h: its box, line, corner and words), in the game's own pixels.
    const RECT r = HomeReplaysButtonRect();
    const float unit = HomeReplaysUnit();
    const auto at = [unit](float n) { return (int)std::lround(n * unit); };
    const int w = r.right - r.left, h = r.bottom - r.top, line = std::max(1, at(0.75f));
    HudSmoothBox(hdc, r.left, r.top, w, h, at(2.25f), homeReplaysOver ? RGB(143,196,255) : RGB(60,78,120), faded(homeReplaysOver ? 255 : 204));
    HudSmoothBox(hdc, r.left + line, r.top + line, w - 2 * line, h - 2 * line, at(1.5f), homeReplaysOver ? RGB(28,42,80) : RGB(15,21,40), faded(homeReplaysOver ? 230 : 204));
    // A screen with a play sign, one game pixel thin like the picture of the Social button.
    static const char* const icon[] = {"############", "#..........#", "#....#.....#", "#....##....#", "#....###...#",
                                       "#....##....#", "#....#.....#", "#..........#", "############"};
    for (int y = 0; y < (int)std::size(icon); ++y)
        for (int x = 0; icon[y][x]; ++x)
            if (icon[y][x] == '#' && (x == 0 || icon[y][x - 1] != '#')) {
                int end = x;
                while (icon[y][end] == '#') ++end;
                const int left = r.left + at(8.f + x), top = r.top + at(7.f + y);
                HudSmoothBox(hdc, left, top, r.left + at(8.f + end) - left, r.top + at(8.f + y) - top, 0, RGB(255,255,255), faded(255));
            }
    if (shown > 0.5f) GameText(hdc, r.left + at(26), r.top + at(8), L"Replays", RGB(222,232,250), unit, false);
}

// The title screen version text now comes from the DLL's bindString hook ("OriginX 26.51", 2026-11-18). The
// OriginX_HomeBrand pack would wrap that text a second time ("OriginX Client OriginX 26.51"), so it is no
// longer wanted: false also removes a pack an older HUD wrote and drops it from the pack stack.
bool HomeBrandWanted()
{
    return false;
}


// ------------------------- Optimization page ------------------
// One scrolling list of rows: the presets, section headers, switches and sliders (each slider sits right
// under the switch it belongs to). The wheel scrolls it a row at a time; only whole rows are drawn.
enum class LiteRowKind { Header, Presets, Switch, Slider, Status };
enum LiteKey
{
    LiteClouds, LiteSun, LiteFog, LiteWeather, LiteShadows,
    LiteParticles, LiteCrit, LitePotion,
    LiteEntities, LiteEntityDistance, LiteMobs, LiteItems, LiteMisc, LitePlayers, LitePlayerDistance, LiteNameTags,
    LiteRender, LiteRenderDistance,
    LitePriority, LiteThrottle, LiteGpu,
    LiteNoSkyFull, LiteBehind, LiteBlockEntities, LiteBlockEntityDistance, LiteVertical, LiteVerticalRows,
    LiteFpsLimit, LiteFpsLimitValue,
    LiteWalls, LiteWallPlayers,
    LiteNone
};
struct LiteRow { LiteRowKind kind; int key; const wchar_t* label; };

const std::vector<LiteRow>& LiteRows()
{
    static const std::vector<LiteRow> rows = {
        {LiteRowKind::Header, LiteNone, L"Presets"},
        {LiteRowKind::Presets, LiteNone, L""},
        {LiteRowKind::Header, LiteNone, L"World"},
        {LiteRowKind::Switch, LiteClouds, L"No clouds"},
        {LiteRowKind::Switch, LiteSun, L"No sun & moon"},
        {LiteRowKind::Switch, LiteNoSkyFull, L"No sky (colors too)"},
        {LiteRowKind::Switch, LiteFog, L"No fog"},
        {LiteRowKind::Switch, LiteWeather, L"No rain & snow"},
        {LiteRowKind::Switch, LiteShadows, L"No shadows"},
        {LiteRowKind::Header, LiteNone, L"Particles"},
        {LiteRowKind::Switch, LiteParticles, L"No particles"},
        {LiteRowKind::Switch, LiteCrit, L"No Critical Hit Effect"},
        {LiteRowKind::Switch, LitePotion, L"No Potion Effect"},
        {LiteRowKind::Header, LiteNone, L"Entities"},
        {LiteRowKind::Switch, LiteEntities, L"No far entities"},
        {LiteRowKind::Slider, LiteEntityDistance, L"Entity distance"},
        {LiteRowKind::Switch, LiteMobs, L"Cull mobs"},
        {LiteRowKind::Switch, LiteItems, L"Cull dropped items"},
        {LiteRowKind::Switch, LiteMisc, L"Cull projectiles & misc"},
        {LiteRowKind::Switch, LitePlayers, L"Cull distant players"},
        {LiteRowKind::Slider, LitePlayerDistance, L"Player distance"},
        {LiteRowKind::Switch, LiteNameTags, L"No name tags"},
        {LiteRowKind::Switch, LiteBehind, L"Skip entities behind you"},
        {LiteRowKind::Switch, LiteWalls, L"Skip entities behind walls"},
        {LiteRowKind::Switch, LiteWallPlayers, L"Players too"},
        {LiteRowKind::Switch, LiteBlockEntities, L"No far block entities"},
        {LiteRowKind::Slider, LiteBlockEntityDistance, L"Block entity distance"},
        {LiteRowKind::Header, LiteNone, L"Render distance"},
        {LiteRowKind::Switch, LiteRender, L"Render Distance"},
        {LiteRowKind::Slider, LiteRenderDistance, L"Chunks"},
        {LiteRowKind::Switch, LiteVertical, L"Vertical render distance"},
        {LiteRowKind::Slider, LiteVerticalRows, L"Sub-chunks above & below"},
        {LiteRowKind::Header, LiteNone, L"System"},
        {LiteRowKind::Switch, LitePriority, L"High process priority"},
        {LiteRowKind::Switch, LiteThrottle, L"Disable CPU power throttling"},
        {LiteRowKind::Switch, LiteGpu, L"High GPU scheduling priority"},
        {LiteRowKind::Switch, LiteFpsLimit, L"FPS limit"},
        {LiteRowKind::Slider, LiteFpsLimitValue, L"Limit"},
        {LiteRowKind::Status, LiteNone, L""},
    };
    return rows;
}

bool* LiteSwitchPtr(int key)
{
    switch (key)
    {
    case LiteClouds: return &liteClouds;
    case LiteSun: return &liteSky;
    case LiteFog: return &liteFog;
    case LiteWeather: return &liteWeather;
    case LiteShadows: return &liteNoShadows;
    case LiteParticles: return &liteNoParticles;
    case LiteCrit: return &liteNoCrit;
    case LitePotion: return &liteNoPotion;
    case LiteEntities: return &liteEntityLimit;
    case LiteMobs: return &liteCullMobs;
    case LiteItems: return &liteCullItems;
    case LiteMisc: return &liteCullMisc;
    case LitePlayers: return &litePlayerLimit;
    case LiteNameTags: return &liteNoNameTags;
    case LiteRender: return &liteRenderEnabled;
    case LitePriority: return &liteHighPriority;
    case LiteThrottle: return &liteNoThrottle;
    case LiteGpu: return &liteGpuPriority;
    case LiteFpsLimit: return &liteFpsLimit;
    case LiteNoSkyFull: return &liteNoSkyFull;
    case LiteBehind: return &liteCullBehind;
    case LiteWalls: return &liteCullWalls;
    case LiteWallPlayers: return &liteCullWallPlayers;
    case LiteBlockEntities: return &liteBlockEntityLimit;
    case LiteVertical: return &liteVerticalLimit;
    default: return nullptr;
    }
}

// Switches that change the generated client pack (the rest work through the DLL or Windows at once).
bool LiteKeyUsesPack(int key)
{
    return key == LiteSun || key == LiteFog || key == LiteWeather || key == LiteShadows ||
           key == LiteParticles || key == LiteCrit || key == LitePotion;
}

// A row that only matters while another switch is on: drawn dimmed while that one is off.
bool LiteRowActive(int key)
{
    switch (key)
    {
    case LiteEntityDistance: case LiteMobs: case LiteItems: case LiteMisc: return liteEntityLimit;
    case LitePlayerDistance: return litePlayerLimit;
    case LiteRenderDistance: return liteRenderEnabled;
    case LiteBlockEntityDistance: return liteBlockEntityLimit;
    case LiteVerticalRows: return liteVerticalLimit;
    case LiteFpsLimitValue: return liteFpsLimit;
    case LiteWallPlayers: return liteCullWalls;
    default: return true;
    }
}

// A row's own settings: shown under it only while its arrow is open (2026-12-20: rows are no longer indented).
// -1 = a row of its own.
int LiteParentOf(int key)
{
    switch (key)
    {
    case LiteEntityDistance: case LiteMobs: case LiteItems: case LiteMisc: return LiteEntities;
    case LitePlayerDistance: return LitePlayers;
    case LiteBlockEntityDistance: return LiteBlockEntities;
    case LiteRenderDistance: return LiteRender;
    case LiteVerticalRows: return LiteVertical;
    case LiteFpsLimitValue: return LiteFpsLimit;
    case LiteWallPlayers: return LiteWalls;
    default: return -1;
    }
}
bool LiteHasChildren(int key)
{
    for (int k = 0; k < LiteNone; k++)
        if (LiteParentOf(k) == key) return true;
    return false;
}
// Whose arrow is open (bit = row id). Kept while the client runs, closed again at start (like Hive Utils).
uint64_t liteOpen = 0;
bool LiteOpen(int key) { return ((liteOpen >> key) & 1) != 0; }
static_assert(LiteNone <= 64, "liteOpen has one bit per Optimization row");

// Sliders: the value, its range and its unit.
struct LiteSliderInfo { int* value; int min, max, step; const wchar_t* unit; };
LiteSliderInfo LiteSlider(int key)
{
    switch (key)
    {
    case LiteEntityDistance: return {&liteEntityDistance, 8, 128, 8, L" blocks"};
    case LitePlayerDistance: return {&litePlayerDistance, 8, 128, 8, L" blocks"};
    case LiteBlockEntityDistance: return {&liteBlockEntityDistance, 8, 128, 8, L" blocks"};
    case LiteVerticalRows: return {&liteVerticalRows, 1, (int)MyClientFeatures::VerticalRowsMax, 1, L" x16 blocks"};
    case LiteFpsLimitValue: return {&liteFpsLimitCode, 1, 6, 1, L""};
    default:                 return {&liteRenderDistance, 4, 48, 2, L" chunks"};
    }
}

// The slider's value as shown (the FPS limit shows its rate, not its code).
std::wstring LiteSliderText(int key)
{
    const LiteSliderInfo i = LiteSlider(key);
    if (key == LiteFpsLimitValue) {
        static const wchar_t* names[] = {L"", L"60 FPS", L"120 FPS", L"144 FPS", L"165 FPS", L"240 FPS", L"Display"};
        return names[std::clamp(*i.value, 1, 6)];
    }
    return std::to_wstring(*i.value) + i.unit;
}


// Preset buttons: Off / Low / Balanced / Max, side by side in the presets row.
constexpr int kLitePresetCount = 4;
const wchar_t* const kLitePresetNames[kLitePresetCount] = {L"Off", L"Low", L"Balanced", L"Max"};

// Before the first change in a session: keep a copy of the game's options.txt next to it.
void BackupGameOptions()
{
    static bool done = false;
    if (done) return;
    if (!texState.found) RefreshTextures();
    if (!texState.found) return;
    std::error_code ec;
    const auto options = texState.root / L"minecraftpe" / L"options.txt";
    const auto backup = texState.root / L"minecraftpe" / L"options.txt.myclient-backup";
    if (std::filesystem::is_regular_file(options, ec))
        std::filesystem::copy_file(options, backup, std::filesystem::copy_options::overwrite_existing, ec);
    done = !ec;
}

// Asks the DLL to apply the current distance once (only while the module and the row are ON).
void RequestRenderDistance()
{
    if (!liteEnabled || !liteRenderEnabled) return;
    BackupGameOptions();
    renderRequestCounter = (renderRequestCounter + 1) & 0xFFu;
}

// Every Optimization setting at once, for the presets.
struct LiteValues
{
    bool clouds, sun, fog, weather, shadows, particles, crit, potion;
    bool entities; int entityDistance; bool mobs, items, misc, players; int playerDistance; bool nameTags;
    bool render; int renderDistance;
    bool priority, throttle, gpu;
    bool walls, wallPlayers;
};

LiteValues CurrentLiteValues()
{
    return {liteClouds, liteSky, liteFog, liteWeather, liteNoShadows, liteNoParticles, liteNoCrit, liteNoPotion,
            liteEntityLimit, liteEntityDistance, liteCullMobs, liteCullItems, liteCullMisc, litePlayerLimit, litePlayerDistance,
            liteNoNameTags, liteRenderEnabled, liteRenderDistance, liteHighPriority, liteNoThrottle, liteGpuPriority,
            liteCullWalls, liteCullWallPlayers};
}

// Off: nothing. Low: the cheap wins that barely change the look. Balanced: also shadows, potion swirls and
// mobs farther than 64 blocks. Max: everything that costs frames, actors behind walls too (name tags stay: they matter
// in a fight, so players behind walls stay as well).
LiteValues LitePresetValues(int preset)
{
    switch (preset)
    {
    case 1:  return {true, false, false, true, false, false, false, false,
                     true, 96, false, true, true, false, 64, false, false, liteRenderDistance, true, true, false, false, false};
    case 2:  return {true, false, false, true, true, false, false, true,
                     true, 64, true, true, true, false, 64, false, false, liteRenderDistance, true, true, true, false, false};
    case 3:  return {true, true, true, true, true, true, true, true,
                     true, 32, true, true, true, true, 64, false, true, 8, true, true, true, true, false};
    default: return {false, false, false, false, false, false, false, false,
                     false, liteEntityDistance, liteCullMobs, liteCullItems, liteCullMisc, false, litePlayerDistance,
                     false, false, liteRenderDistance, false, false, false, false, liteCullWallPlayers};
    }
}

bool SameLiteValues(const LiteValues& a, const LiteValues& b)
{
    // Distances only count while their switch is on (an Off preset keeps whatever the sliders say).
    return a.clouds == b.clouds && a.sun == b.sun && a.fog == b.fog && a.weather == b.weather && a.shadows == b.shadows &&
           a.particles == b.particles && a.crit == b.crit && a.potion == b.potion && a.entities == b.entities &&
           (!a.entities || (a.entityDistance == b.entityDistance && a.mobs == b.mobs && a.items == b.items && a.misc == b.misc)) &&
           a.players == b.players && (!a.players || a.playerDistance == b.playerDistance) && a.nameTags == b.nameTags &&
           a.render == b.render && (!a.render || a.renderDistance == b.renderDistance) &&
           a.priority == b.priority && a.throttle == b.throttle && a.gpu == b.gpu &&
           a.walls == b.walls && (!a.walls || a.wallPlayers == b.wallPlayers);
}

// The preset the settings match now, or -1 (Custom).
int CurrentLitePreset()
{
    const LiteValues now = CurrentLiteValues();
    for (int i = 0; i < kLitePresetCount; i++)
        if (SameLiteValues(now, LitePresetValues(i))) return i;
    return -1;
}

void ApplyLitePreset(int preset)
{
    const LiteValues v = LitePresetValues(preset);
    const bool renderChanged = v.render != liteRenderEnabled || v.renderDistance != liteRenderDistance;
    liteClouds = v.clouds; liteSky = v.sun; liteFog = v.fog; liteWeather = v.weather; liteNoShadows = v.shadows;
    liteNoParticles = v.particles; liteNoCrit = v.crit; liteNoPotion = v.potion;
    liteEntityLimit = v.entities; liteEntityDistance = v.entityDistance;
    liteCullMobs = v.mobs; liteCullItems = v.items; liteCullMisc = v.misc;
    litePlayerLimit = v.players; litePlayerDistance = v.playerDistance; liteNoNameTags = v.nameTags;
    liteRenderEnabled = v.render; liteRenderDistance = v.renderDistance;
    liteHighPriority = v.priority; liteNoThrottle = v.throttle; liteGpuPriority = v.gpu;
    liteCullWalls = v.walls; liteCullWallPlayers = v.wallPlayers;
    if (liteEnabled) ApplyLite();
    if (renderChanged) RequestRenderDistance();
    SaveConfig();
}


// ---- Optimization > System: Windows settings on the game's process ----
// Done by the HUD itself (no DLL needed) while the module and the row are ON. A row switched off (or the module,
// or the HUD closing) puts back Windows' default for that setting; only what this HUD changed is put back.
struct ProcessTweaks { DWORD pid = 0; bool priority = false, throttle = false, gpu = false; };
ProcessTweaks processTweaks;
std::wstring processTweakStatus;

struct PowerThrottlingState { ULONG Version, ControlMask, StateMask; };   // PROCESS_POWER_THROTTLING_STATE
constexpr int kProcessPowerThrottling = 4;                                // PROCESS_INFORMATION_CLASS
constexpr ULONG kThrottleExecutionSpeed = 1;                              // PROCESS_POWER_THROTTLING_EXECUTION_SPEED
constexpr int kGpuPriorityNormal = 2, kGpuPriorityHigh = 4;               // D3DKMT_SCHEDULINGPRIORITYCLASS

// `restoreAll`: put everything back (the HUD is closing).
void ApplyProcessTweaks(bool restoreAll = false)
{
    DWORD pid = 0;
    if (minecraftWindow) GetWindowThreadProcessId(minecraftWindow, &pid);
    if (pid != processTweaks.pid)
    {
        processTweaks = ProcessTweaks{};   // another (or no) game process: nothing of ours is set there yet
        processTweaks.pid = pid;
    }
    const bool wantPriority = !restoreAll && liteEnabled && liteHighPriority;
    const bool wantThrottle = !restoreAll && liteEnabled && liteNoThrottle;
    const bool wantGpu = !restoreAll && liteEnabled && liteGpuPriority;
    if (!pid)
    {
        processTweakStatus = (wantPriority || wantThrottle || wantGpu) ? L"Waiting for the game" : L"";
        return;
    }
    if (wantPriority == processTweaks.priority && wantThrottle == processTweaks.throttle && wantGpu == processTweaks.gpu)
        return;

    HANDLE process = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
    {
        processTweakStatus = Lang::T(L"Windows に断られました（エラー ", L"Windows refused access to Minecraft (error ") + std::to_wstring(GetLastError()) + Lang::T(L"）", L")");
        return;
    }
    std::wstring failed;
    if (wantPriority != processTweaks.priority)
    {
        if (SetPriorityClass(process, wantPriority ? HIGH_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS)) processTweaks.priority = wantPriority;
        else failed += L" priority";
    }
    if (wantThrottle != processTweaks.throttle)
    {
        typedef BOOL (WINAPI* SetInfoFn)(HANDLE, int, LPVOID, DWORD);
        const auto setInfo = (SetInfoFn)(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetProcessInformation");
        // ON: execution speed under our control and not throttled. OFF: Windows decides again.
        PowerThrottlingState state{1, wantThrottle ? kThrottleExecutionSpeed : 0u, 0u};
        if (setInfo && setInfo(process, kProcessPowerThrottling, &state, sizeof(state))) processTweaks.throttle = wantThrottle;
        else { failed += L" throttling"; processTweaks.throttle = wantThrottle; }   // not on this Windows: do not retry
    }
    if (wantGpu != processTweaks.gpu)
    {
        typedef LONG (APIENTRY* SetGpuFn)(HANDLE, int);
        HMODULE gdi = GetModuleHandleW(L"gdi32.dll");
        const auto setGpu = gdi ? (SetGpuFn)(void*)GetProcAddress(gdi, "D3DKMTSetProcessSchedulingPriorityClass") : nullptr;
        if (setGpu && setGpu(process, wantGpu ? kGpuPriorityHigh : kGpuPriorityNormal) >= 0) processTweaks.gpu = wantGpu;
        else { failed += L" GPU"; processTweaks.gpu = wantGpu; }
    }
    CloseHandle(process);
    if (!failed.empty()) processTweakStatus = Lang::T(L"Windows に断られました：", L"Windows refused:") + failed;
    else processTweakStatus = (processTweaks.priority || processTweaks.throttle || processTweaks.gpu) ? L"Applied" : L"";
}



// HUD editor: no menu panel (it used to cover the HUD at the top-left).
// Only a small toolbar at the bottom-centre of the game window with Reset / Done.
bool EditorToolbarRect(
    int& x,
    int& y,
    int& w,
    int& h)
{
    RECT r;

    if (!overlayWindow ||
        !GetClientRect(overlayWindow, &r))
    {
        return false;
    }

    w = 620;
    h = 64;
    x = std::max(0, (int)(r.right - w) / 2);
    y = std::max(0, (int)r.bottom - h - 28);

    return true;
}


void EditorButtonRects(
    int tx,
    int ty,
    int tw,
    RECT& reset,
    RECT& menu,
    RECT& done)
{
    done  = RECT{tx + tw - 16 - 96, ty + 15,
                 tx + tw - 16,      ty + 15 + 34};

    menu  = RECT{done.left - 12 - 88, ty + 15,
                 done.left - 12,      ty + 15 + 34};

    reset = RECT{menu.left - 12 - 88, ty + 15,
                 menu.left - 12,      ty + 15 + 34};
}


void DrawHudEditor(HDC hdc)
{
    int x, y, w, h;

    if (!EditorToolbarRect(x, y, w, h))
        return;

    const ThemeColors t = CurrentTheme();

    DrawRoundBox(hdc, x, y, w, h, 14, t.accent);
    DrawRoundBox(hdc, x + 2, y + 2, w - 4, h - 4, 12, t.bg);

    DrawTextSimple(
        hdc,
        x + 20,
        y + 9,
        L"HUD Editor",
        t.text,
        18
    );

    const bool notice =
        GetTickCount64() < editorNoticeUntil;

    DrawTextSimple(
        hdc,
        x + 20,
        y + 36,
        notice
            ? Lang::T(L"全部を最初の場所に戻しました", L"HUD positions were reset to the defaults")
            : Lang::T(L"ドラッグ：動かす   ホイール：大きさ   Esc：終わる", L"Drag: move   Wheel: size   Esc: done"),
        notice ? t.accentHi : t.muted,
        13
    );

    RECT reset, menu, done;
    EditorButtonRects(x, y, w, reset, menu, done);

    DrawRoundBox(
        hdc, menu.left, menu.top,
        menu.right - menu.left, menu.bottom - menu.top,
        8, t.button
    );

    DrawTextCentered(
        hdc, menu.left, menu.top,
        menu.right - menu.left, menu.bottom - menu.top,
        L"Menu", t.text, 15
    );

    DrawRoundBox(
        hdc, reset.left, reset.top,
        reset.right - reset.left, reset.bottom - reset.top,
        8, t.button
    );

    DrawTextCentered(
        hdc, reset.left, reset.top,
        reset.right - reset.left, reset.bottom - reset.top,
        L"Reset", t.text, 15
    );

    DrawRoundBox(
        hdc, done.left, done.top,
        done.right - done.left, done.bottom - done.top,
        8, t.accent
    );

    DrawTextCentered(
        hdc, done.left, done.top,
        done.right - done.left, done.bottom - done.top,
        L"Done", t.onAccent, 15
    );
}


// ---- Presets ----------------------------------------------------------------------------------
std::wstring PresetsPath() { return GetExecutableDirectory() + L"\\myclient_presets.txt"; }

void LoadPresets()
{
    presetsLoaded = true;
    presets.clear();
    std::ifstream in(std::filesystem::path(PresetsPath()), std::ios::binary);
    std::string line;
    while (std::getline(in, line) && presets.size() < Presets::MaxPresets)
    {
        Presets::Preset preset;
        if (Presets::Parse(line, preset)) presets.push_back(std::move(preset));
    }
}

void SavePresets()
{
    std::string text;
    for (const auto& preset : presets) text += Presets::Serialize(preset) + "\n";
    if (!ReplaceFileBytes(PresetsPath(), text)) NotifySaveFailed(PresetsPath());
}

ULONGLONG presetNowAt = 0;   // when PresetInUse last looked at the settings; 0 = look again

// The settings as the config file has them, now.
std::string ConfigNow()
{
    std::wostringstream text;
    WriteConfig(text);
    return WideToUtf8(text.str());
}

// What a preset remembers: every module's ON/OFF, Hive Utils' own switches one by one, and the HUD's places, colours and
// settings (Presets.h: never a key).
Presets::Preset CapturePreset(const std::string& name)
{
    Presets::Preset preset;
    preset.name = Presets::CleanName(name);
    for (int i = 0; i < kFeatureCount; i++)
    {
        const DetailFeature f = kFeatureList[i];
        if (f == DetailFeature::HiveUtils || !FeatureHasSwitch(f)) continue;
        preset.states.emplace_back("f" + std::to_string((int)f), FeatureEnabled(f));
    }
    preset.states.emplace_back("hive", hiveEnabled);
    preset.states.emplace_back("party", partyAutoAcceptEnabled);
    preset.states.emplace_back("autorq", autoRqEnabled);
    preset.states.emplace_back("hivestats", hiveStatsEnabled);
    preset.details = Presets::DetailsOf(ConfigNow());
    return preset;
}

// Switches every module the preset knows to its saved state through the normal toggle (so pack-based
// modules rewrite their pack, once at the end), then puts its places, colours and settings in. Modules and settings added after
// the preset was saved are left as they are, and so are the keys.
void ApplyPreset(const Presets::Preset& preset)
{
    applyingPreset = true;
    deferLiteApply = true;     // ToggleFeature only marks liteApplyPending
    liteApplyPending = false;
    for (const auto& [key, on] : preset.states)
    {
        if (key == "hive") { hiveEnabled = on; continue; }
        if (key == "party") { partyAutoAcceptEnabled = on; continue; }
        if (key == "autorq") { autoRqEnabled = on; continue; }
        if (key == "hivestats") { hiveStatsEnabled = on; continue; }
        int value = 0;
        if (!Presets::ModuleIndex(key, value)) continue;
        for (int i = 0; i < kFeatureCount; i++)
        {
            const DetailFeature f = kFeatureList[i];
            if ((int)f != value || f == DetailFeature::HiveUtils) continue;
            if (FeatureEnabled(f) != on) ToggleFeature(f);
            break;
        }
    }
    const bool render = liteRenderEnabled;
    const int renderDistance = liteRenderDistance;
    const std::string before = ConfigNow();
    if (const std::string lines = Presets::Overlay(preset, before); !lines.empty())
    {
        std::wistringstream in(Utf8ToWide(lines));
        ReadConfig(in);
        // The settings that are part of the client's resource pack.
        const auto packLines = [](const std::string& config)
        {
            std::string out;
            std::istringstream all(config);
            for (std::string line; std::getline(all, line);)
                for (const char* key : {"LITE ", "LITE2 ", "HITEFFECT ", "FLOATPANELS ", "HOMESCREEN "})
                    if (line.rfind(key, 0) == 0) out += line + "\n";
            return out;
        };
        if (packLines(ConfigNow()) != packLines(before)) liteApplyPending = true;
    }
    deferLiteApply = false;
    applyingPreset = false;
    if (liteApplyPending) ApplyLite();
    liteApplyPending = false;
    if (liteEnabled && (render != liteRenderEnabled || renderDistance != liteRenderDistance)) RequestRenderDistance();
    presetNowAt = 0;
    SaveConfig();
    PushToast(L"Preset: " + Utf8ToWide(preset.name), true);
}

void SavePresetFromBox()
{
    if (!presetsLoaded) LoadPresets();
    const std::string name = Presets::CleanName(WideToUtf8(presetNameText));
    if (name.empty()) { presetStatus = L"Type a name first."; return; }
    for (auto& preset : presets)
        if (preset.name == name)
        {
            preset = CapturePreset(name);
            SavePresets();
            presetStatus = Lang::T(L"上書きしました：", L"Updated: ") + Utf8ToWide(name);
            return;
        }
    if (presets.size() >= Presets::MaxPresets) { presetStatus = L"The list is full: delete or update a preset."; return; }
    presets.push_back(CapturePreset(name));
    SavePresets();
    presetNameText.clear();
    presetStatus = Lang::T(L"保存しました：", L"Saved: ") + Utf8ToWide(name);
}


// ------------------------- Auto RQ page ----------------------------------------------------------
std::wstring AsciiToWide(const char* text)
{
    std::wstring out;
    while (text && *text) out.push_back((wchar_t)(unsigned char)*text++);
    return out;
}

// ------------------------- Textures page ---------------------------------------------------------
std::wstring Utf8ToWide(const std::string& text)
{
    if (text.empty())
        return L"";

    const int length =
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), (int)text.size(), nullptr, 0);

    if (length <= 0)
        return std::wstring(text.begin(), text.end());

    std::wstring wide(length, L'\0');

    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), (int)text.size(), &wide[0], length);

    return wide;
}

std::string WideToUtf8(const std::wstring& text)
{
    if (text.empty())
        return std::string();

    const int length =
        WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), nullptr, 0, nullptr, nullptr);

    if (length <= 0)
        return std::string();

    std::string utf8(length, '\0');

    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), (int)text.size(), &utf8[0], length, nullptr, nullptr);

    return utf8;
}

// The generated Lite pack is not one the user picks: keep it out of the shown / edited stack.
void StripLitePack(TexturePacks::State& state)
{
    auto& ac = state.active;
    ac.erase(std::remove_if(ac.begin(), ac.end(), Leftovers::IsOurs), ac.end());
    auto& st = state.stack;
    st.erase(std::remove_if(st.begin(), st.end(), [](const TexturePacks::Entry& e) { return Leftovers::IsOurs(e.uuid); }), st.end());
}

// What the game says about its own data folder (noted by the DLL; GameDataFolder.h).
std::filesystem::path GameFolderNote()
{
    return MyClientGameFolder::NoteFile(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA"));
}

// The game started with OriginX reads a pack list of its own (GameList.h): from the moment it is there, that is the one shown
// and written. true = it was not used before.
bool UseGameList()
{
    const DWORD pid = MinecraftDataProvider::GamePid() ? MinecraftDataProvider::GamePid() : requestedMinecraftPid;
    if (!GameList::Use(texState, pid)) return false;
    StripLitePack(texState);
    texFileTime = TexturePacks::WriteTime(texState.globalFile);
    return true;
}

void RefreshTextures()
{
    texState =
        TexturePacks::Scan(
            TexturePacks::CandidateRootsFromEnvironment(),
            MyClientGameFolder::Read(GameFolderNote())
        );

    {
        // The generated Lite pack is not a pack the user picks: hide it from the list.
        auto& pk = texState.packs;
        pk.erase(std::remove_if(pk.begin(), pk.end(),
                     [](const TexturePacks::Pack& q) { return q.uuid == LitePack::kPackUuid || q.uuid == HomeBrandPack::Uuid || q.uuid == JavaChatPack::Uuid || q.uuid == MarksPack::Uuid || q.uuid == FloatPack::Uuid; }),
                 pk.end());
        StripLitePack(texState);
    }
    UseGameList();

    texScanned = true;
    texFileTime = TexturePacks::WriteTime(texState.globalFile);
    // Which data folders were looked at and which one holds the list MyClient writes, for when a switch does not
    // reach the game (textures_scan.txt next to the HUD).
    if (FILE* f = _wfopen((GetExecutableDirectory() + L"\\textures_scan.txt").c_str(), L"wb"))
    {
        std::vector<std::wstring> lines;
        std::error_code ec;
        for (const auto& root : TexturePacks::CandidateRootsFromEnvironment())
        {
            const bool dir = std::filesystem::is_directory(root, ec);
            const bool options = std::filesystem::is_regular_file(root / L"minecraftpe" / L"options.txt", ec);
            const bool list = std::filesystem::is_regular_file(root / L"minecraftpe" / L"global_resource_packs.json", ec);
            const bool packs = std::filesystem::is_directory(root / L"resource_packs", ec);
            lines.push_back((root == texState.root ? L"* " : L"  ") + root.wstring() + (dir ? L"" : L"  (missing)") +
                            (options ? L"  options.txt" : L"") + (list ? L"  global_resource_packs.json" : L"") +
                            (packs ? L"  resource_packs" : L""));
        }
        lines.push_back(L"list: " + texState.globalFile.wstring() + L" (" + std::to_wstring(texState.stack.size()) + L" entries)");
        lines.push_back(texState.byGame ? L"folder: the game named it" : L"folder: the newest options.txt");
        const auto generated = LitePack::GeneratedPackRoot(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA"));
        if (!generated.empty()) lines.push_back(L"Generated pack source: " + generated.wstring());
        for (const auto& root : TexturePacks::PackRoots(texState))
            lines.push_back(L"OriginX Lite goes to: " + (root / L"resource_packs" / L"OriginX_Lite").wstring());
        lines.push_back(std::to_wstring(texState.packs.size()) + L" packs found");
        for (const std::wstring& line : lines) { const std::string u = WideToUtf8(line) + "\r\n"; fwrite(u.data(), 1, u.size(), f); }
        fclose(f);
    }
    texEditing = false;          // a rescan shows the game's real list again
    texPendingStack.clear();
    texSubpackFor.clear();
    texStatus = Utf8ToWide(texState.note);
}

// The explicitly registered generated-pack source first, followed by the Minecraft data-folder copies.
std::vector<std::filesystem::path> LitePackFolders()
{
    std::vector<std::filesystem::path> folders;
    const auto generated = LitePack::GeneratedPackRoot(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA"));
    if (!generated.empty()) folders.push_back(generated / L"OriginX_Lite");
    for (const auto& root : TexturePacks::PackRoots(texState))
        folders.push_back(root / L"resource_packs" / L"OriginX_Lite");
    return folders;
}

bool LitePackRef(TexturePacks::Pack& ref)
{
    // The list entry must name the version the folder's manifest has now (it follows the content).
    // The active list may be per-user while the writable pack is in Shared. Never silently request 1.0.0
    // when the manifest next to the active list is missing: that version does not exist in the repository.
    for (const auto& folder : LitePackFolders()) {
        TexturePacks::Pack onDisk;
        if (TexturePacks::ParseManifest(TexturePacks::ReadFile(folder / L"manifest.json"), onDisk) &&
            onDisk.uuid == LitePack::kPackUuid) {
            onDisk.folder = folder;
            ref = std::move(onDisk);
            return true;
        }
    }
    return false;
}

// Particle identifiers the two particle switches silence, read from the game's own vanilla pack
// (data\resource_packs\vanilla\particles) so they match this game version; the usual names when the
// game folder is not known yet. Read once per game folder.
std::string vanillaCritJson;   // the game's own critical-hit particle file (Hit Effect copies it)
void GameParticleIds(std::vector<std::string>& crit, std::vector<std::string>& potion, std::vector<std::string>& all)
{
    static std::wstring scannedFor;
    static std::vector<std::string> foundCrit, foundPotion, foundAll;
    const std::wstring game = MinecraftDataProvider::GameDirectory();
    if (!game.empty() && game != scannedFor)
    {
        scannedFor = game;
        std::vector<std::string> files;
        std::error_code ec;
        const std::filesystem::path dir = std::filesystem::path(game) / L"data" / L"resource_packs" / L"vanilla" / L"particles";
        for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        {
            if (it->path().extension() != L".json") continue;
            std::ifstream in(it->path(), std::ios::binary);
            files.emplace_back((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        }
        foundCrit = LitePack::MatchParticles(files, LitePack::CritKeys());
        foundPotion = LitePack::MatchParticles(files, LitePack::PotionKeys());
        foundAll = LitePack::MatchParticles(files, LitePack::AllKeys());
        vanillaCritJson.clear();
        for (const auto& text : files)
            if (LitePack::ParticleIdentifier(text).find("critical_hit") != std::string::npos) { vanillaCritJson = text; break; }
    }
    crit = foundCrit.empty() ? LitePack::DefaultCritParticles() : foundCrit;
    potion = foundPotion.empty() ? LitePack::DefaultPotionParticles() : foundPotion;
    all = foundAll;   // No particles needs the game's own list (nothing is silenced before the game folder is known)
}

// Every module whose effect comes from the generated client pack (LitePack.h). Add new pack-based modules
// here only: ApplyLite writes the pack from it and the DLL is told to reload packs from it.
bool JavaChatPackWanted()
{
    // Do not hide native chat until this game DLL has opened its publication channel.
    // Retain a known result while a minimized game stops telemetry, reset for another game process.
    static DWORD owner = 0; static int backend = -1;
    const DWORD pid = MinecraftDataProvider::GamePid();
    if (pid != owner) { owner = pid; backend = -1; }
    const int observed = MinecraftDataProvider::JavaChatJsonSupport();
    if (observed >= 0) backend = observed;
    return javaChatEnabled && backend == 1;
}
bool MarksPackWanted();
bool FloatPackWanted();
FloatPack::Options FloatOptions();
std::string clientPacksApplied;   // what the last pack rewrite asked for (ApplyLite); empty = ask the game to reload
// Optimization's rows that live in the pack. The others are the DLL's: switching those needs no reload.
bool LitePackRowsOn()
{
    return liteEnabled && (liteSky || liteFog || liteWeather || liteNoCrit || liteNoPotion || liteNoParticles || liteNoShadows);
}

bool ClientPackWanted()
{
    // Left Hand is not here any more: the DLL mirrors the whole first-person pass (arm and item), and the pack's
    // mirrored arm animations would put the arm back on the right.
    // Shulker Preview / Item Counter: the pack keeps a hovered slot's highlight while their popup hides the tooltip.
    return MarksPackWanted() || FloatPackWanted() || HomeBrandWanted() || LitePackRowsOn() || (fastInventoryEnabled && fastInventoryByPack) || javaChatEnabled || (hitEffectEnabled && hitEffectMagic) ||
           shulkerEnabled || itemCounterEnabled || customInventoryEnabled || homeScreenEnabled;
}
// The DLL reloads packs only while the HUD reports pack switching as wanted: switching the last pack-based
// module OFF made it "not wanted" in the same moment, so that reload never ran and the game kept the
// pack's effects. The request stays on for a few seconds after every client-pack rewrite.
ULONGLONG clientPackReloadUntil = 0;
bool clientPackRetryWanted = false;

std::string VanillaCritParticle()
{
    std::vector<std::string> crit, potion, all;
    GameParticleIds(crit, potion, all);   // scans the game folder once
    return vanillaCritJson;
}

// Home Screen: the logo with its lettering (a picture inside MyClient.exe).
const std::string& HomeScreenMark()
{
    static const std::string mark = []() {
        HMODULE module = GetModuleHandleW(nullptr);
        HRSRC res = FindResourceW(module, MAKEINTRESOURCEW(4), MAKEINTRESOURCEW(10));   // 10 = RT_RCDATA
        HGLOBAL mem = res ? LoadResource(module, res) : nullptr;
        const void* data = mem ? LockResource(mem) : nullptr;
        return data ? std::string(static_cast<const char*>(data), SizeofResource(module, res)) : std::string();
    }();
    return mark;
}
// Where the title screen's panorama is looked up: the packs in texState.stack, then the game's own (none while the game is not known).
std::vector<std::filesystem::path> HomeScreenFolders()
{
    auto folders = TexturePacks::PictureFolders(texState);
    const std::wstring game = MinecraftDataProvider::GameTextureDirectory();
    if (!game.empty())
        for (auto& pack : HomeSky::GamePacks(std::filesystem::path(game) / L"data" / L"resource_packs")) folders.push_back(std::move(pack));
    return folders;
}
// Home Screen's background for the packs in texState.stack (HomeSky.h).
const HomeSky::Sky& HomeScreenSky()
{
    static HomeSky::Sky sky;
    const auto packs = HomeScreenFolders();
    const std::string id = HomeSky::Id(HomeSky::Find(packs));
    if (!id.empty() && id == sky.id) return sky;
    const auto local = TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA");
    sky = local.empty() ? HomeSky::Sky{} : HomeSky::Get(packs, local / L"MyClient" / L"home-sky", [](const std::filesystem::path& file, HomeBackdrop::Face& out) {
        ItemIcons::Image image;
        const bool ok = file.extension() == L".tga" ? ItemIcons::DecodeTga(TexturePacks::ReadFile(file), image, false, 4096)
                                                    : ItemIcons::DecodeWicSquare(file.wstring(), HomeBackdrop::kWork, image);
        if (!ok) return false;
        out = HomeBackdrop::Fit(image.w, image.h, image.bgra);
        return true;
    });
    return sky;
}
std::string homeSkyWritten;   // the background the pack holds now (its id)

// What the modules ask of the client pack now.
LitePack::Options ClientPackOptions()
{
    LitePack::Options o;
    o.homeBrand = false; // only HomeBrandPack in the explicitly registered source owns the label
    o.clouds = false;   // live game option; a transparent pack image would keep clouds hidden after OFF
    o.sky = liteEnabled && liteSky;
    o.fog = liteEnabled && liteFog; o.weather = liteEnabled && liteWeather;
    o.fastUi = fastInventoryEnabled && fastInventoryByPack;
    o.slotHighlight = shulkerEnabled || itemCounterEnabled;
    o.inventory = customInventoryEnabled;
    o.homeScreen = homeScreenEnabled;
    o.pauseScreen = homeScreenPause;
    if (homeScreenEnabled)
    {
        const HomeSky::Sky& sky = HomeScreenSky();
        o.homeMark = HomeScreenMark();
        o.homeSkyId = sky.id;
        o.homeSky = sky.png;
    }
    o.javaChat = false; // shared Lite never carries chat hiding
    o.leftHand = false;   // see ClientPackWanted
    o.noCrit = liteEnabled && liteNoCrit;
    o.noPotion = liteEnabled && liteNoPotion;
    o.noParticles = liteEnabled && liteNoParticles;
    o.noShadows = liteEnabled && liteNoShadows;
    if (o.noCrit || o.noPotion || o.noParticles)
        GameParticleIds(o.critParticles, o.potionParticles, o.allParticles);
    if (hitEffectEnabled && hitEffectMagic)
        o.enchantedHit = LitePack::EnchantedHitParticle(VanillaCritParticle());
    return o;
}

// Names what the client's packs hold: the same text = nothing for the game to read again.
std::string ClientPacksKey(const LitePack::Options& o)
{
    std::string key = std::to_string(ClientPackWanted() ? LitePack::ContentVersion(o) : 0) + (HomeBrandWanted() ? "|brand" : "") +
                      (MarksPackWanted() ? "|marks" : "") + (JavaChatPackWanted() ? "|chat" : "");
    if (FloatPackWanted())
    {
        const FloatPack::Options f = FloatOptions();
        key += "|float" + std::to_string((int)f.theme) + (f.logo ? "l" : "");
    }
    return key + "|";
}

// Windows is shutting down (WM_ENDSESSION): the packs have been taken out and are not written again.
bool windowsEnding = false;

// The game is still starting and has not read its packs: they stay as the DLL put them in place (HudSession::StartHold).
bool clientPacksHeld = false;
bool GameStillReadsPacks()
{
    static HudSession::StartHold hold;
    const DWORD pid = MinecraftDataProvider::GamePid() ? MinecraftDataProvider::GamePid() : requestedMinecraftPid;
    return hold.Holding(pid, MinecraftDataProvider::IsOnTitleScreen() == 1 || MinecraftDataProvider::IsInWorld(), GetTickCount64());
}

// Writes / removes the generated Lite pack and puts it above the user's chosen pack.
bool ApplyLite()
{
    if (windowsEnding) return true;
    ++liteApplyCount;
    clientPackRetryWanted = true;
    if (GameStillReadsPacks()) { clientPacksHeld = true; return false; }   // written as soon as the game has read them (the main loop)
    if (!texState.found)
        RefreshTextures();
    else
        UseGameList();

    if (!texState.found)
    {
        liteStatus = L"Minecraft's data folder was not found.";
        return false;
    }

    const std::vector<std::filesystem::path> folders = LitePackFolders();
    // An older OriginX left a title screen of its own in the shared copies; the folders written below hold Home Screen's now.
    std::vector<std::filesystem::path> legacyFolders;
    for (const auto& root : TexturePacks::CandidateRootsFromEnvironment())
    {
        const auto folder = root / L"resource_packs" / L"OriginX_Lite";
        if (!homeScreenEnabled || std::none_of(folders.begin(), folders.end(), [&](const auto& f) { return MyClientGameFolder::Same(f, folder); }))
            legacyFolders.push_back(folder);
    }
    if (!HomeBrandPack::CleanLegacy(legacyFolders) ||
        !HomeBrandPack::Write(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA"), HomeBrandWanted()) ||
        !MarksPack::Write(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA"), MarksPackWanted()) ||
        !FloatPack::Write(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA"), FloatOptions(), FloatPackWanted()) ||
        !JavaChatPack::Write(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA"), JavaChatPackWanted())) {
        liteStatus = L"Could not write the pack. Trying again";
        return false;
    }

    // The pack carries Optimization and Fast Inventory; each part only while its module is ON.
    const bool packWanted = ClientPackWanted();
    const LitePack::Options o = packWanted ? ClientPackOptions() : LitePack::Options();
    if (packWanted)
    {
        bool written = !folders.empty();
        for (size_t i = 0; i < folders.size(); ++i) {
            const bool copyWritten = LitePack::Write(folders[i], o);
            written = copyWritten && written; // stale UI in any registered/mirrored copy must remain pending
        }
        // r57-test54: the game reads global_resource_packs.json before the DLL attaches the generated-pack source,
        // drops packs it cannot find and saves the list again: OriginX Marks, kept only in generated-packs, was
        // dropped (Lite survived through its copies here). Mirror Marks next to those copies.
        if (MarksPackWanted())
            for (const auto& root : TexturePacks::PackRoots(texState))
                written = MarksPack::WriteFolder(root / L"resource_packs" / L"OriginX_Marks") && written;
        if (FloatPackWanted())   // same reason: the game drops a stack entry it cannot find in its own folders
            for (const auto& root : TexturePacks::PackRoots(texState))
                written = FloatPack::WriteFolder(root / L"resource_packs" / FloatPack::FolderName, FloatOptions()) && written;
        if (!written)
        {
            liteStatus = L"Could not write the pack. Trying again";
            return false;
        }
        if (homeScreenEnabled) EarlyPack::Remember(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA"), o);   // for the next start (EarlyPack.h)
        homeSkyWritten = o.homeSkyId;
    }
    else
    {
        // Leaving the pack's files behind kept e.g. Left Hand's animations around after it was switched off.
        bool cleaned = true;
        for (const auto& folder : folders) {
            std::error_code ec;
            const bool exists = std::filesystem::exists(folder, ec);
            if (ec || (exists && !LitePack::Write(folder, LitePack::NothingOn()))) cleaned = false;
        }
        if (!cleaned) {
            liteStatus = L"Could not write the pack. Trying again";
            return false;
        }
    }
    TexturePacks::Pack ref;
    if (packWanted && !LitePackRef(ref)) {
        liteStatus = L"Could not write the pack. Trying again";
        return false;
    }

    // The player's own packs stay exactly as they are (all of them, same order); Lite goes on top.
    std::string error;
    const std::string listBefore = TexturePacks::ReadFile(texState.globalFile);
    const auto stack = FloatPack::WithEntry(MarksPack::WithEntry(JavaChatPack::WithEntry(HomeBrandPack::WithEntry(texState.stack, HomeBrandWanted()), JavaChatPackWanted()), MarksPackWanted()), FloatPackWanted(), FloatOptions());
    if (!TexturePacks::WriteStack(texState, stack, error, packWanted ? &ref : nullptr))
    {
        liteStatus = Lang::T(L"パックの一覧を書けませんでした：", L"Could not update the pack list: ") + Utf8ToWide(error);
        return false;
    }
    if (!MarksPack::CommitRequest(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA"), MarksPackWanted()) ||
        !FloatPack::CommitRequest(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA"), FloatPackWanted()) ||
        !JavaChatPack::CommitRequest(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA"), JavaChatPackWanted())) {
        liteStatus = L"Could not write the pack. Trying again";
        return false;
    }
    StripLitePack(texState);
    texFileTime = TexturePacks::WriteTime(texState.globalFile);

    // The game reads every pack again for a reload (1.4-3.3 s in the author's logs): asked only when a pack really changed.
    const std::string applied = ClientPacksKey(o);
    if (applied == clientPacksApplied && listBefore == TexturePacks::ReadFile(texState.globalFile))
    {
        liteStatus = packWanted ? L"Applied" : L"Off";
        clientPackRetryWanted = false;
        return true;
    }
    clientPacksApplied = applied;

    texturesSeq++;
    clientPackReloadUntil = GetTickCount64() + 5000;
    liteStatus = MinecraftDataProvider::IsInWorld() && !MinecraftDataProvider::IsLiveTexturesAvailable() ? Lang::T(L"タイトル画面で反映されます", L"Applied on the title screen")
               : packWanted ? L"Applied" : L"Off";
    clientPackRetryWanted = false;
    return true;
}

void DeleteClientPackFolders(const std::filesystem::path& root)
{
    std::error_code ec;
    std::filesystem::remove_all(root / L"resource_packs" / L"OriginX_Lite", ec);
    std::filesystem::remove_all(root / L"resource_packs" / L"OriginX_Marks", ec);
    std::filesystem::remove_all(root / L"resource_packs" / FloatPack::FolderName, ec);
}

// What the player chooses in the game's settings or on the Textures page goes to the list all clients share, too (GameList.h).
void FollowPlayersPacks()
{
    static GameList::Follow follow;
    static std::filesystem::path followed;
    if (texState.playersFile.empty()) return;
    if (followed != texState.globalFile) { follow = {}; followed = texState.globalFile; }
    follow.Tick(texState.globalFile, texState.playersFile);
}

// test306: OriginX's own packs (Lite, Marks, Float) stayed in the game's pack list and folders after OriginX
// closed, so other clients started with them on. Once the game is gone they are taken out of the list and their
// copies in the game's folders are deleted; the next OriginX launch writes them again (ApplyLite).
void RemoveClientPacks(HudSession::CleanUp how = HudSession::CleanUp::All)
{
    const bool own = texState.found && (UseGameList() || !texState.playersFile.empty());
    if (how == HudSession::CleanUp::Nothing && !own) return;
    clientPacksApplied.clear();
    if (!texState.found) RefreshTextures();
    if (!texState.found) return;
    if (!texState.playersFile.empty())   // the game's own list: the last thing the player chose stays, the list goes
    {
        FollowPlayersPacks();
        std::error_code ec;
        std::filesystem::remove(texState.globalFile, ec);
        texState.globalFile = texState.playersFile;
        texState.playersFile.clear();
        if (how == HudSession::CleanUp::All)
            for (const auto& root : TexturePacks::PackRoots(texState)) DeleteClientPackFolders(root);
        texFileTime = TexturePacks::WriteTime(texState.globalFile);
        return;
    }
    std::string error;
    const auto stack = FloatPack::WithEntry(MarksPack::WithEntry(JavaChatPack::WithEntry(HomeBrandPack::WithEntry(texState.stack, false), false), false), false, FloatOptions());
    TexturePacks::WriteStack(texState, stack, error, nullptr);
    if (how == HudSession::CleanUp::All)
        for (const auto& root : TexturePacks::PackRoots(texState)) DeleteClientPackFolders(root);
    StripLitePack(texState);
    texFileTime = TexturePacks::WriteTime(texState.globalFile);
}

// Another client's game is no reason to leave anything behind (test382): until then it kept OriginX's screens for good.
bool StartedWithOriginX(DWORD pid)
{
    std::error_code ec;
    const auto& players = texState.playersFile.empty() ? texState.globalFile : texState.playersFile;
    return Leftovers::HudThere(pid) || (!players.empty() && std::filesystem::is_regular_file(GameList::Own(players, pid), ec));
}

bool AnotherOfOurs(DWORD pid)
{
    bool another = false;
    const HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (list != INVALID_HANDLE_VALUE)
    {
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        for (BOOL more = Process32FirstW(list, &entry); more; more = Process32NextW(list, &entry))
            another = another || (entry.th32ProcessID != pid && _wcsicmp(entry.szExeFile, L"Minecraft.Windows.exe") == 0 && StartedWithOriginX(entry.th32ProcessID));
        CloseHandle(list);
    }
    return another;
}

// What to do with them now that the overlay closes. The game's window goes first, its process a moment later, and until then
// it still reads its packs.
HudSession::CleanUp ClientPacksAfterGame()
{
    const DWORD pid = MinecraftDataProvider::GamePid() ? MinecraftDataProvider::GamePid() : requestedMinecraftPid;
    bool ended = true;
    if (pid)
    {
        if (HANDLE game = OpenProcess(SYNCHRONIZE, FALSE, pid))
        {
            ended = WaitForSingleObject(game, minecraftWindow ? 0 : 15000) == WAIT_OBJECT_0;
            CloseHandle(game);
        }
        else ended = GetLastError() == ERROR_INVALID_PARAMETER;   // there is no such process any more
    }
    return HudSession::CleanUpFor(ended, AnotherOfOurs(pid));
}

// The game has named another data folder than the one the packs were looked up in (another account, or options.txt
// files written by someone else): what OriginX put in the wrong list is taken out, and the packs are looked up again.
void FollowGameFolder()
{
    static ULONGLONG checkedAt = 0;
    static std::filesystem::file_time_type seen = std::filesystem::file_time_type::min();
    const ULONGLONG now = GetTickCount64();
    if (now - checkedAt < 1000) return;
    checkedAt = now;
    if (UseGameList() && ClientPackWanted()) { clientPacksApplied.clear(); ApplyLite(); }
    FollowPlayersPacks();
    const auto written = TexturePacks::WriteTime(GameFolderNote());
    if (written == seen) return;
    seen = written;
    if (!texState.found) return;   // not looked up yet: the first look reads the note itself
    const auto game = MyClientGameFolder::Read(GameFolderNote());
    if (game.root.empty() || MyClientGameFolder::Same(game.root, texState.root)) return;
    // The folders the game reads now stay: it may be reading them (Shared belongs to both accounts).
    const auto before = TexturePacks::PackRoots(texState);
    if (ClientPackWanted()) RemoveClientPacks(HudSession::CleanUp::ListOnly);
    RefreshTextures();
    if (ClientPackWanted()) { clientPacksApplied.clear(); ApplyLite(); }
    const auto used = TexturePacks::PackRoots(texState);
    for (const auto& root : before)
        if (std::none_of(used.begin(), used.end(), [&](const auto& u) { return MyClientGameFolder::Same(u, root); })) DeleteClientPackFolders(root);
}

// Home Screen's background is made again when the packs changed outside of OriginX, or once the game's own pictures can be
// reached (on the very first start). Only on the title screen: in a world this would reload the resources.
void FollowHomeSky()
{
    static ULONGLONG checkedAt = 0;
    const ULONGLONG now = GetTickCount64();
    if (!homeScreenEnabled || !texState.found || now - checkedAt < 2000 || !OnHomeScreen()) return;
    checkedAt = now;
    const std::string id = HomeSky::Id(HomeSky::Find(HomeScreenFolders()));
    static std::string tried;   // a picture that cannot be read is not tried again and again
    if (id.empty() || id == homeSkyWritten || id == tried) return;
    tried = id;
    ApplyLite();
}

// Makes `stack` the active pack list (first = highest priority), with the Lite pack on top while it is needed.
bool WriteTextureStack(const std::vector<TexturePacks::Entry>& stack, std::string& error)
{
    TexturePacks::Pack liteRef;
    const bool packWanted = ClientPackWanted();
    if (homeScreenEnabled)
    {
        // Other packs, another background: the client pack is written again before the game reads the new list.
        const auto before = texState.stack;
        texState.stack = stack;
        const LitePack::Options o = ClientPackOptions();
        texState.stack = before;
        if (o.homeSkyId != homeSkyWritten)
        {
            for (const auto& folder : LitePackFolders())
                if (!LitePack::Write(folder, o)) { error = "Could not write the client pack."; return false; }
            homeSkyWritten = o.homeSkyId;
            clientPacksApplied = ClientPacksKey(o);
        }
    }
    if (packWanted && !LitePackRef(liteRef)) {
        error = "Could not read the Lite pack's version.";
        return false;
    }
    const auto sessionStack = FloatPack::WithEntry(MarksPack::WithEntry(JavaChatPack::WithEntry(HomeBrandPack::WithEntry(stack, HomeBrandWanted()), JavaChatPackWanted()), MarksPackWanted()), FloatPackWanted(), FloatOptions());
    if (!TexturePacks::WriteStack(texState, sessionStack, error, packWanted ? &liteRef : nullptr))
        return false;
    // Keep the exact Done request and the file read back immediately after writing. A later copy of the
    // game's list may already have been overwritten by its settings screen, hiding a subpack-only change.
    if (FILE* f = _wfopen((GetExecutableDirectory() + L"\\textures_apply.txt").c_str(), L"wb")) {
        const std::string note = "list: " + WideToUtf8(texState.globalFile.wstring()) +
            "\r\nrequested:\r\n" + TexturePacks::BuildStack(sessionStack, packWanted ? &liteRef : nullptr) +
            "\r\nread back:\r\n" + TexturePacks::ReadFile(texState.globalFile);
        fwrite(note.data(), 1, note.size(), f);
        fclose(f);
    }
    if (!MarksPack::CommitRequest(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA"), MarksPackWanted()) ||
        !FloatPack::CommitRequest(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA"), FloatPackWanted()) ||
        !JavaChatPack::CommitRequest(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA"), JavaChatPackWanted())) {
        error = "Could not record the chat profile request.";
        return false;
    }
    StripLitePack(texState);
    texFileTime = TexturePacks::WriteTime(texState.globalFile);
    texturesSeq++;   // asks the DLL to make the game re-read the list
    return true;
}

// Delete button at the right end of pack row r (0 = top visible row). The first click arms it (turns red),
// a second click within kTexDeleteArmMs sends the pack folder to the Recycle Bin.
constexpr ULONGLONG kTexDeleteArmMs = 4000;
std::wstring texDeleteArmed;          // folder of the pack waiting for the second click
ULONGLONG texDeleteArmedAt = 0;
bool TexDeleteArmed(const TexturePacks::Pack& pack)
{
    return texDeleteArmed == pack.folder.wstring() && GetTickCount64() - texDeleteArmedAt < kTexDeleteArmMs;
}
// Clicking packs edits a copy of the active stack (texPendingStack); Done writes it, Cancel drops it.
// While nothing differs from the game's list, texEditing is false and the list shows the real stack.
const std::vector<TexturePacks::Entry>& TexShownStack() { return texEditing ? texPendingStack : texState.stack; }
int TexStackPos(const std::vector<TexturePacks::Entry>& stack, const std::string& uuid)
{
    for (size_t i = 0; i < stack.size(); i++)
        if (stack[i].uuid == uuid) return (int)i;
    return -1;
}
bool SameStack(const std::vector<TexturePacks::Entry>& a, const std::vector<TexturePacks::Entry>& b)
{
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++)
        if (a[i].uuid != b[i].uuid || a[i].json != b[i].json) return false;
    return true;
}
// Subpack the shown stack selects for `pack` ("" = none chosen: the game uses the pack's default).
std::string TexSubpackChosen(const TexturePacks::Pack& pack)
{
    const auto& stack = TexShownStack();
    const int pos = TexStackPos(stack, pack.uuid);
    return pos >= 0 ? TexturePacks::SubpackOf(stack[pos]) : std::string();
}
std::wstring TexSubpackLabel(const TexturePacks::Pack& pack, const std::string& folder)
{
    for (const auto& sp : pack.subpacks)
        if (sp.folder == folder) return Utf8ToWide(sp.name.empty() ? sp.folder : sp.name);
    return folder.empty() ? L"Default" : Utf8ToWide(folder);
}


void ApplyPendingTextures()
{
    if (!texturesEnabled)
    {
        texStatus = L"Switch Textures on first";
        return;
    }
    std::string error;
    const std::vector<TexturePacks::Entry> stack = texPendingStack;
    if (!WriteTextureStack(stack, error))
    {
        texStatus = Lang::T(L"切り替えられませんでした：", L"Could not switch: ") + Utf8ToWide(error);
        return;
    }
    texEditing = false;
    texPendingStack.clear();
    texStatus = MinecraftDataProvider::IsInWorld() && !MinecraftDataProvider::IsLiveTexturesAvailable() ? Lang::T(L"タイトル画面で反映されます", L"Applied on the title screen")
              : stack.empty() ? std::wstring(Lang::T(L"最初のテクスチャに戻しました", L"Switched to the default textures"))
                              : Lang::T(L"", L"Applied ") + std::to_wstring(stack.size()) + Lang::T(L" 個のパックを使います", stack.size() == 1 ? L" pack" : L" packs");
}

void UpdatePendingStatus()
{
    texEditing = !SameStack(texPendingStack, texState.stack);
    texStatus = texEditing ? Lang::T(L"まだ反映していません。Done を押すと ", L"Not applied yet: click Done to use ") + std::to_wstring(texPendingStack.size()) +
                                 Lang::T(L" 個のパックを使います", texPendingStack.size() == 1 ? L" pack" : L" packs")
                           : std::wstring();
    texNotApplied = texEditing;
}

std::filesystem::path PackInboxFolder()
{
    return TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA") / L"MyClient" / L"packs-inbox";
}

// Unpacks a zip-based archive (.mcpack / .mcaddon / .zip) with the tar.exe that ships with Windows 10+.
bool ExtractWithTar(const std::filesystem::path& archive, const std::filesystem::path& destination)
{
    std::wstring command =
        L"tar.exe -xf \"" + archive.wstring() + L"\" -C \"" + destination.wstring() + L"\"";

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION process{};

    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process))
        return false;

    const DWORD waited = WaitForSingleObject(process.hProcess, 120000);
    DWORD code = 1;

    if (waited == WAIT_OBJECT_0)
        GetExitCodeProcess(process.hProcess, &code);
    else
        TerminateProcess(process.hProcess, 1);

    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);

    return waited == WAIT_OBJECT_0 && code == 0;
}

void InstallInboxPacks()
{
    RefreshTextures();

    if (!texState.found)
    {
        texStatus = L"Minecraft's data folder was not found.";
        return;
    }

    std::error_code ec;
    std::filesystem::create_directories(PackInboxFolder(), ec);

    const PackInstall::Summary r =
        PackInstall::InstallInbox(PackInboxFolder(), texState.root, ExtractWithTar);

    RefreshTextures();

    if (r.files == 0 && r.failed == 0)
    {
        texStatus = L"The inbox is empty. Put .mcpack / .mcaddon / .zip files in it first";
        return;
    }

    texStatus =
        Lang::T(L"入れました：", L"Installed ") + std::to_wstring(r.Installed()) +
        Lang::T(L"（リソース ", L" (resource ") + std::to_wstring(r.resource) +
        Lang::T(L"、アドオン ", L", add-on ") + std::to_wstring(r.behavior) +
        Lang::T(L"、スキン ", L", skin ") + std::to_wstring(r.skin) + Lang::T(L"）", L")") +
        (r.failed ? Lang::T(L"、失敗 ", L", failed ") + std::to_wstring(r.failed) : std::wstring()) +
        (r.skipped ? Lang::T(L"、とばした数 ", L", skipped ") + std::to_wstring(r.skipped) : std::wstring()) +
        (r.behavior ? Lang::T(L"。アドオンはマイクラを開き直すと使えます", L". Restart Minecraft for add-ons") : L"");
}

// Removes an installed pack: takes it off the active list first, then moves its folder to the Recycle Bin
// (so a mistake can be undone from there).
void DeleteTexturePack(const TexturePacks::Pack& pack)
{
    const std::wstring name = Utf8ToWide(pack.name);
    if (pack.folder.empty() || !std::filesystem::is_directory(pack.folder))
    {
        RefreshTextures();
        texStatus = Lang::T(L"消せませんでした（フォルダがありません）：", L"Could not delete (folder not found): ") + name;
        return;
    }
    if (TexturePacks::IsActive(texState, pack))
    {
        // Only this pack leaves the active list; the rest of the stack stays.
        std::vector<TexturePacks::Entry> stack = texState.stack;
        stack.erase(std::remove_if(stack.begin(), stack.end(), [&](const TexturePacks::Entry& e) { return e.uuid == pack.uuid; }), stack.end());
        std::string error;
        if (!WriteTextureStack(stack, error))
        {
            texStatus = Lang::T(L"消せませんでした：", L"Could not delete ") + name + L": " + Utf8ToWide(error);
            return;
        }
    }

    std::wstring from = pack.folder.wstring();
    from.push_back(L'\0');   // SHFileOperation takes a double-null-terminated list
    SHFILEOPSTRUCTW op{};
    op.wFunc = FO_DELETE;
    op.pFrom = from.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
    const int result = SHFileOperationW(&op);
    RefreshTextures();   // resets texStatus and any unapplied edit, so the result is set after it
    texStatus = result == 0 && !op.fAnyOperationsAborted
        ? Lang::T(L"ごみ箱に入れました：", L"Moved to the Recycle Bin: ") + name
        : Lang::T(L"消せませんでした（マイクラが使っているかもしれません。エラー ", L"Could not delete (is Minecraft using it? error ") + std::to_wstring(result) + Lang::T(L"）：", L"): ") + name;
}

// Packs switched in Minecraft's own settings rewrite global_resource_packs.json: show that list here too
// (checked once a second while the page is open; an unapplied edit on the page is left alone).
void FollowGameTextureList()
{
    const ULONGLONG now = GetTickCount64();
    if (!texScanned || texEditing || !texState.found || now - texFileCheckedAt < 1000)
        return;
    texFileCheckedAt = now;
    if (TexturePacks::WriteTime(texState.globalFile) == texFileTime)
        return;
    const std::wstring status = texStatus;
    RefreshTextures();
    if (texStatus.empty())
        texStatus = status.empty() ? L"Updated from Minecraft's settings" : status;
}


// The G menu panel is 920x590 and starts at (10,10) in its own coordinates.
// Shift it so it sits in the middle of the game window. (The HUD layout editor
// keeps raw coordinates because it edits positions on the game screen.)
bool GlassContentShown();
void GlassContentOrigin(int& ox, int& oy);   // with the glass pages

void MenuOffset(
    int& ox,
    int& oy)
{
    ox = 0;
    oy = 0;

    if (GlassContentShown())
    {
        GlassContentOrigin(ox, oy);
        return;
    }

    if (!overlayWindow || hudEditMode)
        return;

    RECT r;

    if (!GetClientRect(
            overlayWindow,
            &r))
    {
        return;
    }

    ox = std::max(
        0,
        (int)(r.right - 920) / 2 - 10
    );

    oy = std::max(
        0,
        (int)(r.bottom - 590) / 2 - 10
    );
}


// ------------------------- Home --------------------------------
// The first screen of the menu (G): a beacon and its beam with four buttons beside it, drawn straight on the
// game (DrawHome, HomeArt.h). The head and greeting of the earlier card are gone (2026-12-03 design).
enum class HomeItem { None = -1, Mods = 0, Closet = 1, Settings = 2, Hud = 3 };   // clockwise from the top
HomeItem homeHover = HomeItem::None;

struct HomeLayout { float cx, cy, inner, outer, s; };
HomeLayout GetHomeLayout()
{
    RECT r{0, 0, 1280, 720};
    if (overlayWindow) GetClientRect(overlayWindow, &r);
    const float w = (float)std::max<LONG>(r.right, 320), h = (float)std::max<LONG>(r.bottom, 240);
    const float s = std::clamp(std::min(w / 1280.0f, h / 720.0f), 0.55f, 1.6f);
    return {w / 2, h / 2, 74 * s, 196 * s, s};
}

constexpr HomeItem kHomeTileItems[4] = { HomeItem::Mods, HomeItem::Closet, HomeItem::Hud, HomeItem::Settings };

// The beacon home screen's art and buttons (HomeArt.h) for this window. Buttons in reading order: Modules,
// Closet, HUD layout, Settings (kHomeTileItems).
HomeArt::Params HomeArtParams()
{
    const HomeLayout l = GetHomeLayout();
    return {(int)std::lround(l.cx * 2), (int)std::lround(l.cy * 2), l.s, l.cx, l.cy,
            ((uint32_t)GetRValue(GlassAccent()) << 16) | ((uint32_t)GetGValue(GlassAccent()) << 8) | GetBValue(GlassAccent()), -1};
}

// Which button (if any) is at window point (mx, my).
HomeItem HomeItemAt(int mx, int my)
{
    const int slot = HomeArt::PlateAt(HomeArtParams(), mx + 0.5f, my + 0.5f);
    return slot < 0 ? HomeItem::None : kHomeTileItems[slot];
}

void HomeStroke(HDC hdc, const std::vector<float>& xs, const std::vector<float>& ys, bool closed, float thick, COLORREF color)
{
    const size_t n = xs.size();
    for (size_t i = 0; i + 1 < n; i++) DrawLineSmooth(hdc, xs[i], ys[i], xs[i + 1], ys[i + 1], thick, color);
    if (closed && n > 2) DrawLineSmooth(hdc, xs[n - 1], ys[n - 1], xs[0], ys[0], thick, color);
}

// Line icons in the ring (white strokes): house, person, gear, pencil. (cx, cy) centre, u = size.
void DrawHomeIcon(HDC hdc, HomeItem item, float cx, float cy, float u, COLORREF color)
{
    const float t = std::max(1.6f, u * 0.075f);
    std::vector<float> xs, ys;
    const auto P = [&](float x, float y) { xs.push_back(cx + x * u); ys.push_back(cy + y * u); };
    const auto flush = [&](bool closed) { HomeStroke(hdc, xs, ys, closed, t, color); xs.clear(); ys.clear(); };
    const float pi = 3.14159265f;
    switch (item)
    {
    case HomeItem::Mods:   // house
        P(-0.56f, 0.02f); P(0, -0.50f); P(0.56f, 0.02f); flush(false);
        P(-0.40f, -0.12f); P(-0.40f, 0.48f); P(0.40f, 0.48f); P(0.40f, -0.12f); flush(false);
        P(-0.12f, 0.48f); P(-0.12f, 0.16f); P(0.12f, 0.16f); P(0.12f, 0.48f); flush(false);
        break;
    case HomeItem::Closet: // person
        for (int i = 0; i < 28; i++) P(0.19f * std::cos(2 * pi * i / 28), -0.27f + 0.19f * std::sin(2 * pi * i / 28));
        flush(true);
        for (int i = 0; i <= 20; i++) P(0.40f * std::cos(pi + pi * i / 20), 0.50f + 0.40f * std::sin(pi + pi * i / 20));
        flush(true);
        break;
    case HomeItem::Settings: // gear: 8 teeth, hole in the middle
        for (int i = 0; i < 8; i++)
        {
            const float a = 2 * pi * i / 8, half = pi / 8;
            P(0.36f * std::cos(a - half * 0.95f), 0.36f * std::sin(a - half * 0.95f));
            P(0.50f * std::cos(a - half * 0.45f), 0.50f * std::sin(a - half * 0.45f));
            P(0.50f * std::cos(a + half * 0.45f), 0.50f * std::sin(a + half * 0.45f));
            P(0.36f * std::cos(a + half * 0.95f), 0.36f * std::sin(a + half * 0.95f));
        }
        flush(true);
        for (int i = 0; i < 24; i++) P(0.15f * std::cos(2 * pi * i / 24), 0.15f * std::sin(2 * pi * i / 24));
        flush(true);
        break;
    case HomeItem::Hud:    // pencil, tip at the lower left
    {
        const float dx = 0.7071f, dy = -0.7071f, nx = 0.7071f, ny = 0.7071f, w = 0.15f;
        const auto A = [&](float along, float side) { P(along * dx + side * nx, along * dy + side * ny); };
        A(-0.62f, 0); A(-0.30f, w); A(0.58f, w); A(0.58f, -w); A(-0.30f, -w); flush(true);
        A(0.36f, w); A(0.36f, -w); flush(false);
        A(-0.30f, w); A(-0.30f, -w); flush(false);
        break;
    }
    default: break;
    }
}

// Steve's face, for when no skin was seen yet (8x8, 0x00RRGGBB).
const uint32_t kDefaultFace[64] = {
    0x2F200D,0x2B1E0D,0x2F1F0F,0x281C0B,0x241808,0x261A0A,0x2B1E0D,0x2A1D0D,
    0x2B1E0D,0x2B1E0D,0x2B1E0D,0x332411,0x422A12,0x3F2A15,0x2C1E0E,0x281C0B,
    0x2B1E0D,0xB6896C,0xBD8E72,0xC69680,0xBD8B72,0xBD8E74,0xAC765A,0x342512,
    0xAA7D66,0xB4846D,0xAA7D66,0xAD806D,0x9C725C,0xBB8972,0x9C694C,0x9C694C,
    0xB4846D,0xFFFFFF,0x523D89,0xB57B67,0xBB8972,0x523D89,0xFFFFFF,0xAA7D66,
    0x9C6346,0xB37B62,0xB78272,0x6A4030,0x6A4030,0xBE886C,0xA26A47,0x805334,
    0x905E43,0x965F40,0x40281A,0x40281A,0x40281A,0x40281A,0x8F5E3E,0x815339,
    0x6F452C,0x6D432A,0x7A4E33,0x83553B,0x83553B,0x7A4E33,0x704B32,0x5E3E2A,
};

// The head picture to show: the player's skin (face + hat) or Steve. Remembers the last skin seen in
// myclient_skin.bin next to the HUD, so it also shows before the game sends one.
std::wstring SkinCachePath() { return GetExecutableDirectory() + L"\\myclient_skin.bin"; }
const std::vector<uint8_t>& CurrentSkin(uint32_t& w, uint32_t& h)
{
    static bool loaded = false;
    static uint32_t saved = 0;
    if (!loaded)
    {
        loaded = true;
        if (FILE* f = _wfopen(SkinCachePath().c_str(), L"rb"))
        {
            uint32_t head[3] = {};
            if (fread(head, sizeof(head), 1, f) == 1 && head[0] == MyClientSkin::Magic &&
                head[1] >= 64 && head[1] <= MyClientSkin::MaxSide && head[2] >= 32 && head[2] <= MyClientSkin::MaxSide)
            {
                std::vector<uint8_t> rgba((size_t)head[1] * head[2] * 4);
                if (fread(rgba.data(), rgba.size(), 1, f) == 1)
                    MinecraftDataProvider::SetSkin(std::move(rgba), head[1], head[2]);
            }
            fclose(f);
        }
        MinecraftDataProvider::GetSkin(w, h, saved);
    }
    uint32_t changes = 0;
    const std::vector<uint8_t>& rgba = MinecraftDataProvider::GetSkin(w, h, changes);
    if (changes != saved && rgba.empty())
    {
        saved = changes;
        _wremove(SkinCachePath().c_str());   // a persona / own-model skin: the default head from now on
    }
    else if (changes != saved)
    {
        saved = changes;
        if (FILE* f = _wfopen(SkinCachePath().c_str(), L"wb"))
        {
            const uint32_t head[3] = {MyClientSkin::Magic, w, h};
            fwrite(head, sizeof(head), 1, f);
            fwrite(rgba.data(), rgba.size(), 1, f);
            fclose(f);
        }
    }
    return rgba;
}

// ---- Module chips: what is switched on, in four groups around the ring (like Blueberry's G menu) ----
// Upper left: HUD elements. Lower left: game helpers. Upper right: visuals. Lower right: performance / client.
enum class ChipGroup { Hud = 0, Game = 1, Visual = 2, System = 3 };
ChipGroup FeatureChipGroup(DetailFeature f)
{
    if (FeatureIsHud(f)) return ChipGroup::Hud;
    switch (f)
    {
    case DetailFeature::HiveUtils: case DetailFeature::Replay: case DetailFeature::FastInventory:
    case DetailFeature::AutoRq: case DetailFeature::PartyAutoAccept:
        return ChipGroup::Game;
    case DetailFeature::Lite: case DetailFeature::FrameGen:
        return ChipGroup::System;
    default:
        return ChipGroup::Visual;
    }
}

struct HomeChip { DetailFeature feature; ChipGroup group; RECT rect; int more; };   // more > 0: "+N more"

// One line at the bottom left of the home screen, stopping before the beacon's base; what does not fit
// becomes "+N" (it opens the module list).
constexpr float kHomeEdge = 88, kHomeChipsMid = 67;   // units from the window's sides / from its bottom
std::vector<HomeChip> HomeChips(HDC hdc)
{
    const HomeLayout l = GetHomeLayout();
    std::vector<DetailFeature> on;
    for (int g = 0; g < 4; g++)   // grouped: HUD, game, visual, system
        for (int i = 0; i < kFeatureCount; i++)
            if (FeatureEnabled(kFeatureList[i]) && (int)FeatureChipGroup(kFeatureList[i]) == g)
                on.push_back(kFeatureList[i]);

    const auto S = [&](float u) { return (int)std::lround(u * l.s); };
    const int textSize = std::max(12, S(13.4f)), h = std::max(textSize + 6, S(22)), gap = S(17.6f);
    const int mid = (int)std::lround(l.cy * 2) - S(kHomeChipsMid), top = mid - h / 2;
    const int left = S(kHomeEdge), right = (int)std::lround(HomeArt::BaseLeft(HomeArtParams())) - S(16);
    FontStyle semi(FW_MEDIUM);
    const auto width = [&](const std::wstring& text) { return TextWidth(hdc, text, textSize) + (text[0] == L'+' ? 0 : S(13)); };
    std::vector<HomeChip> chips;
    int x = left;
    for (size_t i = 0; i < on.size(); i++)
    {
        const int w = width(FeatureTitle(on[i]));
        const int moreW = i + 1 < on.size() ? width(L"+" + std::to_wstring(on.size() - i - 1)) + gap : 0;
        if (x + w + moreW > right)
        {
            const int n = (int)(on.size() - i);
            const std::wstring text = L"+" + std::to_wstring(n);
            chips.push_back({DetailFeature::None, ChipGroup::Hud, RECT{x, top, x + width(text), top + h}, n});
            break;
        }
        chips.push_back({on[i], FeatureChipGroup(on[i]), RECT{x, top, x + w, top + h}, 0});
        x += w + gap;
    }
    return chips;
}

int homeChipHover = -1;   // index into HomeChips, -1 = none

// Chip at window point (mx, my), or -1.
int HomeChipAt(int mx, int my)
{
    if (!overlayWindow) return -1;
    HDC dc = GetDC(overlayWindow);
    if (!dc) return -1;
    const std::vector<HomeChip> chips = HomeChips(dc);
    ReleaseDC(overlayWindow, dc);
    for (size_t i = 0; i < chips.size(); i++)
    {
        const RECT& r = chips[i].rect;
        if (mx >= r.left && mx < r.right && my >= r.top && my < r.bottom) return (int)i;
    }
    return -1;
}

// ---- Mods page: a glass panel over the blurred game (light or dark glass) ----
// Left: icon buttons (Mods, Settings, Closet, Presets, light/dark, Edit HUD). Top: back, the tabs (Quick Access =
// the pinned modules, Visual, HUD, Input, Misc) and the search box. Below: the modules in two columns, each row
// with its name, a gear (its settings page) and a switch; a switched-on row is blue. Right-click a row: pin / unpin.
// Drawn in window coordinates like the home screen and scaled with it. The glass boxes are translucent
// (OverlayAlpha) and a separate window under the overlay blurs the game behind the panel.
void OpenHudEditor();   // defined with OpenMenu below

bool GlassModsShown()
{
    return !hudEditMode && !replaysOpen && selectedCategory == MenuCategory::Feature && detailFeature == DetailFeature::None;
}

bool GlassClosetShown()
{
    return !hudEditMode && !replaysOpen && selectedCategory == MenuCategory::Closet;
}

// Settings, Presets and a module's settings page: their own layout (old menu coordinates, the content was
// x 190..920, y 62..590) drawn inside the glass frame with glass colours.
bool GlassContentShown()
{
    return menuOpen && !hudEditMode && !replaysOpen &&
           (selectedCategory == MenuCategory::Settings || selectedCategory == MenuCategory::Presets ||
            (selectedCategory == MenuCategory::Feature && detailFeature != DetailFeature::None));
}

bool GlassPageShown() { return GlassModsShown() || GlassClosetShown() || GlassContentShown(); }

ModsTab ModsTabOf(DetailFeature f)
{
    if (FeatureIsHud(f) || f == DetailFeature::ItemCounter) return ModsTab::Hud;
    switch (f)
    {
    case DetailFeature::FastInventory: case DetailFeature::MenuOpen: case DetailFeature::CommandHotkeys:
    case DetailFeature::CpsLimiter: case DetailFeature::AutoJump: case DetailFeature::AutoSneak: case DetailFeature::AutoSprint:
        return ModsTab::Input;
    case DetailFeature::HiveUtils: case DetailFeature::Replay: case DetailFeature::Nick: case DetailFeature::Lite:
    case DetailFeature::FrameGen: case DetailFeature::DebugMenu:
    case DetailFeature::GameLanguage: case DetailFeature::DeathCoords:
        return ModsTab::Misc;
    default:
        return ModsTab::Visual;
    }
}

bool FeaturePinned(DetailFeature f)
{
    return std::find(pinnedFeatures.begin(), pinnedFeatures.end(), f) != pinnedFeatures.end();
}

void TogglePin(DetailFeature f)
{
    const auto it = std::find(pinnedFeatures.begin(), pinnedFeatures.end(), f);
    if (it != pinnedFeatures.end()) pinnedFeatures.erase(it);
    else pinnedFeatures.push_back(f);
    SaveConfig();
}

// The rows of the current tab (or every module matching the search): pinned first, then by name. Kept until what it is
// made of changes (test334: one menu frame asked for it 159 times and sorted it each time, 10 ms).
const std::vector<DetailFeature>& GlassFeatures()
{
    static std::vector<DetailFeature> list, pinned;
    static std::wstring query;
    static ModsTab tab{};
    static bool made = false;
    if (made && tab == modsTab && query == searchQuery && pinned == pinnedFeatures) return list;
    made = true; tab = modsTab; query = searchQuery; pinned = pinnedFeatures;
    list.clear();
    const bool searching = !searchQuery.empty();
    for (int i = 0; i < kFeatureCount; i++)
    {
        const DetailFeature f = kFeatureList[i];
        if (f == DetailFeature::MenuOpen) continue;   // its key is on the settings page (the gear)
        if (f == DetailFeature::FrameGen) continue;   // in Optimization's page
        const bool wanted = searching ? ContainsNoCase(FeatureTitle(f), searchQuery)
                                      : (modsTab == ModsTab::Quick || ModsTabOf(f) == modsTab);
        if (wanted) list.push_back(f);
    }
    std::sort(list.begin(), list.end(), [](DetailFeature a, DetailFeature b)
    {
        const bool pa = FeaturePinned(a), pb = FeaturePinned(b);
        if (pa != pb) return pa;
        return _wcsicmp(FeatureTitle(a).c_str(), FeatureTitle(b).c_str()) < 0;
    });
    return list;
}

// Layout in panel units (992 x 640), scaled by s and placed in the middle of the window: one rounded glass panel
// (2026-12-03 design "A, centred": docs/superpowers/specs/2026-12-03-menu-sidebar-design.md).
// Left: a sidebar with the OriginX mark, search and the pages (Modules, Closet, Presets, Settings).
// Right: the page. The Modules page: its title, category tabs, then the modules as rows in two columns.
constexpr float kGlassW = 1032, kGlassH = 700;   // 2026-12-17 design: rail 72 + page 960
constexpr float kSideW = 200;             // the sidebar
constexpr float kMainX = 232;             // where a page's content starts
constexpr float kMainR = kGlassW - 32;    // ...and ends
// Settings, Presets and a module's settings are a panel at the right of the module list (2026-12-16 design): its
// content columns. DrawGlassSidePanel moves them while the panel slides in.
constexpr float kSidePanelW = 640;
float glassMainX = kGlassW - kSidePanelW + 28, glassMainR = kGlassW - 28;
bool glassSidePanel = false;   // DrawGlassRows is drawing into the side panel (no frame of its own)
constexpr float kPanelRadius = 26;
constexpr float kTitleMid = 43;           // a page's title (its middle line)
constexpr float kChipY = kTitleMid - 17;  // the title row's buttons (34 high, e.g. the Closet's)
struct GlassLayout
{
    float s; int x, y, w, h;
    int L(float u) const { return (int)std::lround(u * s); }
    RECT R(float ux, float uy, float uw, float uh) const
    {
        return RECT{x + L(ux), y + L(uy), x + L(ux + uw), y + L(uy + uh)};
    }
};

struct GlassColors; void DrawDawnTitle(HDC, const GlassLayout&, const GlassColors&, const std::wstring&);
void UpdateDawnColumns();
// Opening the menu (2026-12-20 author request, after a GIF preview; MenuMotion.h): the game behind darkens,
// the panel fades in, grows from 94 % and rises into place in 0.26 s, then the module tiles come in one
// after another (DrawGlassMods).
ULONGLONG menuOpenedAt = 0;
extern ULONGLONG homeAnimUntil;
extern bool menuAnimation;
// Milliseconds since G opened the menu (large when there is nothing to animate).
float MenuOpenMs()
{
    if (!menuAnimation || menuOpenedAt == 0) return 1e6f;
    return (float)(GetTickCount64() - menuOpenedAt);
}
// 0..1 of the panel's opening (eased); asks for repaints while it runs.
float MenuOpenE()
{
    const float ms = MenuOpenMs();
    if (ms >= MenuMotion::kOpenMs) return 1.0f;
    homeAnimUntil = GetTickCount64() + 40;
    return MenuMotion::OpenT(ms);
}
// The light behind the player on the Skins page's Cape tab (DrawClosetGlow).
extern int closetTab;
bool ClosetGlowShown() { return selectedCategory == MenuCategory::Closet && closetTab == 1; }
COLORREF ClosetGlowLight(COLORREF base) { return MixRgb(base, GlassAccent(), 42); }
// What the see-through menu's surfaces are and how solid: the panel and an OFF tile the least, an ON tile more.
std::vector<OverlayAlpha::Surface> MenuSurfaces()
{
    const GlassColors c = GlassTheme();
    const int base = menuOpacity * 255 / 100;
    const auto surface = [&](COLORREF v, int more)
    {
        return OverlayAlpha::Surface{(uint32_t)GetRValue(v) << 16 | (uint32_t)GetGValue(v) << 8 | GetBValue(v), (uint8_t)(base + (255 - base) * more / 100)};
    };
    std::vector<OverlayAlpha::Surface> all{surface(c.panel, 0), surface(c.fill, 0), surface(c.chip, 20), surface(c.side, 50), surface(c.sel, 50)};
    // The light's own steps: as see-through as the card at its rim, soon as solid as `side` and `sel`, which its colours pass
    // on the way (they would take it over at once, in a visible line).
    if (ClosetGlowShown())
        for (int t = 4; t <= 100; t += 4) all.push_back(surface(MixRgb(c.fill, ClosetGlowLight(c.fill), t), std::min(50, t * 2)));
    return all;
}
bool MenuVeiled() { return menuOpen && !hudEditMode && MenuSeeThrough() && menuVeilRect.right > menuVeilRect.left; }
// The picture in the game with the menu still solid: the scroll's own frames are made from it (MenuVeiled only).
std::vector<uint32_t> menuSolid;
// The last step of a finished picture's rows [top, bottom): the darkened game, the see-through menu, the fade-in.
void FinishMenuRows(uint32_t* bits, int w, int h, int top, int bottom, uint8_t dim, uint8_t fade)
{
    uint32_t* const at = bits + (size_t)top * w;
    if (!MenuVeiled()) { OverlayAlpha::Backdrop(at, w, bottom - top, dim, fade); return; }
    OverlayAlpha::Backdrop(at, w, bottom - top, dim, 255);
    if (menuSolid.size() != (size_t)w * h) menuSolid.assign((size_t)w * h, 0);
    std::copy_n(at, (size_t)(bottom - top) * w, menuSolid.data() + (size_t)top * w);
    const RECT& r = menuVeilRect;
    OverlayAlpha::Veil(bits, w, h, r.left, std::max(top, (int)r.top), r.right, std::min(bottom, (int)r.bottom), MenuSurfaces(), dim, menuKept);
    if (fade != 255) OverlayAlpha::Backdrop(at, w, bottom - top, 0, fade);
}

// The black under the open menu's picture and the picture's fade (OverlayAlpha::Backdrop), for the paint code.
uint8_t MenuBackdropDim() { return (menuOpen && !hudEditMode && GlassPageShown()) ? MenuMotion::kDimAlpha : 0; }
uint8_t MenuBackdropFade() { return MenuBackdropDim() ? (uint8_t)std::lround(255 * MenuOpenE()) : 255; }

GlassLayout GetGlassLayout()
{
    const HomeLayout l = GetHomeLayout();
    const float full = std::min({l.s, l.cx * 2 * 0.94f / kGlassW, l.cy * 2 * 0.92f / kGlassH});
    const float e = MenuOpenE(), s = full * MenuMotion::OpenScale(e);
    GlassLayout g{s, 0, 0, (int)std::lround(kGlassW * s), (int)std::lround(kGlassH * s)};
    g.x = (int)std::lround(l.cx - g.w / 2.0f);
    g.y = (int)std::lround(l.cy - g.h / 2.0f + MenuMotion::kOpenRise * full * (1 - e));
    return g;
}

// Where the old layout's (0, 0) goes so its content sits under the top bar, centred in the panel.
void GlassContentOrigin(int& ox, int& oy)
{
    const GlassLayout g = GetGlassLayout();
    ox = g.x + g.L(kMainX) + std::max(0, (g.L(kMainR - kMainX) - 730) / 2) - 190;
    oy = g.y + g.L(74) - 62;
}

// The page switcher's parts and the bar's buttons. GlassRail is the order the click code knows them by.
enum class GlassRail { Mods = 0, Settings = 1, Closet = 2, Presets = 3, Theme = 4, EditHud = 5 };
const wchar_t* const kRailNames[4] = { L"Modules", L"Closet", L"Presets", L"Settings" };
constexpr GlassRail kRailOrder[4] = { GlassRail::Mods, GlassRail::Closet, GlassRail::Presets, GlassRail::Settings };
// The sidebar's page tabs, one under another.
RECT GlassRailRect(const GlassLayout& g, int i)
{
    if ((GlassRail)i == GlassRail::Theme) return RECT{0, 0, 0, 0};   // light glass was removed (2026-11-30)
    if ((GlassRail)i == GlassRail::EditHud) return RECT{0, 0, 0, 0};   // on the home screen and the Settings page
    for (int k = 0; k < 4; k++)
        if ((int)kRailOrder[k] == i) return g.R(16, 118 + 40.0f * k, kSideW - 32, 36);
    return RECT{0, 0, 0, 0};
}
RECT GlassCloseRect(const GlassLayout& g) { return g.R(kGlassW - 54, 24, 30, 30); }
// The back button: only on a page under another one (a module's page, under Modules), before its breadcrumb.
bool GlassHasBack() { return selectedCategory == MenuCategory::Feature && detailFeature != DetailFeature::None; }
RECT GlassBackRect(const GlassLayout& g) { return GlassHasBack() ? g.R(96, 26, 40, 40) : RECT{0, 0, 0, 0}; }
// In the sidebar, on every page (on another page a click goes to Modules and starts the search there).
RECT GlassSearchRect(const GlassLayout& g) { return g.R(16, 68, kSideW - 32, 32); }

// The category chips: Visual, HUD, Input, Misc, then the pinned ones.
const wchar_t* const kModsTabNames[kModsTabCount] = { L"ALL", L"VISUAL", L"HUD", L"INPUT", L"MISC" };
int ModsTabCount(ModsTab tab);


bool ContainsPoint(const RECT& r, int x, int y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }

// A glass box: drawn hard-edged in its colour (see OverlayAlpha::Glass), made translucent and smoothed later.
// `hole`: a part that a box drawn later covers completely; it is neither filled nor searched (test334: the menu's
// shadow, border and panel were about ten layers over the whole panel).
void GlassBox(HDC hdc, const RECT& r, int radius, COLORREF color, uint8_t alpha, uint8_t corners, const RECT* hole)
{
    const int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0) return;
    int width = 0, height = 0;
    uint32_t* px = DibPixels(hdc, width, height);
    if (!px)
    {
        DrawRoundBox(hdc, r.left, r.top, w - 1, h - 1, radius, color);
        return;
    }
    radius = std::clamp(radius, 0, std::min(w, h) / 2);
    const uint32_t rgb = ((uint32_t)GetRValue(color) << 16) | ((uint32_t)GetGValue(color) << 8) | GetBValue(color);
    const OverlayAlpha::Glass glass{r.left, r.top, r.right, r.bottom, radius, rgb, alpha, corners};
    const OverlayAlpha::Translucent whole{r.left, r.top, r.right, r.bottom, rgb, alpha};
    if (hole)
    {
        OverlayAlpha::Translucent parts[4];
        const int n = OverlayAlpha::AroundHole(whole, hole->left, hole->top, hole->right, hole->bottom, parts);
        HardRoundBox(hdc, px, width, height, glass, color, hole);
        translucentRects.insert(translucentRects.end(), parts, parts + n);
    }
    else
    {
        HardRoundBox(hdc, px, width, height, glass, color);
        translucentRects.push_back(whole);
    }
    glassShapes.push_back(glass);
}
// The part of the menu's panel that is surely covered by the panel drawn in it: whole rows between its round corners.
RECT PanelInside(const RECT& panel, int radius, int rim)
{
    return RECT{panel.left + rim, panel.top + rim + radius, panel.right - rim, panel.bottom - rim - radius};
}

// Line icons of the page (centre cx, cy; size u).
enum class GlassIcon { Back, Close, Save, Pin, Puzzle, Moon, Sun };
void DrawGlassIcon(HDC hdc, GlassIcon icon, float cx, float cy, float u, COLORREF color)
{
    const float t = std::max(1.6f, u * 0.08f), pi = 3.14159265f;
    std::vector<float> xs, ys;
    const auto P = [&](float x, float y) { xs.push_back(cx + x * u); ys.push_back(cy + y * u); };
    const auto flush = [&](bool closed) { HomeStroke(hdc, xs, ys, closed, t, color); xs.clear(); ys.clear(); };
    const auto fill = [&]() { if (xs.size() > 2) FillPolygonSmooth(hdc, xs.data(), ys.data(), (int)xs.size(), color); xs.clear(); ys.clear(); };
    switch (icon)
    {
    case GlassIcon::Back:
        P(0.45f, 0); P(-0.45f, 0); flush(false);
        P(-0.05f, -0.38f); P(-0.45f, 0); P(-0.05f, 0.38f); flush(false);
        break;
    case GlassIcon::Close:
        P(-0.36f, -0.36f); P(0.36f, 0.36f); flush(false);
        P(0.36f, -0.36f); P(-0.36f, 0.36f); flush(false);
        break;
    case GlassIcon::Save:   // floppy disk
        P(-0.42f, -0.42f); P(0.26f, -0.42f); P(0.42f, -0.26f); P(0.42f, 0.42f); P(-0.42f, 0.42f); flush(true);
        P(-0.24f, -0.42f); P(-0.24f, -0.16f); P(0.16f, -0.16f); P(0.16f, -0.42f); flush(false);
        P(-0.24f, 0.42f); P(-0.24f, 0.12f); P(0.24f, 0.12f); P(0.24f, 0.42f); flush(false);
        break;
    case GlassIcon::Pin:    // push pin, tilted, point at the lower left
    {
        // rotated 45 degrees: the pin's axis (0, 1) points to the lower left
        const float c = 0.7071f;
        const auto Q = [&](float x, float y) { P(x * c - y * c, x * c + y * c); };
        Q(-0.30f, -0.52f); Q(0.30f, -0.52f); Q(0.30f, -0.40f); Q(0.19f, -0.40f); Q(0.19f, -0.06f);
        Q(0.38f, 0.08f); Q(-0.38f, 0.08f); Q(-0.19f, -0.06f); Q(-0.19f, -0.40f); Q(-0.30f, -0.40f);
        fill();
        Q(0, 0.08f); Q(0, 0.52f); flush(false);
        break;
    }
    case GlassIcon::Puzzle:
        P(-0.42f, -0.28f); P(-0.12f, -0.28f);
        for (int i = 0; i <= 10; i++) { const float a = pi + pi * i / 10; P(0.12f * std::cos(a), -0.28f + 0.12f * std::sin(a)); }
        P(0.42f, -0.28f); P(0.42f, -0.12f);
        for (int i = 0; i <= 10; i++) { const float a = -pi / 2 + pi * i / 10; P(0.42f + 0.12f * std::cos(a), 0.12f * std::sin(a)); }
        P(0.42f, 0.44f); P(-0.42f, 0.44f); flush(true);
        break;
    case GlassIcon::Moon:   // crescent: an arc of one circle closed by an arc of a second one
    {
        const float r1 = 0.42f, r2 = 0.3245f;
        for (int i = 0; i <= 28; i++) { const float a = (40 + 280.0f * i / 28) * pi / 180; P(r1 * std::cos(a), r1 * std::sin(a)); }
        for (int i = 0; i <= 16; i++) { const float a = (236.3f - 112.6f * i / 16) * pi / 180; P(0.5f + r2 * std::cos(a), r2 * std::sin(a)); }
        fill();
        break;
    }
    case GlassIcon::Sun:
        for (int i = 0; i < 20; i++) P(0.2f * std::cos(2 * pi * i / 20), 0.2f * std::sin(2 * pi * i / 20));
        fill();
        for (int i = 0; i < 8; i++)
        {
            const float a = 2 * pi * i / 8;
            P(0.32f * std::cos(a), 0.32f * std::sin(a)); P(0.46f * std::cos(a), 0.46f * std::sin(a)); flush(false);
        }
        break;
    }
}

// Card corners: the top right one cut like the panel's, the others round.
// Cards and tiles: square corners, the top right and bottom left cut off (the panel's shape, smaller).
constexpr uint8_t kCardCorners = OverlayAlpha::AllRound;
constexpr float kCardCut = 14;   // the corner radius of cards and tiles (panel units)

// A glass box with an accent outline (`ring` pixels): the accent box, the fill inside it.
void GlassRingBox(HDC hdc, const RECT& r, int radius, COLORREF fill, uint8_t fillA, COLORREF ring, uint8_t ringA, int width,
                  uint8_t corners = kCardCorners)
{
    GlassBox(hdc, r, radius, ring, ringA, corners);
    // A cut corner's inner line is `width` further in along the diagonal: sqrt(2) - 1 more along the edges.
    GlassBox(hdc, RECT{r.left + width, r.top + width, r.right - width, r.bottom - width},
             std::max(0, radius - (int)std::lround(width * 0.414f)), fill, fillA, corners);
}

// A lit frame (2026-12-03 design, the home screen's buttons brought to the menu): over glass `base`, a fill of the
// accent fading from `from` % on the left to `to` % on the right, a line bright on the left and fading to the
// right, and (unless `bar` is false) a bar on the left edge. The fill is a run of glass strips, each its own colour (OverlayAlpha finds
// glass by colour); the line and the bar are solid ink over them.
COLORREF LitBright() { return MixRgb(GlassAccent(), RGB(255,255,255), 92); }
COLORREF LitFaded() { return MixRgb(GlassAccent(), RGB(255,255,255), 60); }
COLORREF LitFillAt(COLORREF base, int from, int to, float t)
{
    return MixRgb(base, GlassAccent(), (int)std::lround(from + (to - from) * std::clamp(t, 0.0f, 1.0f)));
}
void GlassLitFrame(HDC hdc, const RECT& r, int radius, COLORREF base, uint8_t baseA, int from, int to, float scale, bool bar = true)
{
    using namespace OverlayAlpha;
    const int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0) return;
    radius = std::clamp(radius, 0, std::min(w, h) / 2);
    const auto fillAt = [&](int x) { return LitFillAt(base, from, to, (x - r.left + 0.5f) / w); };
    // The two ends carry the round corners; between them, strips about 7 units wide (wider ones band).
    const int end = std::max(radius, 1), inner = w - 2 * end;
    GlassBox(hdc, RECT{r.left, r.top, r.left + end, r.bottom}, radius, fillAt(r.left), baseA, Corners(Round, Square, Round, Square));
    GlassBox(hdc, RECT{r.right - end, r.top, r.right, r.bottom}, radius, fillAt(r.right - 1), baseA, Corners(Square, Round, Square, Round));
    if (inner > 0)
    {
        const int strips = std::clamp(inner / std::max(3, (int)std::lround(7 * scale)), 1, 64);
        for (int i = 0; i < strips; i++)
        {
            const int x0 = r.left + end + inner * i / strips, x1 = r.left + end + inner * (i + 1) / strips;
            GlassBox(hdc, RECT{x0, r.top, x1, r.bottom}, 0, fillAt((x0 + x1) / 2), baseA, Corners(Square, Square, Square, Square));
        }
    }
    // The line: almost white on the left, 45 % of the light accent at 45 % of the width, 10 % on the right
    // (mixed with the fill under it, as solid ink).
    const float thick = std::max(1.0f, 1.2f * scale), in = thick / 2;
    const auto inkAt = [&](float x)
    {
        const float t = std::clamp((x - r.left) / (float)w, 0.0f, 1.0f);
        const COLORREF line = t < 0.45f ? MixRgb(LitBright(), LitFaded(), (int)(t / 0.45f * 100)) : LitFaded();
        const float a = t < 0.45f ? 0.95f + (0.45f - 0.95f) * t / 0.45f : 0.45f + (0.10f - 0.45f) * (t - 0.45f) / 0.55f;
        return MixRgb(fillAt((int)x), line, (int)std::lround(a * 100));
    };
    const float L = r.left + in, T = r.top + in, R = r.right - in, B = r.bottom - in, rad = std::max(0.0f, radius - in);
    std::vector<float> xs, ys;
    const float pi = 3.14159265f;
    const auto arc = [&](float cx, float cy, float a0, float a1)
    {
        for (int k = 0; k <= 8; k++)
        {
            const float a = a0 + (a1 - a0) * k / 8;
            xs.push_back(cx + rad * std::cos(a));
            ys.push_back(cy + rad * std::sin(a));
        }
    };
    const auto edge = [&](float x0, float y0, float x1, float y1, int n)
    {
        for (int k = 1; k < n; k++) { xs.push_back(x0 + (x1 - x0) * k / n); ys.push_back(y0 + (y1 - y0) * k / n); }
    };
    arc(L + rad, T + rad, pi, 1.5f * pi);
    edge(L + rad, T, R - rad, T, 24);
    arc(R - rad, T + rad, 1.5f * pi, 2 * pi);
    arc(R - rad, B - rad, 0, 0.5f * pi);
    edge(R - rad, B, L + rad, B, 24);
    arc(L + rad, B - rad, 0.5f * pi, pi);
    const size_t n = xs.size();
    for (size_t i = 0; i < n; i++)
    {
        const size_t j = (i + 1) % n;
        DrawLineSmooth(hdc, xs[i], ys[i], xs[j], ys[j], thick, inkAt((xs[i] + xs[j]) / 2));
    }
    if (!bar) return;   // a pill: its round end is the bright edge
    const int bw = std::max(2, (int)std::lround(3 * scale)), gap = std::min((int)std::lround(10 * scale), h / 5);
    DrawRoundBox(hdc, r.left, r.top + gap, bw - 1, h - 2 * gap - 1, bw / 2, LitBright());
}

// Glass edge (2026-12-03): a 1 px light line just inside a panel's top edge, brightest in the middle and fading
// toward the rounded corners. Solid ink (it stays solid over the translucent glass), drawn into the DIB directly.
void DrawGlassSheen(HDC hdc, const RECT& r, int radius, COLORREF base = RGB(14,22,40), COLORREF light = RGB(150,186,244))
{
    int width = 0, height = 0;
    uint32_t* px = DibPixels(hdc, width, height);
    if (!px) return;
    POINT org{};
    GetViewportOrgEx(hdc, &org);
    const int y = r.top + 1 + org.y, x0 = r.left + radius + org.x, x1 = r.right - radius + org.x;
    if (y < 0 || y >= height || x1 <= x0) return;
    for (int x = std::max(0, x0); x < std::min(width, x1); x++)
    {
        const float t = (x - x0) / (float)std::max(1, x1 - x0 - 1);
        const int k = (int)std::lround(std::sin(t * 3.14159265f) * 70);
        const COLORREF c = MixRgb(base, light, k);
        px[(size_t)y * width + x] = ((uint32_t)GetRValue(c) << 16) | ((uint32_t)GetGValue(c) << 8) | GetBValue(c);
    }
}

// The four-pointed star of the OriginX mark (filled), centre (cx, cy), `u` from tip to tip.
void DrawBrandStar(HDC hdc, float cx, float cy, float u, COLORREF color)
{
    float xs[8], ys[8];
    for (int i = 0; i < 8; i++)
    {
        const float a = i * 3.14159265f / 4 - 3.14159265f / 2, r = (i % 2 ? 0.17f : 0.5f) * u;
        xs[i] = cx + r * std::cos(a);
        ys[i] = cy + r * std::sin(a);
    }
    FillPolygonSmooth(hdc, xs, ys, 8, color);
}

// Magnifying glass (search box).
void DrawSearchIcon(HDC hdc, float cx, float cy, float u, COLORREF color)
{
    std::vector<float> xs, ys;
    for (int i = 0; i <= 28; i++)
    {
        const float a = 2 * 3.14159265f * i / 28;
        xs.push_back(cx - 0.08f * u + 0.3f * u * std::cos(a));
        ys.push_back(cy - 0.08f * u + 0.3f * u * std::sin(a));
    }
    HomeStroke(hdc, xs, ys, false, std::max(1.5f, u * 0.09f), color);
    DrawLineSmooth(hdc, cx + 0.15f * u, cy + 0.15f * u, cx + 0.42f * u, cy + 0.42f * u, std::max(1.6f, u * 0.1f), color);
}

// Small spaced-out capitals (section labels: MENU, TOOLS, a page's kicker).
void DrawCaps(HDC hdc, int x, int y, const std::wstring& text, COLORREF color, int size, int tracking)
{
    FontStyle caps(FW_BOLD, hdc, std::max(1, tracking));
    DrawTextSimple(hdc, x, y, text, color, size);
}

// A switch: a fully round pill track with a round knob (the knob slides right and the track lights up when on).
// Both are glass boxes, so OverlayAlpha smooths their edges (no stair steps).
// `onAccentRow` is kept for callers that draw it on an accent surface: the track is then the lighter accent.
// The switches slide (2026-11-03 user report: they jumped): each one, known by where it is drawn, eases its knob and
// colour toward the new state over ~120 ms; while any is moving the menu repaints every frame (switchAnimUntil).
// 2026-12-01 (author, test144): a page change (Visual -> HUD) slid a switch from the card that was there before; and
// the slide felt jerky (it jumped a third of the way in the first frame). Now each slide is a 180 ms ease-in-out
// from where it was, and a different page (or scroll) starts with every switch at rest.
struct SwitchMotion { float from = 0, p = 0, target = 0; ULONGLONG start = 0, at = 0; };
std::map<std::pair<int, int>, SwitchMotion> switchMotions;
ULONGLONG switchAnimUntil = 0;
extern int glassRowScroll;
constexpr float kSwitchSlideMs = 180.0f;

// `module`: whose switch it is (>= 0), in the list where the cards move about; -1 = known by its place.
float SwitchProgress(const RECT& r, bool on, int module)
{
    const float target = on ? 1.0f : 0.0f;
    if (scrollStripDrawing) return target;
    const ULONGLONG now = GetTickCount64();
    // What page is shown: switches of another page are other switches, even where they sit at the same place.
    static long long lastPage = -1;
    const long long page = (long long)modsTab | ((long long)selectedCategory << 4) | ((long long)detailFeature << 12) |
                           ((long long)(featureScrollRow & 0xFFFF) << 24) | ((long long)(glassRowScroll & 0xFFFF) << 40);
    if (page != lastPage) { lastPage = page; switchMotions.clear(); }
    if (switchMotions.size() > 512) switchMotions.clear();
    auto [it, fresh] = switchMotions.try_emplace(module >= 0 ? std::pair<int, int>{INT_MIN, module} : std::pair<int, int>{r.left, r.top});
    SwitchMotion& m = it->second;
    // A switch not drawn for a while (another page, scrolled) shows its state at once.
    if (fresh || now - m.at > 250) { m.p = m.from = m.target = target; m.start = now; }
    else if (target != m.target) { m.from = m.p; m.target = target; m.start = now; }
    if (m.p != m.target) {
        const float t = std::clamp((now - m.start) / kSwitchSlideMs, 0.0f, 1.0f);
        const float e = t * t * (3.0f - 2.0f * t);   // ease in and out
        m.p = t >= 1.0f ? m.target : m.from + (m.target - m.from) * e;
    }
    m.at = now;
    if (m.p != m.target) switchAnimUntil = now + 40;
    return m.p;
}

// A smooth pill (round ends, anti-aliased) filled with a left-to-right gradient, painted straight into the back buffer
// so the colour changes pixel by pixel. Logical, fractional coordinates. Returns false when there is no back buffer.
bool FillPillSmooth(HDC hdc, float x0, float y0, float x1, float y1, COLORREF left, COLORREF right)
{
    int width = 0, height = 0;
    uint32_t* px = DibPixels(hdc, width, height);
    if (!px || x1 <= x0 || y1 <= y0) return false;
    POINT o{0, 0};
    LPtoDP(hdc, &o, 1);
    x0 += o.x; x1 += o.x; y0 += o.y; y1 += o.y;
    const float r = std::min(y1 - y0, x1 - x0) / 2, cy = (y0 + y1) / 2, ax = x0 + r, bx = x1 - r;
    constexpr int kSub = 4;
    for (int y = (int)std::floor(y0); y < (int)std::ceil(y1); y++)
        for (int x = (int)std::floor(x0); x < (int)std::ceil(x1); x++)
        {
            int inside = 0;
            for (int sy = 0; sy < kSub; sy++)
                for (int sx = 0; sx < kSub; sx++)
                {
                    const float qx = x + (sx + 0.5f) / kSub, qy = y + (sy + 0.5f) / kSub;
                    const float ex = qx - std::clamp(qx, ax, bx), ey = qy - cy;
                    if (ex * ex + ey * ey <= r * r) inside++;
                }
            const int k = (int)std::lround(100.0f * std::clamp((x + 0.5f - x0) / (x1 - x0), 0.0f, 1.0f));
            BlendPixel(px, width, height, x, y, MixRgb(left, right, k), inside * 255 / (kSub * kSub));
        }
    return true;
}

// A pill filled with a left-to-right gradient: smooth pixels when the back buffer is there, glass strips otherwise.
void GlassPillGradient(HDC hdc, const RECT& r, COLORREF left, COLORREF right)
{
    using namespace OverlayAlpha;
    const int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0) return;
    if (FillPillSmooth(hdc, (float)r.left, (float)r.top, (float)r.right, (float)r.bottom, left, right)) return;
    const int end = std::min(h / 2, w / 2), inner = w - 2 * end;
    const auto at = [&](int x) { return MixRgb(left, right, (int)std::lround(100.0f * (x - r.left + 0.5f) / w)); };
    GlassBox(hdc, RECT{r.left, r.top, r.left + end, r.bottom}, end, at(r.left), 255, Corners(Round, Square, Round, Square));
    GlassBox(hdc, RECT{r.right - end, r.top, r.right, r.bottom}, end, at(r.right - 1), 255, Corners(Square, Round, Square, Round));
    for (LONG x = r.left + end; x < r.left + end + inner; x += 2)
        GlassBox(hdc, RECT{x, r.top, std::min<LONG>(x + 2, r.left + end + inner), r.bottom}, 0, at((int)x + 1), 255, Corners(Square, Square, Square, Square));
}

// The switch (2026-12-04 author request: prettier, like the lit frames). On: a track lit from the left (light accent
// fading into the accent) with a light rim and a white knob. Off: a dark track with a faint
// accent outline and a pale knob. `onAccentRow` is kept for callers; the lit track reads on every background.
void DrawGlassSwitch(HDC hdc, const RECT& r, bool on, const GlassColors& c, bool onAccentRow, int module)
{
    (void)onAccentRow;
    const int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0) return;
    const float p = SwitchProgress(r, on, module);
    const int k = (int)std::lround(p * 100);
    const COLORREF A = GlassAccent();
    const COLORREF offFill = MixRgb(c.track, RGB(0,0,0), 22), offEdge = MixRgb(c.track, LitFaded(), 30);
    const COLORREF edge = MixRgb(offEdge, MixRgb(A, RGB(255,255,255), 45), k);
    // Lit from the left: a clearly lighter accent on the left, a deeper accent on the right.
    const COLORREF left = MixRgb(offFill, MixRgb(A, RGB(255,255,255), 42), k), right = MixRgb(offFill, MixRgb(A, RGB(0,0,0), 18), k);
    const float rim = std::max(1.0f, h / 18.0f);
    GlassPillGradient(hdc, r, edge, MixRgb(edge, right, 40));
    GlassPillGradient(hdc, RECT{(LONG)std::lround(r.left + rim), (LONG)std::lround(r.top + rim), (LONG)std::lround(r.right - rim), (LONG)std::lround(r.bottom - rim)}, left, right);
    const float pad = std::max(2.0f, h / 8.0f), knob = h - 2 * pad;
    if (knob <= 0) return;
    const float cy = r.top + h / 2.0f, kl = r.left + pad + knob / 2, kr = r.right - pad - knob / 2, kx = kl + (kr - kl) * p;
    const COLORREF knobColor = MixRgb(RGB(196,208,232), RGB(255,255,255), k);
    // A soft darker ring under the knob so it sits on the track, then the knob.
    const COLORREF under = MixRgb(left, right, (int)std::lround(100 * p));
    DrawLineSmooth(hdc, kx, cy + 0.5f, kx, cy + 0.5f, knob + 2.0f, MixRgb(under, RGB(0,0,0), 30));
    DrawLineSmooth(hdc, kx, cy, kx, cy, knob, knobColor);
}

// The parts every page shares: the panel (a soft shadow, a light rim, the glass) and the top bar: the OriginX mark,
// the page switcher (`current` chosen), light / dark and close. The search box belongs to the Modules page.
void DrawGlassFrame(HDC hdc, const GlassLayout& g, const GlassColors& c, GlassRail current)
{
    const RECT panel{g.x, g.y, g.x + g.w, g.y + g.h};
    const int radius = g.L(kPanelRadius);

    // Drop shadow (Settings: its strength): thin rings of dark glass, fading out, mostly under the panel.
    const int rim = std::max(1, g.L(1));
    const RECT inside = PanelInside(panel, radius, rim);
    if (glassShadow > 0)
    {
        constexpr int kRings = 12;
        for (int k = 0; k < kRings; k++)
        {
            const float f = (k + 1) / (float)kRings;
            const int grow = g.L(1.6f * (kRings - k)), drop = g.L(12);
            const int alpha = (int)(glassShadow * 0.9f * f * f);
            GlassBox(hdc, RECT{panel.left - grow, panel.top - grow / 2 + drop, panel.right + grow, panel.bottom + grow + drop},
                     radius + grow, RGB(0,0,1 + k), (uint8_t)std::clamp(alpha, 1, 255), OverlayAlpha::AllRound, &inside);
        }
    }
    menuVeilRect = panel;
    GlassBox(hdc, panel, radius, c.border, c.borderA, OverlayAlpha::AllRound, &inside);
    GlassBox(hdc, RECT{panel.left + rim, panel.top + rim, panel.right - rim, panel.bottom - rim}, radius - rim, c.panel, c.panelA);
    DrawGlassSheen(hdc, panel, radius, AddRgb(c.panel, 3, 3, 4), MixRgb(c.panel, RGB(170,200,250), 75));

    // The sidebar: darker glass on the left, a hairline at its edge.
    {
        using namespace OverlayAlpha;
        const RECT side{panel.left + rim, panel.top + rim, g.x + g.L(kSideW), panel.bottom - rim};
        const COLORREF tint = glassDark ? MixRgb(c.panel, RGB(0,0,0), 16) : AddRgb(c.panel, -8, -7, -4);
        GlassBox(hdc, side, radius - rim, tint, glassDark ? 250 : c.panelA, Corners(Round, Square, Round, Square));
        HBRUSH line = CreateSolidBrush(c.line);
        const RECT hair{side.right, panel.top + rim, side.right + std::max(1, g.L(1)), panel.bottom - rim};
        FillRect(hdc, &hair, line);
        DeleteObject(line);
    }

    // The mark and the name.
    {
        const int logo = g.L(22), mid = g.y + g.L(36);
        if (!DrawLogo(hdc, g.x + g.L(20), mid - logo / 2, logo))
            DrawBrandStar(hdc, g.x + g.L(20) + logo / 2.0f, (float)mid, (float)logo, GlassAccent());
        FontStyle bold(FW_BOLD);
        const int size = std::max(13, g.L(17));
        DrawTextSimple(hdc, g.x + g.L(20 + 30), mid - TextMiddle(hdc, size), L"OriginX", c.text, size);
    }

    // Search (every page; it searches the modules).
    {
        const RECT r = GlassSearchRect(g);
        const bool typing = searchActive && current == GlassRail::Mods && !GlassHasBack();
        if (typing)
            GlassRingBox(hdc, r, g.L(10), c.sel, c.selA, GlassAccent(), kGlassAccentAlpha, std::max(1, g.L(1.2f)), OverlayAlpha::AllRound);
        else
            GlassRingBox(hdc, r, g.L(10), c.chip, c.chipA, c.line, 255, std::max(1, g.L(0.8f)), OverlayAlpha::AllRound);
        const int mid = (r.top + r.bottom) / 2;
        DrawSearchIcon(hdc, r.left + g.L(16), (float)mid, (float)g.L(13), typing ? GlassAccent() : c.muted);
        const int size = std::max(12, g.L(12));
        FontStyle semi(FW_SEMIBOLD);
        if (searchQuery.empty() && !typing)
            DrawTextSimple(hdc, r.left + g.L(32), mid - TextMiddle(hdc, size), L"Search", c.muted, size);
        else
            DrawTextSimple(hdc, r.left + g.L(32), mid - TextMiddle(hdc, size), searchQuery + ImeTail(typing), c.text, size);
    }

    // The pages, one under another: the chosen one filled, with an accent bar at the sidebar's edge.
    {
        const int size = std::max(12, g.L(12.5f));
        for (int k = 0; k < 4; k++)
        {
            const int i = (int)kRailOrder[k];
            const RECT r = GlassRailRect(g, i);
            const bool chosen = i == (int)current;
            const int mid = (r.top + r.bottom) / 2;
            if (chosen)   // a lit frame over the sidebar's glass (2026-12-03 design)
                GlassLitFrame(hdc, r, g.L(10), MixRgb(c.panel, RGB(0,0,0), 16), 250, 30, 3, g.L(1000) / 1000.0f);
            const COLORREF ink = chosen ? c.text : c.icon;
            const float ix = (float)(r.left + g.L(19)), u = (float)g.L(15);
            switch (kRailOrder[k])
            {
            case GlassRail::Mods:     DrawGlassIcon(hdc, GlassIcon::Puzzle, ix, (float)mid, u, ink); break;
            case GlassRail::Closet:   DrawHomeIcon(hdc, HomeItem::Closet, ix, mid - u * 0.1f, u, ink); break;
            case GlassRail::Presets:  DrawGlassIcon(hdc, GlassIcon::Save, ix, (float)mid, u * 0.95f, ink); break;
            default:                  DrawHomeIcon(hdc, HomeItem::Settings, ix, (float)mid, u * 1.1f, ink); break;
            }
            FontStyle weight(chosen ? FW_BOLD : FW_SEMIBOLD);
            DrawTextSimple(hdc, r.left + g.L(38), mid - TextMiddle(hdc, size), kRailNames[k], ink, size);
        }
    }

    // Close.
    {
        const RECT r = GlassCloseRect(g);
        GlassRingBox(hdc, r, g.L(9), c.chip, c.chipA, c.line, 255, std::max(1, g.L(0.8f)), OverlayAlpha::AllRound);
        DrawGlassIcon(hdc, GlassIcon::Close, (r.left + r.right) / 2.0f, (r.top + r.bottom) / 2.0f, (float)g.L(11), c.icon);
    }
    if (GlassHasBack())
    {
        const RECT r = GlassBackRect(g);
        GlassRingBox(hdc, r, g.L(8), c.chip, c.chipA, c.line, 255, std::max(1, g.L(0.8f)), OverlayAlpha::AllRound);
        DrawGlassIcon(hdc, GlassIcon::Back, (r.left + r.right) / 2.0f, (r.top + r.bottom) / 2.0f, (float)g.L(12), c.icon);
    }
}

// A page's title at the top of the page area. A module's page instead has the back button, "Modules / <tab>" and the name.
void DrawGlassTitle(HDC hdc, const GlassLayout& g, const GlassColors& c, const std::wstring& title)
{
    if (GlassHasBack())
    {
        // 2026-12-17 design: back button, "Modules / VISUAL" over the module's name; no ON / OFF here.
        const RECT back = GlassBackRect(g);
        GlassBox(hdc, back, g.L(10), c.fill, c.fillA);
        DrawGlassIcon(hdc, GlassIcon::Back, (back.left + back.right) / 2.0f, (back.top + back.bottom) / 2.0f, (float)g.L(12), c.muted);
        const int x = back.right + g.L(14), small = std::max(12, g.L(12)), big = std::max(16, g.L(22));
        {
            FontStyle semi(FW_SEMIBOLD);
            const std::wstring crumb = std::wstring(Lang::T(L"モジュール", L"Modules")) + L" / " + kModsTabNames[(int)ModsTabOf(detailFeature)];
            DrawTextSimple(hdc, x, back.top + g.L(2), crumb, c.muted, small);
        }
        FontStyle bold(FW_BOLD);
        DrawTextSimple(hdc, x, back.bottom - g.L(2) - TextMiddle(hdc, big) * 2 + g.L(4), title, c.text, big);
        return;
    }
    DrawDawnTitle(hdc, g, c, title);
}

// A scrollbar at the panel's right edge: `first` of `count` positions shown, `shown` at a time (a thumb only).
void DrawGlassScrollbar(HDC hdc, const GlassLayout& g, const GlassColors& c, float top, float height, int first, int count, int shown)
{
    if (count <= shown || count <= 0) return;
    const RECT track = g.R(glassSidePanel ? glassMainR + 16 : kGlassW - 12, top, 3, height);
    const int th = track.bottom - track.top, thumb = std::max(g.L(24), th * shown / count);
    const int y = track.top + (th - thumb) * first / std::max(1, count - shown);
    const int w = track.right - track.left;
    DrawRoundBox(hdc, track.left, y, w - 1, thumb - 1, w / 2, MixRgb(c.panel, c.text, 28));
}

int ModsTabCount(ModsTab tab)
{
    int n = 0;
    for (int i = 0; i < kFeatureCount; i++)
    {
        const DetailFeature f = kFeatureList[i];
        if (f == DetailFeature::MenuOpen || f == DetailFeature::FrameGen) continue;
        n += tab == ModsTab::Quick || ModsTabOf(f) == tab;
    }
    return n;
}

// A module's name on its tile: the long ones shortened (the page keeps the full name).
std::wstring CardTitle(DetailFeature f)
{
    switch (f)
    {
    case DetailFeature::Nametag:         return L"Nametag";
    case DetailFeature::Resources:       return L"Resources";
    case DetailFeature::PartyAutoAccept: return L"Party Accept";
    default:                             return FeatureTitle(f);
    }
}

// ---- The module list (2026-12-16 design, docs/superpowers/specs/2026-12-16-modules-beam-design.md) ----
// One rounded window with a blue line along its top. Top: the OriginX mark and name, the category tabs (ALL first)
// and the search box. Middle: the modules as tiles in three columns (name, key, ON / OFF; on = a blue bar and tint
// on the left). Hover: a blue outline, a pin star and "SETTINGS ›". Bottom: HUD, SKINS, PRESETS, SETTINGS.
// Left click toggles, right click opens the module's settings, the star pins (pinned modules come first).
// 2026-12-17 user: names were hard to read, and the hover's SETTINGS › sat where ON / OFF was, so a toggle opened
// the settings. Now nothing moves on hover: star (pin) left, gear (settings) and switch right, bigger text.
// listStyle 0: three columns; 1: two wider columns.
int kListCols = 3, kListRows = 7;
float kTileH = 64, kTilePitch = 76;
// 2026-12-17 design (dawn sky): the rail on the left (72 wide), the page right of it.
constexpr float kRailW = 72, kModX = 96, kModR = kGlassW - 24, kModTop = 136, kTileGap = 12;
int modsHover = -1;   // tile under the mouse (position in GlassFeatures), -1 = none
// Page changes inside the menu animate (2026-12-17 design): when the page changed and which way it moves
// (1: into a module's page, -1: back to the list, 0: a rail page, faded in).
ULONGLONG menuPageChangedAt = 0;
int menuPageDir = 0;
extern ULONGLONG homeAnimUntil;
void NoteMenuPageChange(int dir = 0) { menuPageChangedAt = GetTickCount64(); menuPageDir = dir; }
// 0..1 of the page change (eased); asks for repaints while it runs.
float MenuPageT(float ms)
{
    const ULONGLONG now = GetTickCount64();
    float t = menuAnimation ? std::min(1.0f, (now - menuPageChangedAt) / ms) : 1.0f;
    if (t < 1) homeAnimUntil = now + 40;
    return 1 - (1 - t) * (1 - t) * (1 - t);
}

// Tabs: "ALL 30" ... in one track at the page's top left.
int ModsTabCount(ModsTab tab);
RECT ListTabRect(const GlassLayout& g, int i)
{
    HDC dc = CreateCompatibleDC(nullptr);
    int x = g.x + g.L(kModX + 4), w = 0;
    const int size = std::max(12, g.L(13));
    for (int k = 0; k < kModsTabCount && dc; k++)
    {
        FontStyle semi(FW_SEMIBOLD);
        const int width = TextWidth(dc, kModsTabNames[k], size) + g.L(6) + TextWidth(dc, std::to_wstring(ModsTabCount((ModsTab)k)), std::max(12, g.L(12))) + g.L(28);
        if (k == i) { w = width; break; }
        x += width + g.L(2);
    }
    if (dc) DeleteDC(dc);
    return RECT{x, g.y + g.L(76), x + w, g.y + g.L(104)};
}
RECT ListSearchRect(const GlassLayout& g) { return g.R(kModR - 240, 72, 240, 36); }
RECT ListSearchClearRect(const GlassLayout& g) { return g.R(kModR - 34, 74, 30, 32); }

// Pinned modules come first (GlassFeatures sorts them); a thin line and a little space split them from the rest.
int ListPinnedCount()
{
    if (!searchQuery.empty()) return 0;
    int n = 0;
    for (DetailFeature f : GlassFeatures()) n += FeaturePinned(f) ? 1 : 0;
    return n;
}
int ListRowOf(int pos, int pinned)
{
    if (pinned <= 0 || pinned >= (int)GlassFeatures().size()) return pos / kListCols;
    return pos < pinned ? pos / kListCols : (pinned + kListCols - 1) / kListCols + (pos - pinned) / kListCols;
}
int ListRowCount()
{
    const int n = (int)GlassFeatures().size(), pinned = ListPinnedCount();
    return n == 0 ? 0 : ListRowOf(n - 1, pinned) + 1;
}
constexpr float kListBottom = kGlassH - 16, kPinGap = 14;
// The list's visible band: from under the hairline below the tabs to kListBottom; rows cut by its edges
// fade out over these bands (DrawGlassMods).
constexpr float kTilesTop = 124, kListTopFade = kModTop - kTilesTop - 1, kListBottomFade = 13;
// The row the list shows at its top (fractional while it scrolls).
float ListScrollPos()
{
    return menuScroll.page == ScrollPage::List ? (float)menuScroll.spring.x : (float)featureScrollRow;
}
int ListShownRows();
void ClampListScroll();
bool ListPointInView(const GlassLayout& g, int, int my);
// The list's bottom edge: a fade band under the last whole row, so at rest no part of the next row shows.
CardMotion cardMotion;   // the cards on their way after a star was pressed (CardMotion.h), in pixels of the panel
float ListViewBottom()
{
    const float rest = kModTop + ListShownRows() * kTilePitch - kTileGap + (ListPinnedCount() > 0 ? kPinGap : 0) + kListBottomFade;
    return cardMotion.At(CardMotion::kBottom, {0, rest}, ToastClockMs()).y;
}
RECT ListTileRectAt(const GlassLayout& g, int pos, float y);   // at height y of the panel
// Where the tile belongs, in the list's view or not.
RECT ListTileRestRect(const GlassLayout& g, int pos)
{
    const int pinned = ListPinnedCount();
    const bool after = pinned > 0 && pos >= pinned && pinned < (int)GlassFeatures().size();
    // On whole pixels counted from the list's first row, like the moving strip (SmoothScroll.h): nothing jumps when it stops.
    RECT t = ListTileRectAt(g, pos, 0);
    OffsetRect(&t, 0, g.L(kModTop) + g.L(ListRowOf(pos, pinned) * kTilePitch + (after ? kPinGap : 0)) -
                      (int)std::lround(SmoothScroll::RowPx(ListScrollPos(), kTilePitch * g.s)));
    return t;
}
// The whole tile where it is now, even where the list's edges cut it (drawing); clicks go through ListPointInView too.
RECT ListTileRect(const GlassLayout& g, int pos)
{
    RECT t = ListTileRestRect(g, pos);
    const CardMotion::Place rest{(float)(t.left - g.x), (float)(t.top - g.y)};
    const CardMotion::Place at = cardMotion.At((int)GlassFeatures()[pos], rest, ToastClockMs());
    OffsetRect(&t, (int)std::lround(at.x - rest.x), (int)std::lround(at.y - rest.y));
    if (t.bottom <= g.y + g.L(kTilesTop) || t.top >= g.y + g.L(ListViewBottom())) return RECT{0, 0, 0, 0};
    return t;
}
// The line under the starred cards, in units of the panel. False = there is none.
bool ListPinLineRest(float& y)
{
    const int pinned = ListPinnedCount();
    if (pinned <= 0 || pinned >= (int)GlassFeatures().size()) return false;
    y = kModTop + ((pinned + kListCols - 1) / kListCols - ListScrollPos()) * kTilePitch - kTileGap / 2 + kPinGap / 2;
    return true;
}
bool ListPinLine(float& y)
{
    if (!ListPinLineRest(y)) return false;
    const double now = ToastClockMs();
    if (cardMotion.Moving(now) && !cardMotion.Known(CardMotion::kLine)) return false;   // it comes when the cards have made room
    y = cardMotion.At(CardMotion::kLine, {0, y}, now).y;
    return true;
}
// The star of `f` was pressed: it lights up in its place, then every card slides to its new one.
void TogglePinMoving(DetailFeature f)
{
    const GlassLayout g = GetGlassLayout();
    const double now = ToastClockMs();
    std::map<int, CardMotion::Place> from;
    const std::vector<DetailFeature> before = GlassFeatures();
    for (int pos = 0; pos < (int)before.size(); pos++)
    {
        const RECT t = ListTileRestRect(g, pos);
        from[(int)before[pos]] = cardMotion.At((int)before[pos], {(float)(t.left - g.x), (float)(t.top - g.y)}, now);
    }
    float line = 0;
    if (ListPinLine(line)) from[CardMotion::kLine] = {0, line};
    from[CardMotion::kBottom] = {0, ListViewBottom()};
    StopMenuScroll();
    TogglePin(f);
    ClampListScroll();
    if (!menuAnimation) return;
    cardMotion.Start(now, (int)f, std::move(from));
    switchAnimUntil = GetTickCount64() + (ULONGLONG)(CardMotion::kHoldMs + CardMotion::kMoveMs) + 40;   // every frame until they are there
}
// The tile under the mouse (its place in GlassFeatures), -1 = none. The one that slides on top comes first.
int ListTileAt(const GlassLayout& g, int mx, int my)
{
    if (!ListPointInView(g, mx, my)) return -1;
    const std::vector<DetailFeature>& list = GlassFeatures();
    const int lifted = cardMotion.Lifted(ToastClockMs());
    int hit = -1;
    for (int pos = 0; pos < (int)list.size(); pos++)
        if (ContainsPoint(ListTileRect(g, pos), mx, my)) { if ((int)list[pos] == lifted) return pos; if (hit < 0) hit = pos; }
    return hit;
}
RECT ListTileRectAt(const GlassLayout& g, int pos, float y)
{
    const int pinned = ListPinnedCount();
    const int col = pinned > 0 && pos >= pinned ? (pos - pinned) % kListCols : pos % kListCols;
    const float w = (kModR - kModX - (kListCols - 1) * kTileGap) / kListCols;
    return g.R(kModX + col * (w + kTileGap), y, w, kTileH);
}
// A tile's fixed controls, from the right: the switch, the star (pin), the gear (settings).
RECT ListSwitchRect(const GlassLayout& g, const RECT& tile)
{
    const int w = g.L(34), h = g.L(19), mid = (tile.top + tile.bottom) / 2;
    return RECT{tile.right - g.L(16) - w, mid - h / 2, tile.right - g.L(16), mid - h / 2 + h};
}
RECT ListPinRect(const GlassLayout& g, const RECT& tile)
{
    const RECT sw = ListSwitchRect(g, tile);
    const int s = g.L(24), mid = (tile.top + tile.bottom) / 2;
    return RECT{sw.left - g.L(8) - s, mid - s / 2, sw.left - g.L(8), mid - s / 2 + s};
}
RECT ListSettingsRect(const GlassLayout& g, const RECT& tile)
{
    const RECT pin = ListPinRect(g, tile);
    const int s = g.L(24), mid = (tile.top + tile.bottom) / 2;
    return RECT{pin.left - g.L(4) - s, mid - s / 2, pin.left - g.L(4), mid - s / 2 + s};
}
// The rail: Modules, Skins, HUD, then (under a hairline) Settings.
constexpr int kRailItems = 4;
// A page's name: the same in the bar and on the home screen.
const wchar_t* RailName(int i)
{
    return i == 0 ? Lang::T(L"モジュール", L"Modules") : i == 1 ? Lang::T(L"スキン", L"Skins") : i == 2 ? L"HUD" : Lang::T(L"設定", L"Settings");
}
RECT ListBarRect(const GlassLayout& g, int i)
{
    return g.R(6, 18 + i * 70.0f + (i == 3 ? 17 : 0), kRailW - 12, 62);
}

bool ListPointInView(const GlassLayout& g, int, int my) { return my >= g.y + g.L(kTilesTop) && my < g.y + g.L(ListViewBottom()); }
int ListShownRows() { return (int)((kListBottom - kModTop - (ListPinnedCount() > 0 ? kPinGap : 0) + kTileGap) / kTilePitch); }
void ClampListScroll()
{
    featureScrollRow = std::clamp(featureScrollRow, 0, std::max(0, ListRowCount() - ListShownRows()));
}

void DrawListStar(HDC hdc, float cx, float cy, float r, COLORREF color, bool filled)
{
    POINT pts[10];
    for (int k = 0; k < 10; k++)
    {
        const float a = -1.5707963f + k * 0.6283185f, rr = (k % 2) ? r * 0.45f : r;
        pts[k] = POINT{(LONG)std::lround(cx + rr * std::cos(a)), (LONG)std::lround(cy + rr * std::sin(a))};
    }
    if (filled)
    {
        HBRUSH b = CreateSolidBrush(color);
        HPEN pen = CreatePen(PS_SOLID, 1, color);
        HGDIOBJ ob = SelectObject(hdc, b), op = SelectObject(hdc, pen);
        Polygon(hdc, pts, 10);
        SelectObject(hdc, ob); SelectObject(hdc, op);
        DeleteObject(b); DeleteObject(pen);
    }
    else
        for (int k = 0; k < 10; k++)
            DrawLineSmooth(hdc, (float)pts[k].x, (float)pts[k].y, (float)pts[(k + 1) % 10].x, (float)pts[(k + 1) % 10].y,
                           std::max(1.0f, r * 0.14f), color);
}

// The module list's window: the panel, its blue top line, the mark and "OriginX" (the Skins page has it too).
bool HandleListBarClick(const GlassLayout& g, int mx, int my)
{
    for (int i = 0; i < kRailItems; i++)
        if (ContainsPoint(ListBarRect(g, i), mx, my))
        {
            waitingForShortcut = false;
            partyAddingPlayer = false;
            modsHover = -1;
            searchActive = false;
            switch (i)
            {
            case 0:  selectedCategory = MenuCategory::Feature; detailFeature = DetailFeature::None; break;
            case 1:  selectedCategory = MenuCategory::Closet; break;
            case 2:  OpenHudEditor(); break;
            default: selectedCategory = MenuCategory::Settings; presetStatus.clear(); break;
            }
            NoteMenuPageChange();
            return true;
        }
    if (ContainsPoint(GlassCloseRect(GetGlassLayout()), mx, my)) { CloseMenu(); return true; }
    return false;
}

// The rail's icons (centre cx, cy; size u).
void DrawRailIcon(HDC hdc, int i, float cx, float cy, float u, COLORREF ink)
{
    const float w = std::max(1.2f, u * 0.09f);
    switch (i)
    {
    case 0:   // four rounded squares
        for (int k = 0; k < 4; k++)
        {
            const float a = u * 0.36f, gap = u * 0.16f;
            const float x = k % 2 ? cx + gap / 2 : cx - gap / 2 - a, y = k / 2 ? cy + gap / 2 : cy - gap / 2 - a;
            DrawLineSmooth(hdc, x, y, x + a, y, w, ink); DrawLineSmooth(hdc, x + a, y, x + a, y + a, w, ink);
            DrawLineSmooth(hdc, x + a, y + a, x, y + a, w, ink); DrawLineSmooth(hdc, x, y + a, x, y, w, ink);
        }
        break;
    case 1: DrawHomeIcon(hdc, HomeItem::Closet, cx, cy - u * 0.08f, u, ink); break;
    case 2:   // a cross of arrows (move)
    {
        const float r = u * 0.5f, h = u * 0.16f;
        DrawLineSmooth(hdc, cx - r, cy, cx + r, cy, w, ink);
        DrawLineSmooth(hdc, cx, cy - r, cx, cy + r, w, ink);
        const float tips[4][4] = {{-r, 0, 1, 0}, {r, 0, -1, 0}, {0, -r, 0, 1}, {0, r, 0, -1}};
        for (const auto& t : tips)
        {
            const float x = cx + t[0], y = cy + t[1];
            DrawLineSmooth(hdc, x, y, x + t[2] * h + t[3] * h, y + t[3] * h + t[2] * h, w, ink);
            DrawLineSmooth(hdc, x, y, x + t[2] * h - t[3] * h, y + t[3] * h - t[2] * h, w, ink);
        }
        break;
    }
    default: DrawHomeIcon(hdc, HomeItem::Settings, cx, cy, u * 1.05f, ink); break;
    }
}

// Which rail item is the page shown: 0 Modules, 1 Skins, 3 Settings.
int CurrentRailItem()
{
    if (selectedCategory == MenuCategory::Closet) return 1;
    if (selectedCategory == MenuCategory::Settings || selectedCategory == MenuCategory::Presets) return 3;
    return 0;
}

// The menu's window (2026-12-17 design, docs/superpowers/specs/2026-12-17-menu-redesign-design.md): one opaque
// navy panel, the rail joined on its left (Modules, Skins, HUD, Settings, each with its name under it), the close
// button at the top right.
void DrawListFrame(HDC hdc, const GlassLayout& g, const GlassColors& c)
{
    const COLORREF accent = GlassAccent();
    const RECT panel{g.x, g.y, g.x + g.w, g.y + g.h};
    const int radius = g.L(16), rim = std::max(1, g.L(1));
    const RECT inside = PanelInside(panel, radius, rim);
    if (glassShadow > 0)
    {
        constexpr int kRings = 10;
        for (int k = 0; k < kRings; k++)
        {
            const float f = (k + 1) / (float)kRings;
            const int grow = g.L(1.6f * (kRings - k)), drop = g.L(10);
            const int alpha = (int)(glassShadow * 0.8f * f * f);
            GlassBox(hdc, RECT{panel.left - grow, panel.top - grow / 2 + drop, panel.right + grow, panel.bottom + grow + drop},
                     radius + grow, RGB(0,0,1 + k), (uint8_t)std::clamp(alpha, 1, 255), OverlayAlpha::AllRound, &inside);
        }
    }
    menuVeilRect = panel;
    GlassBox(hdc, panel, radius, c.border, c.borderA, OverlayAlpha::AllRound, &inside);
    GlassBox(hdc, RECT{panel.left + rim, panel.top + rim, panel.right - rim, panel.bottom - rim}, radius - rim, c.panel, c.panelA);
    {   // the rail: a darker strip, a hairline at its edge
        using namespace OverlayAlpha;
        const RECT rail{panel.left + rim, panel.top + rim, g.x + g.L(kRailW), panel.bottom - rim};
        GlassBox(hdc, rail, radius - rim, c.chip, c.chipA, Corners(Round, Square, Round, Square));
        HBRUSH line = CreateSolidBrush(c.line);
        const RECT hair{rail.right, rail.top, rail.right + rim, rail.bottom};
        FillRect(hdc, &hair, line);
        const RECT r3 = ListBarRect(g, 3);
        const RECT div{g.x + g.L(16), r3.top - g.L(10), g.x + g.L(kRailW - 16), r3.top - g.L(10) + rim};
        FillRect(hdc, &div, line);
        DeleteObject(line);
    }
    const int current = CurrentRailItem();
    for (int i = 0; i < kRailItems; i++)
    {
        const RECT r = ListBarRect(g, i);
        const bool on = i == current;
        if (on)
        {
            GlassBox(hdc, r, g.L(10), MixRgb(c.chip, accent, 10), 255);
            const int bw = std::max(2, g.L(3));
            DrawRoundBox(hdc, g.x + rim, r.top + g.L(12), bw - 1, r.bottom - r.top - g.L(24) - 1, bw / 2, accent);
        }
        const COLORREF ink = on ? accent : c.muted;
        const float cx = (r.left + r.right) / 2.0f;
        DrawRailIcon(hdc, i, cx, r.top + g.L(22), (float)g.L(20), ink);
        FontStyle semi(on ? FW_BOLD : FW_SEMIBOLD);
        DrawTextCentered(hdc, r.left - g.L(4), r.top + g.L(38), r.right - r.left + g.L(8), g.L(18), RailName(i), ink, std::max(11, g.L(11)));
    }
    {   // close
        const RECT r = GlassCloseRect(g);
        DrawGlassIcon(hdc, GlassIcon::Close, (r.left + r.right) / 2.0f, (r.top + r.bottom) / 2.0f, (float)g.L(12), c.muted);
    }
}

// The page's title at its top left (Modules, Skins, Settings).
void DrawDawnTitle(HDC hdc, const GlassLayout& g, const GlassColors& c, const std::wstring& title)
{
    FontStyle bold(FW_BOLD);
    const int size = std::max(16, g.L(22));
    DrawTextSimple(hdc, g.x + g.L(kModX), g.y + g.L(40) - TextMiddle(hdc, size), title, c.text, size);
}

constexpr float kModPlateX = 10, kModPlate = 42;   // the plate under a module's picture

// One module of the list, in its tile `t`.
void DrawModTile(HDC hdc, const GlassLayout& g, const GlassColors& c, const RECT& t, DetailFeature f, bool hover)
{
    const COLORREF accent = GlassAccent();
    const int nameSize = std::max(13, g.L(15));
    const bool hasSwitch = FeatureHasSwitch(f), on = hasSwitch && FeatureEnabled(f);
    const int tr = g.L(10);
    COLORREF fill = on ? c.side : c.fill;
    if (hover) fill = MixRgb(fill, RGB(255,255,255), 5);
    if (MenuSeeThrough())   // a thin edge, or the tile melts into the game
        GlassRingBox(hdc, t, tr, fill, 255, MixRgb(c.panel, RGB(190,210,255), (100 - menuOpacity) * 2 / 3), 255, std::max(1, g.L(1)), OverlayAlpha::AllRound);
    else
        GlassBox(hdc, t, tr, fill, 255);
    if (on)
    {
        const int bw = std::max(2, g.L(3));
        DrawRoundBox(hdc, t.left, t.top + g.L(12), bw - 1, t.bottom - t.top - g.L(24) - 1, bw / 2, accent);
    }
    const int mid = (t.top + t.bottom) / 2;
    const RECT pin = ListPinRect(g, t), gear = ListSettingsRect(g, t), sw = ListSwitchRect(g, t);
    {
        // The picture on its plate. It keeps its size while the panel grows into place.
        const int cx = t.left + g.L(kModPlateX) + g.L(kModPlate) / 2, half = g.L(kModPlate) / 2;
        const RECT plate{cx - half, mid - half, cx + half, mid + half};
        const COLORREF under = on ? MixRgb(c.panel, accent, 20) : MixRgb(fill, RGB(255,255,255), 5);
        GlassRingBox(hdc, plate, g.L(8), under, 255, on ? MixRgb(under, accent, 75) : MixRgb(fill, RGB(190,210,255), 14), 255,
                     std::max(1, g.L(1)), OverlayAlpha::AllRound);
        bool pending = false;
        if (!DrawModulePicture(hdc, f, cx, mid, ModulePictures::PixelSize(g.s / MenuMotion::OpenScale(MenuOpenE())), on, pending) && !pending)
        {
            const int size = std::max(14, g.L(22));   // the game has no such picture: the line icon
            DrawModuleIcon(hdc, f, cx - size / 2, mid - size / 2, size, on ? c.text : c.muted, on ? accent : c.muted);
        }
    }
    {
        FontStyle semi(FW_SEMIBOLD);
        DrawTextSimple(hdc, t.left + g.L(kModPlateX + kModPlate + 11), mid - TextMiddle(hdc, nameSize), CardTitle(f), on ? c.text : c.muted, nameSize);
    }
    const bool pinnedF = FeaturePinned(f);
    DrawHomeIcon(hdc, HomeItem::Settings, (gear.left + gear.right) / 2.0f, (gear.top + gear.bottom) / 2.0f, (float)g.L(15),
                 hover ? c.text : c.muted);
    const float glow = cardMotion.Star((int)f, ToastClockMs());
    DrawListStar(hdc, (pin.left + pin.right) / 2.0f, (pin.top + pin.bottom) / 2.0f + g.L(0.5f), g.L(7.5f) * (1 + 0.35f * glow),
                 MixRgb(pinnedF ? accent : MixRgb(c.muted, fill, 45), RGB(255,255,255), (int)(55 * glow)), pinnedF);
    if (hasSwitch) DrawGlassSwitch(hdc, sw, on, c, true, (int)f);
}

// While the menu is closed: the game's pictures for the module list (and the texture packs' folders) are read before it opens.
void PrepareModulePictures()
{
    static ULONGLONG checkedAt = 0;
    const ULONGLONG now = GetTickCount64();
    if (menuOpen || now - checkedAt < 1000 || MinecraftDataProvider::GameTextureDirectory().empty()) return;
    checkedAt = now;
    const int size = ModulePictures::PixelSize(GetGlassLayout().s / MenuMotion::OpenScale(MenuOpenE()));
    for (const DetailFeature f : kFeatureList)
        if (const ModulePictures::Picture* const p = ModulePictureOf(f))
        {
            bool pending = false;
            std::vector<const ItemIcons::Image*> layers;
            ModulePictureLayers(*p, size, false, pending, layers);
        }
}

void DrawGlassMods(HDC hdc)
{
    const GlassLayout g = GetGlassLayout();
    const GlassColors c = GlassTheme();
    const COLORREF accent = GlassAccent();
    DrawListFrame(hdc, g, c);
    const float fade = MenuPageT(120);
    const int slide = menuPageDir < 0 ? -g.L(24 * (1 - fade)) : 0;
    // Tiles.
    ClampListScroll();
    const std::vector<DetailFeature> list = GlassFeatures();
    if (list.empty())
    {
        const std::wstring text = !searchQuery.empty() ? std::wstring(Lang::T(L"見つかりません", L"No modules found")) : L"";
        FontStyle semi(FW_SEMIBOLD);
        DrawTextSimple(hdc, g.x + g.L(kModX + 2), g.y + g.L(kModTop + 6), text, c.muted, std::max(12, g.L(14)));
    }
    const int pinned = ListPinnedCount();
    if (float y = 0; ListPinLine(y))
    {
        if (y > kTilesTop && y < ListViewBottom())
        {
            HBRUSH line = CreateSolidBrush(c.line);
            const RECT hair{g.x + g.L(kModX), g.y + g.L(y), g.x + g.L(kModR), g.y + g.L(y) + std::max(1, g.L(1))};
            FillRect(hdc, &hair, line);
            DeleteObject(line);
        }
    }
    // Blending toward the panel (the tiles coming in, the list's cut edges) needs a solid panel.
    int pw = 0, ph = 0;
    uint32_t* const px = c.panelA == 255 ? (GdiFlush(), DibPixels(hdc, pw, ph)) : nullptr;
    const uint32_t panelRgb = ((uint32_t)GetRValue(c.panel) << 16) | ((uint32_t)GetGValue(c.panel) << 8) | GetBValue(c.panel);
    const auto blendRows = [&](int left, int right, int top, int bottom, auto keepAt)
    {
        if (!px) return;
        GdiFlush();
        left = std::max(left, 0); right = std::min(right, pw); top = std::max(top, 0); bottom = std::min(bottom, ph);
        for (int y = top; y < bottom; y++)
        {
            const float keep = std::clamp((float)keepAt(y), 0.0f, 1.0f);
            if (keep >= 1) continue;
            const int k = (int)std::lround(keep * 256);
            uint32_t* row = px + (size_t)y * pw;
            for (int x = left; x < right; x++)
            {
                const uint32_t v = row[x] & 0x00FFFFFFu;
                uint32_t out = 0;
                for (int sh = 0; sh < 24; sh += 8)
                {
                    const int a = (int)((v >> sh) & 0xFF), b = (int)((panelRgb >> sh) & 0xFF);
                    out |= (uint32_t)(b + ((a - b) * k >> 8)) << sh;
                }
                row[x] = out;
            }
        }
    };
    // Opening: each visible tile fades in and rises into place, one after another (MenuMotion::TileT).
    // Rows cut by the list's bottom can reach past the panel: keep what is under it (the shadow) and put it back.
    const int under0 = g.y + g.h - std::max(1, g.L(1)), under1 = std::min(ph, g.y + g.h + g.L(kTileH) + 2);
    const int underL = std::max(0, g.x), underR = std::min(pw, g.x + g.w);
    std::vector<uint32_t> under;
    if (px && under1 > under0 && underR > underL)
    {
        GdiFlush();
        for (int y = std::max(0, under0); y < under1; y++)
            under.insert(under.end(), px + (size_t)y * pw + underL, px + (size_t)y * pw + underR);
    }
    const float openMs = MenuOpenMs();
    const bool tilesComing = openMs < MenuMotion::OpenDoneMs(kListRows, kListCols);
    if (tilesComing) homeAnimUntil = GetTickCount64() + 40;
    // The card whose star was pressed slides over the others.
    std::vector<int> order(list.size());
    for (int pos = 0; pos < (int)list.size(); pos++) order[pos] = pos;
    const double cardsNow = ToastClockMs();
    if (cardMotion.Moving(cardsNow))
    {
        std::stable_partition(order.begin(), order.end(), [&, top = cardMotion.Lifted(cardsNow)](int pos) { return (int)list[pos] != top; });
        POINT mouse{};
        if (GetCursorPos(&mouse) && ScreenToClient(overlayWindow, &mouse)) modsHover = ListTileAt(g, mouse.x, mouse.y);
    }
    for (const int pos : order)
    {
        RECT t = ListTileRect(g, pos);
        if (t.right <= t.left) continue;
        if (!px && t.bottom > g.y + g.L(kListBottom)) continue;   // no pixels to put back: only rows inside the panel
        float come = 1;
        if (tilesComing)
        {
            const int vrow = std::max(0, ListRowOf(pos, pinned) - featureScrollRow);
            const int col = pinned > 0 && pos >= pinned ? (pos - pinned) % kListCols : pos % kListCols;
            come = MenuMotion::TileT(openMs, vrow, col);
            if (come <= 0) continue;
        }
        OffsetRect(&t, slide, g.L(MenuMotion::kTileRise * (1 - come)));
        DrawModTile(hdc, g, c, t, list[pos], pos == modsHover);
        if (come < 1) blendRows(t.left, t.right, t.top, t.bottom, [&](int) { return come; });
    }
    // The list's edges: cover what pokes past them, then fade the rows they cut (only while some do).
    {
        HBRUSH fill = CreateSolidBrush(c.panel);
        const int left = g.x + g.L(kModX) - g.L(2), right = g.x + g.L(kModR) + g.L(2);
        if (!under.empty())
        {
            GdiFlush();
            size_t i = 0;
            for (int y = std::max(0, under0); y < under1; y++, i += underR - underL)
                std::copy(under.begin() + i, under.begin() + i + (underR - underL), px + (size_t)y * pw + underL);
        }
        const int top = g.y + g.L(kTilesTop), bottom = g.y + g.L(ListViewBottom());
        const RECT above{left, g.y + g.L(kTilesTop - kTileH - kTileGap), right, top};
        const RECT below{left, bottom, right, g.y + g.h - std::max(1, g.L(1))};
        FillRect(hdc, &above, fill);
        FillRect(hdc, &below, fill);
        DeleteObject(fill);
        const float topF = (float)g.L(kTilesTop), bottomF = (float)g.L(ListViewBottom());
        const float topBand = (float)g.L(kListTopFade), bottomBand = (float)g.L(kListBottomFade);
        blendRows(left, right, top, bottom, [&](int y) { return MenuMotion::EdgeFade((float)(y - g.y) + 0.5f, topF, bottomF, topBand, bottomBand); });
    }
    DrawDawnTitle(hdc, g, c, Lang::T(L"モジュール", L"Modules"));

    // Tabs, in one dark track.
    {
        const RECT first = ListTabRect(g, 0), last = ListTabRect(g, kModsTabCount - 1);
        const int pad = g.L(4);
        GlassBox(hdc, RECT{first.left - pad, first.top - pad, last.right + pad, last.bottom + pad}, g.L(10), c.chip, c.chipA);
    }
    for (int i = 0; i < kModsTabCount; i++)
    {
        const RECT r = ListTabRect(g, i);
        const bool chosen = (int)modsTab == i && searchQuery.empty();
        if (chosen) GlassBox(hdc, r, g.L(8), c.side, c.sideA);
        const int size = std::max(12, g.L(13)), small = std::max(12, g.L(12));
        int w = 0;
        { FontStyle semi(FW_SEMIBOLD); w = TextWidth(hdc, kModsTabNames[i], size); }
        const std::wstring count = std::to_wstring(ModsTabCount((ModsTab)i));
        const int total = w + g.L(6) + TextWidth(hdc, count, small);
        const int x = (r.left + r.right - total) / 2, mid = (r.top + r.bottom) / 2;
        { FontStyle semi(FW_SEMIBOLD); DrawTextSimple(hdc, x, mid - TextMiddle(hdc, size), kModsTabNames[i], chosen ? c.text : c.muted, size); }
        DrawTextSimple(hdc, x + w + g.L(6), mid - TextMiddle(hdc, small), count, MixRgb(c.muted, c.panel, 25), small);
    }

    // Search.
    {
        const RECT r = ListSearchRect(g);
        if (searchActive) GlassRingBox(hdc, r, g.L(10), c.chip, c.chipA, accent, 255, std::max(1, g.L(1.2f)), OverlayAlpha::AllRound);
        else GlassRingBox(hdc, r, g.L(10), c.chip, c.chipA, c.line, 255, std::max(1, g.L(1)), OverlayAlpha::AllRound);
        const int mid = (r.top + r.bottom) / 2, size = std::max(12, g.L(13));
        DrawSearchIcon(hdc, r.left + g.L(18), (float)mid, (float)g.L(13), searchActive ? accent : c.muted);
        FontStyle semi(FW_SEMIBOLD);
        if (searchQuery.empty() && !searchActive)
            DrawTextSimple(hdc, r.left + g.L(36), mid - TextMiddle(hdc, size), L"Search", c.muted, size);
        else
            DrawTextSimple(hdc, r.left + g.L(36), mid - TextMiddle(hdc, size), searchQuery + ImeTail(searchActive), c.text, size);
        if (!searchQuery.empty())
        {
            const RECT x = ListSearchClearRect(g);
            DrawGlassIcon(hdc, GlassIcon::Close, (x.left + x.right) / 2.0f, (x.top + x.bottom) / 2.0f, (float)g.L(9), c.muted);
        }
    }
    {   // the line under the top part
        HBRUSH line = CreateSolidBrush(c.line);
        const RECT hair{g.x + g.L(kRailW) + 1, g.y + g.L(120), g.x + g.w - 1, g.y + g.L(120) + std::max(1, g.L(1))};
        FillRect(hdc, &hair, line);
        DeleteObject(line);
    }
    {
        const int rows = ListRowCount(), shown = ListShownRows();
        if (rows > shown)
        {
            const RECT track = g.R(kGlassW - 12, kModTop, 3, kListBottom - kModTop);
            const int th = track.bottom - track.top, thumb = std::max(g.L(24), th * shown / rows);
            const int y = track.top + (int)((th - thumb) * ListScrollPos() / std::max(1, rows - shown));
            DrawRoundBox(hdc, track.left, y, std::max(2, g.L(3)) - 1, thumb - 1, 1, MixRgb(c.muted, c.panel, 40));
        }
    }
}

// Mouse over the list: which tile is hovered. True = it changed (repaint).
bool UpdateListHover(int mx, int my)
{
    const GlassLayout g = GetGlassLayout();
    const int hit = ListTileAt(g, mx, my);
    if (hit == modsHover) return false;
    modsHover = hit;
    return true;
}

// Close, back and the left icon column of any glass page. True = handled.
bool HandleGlassFrameClick(const GlassLayout& g, int mx, int my)
{
    if (ContainsPoint(GlassBackRect(g), mx, my))
    {
        if (selectedCategory == MenuCategory::Feature && detailFeature != DetailFeature::None)
            detailFeature = DetailFeature::None;   // a module's page: back to the list
        else
            selectedCategory = MenuCategory::Feature;
        waitingForShortcut = false;
        NoteMenuPageChange(-1);
        return true;
    }
    return HandleListBarClick(g, mx, my);   // the rail and the close button
}

// Mouse on the module list (window coordinates). Left: toggle a tile, its star pins, SETTINGS › opens its page;
// right: open its page.
void HandleGlassClick(int mx, int my, bool right)
{
    const GlassLayout g = GetGlassLayout();
    if (!right && !searchQuery.empty() && ContainsPoint(ListSearchClearRect(g), mx, my))
    {
        searchQuery.clear();
        searchActive = false;
        featureScrollRow = 0; StopMenuScroll();
        return;
    }
    if (!right)
        searchActive = ContainsPoint(ListSearchRect(g), mx, my);
    if (searchActive)
        return;

    const std::vector<DetailFeature> list = GlassFeatures();
    if (const int pos = ListTileAt(g, mx, my); pos >= 0)
    {
        const RECT t = ListTileRect(g, pos);
        waitingForShortcut = false;
        partyAddingPlayer = false;
        const DetailFeature f = list[pos];
        if (right || ContainsPoint(ListSettingsRect(g, t), mx, my) || !FeatureHasSwitch(f))   // the gear
        {
            detailFeature = f;
            modsHover = -1;
            NoteMenuPageChange(1);
        }
        else if (ContainsPoint(ListPinRect(g, t), mx, my))
            TogglePinMoving(f);
        else
            ToggleFeature(f);
        return;
    }
    if (right)
        return;
    for (int i = 0; i < kModsTabCount; i++)
        if (ContainsPoint(ListTabRect(g, i), mx, my))
        {
            modsTab = (ModsTab)i;
            searchQuery.clear();
            featureScrollRow = 0; StopMenuScroll();
            return;
        }
    HandleListBarClick(g, mx, my);
}

// ---- Settings, Presets and the module pages as rows ----
// One rounded row per setting, across the panel: its name (and a grey note under it) on the left, its control
// on the right (a switch, a slider with its value, colour swatches, a key button, choices, a button, a text box
// or a radio mark). Headers split long pages; lists (texture packs, party players, presets) use custom rows.
// Drawn in window coordinates like the Mods page; the rows scroll with the wheel.
enum class GlassRowKind { Switch, Slider, Colors, Key, Choice, Button, Info, Header, Radio, Text, Custom };
struct GlassRowCtx;
struct GlassSetting
{
    GlassRowKind kind = GlassRowKind::Info;
    std::wstring label, note;
    std::function<bool()> on;                 // Switch, Radio (chosen), Text (being typed in)
    std::function<void()> press;              // Switch (toggle), Button, Radio (choose), Text (start typing)
    std::function<float()> value;             // Slider: 0..1
    std::function<void(float)> setValue;      // Slider (while dragging)
    std::function<void()> released;           // Slider: the knob was let go (after SaveConfig)
    std::function<std::wstring()> text;       // Slider: its value; Info: the right-hand text; Button: caption; Text: contents
    std::function<int()> tone;                // Info text: 0 grey, 1 good, 2 waiting, 3 bad
    std::vector<COLORREF> colors;             // Colors
    bool rainbow = false;                     // Colors: a rainbow button first (your own colour = index colors.size())
    std::function<COLORREF()> moving;         // Colors: colour 0 changes by itself; drawn round, in the colour of the moment
    std::function<COLORREF(float)> gradient;  // Slider: the track drawn as this colour along it (0..1)
    std::vector<std::wstring> options;        // Choice; Text: the button beside the box (optional)
    std::function<int()> chosen;              // Colors / Choice
    std::function<void(int)> choose;          // Colors / Choice; Text: its button
    DetailFeature keyOf = DetailFeature::None;   // Key: whose shortcut
    int keySlot = -1;                         // Key: a Command Hotkeys line (-1 = the module's own key)
    bool dim = false;                         // only matters while another switch is on
    bool warn = false;                        // the note is a warning: always shown (2026-12-21 author)
    std::function<bool()> lit;                // the row is drawn in the accent colour (in use)
    std::function<bool()> expanded;           // Switch with an arrow button: its own settings are shown under it
    std::function<void()> toggleExpand;       // ...and the button opens / closes them
    std::function<void(HDC, const GlassRowCtx&)> draw;                 // Custom: the right-hand part
    std::function<bool(HWND, const GlassRowCtx&, int, int, bool)> click; // Custom: true = handled
    float pitch = 0;                          // the row's height in layout units (0 = the usual)
};
struct GlassLayout;
struct GlassRowCtx { const GlassLayout& g; const RECT& row; const GlassColors& c; bool lit; };

int glassRowScroll = 0;        // first visible row
bool glassToFrameGen = false;  // the next Optimization page shown starts at its Frame Generation part
bool frameGenOpen = false;     // Frame Generation's arrow: its key and settings are shown under its switch
int hiveOpen = 0;              // Hive Utils: whose settings are open under its switch (bits: 1 party, 2 auto RQ, 4 stats)
int glassSliderDrag = -1;      // row whose slider is being dragged (-1 = none)
constexpr float kGlassRowBottom = kGlassH - 18, kGlassRowPitch = 50, kGlassRowGap = 0;
// Where the rows start: under a module page's header (breadcrumb, name, explanation), or under a page's title and caption.
float GlassRowTop() { return GlassHasBack() ? 104.0f : 84.0f; }

float GlassRowPitch(const GlassSetting& s) { return s.pitch > 0 ? s.pitch : s.kind == GlassRowKind::Header ? 38.0f : kGlassRowPitch; }

GlassSetting SwitchSetting(const std::wstring& label, bool& flag)
{
    GlassSetting s;
    s.kind = GlassRowKind::Switch;
    s.label = label;
    s.on = [&flag]() { return flag; };
    s.press = [&flag]() { flag = !flag; SaveConfig(); };
    return s;
}

// A row that says how things are now: a short text at the right, or `note` under the label (an error, a list, why something
// does not work). Never an explanation (2026-12-17 author decision; tests/test_menu_texts.py).
GlassSetting InfoSetting(const std::wstring& label, std::function<std::wstring()> text, std::function<int()> tone = nullptr)
{
    GlassSetting s;
    s.label = label;
    s.text = std::move(text);
    s.tone = std::move(tone);
    return s;
}
GlassSetting InfoSetting(const std::wstring& label, const std::wstring& note, std::function<int()> tone = nullptr)
{
    GlassSetting s;
    s.label = label;
    s.note = note;
    s.tone = std::move(tone);
    return s;
}

GlassSetting HeaderSetting(const std::wstring& label)
{
    GlassSetting s;
    s.kind = GlassRowKind::Header;
    s.label = label;
    return s;
}

GlassSetting ButtonSetting(const std::wstring& label, const std::wstring& caption, std::function<void()> press)
{
    GlassSetting s;
    s.kind = GlassRowKind::Button;
    s.label = label;
    s.text = [caption]() { return caption; };
    s.press = std::move(press);
    return s;
}

GlassSetting RadioSetting(const std::wstring& label, std::function<bool()> on, std::function<void()> press)
{
    GlassSetting s;
    s.kind = GlassRowKind::Radio;
    s.label = label;
    s.on = std::move(on);
    s.press = std::move(press);
    return s;
}

GlassSetting PercentSlider(const std::wstring& label, int& percent, int low, int high)
{
    GlassSetting s;
    s.kind = GlassRowKind::Slider;
    s.label = label;
    s.value = [&percent, low, high]() { return (percent - low) / (float)(high - low); };
    s.setValue = [&percent, low, high](float t) { percent = low + (int)std::lround(t * (high - low)); };
    s.text = [&percent]() { return std::to_wstring(percent) + L"%"; };
    return s;
}

// Shown only while playing on The Hive, by modules that stay off there.
void HiveOffRow(std::vector<GlassSetting>& rows, const wchar_t* why)
{
    if (!OnTheHive()) return;
    GlassSetting s = InfoSetting(L"Off on The Hive", why, []() { return 2; });
    s.warn = true;
    rows.push_back(s);
}

// A palette with the rainbow button; under it, while open, the three sliders of your own colour `hsv`.
// `picker` names the palette for glassPickerOpen; the brightness stays within minV..maxV.
void PaletteWithPicker(std::vector<GlassSetting>& rows, const std::wstring& label, std::vector<COLORREF> colors,
                       int& index, GlassHsv& hsv, int picker, int minV = 0, int maxV = 100)
{
    const int count = (int)colors.size();
    GlassSetting s;
    s.kind = GlassRowKind::Colors;
    s.label = label;
    s.colors = std::move(colors);
    s.chosen = [&index]() { return index; };
    s.rainbow = true;
    s.choose = [&index, count, picker](int i)
    {
        if (i == count)   // the rainbow button: your own colour, and its sliders open / close
            glassPickerOpen = glassPickerOpen == picker && index == count ? -1 : picker;
        else if (glassPickerOpen == picker)
            glassPickerOpen = -1;
        index = i;
        SaveConfig();
    };
    if (index == count)
    {
        const COLORREF c = HsvToRgb(hsv);
        wchar_t hex[16];
        swprintf(hex, 16, L"#%02X%02X%02X", GetRValue(c), GetGValue(c), GetBValue(c));
        s.note = std::wstring(Lang::T(L"自分の色 ", L"Your own color ")) + hex;
    }
    rows.push_back(s);
    if (glassPickerOpen != picker || index != count)
        return;

    hsv.v = std::clamp(hsv.v, minV, maxV);
    GlassHsv* own = &hsv;
    const auto slider = [&](const wchar_t* name, int part, int low, int high)
    {
        GlassSetting r;
        r.kind = GlassRowKind::Slider;
        r.label = name;
        int* value = part == 0 ? &own->h : part == 1 ? &own->s : &own->v;
        r.value = [value, low, high]() { return (*value - low) / (float)(high - low); };
        r.setValue = [value, low, high](float t) { *value = low + (int)std::lround(t * (high - low)); };
        r.text = [value, part]() { return std::to_wstring(*value) + (part == 0 ? L"\u00B0" : L"%"); };
        r.gradient = [own, part, low, high](float t)
        {
            GlassHsv c = *own;
            const int v = low + (int)std::lround(t * (high - low));
            if (part == 0) { c.h = v; c.s = std::max(c.s, 60); c.v = std::max(c.v, 70); }   // the hue track stays colourful
            else if (part == 1) c.s = v;
            else c.v = v;
            return HsvToRgb(c);
        };
        rows.push_back(r);
    };
    slider(L"Hue", 0, 0, 359);
    slider(L"Saturation", 1, 0, 100);
    slider(L"Brightness", 2, minV, maxV);
}

// The Settings page's palettes: `which` 0 accent, 1 light glass, 2 dark glass. Light glass stays light and
// dark glass dark, so the text on them stays readable.
void PaletteWithPicker(std::vector<GlassSetting>& rows, const std::wstring& label, const COLORREF* colors, int count,
                       int& index, int which)
{
    PaletteWithPicker(rows, label, std::vector<COLORREF>(colors, colors + count), index, glassCustom[which], which,
                      which == 1 ? 70 : 0, which == 2 ? 40 : 100);
}

// A HUD module's colour rows: text, box (when it has one), the Border switch and its colour, and for
// Keystrokes the pressed key.
void HudColorRows(std::vector<GlassSetting>& rows, HudElementId id, bool hasBox)
{
    if ((int)id <= 0 || (int)id >= kHudLookCount) return;
    HudLook& look = hudLooks[(int)id];
    const int picker = 100 + (int)id * kHudPartCount;   // one per module and part
    rows.push_back(HeaderSetting(L"Colors"));
    PaletteWithPicker(rows, L"Text color", HudPalette(id, HudText), look.index[HudText],
                      look.custom[HudText], picker + HudText);
    if (id == HudElementId::Keystrokes)
        PaletteWithPicker(rows, L"Pressed key color", HudPalette(id, HudPressed),
                          look.index[HudPressed], look.custom[HudPressed], picker + HudPressed);
    if (hasBox)
        PaletteWithPicker(rows, L"Background color", HudPalette(id, HudBox),
                          look.index[HudBox], look.custom[HudBox], picker + HudBox);
    const bool ownFrame = HudTooltipLook(id) && HudBoxShown(id);
    if (HudFrameOnly(id) || ownFrame)
        PaletteWithPicker(rows, L"Frame color", HudPalette(id, HudBorder),
                          look.index[HudBorder], look.custom[HudBorder], picker + HudBorder);
    GlassSetting reset = ButtonSetting(L"Reset colors", L"Reset", [&look]()
    {
        const int box = look.box;
        const bool see = look.see, frame = look.border;
        look = HudLook{};
        look.box = box;   // the Background choice is not a colour
        look.see = see;
        look.border = frame;
        glassPickerOpen = -1;
        SaveConfig();
    });
    rows.push_back(reset);
}

GlassSetting ChoiceSetting(const std::wstring& label, std::vector<std::wstring> options,
                           std::function<int()> chosen, std::function<void(int)> choose)
{
    GlassSetting s;
    s.kind = GlassRowKind::Choice;
    s.label = label;
    s.options = std::move(options);
    s.chosen = std::move(chosen);
    s.choose = std::move(choose);
    return s;
}

// The "Enabled" switch of a module (or of one part of Hive Utils).
GlassSetting EnabledSetting(DetailFeature f, const std::wstring& label = L"Enabled")
{
    GlassSetting s;
    s.kind = GlassRowKind::Switch;
    s.label = label;
    // 2026-12-09 author decision: no maps on The Hive (its rules deny minimaps); the switch keeps its setting.
    if (f == DetailFeature::Minimap && MinimapHud::hive)
        s.note = L"Off on The Hive (its rules). Back when you leave", s.warn = true;
    s.on = [f]() { return FeatureEnabled(f); };
    s.press = [f]() { ToggleFeature(f); };
    return s;
}

GlassSetting KeySetting(DetailFeature f)
{
    GlassSetting s;
    s.kind = GlassRowKind::Key;
    s.label = f == DetailFeature::Zoom ? L"Zoom key" : f == DetailFeature::MenuOpen ? L"Menu key"
              : f == DetailFeature::DebugMenu ? L"Debug key" : f == DetailFeature::Freelook ? L"Freelook key"
              : f == DetailFeature::GameLanguage ? L"Switch key" : f == DetailFeature::Minimap ? L"World map key" : L"Keybind";
    s.keyOf = f;
    return s;
}

// A trash button that needs a second click (TrashConfirm); `id` names what it deletes.
void DrawGlassTrash(HDC hdc, const RECT& r, bool armed, const GlassColors& c)
{
    DrawReplayIconButton(hdc, r, 0, armed ? RGB(190,60,60) : c.panel, armed ? RGB(255,255,255) : c.text);
}

// A small boxed button inside a custom row.
void DrawGlassSmallButton(HDC hdc, const GlassLayout& g, const RECT& r, const std::wstring& text, bool accent, const GlassColors& c)
{
    // "Not Set" is a placeholder, not a value: an outlined empty slot with muted text (2026-12-03 review).
    const bool placeholder = !accent && text == L"Not Set";
    if (placeholder)
        GlassRingBox(hdc, r, g.L(8), c.fill, c.fillA, MixRgb(c.fill, RGB(130,160,220), 32), 255, std::max(1, g.L(1)), OverlayAlpha::AllRound);
    else
        GlassBox(hdc, r, g.L(8), accent ? GlassAccent() : c.chip, accent ? kGlassAccentAlpha : c.chipA);
    FontStyle semi(placeholder ? FW_NORMAL : FW_SEMIBOLD);
    DrawTextCentered(hdc, r.left, r.top, r.right - r.left, r.bottom - r.top, text, accent ? RGB(255,255,255) : placeholder ? c.muted : c.text,
                     std::max(12, g.L(11)));
}

// "Background" of a HUD module: Black (a solid dark box), Translucent (the game shows through it), Frame only
// (just the border) or None. `box` / `see` are the module's switches; the border is its HudLook's (the Border
// switch under Colors also adds it to a box).
void BackgroundSetting(std::vector<GlassSetting>& rows, HudElementId id, std::function<bool()> box, std::function<bool()> see,
                       std::function<void(bool, bool)> set, bool enabled)
{
    if ((int)id <= 0 || (int)id >= kHudLookCount) return;
    HudLook& look = hudLooks[(int)id];
    GlassSetting s = ChoiceSetting(L"Background", {L"Black", L"Translucent", L"Frame only", L"None"},
        [box, see, &look]() { return box() ? (see() ? 1 : 0) : (look.border ? 2 : 3); },
        [set, &look](int i)
        {
            set(i <= 1, i == 1);
            look.border = i == 2;
            SaveConfig();
        });
    if (box() && see() && enabled && overlayAlphaError)
    {
        s.note = Lang::T(L"Windows が半透明を断ったので、すける箱の代わりに黒い箱を出しています（エラー ", L"Windows refused it, so a solid box is used (error ") +
                 std::to_wstring(overlayAlphaError) + Lang::T(L"）", L")");
        s.warn = true;
    }
    rows.push_back(s);
}

// The Arrow / Resource Counters keep their own switches (COUNTERBG).
void CounterSettings(std::vector<GlassSetting>& rows, HudElementId id, bool& box, bool& see, bool enabled)
{
    BackgroundSetting(rows, id, [&box]() { return box; }, [&see]() { return see; },
                      [&box, &see](bool b, bool t) { box = b; see = t; }, enabled);
}

// The other HUD modules with a box: kept in their HudLook.
void HudBoxSettings(std::vector<GlassSetting>& rows, HudElementId id, bool enabled)
{
    if ((int)id <= 0 || (int)id >= kHudLookCount) return;
    HudLook& look = hudLooks[(int)id];
    BackgroundSetting(rows, id, [id]() { return HudBoxOn(id); }, [id]() { return HudSeeThrough(id); },
                      [&look](bool b, bool t) { look.box = b ? 1 : 0; look.see = t; }, enabled);
}

// Said only when the running game cannot do it.
GlassSetting NotAvailableSetting() { return InfoSetting(L"Not available", L"This Minecraft version cannot do it", []() { return 3; }); }
void ToolStateRow(std::vector<GlassSetting>& rows, uint32_t bit)
{
    const uint32_t ready = MinecraftDataProvider::ToolsReady();
    if (ready && !(ready & bit)) rows.push_back(NotAvailableSetting());
}

bool AddPartyPlayerFromInput();   // defined with the overlay control below

void OpenReplayFolder()
{
    std::wstring dir;
    wchar_t base[MAX_PATH]{};
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    MinecraftDataProvider::ReplayStatus st{};
    if (MinecraftDataProvider::GetReplayStatus(st) && st.path[0])
    {
        dir = Utf8ToWide(st.path);
        const size_t cut = dir.find_last_of(L"\\/");
        if (cut != std::wstring::npos)
            dir.resize(cut);
    }
    else if (n > 0 && n < MAX_PATH)
        dir = std::wstring(base) + L"\\MyClient\\Replays";
    if (!dir.empty())
    {
        CreateDirectoryW((std::wstring(base) + L"\\MyClient").c_str(), nullptr);
        CreateDirectoryW(dir.c_str(), nullptr);
        ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

// ---- The rows of each page ----
void TextureRows(std::vector<GlassSetting>& rows);
namespace SchematicUi { void Rows(std::vector<GlassSetting>& rows); }
void PartyRows(std::vector<GlassSetting>& rows);
void PresetRows(std::vector<GlassSetting>& rows);
void LiteSettings(std::vector<GlassSetting>& rows);
void FrameGenRows(std::vector<GlassSetting>& rows);

// The settings of one part of Hive Utils (shown under its switch).
void HivePartRows(std::vector<GlassSetting>& rows, DetailFeature part)
{
    switch (part)
    {
    case DetailFeature::PartyAutoAccept:
        PartyRows(rows);
        break;
    case DetailFeature::AutoRq:
        rows.push_back(HeaderSetting(L"Mode"));
        rows.push_back(RadioSetting(L"Auto (current game)", []() { return autoRqMode < 0; }, []() { autoRqMode = -1; SaveConfig(); }));
        for (int i = 0; i < (int)MyClientAutoRq::kModeCount; i++)
            rows.push_back(RadioSetting(AsciiToWide(MyClientAutoRq::kModes[i].name), [i]() { return autoRqMode == i; }, [i]() { autoRqMode = i; SaveConfig(); }));
        if (autoRqMode < 0 || MyClientAutoRq::kModes[autoRqMode].team)
            rows.push_back(InfoSetting(L"In a party", []() { return std::wstring(L"Only the leader can queue"); }, []() { return 2; }));
        break;
    case DetailFeature::HiveStats:
    {
        GlassSetting a = SwitchSetting(L"Auto-detect game", hiveStatsAuto);
        if (hiveStatsAuto)
            a.note = hiveDetectedGame >= 0 ? Lang::T(L"見つかったゲーム：", L"Detected: ") + AsciiToWide(HiveStats::kGames[hiveDetectedGame].name)
                                           : std::wstring(Lang::T(L"見つからないので、下で選んだものを使います", L"Not detected: the pick below is used"));
        a.press = []() { hiveStatsAuto = !hiveStatsAuto; SaveConfig(); };
        rows.push_back(a);
        rows.push_back(HeaderSetting(L"Game"));
        for (int i = HiveStats::kHidden; i < HiveStats::kGameCount; i++)
            if (HiveStats::Pickable(i)) rows.push_back(RadioSetting(HiveStatsGameName(i), [i]() { return i == HiveStatsShownGame(); },
                                        [i]() { hiveStatsGame = i; hiveStatsAuto = false; SaveConfig(); }));
        HudBoxSettings(rows, HudElementId::HiveStats, HiveStatsShown());
        HudColorRows(rows, HudElementId::HiveStats, HudBoxOn(HudElementId::HiveStats));
        break;
    }
    default:
        break;
    }
}

// ---- Settings > Share: config sharing codes (docs/config-sharing-design.md, stage A) ----
#include "ConfigShare/Bind.h"
#include "ConfigShare/Worker.h"

namespace ShareUi {
ConfigShare::Worker& TheWorker()
{
    static ConfigShare::Worker worker;
    static bool hooked = false;
    if (!hooked) { worker.SetOnDone([]() { if (overlayWindow) InvalidateRect(overlayWindow, nullptr, FALSE); }); hooked = true; }
    return worker;
}
std::wstring status;
bool statusBad = false;
// The pasted code waiting on the confirm rows (only the Apply button leads to Apply()).
bool pending = false;
ConfigShare::DecodeResult incoming;
ConfigShare::DiffResult diff;
uint8_t chosen = 0;
bool backingUp = false;
// Undo of the last import (memory only; gone when the HUD closes).
bool hasUndo = false;
ConfigShare::Snapshot undo;
uint8_t undoCategories = 0;

void Say(const wchar_t* ja, const wchar_t* en, bool bad) { status = Lang::T(ja, en); statusBad = bad; }

bool CopyToClipboard(const std::string& utf8)
{
    const std::wstring text = Utf8ToWide(utf8);
    if (!OpenClipboard(overlayWindow)) return false;
    bool ok = false;
    EmptyClipboard();
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t)))
    {
        if (void* p = GlobalLock(mem))
        {
            memcpy(p, text.c_str(), (text.size() + 1) * sizeof(wchar_t));
            GlobalUnlock(mem);
            ok = SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
        }
        if (!ok) GlobalFree(mem);
    }
    CloseClipboard();
    return ok;
}

// Copies at most 16KB + 1 characters, so an oversized paste is still seen as too large.
bool ReadClipboard(std::string& out)
{
    out.clear();
    if (!OpenClipboard(overlayWindow)) return false;
    std::wstring text;
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT))
        if (const wchar_t* p = static_cast<const wchar_t*>(GlobalLock(data)))
        {
            for (size_t i = 0; p[i] && i <= ConfigShare::MaxInputBytes; i++) text += p[i];
            GlobalUnlock(data);
        }
    CloseClipboard();
    out = WideToUtf8(text);
    return true;
}

uint8_t Usable(uint8_t categories)
{
    if (!ConfigShare::HudAvailable()) categories &= uint8_t(~uint8_t(ConfigShare::Category::Hud));
    return categories;
}

void CopyCode()
{
    using namespace ConfigShare;
    const uint8_t cats = Usable(AllCategories);
    const std::string code = EncodeCode(Capture(cats), cats, "", "");
    if (!CopyToClipboard(code)) { Say(L"クリップボードを開けませんでした", L"Could not open the clipboard", true); return; }
    if (cats & uint8_t(Category::Hud)) Say(L"今の設定をコピーしました", L"Copied the current settings", false);
    else Say(L"コピーしました（ゲームが起動していないので HUD の位置は含めていません）", L"Copied (HUD positions left out: the game is not running)", false);
}

void PasteCode()
{
    std::string text;
    if (!ReadClipboard(text)) { Say(L"クリップボードを開けませんでした", L"Could not open the clipboard", true); return; }
    pending = false;
    if (!TheWorker().Decode({std::move(text), ConfigShare::Capture(ConfigShare::AllCategories)}))
        Say(L"処理中です。少し待ってからもう一度押してください", L"Busy. Try again in a moment", true);
    else
        Say(L"コードを確かめています…", L"Checking the code…", false);
}

void FinishApply()
{
    using namespace ConfigShare;
    const uint8_t cats = Usable(chosen & incoming.categories);
    const int before = liteApplyCount;
    const ApplyReport rep = Apply(incoming.snapshot, cats, &undo);
    hasUndo = true;
    undoCategories = cats;
    pending = false;
    status = std::wstring(Lang::T(L"設定を読み込みました（", L"Loaded the settings (")) + std::to_wstring(rep.changed) +
             Lang::T(L" 項目）。ApplyLite: ", L" changed). ApplyLite: ") + std::to_wstring(liteApplyCount - before);
    statusBad = false;
    if (overlayWindow) InvalidateRect(overlayWindow, nullptr, FALSE);
}

void UndoImport()
{
    if (!hasUndo) return;
    // HUD positions cannot be put back without the game window: keep the undo for later
    // instead of restoring only part of it and losing the rest.
    if ((undoCategories & uint8_t(ConfigShare::Category::Hud)) && !ConfigShare::HudAvailable())
    {
        Say(L"HUD の位置を戻すにはゲームが必要です。ゲームを起動してからもう一度押してください",
            L"Putting HUD positions back needs the game. Start the game, then press again", true);
        return;
    }
    const int before = liteApplyCount;
    ConfigShare::Snapshot discard;
    const ConfigShare::ApplyReport rep = ConfigShare::Apply(undo, Usable(undoCategories), &discard);
    hasUndo = false;
    status = std::wstring(Lang::T(L"直前のインポートを元に戻しました（", L"Undid the last import (")) + std::to_wstring(rep.changed) +
             Lang::T(L" 項目）。ApplyLite: ", L" changed). ApplyLite: ") + std::to_wstring(liteApplyCount - before);
    statusBad = false;
}

const wchar_t* ErrorText(ConfigShare::DecodeError e)
{
    using E = ConfigShare::DecodeError;
    switch (e)
    {
    case E::TooLarge: return Lang::T(L"コードが大きすぎます", L"The code is too large");
    case E::NotACode: return Lang::T(L"クリップボードに共有コードがありません", L"No share code on the clipboard");
    case E::SiteCode: return Lang::T(L"サイトのコードにはまだ対応していません", L"Site codes are not supported yet");
    case E::BadBase64:
    case E::BadCrc: return Lang::T(L"コードが途中で切れているか、書き換わっています", L"The code is cut short or was changed");
    case E::NewerCodeVersion:
    case E::NewerSchema: return Lang::T(L"新しいクライアントのコードです。クライアントを更新してください", L"Made by a newer client. Please update");
    case E::TooManyItems: return Lang::T(L"項目が多すぎます", L"Too many items");
    case E::DuplicateId: return Lang::T(L"同じ項目が 2 回入っているので読めません", L"An item appears twice");
    default: return Lang::T(L"コードが壊れています", L"The code is broken");
    }
}

// UI thread, every time the Settings rows are built: take a finished job.
void PollOne(ConfigShare::WorkerResult* r);
void Poll()
{
    while (auto r = TheWorker().TryTakeResult()) PollOne(&*r);
}
void PollOne(ConfigShare::WorkerResult* r)
{
    if (r->type == ConfigShare::WorkerResult::Type::Decode)
    {
        if (!r->decoded.ok()) { pending = false; status = ErrorText(r->decoded.error); statusBad = true; return; }
        incoming = std::move(r->decoded);
        diff = r->diff;
        chosen = incoming.categories;
        pending = true;
        Say(L"内容を確かめて「適用」を押してください", L"Check the contents, then press Apply", false);
        return;
    }
    backingUp = false;
    if (!pending) return;
    if (!r->backupOk) { Say(L"バックアップを作れなかったので、適用しませんでした", L"Could not make a backup, so nothing was applied", true); return; }
    FinishApply();
}

void StartApply()
{
    if (!pending || backingUp) return;
    if (!(Usable(chosen & incoming.categories))) { Say(L"適用するカテゴリを選んでください", L"Choose at least one category", true); return; }
    ConfigSaver().Flush();   // the copy must hold the newest settings
    const std::filesystem::path config(ConfigPath());
    const std::filesystem::path dir = std::filesystem::path(GetExecutableDirectory()) / L"config_backups";
    if (!TheWorker().Backup({config, dir})) { Say(L"処理中です。少し待ってからもう一度押してください", L"Busy. Try again in a moment", true); return; }
    backingUp = true;
}

std::wstring NameList(const std::vector<uint16_t>& ids)
{
    std::wstring out;
    for (uint16_t id : ids) { if (!out.empty()) out += L", "; out += ConfigShare::ModuleName(id); }
    return out.empty() ? std::wstring(Lang::T(L"なし", L"None")) : out;
}

// At the top of Settings, right after an import (Q2): the undo button stands out there.
void UndoRow(std::vector<GlassSetting>& rows)
{
    if (!hasUndo) return;
    GlassSetting s = ButtonSetting(Lang::T(L"直前のインポートを元に戻す", L"Undo the last import"), Lang::T(L"元に戻す", L"Undo"), []() { UndoImport(); });
    s.lit = []() { return true; };
    rows.push_back(s);
}

void Rows(std::vector<GlassSetting>& rows)
{
    using namespace ConfigShare;
    rows.push_back(HeaderSetting(L"Share"));
    rows.push_back(ButtonSetting(L"Current settings", L"Copy", []() { CopyCode(); }));
    rows.push_back(ButtonSetting(L"Settings code", L"Paste", []() { PasteCode(); }));
    if (!status.empty())
        rows.push_back(InfoSetting(L"Status", []() { return status; }, []() { return statusBad ? 3 : 1; }));
    if (!pending) return;

    // ---- Confirm rows ----
    rows.push_back(HeaderSetting(Lang::T(L"読み込む内容", L"What will be loaded")));
    const std::wstring name = incoming.name.empty() ? std::wstring(Lang::T(L"（名前なし）", L"(no name)")) : Utf8ToWide(incoming.name);
    const std::wstring author = incoming.author.empty() ? std::wstring(Lang::T(L"（不明）", L"(unknown)")) : Utf8ToWide(incoming.author);
    rows.push_back(InfoSetting(name, std::wstring(Lang::T(L"作者：", L"Author: ")) + author + Lang::T(L"（自己申告）", L" (self-declared)")));
    struct Cat { Category c; const wchar_t* ja; const wchar_t* en; };
    static const Cat cats[4] = {{Category::Modules, L"モジュール", L"Modules"}, {Category::Hud, L"HUD の位置", L"HUD positions"},
                                {Category::Theme, L"テーマ", L"Theme"}, {Category::Lite, L"Lite", L"Lite"}};
    const bool hudOk = HudAvailable();
    for (const Cat& k : cats)
    {
        const uint8_t bit = uint8_t(k.c);
        const bool inCode = (incoming.categories & bit) != 0;
        const bool usable = inCode && (k.c != Category::Hud || hudOk);
        GlassSetting s;
        s.kind = GlassRowKind::Switch;
        s.label = Lang::T(k.ja, k.en);
        s.note = !inCode ? std::wstring(Lang::T(L"このコードには入っていません", L"Not in this code"))
                 : !usable ? std::wstring(Lang::T(L"ゲームを起動してから使えます", L"Available once the game is running"))
                           : std::to_wstring(diff.changed[CategoryIndex(k.c)]) + Lang::T(L" 項目が変わります", L" will change");
        s.on = [bit, usable]() { return usable && (chosen & bit) != 0; };
        s.press = [bit, usable]() { if (usable) chosen ^= bit; };
        s.dim = !usable;
        rows.push_back(s);
    }
    if (chosen & incoming.categories & uint8_t(Category::Modules))
    {
        rows.push_back(InfoSetting(Lang::T(L"オンになるモジュール", L"Turned ON"), NameList(diff.turnedOn)));
        rows.push_back(InfoSetting(Lang::T(L"オフになるモジュール", L"Turned OFF"), NameList(diff.turnedOff)));
    }
    if (incoming.warnings > 0)
        rows.push_back(InfoSetting(Lang::T(L"警告", L"Warnings"),
                                   std::to_wstring(incoming.warnings) + Lang::T(L" 項目を読み飛ばすか、範囲に丸めました", L" items skipped or clamped to range"),
                                   []() { return 2; }));
    GlassSetting apply = ButtonSetting(Lang::T(L"適用", L"Apply"), backingUp ? Lang::T(L"保存中…", L"Saving…") : Lang::T(L"適用", L"Apply"), []() { StartApply(); });
    apply.lit = []() { return true; };
    rows.push_back(apply);
    rows.push_back(ButtonSetting(Lang::T(L"やめる", L"Cancel"), Lang::T(L"やめる", L"Cancel"),
                                 []() { pending = false; Say(L"読み込みをやめました", L"Cancelled", false); }));
}
} // namespace ShareUi

std::vector<GlassSetting> GlassSettings()
{
    std::vector<GlassSetting> rows;
    if (selectedCategory == MenuCategory::Settings)
    {
        ShareUi::Poll();
        // 2026-12-17 design: one list, in this order; only Presets and Share keep a heading.
        rows.push_back(KeySetting(DetailFeature::MenuOpen));
        rows.push_back(ChoiceSetting(L"Language", {L"日本語", L"English"},
                                     []() { return Lang::English() ? 1 : 0; },
                                     [](int i) { Lang::Current() = i ? Lang::Id::En : Lang::Id::Ja; Lang::Save(Lang::Current()); }));
        PaletteWithPicker(rows, L"Accent color", kGlassAccents, kGlassAccentCount, glassAccentIndex, 0);
        PaletteWithPicker(rows, L"Menu color", kGlassDarkTints, kGlassDarkCount, glassDarkIndex, 2);
        PaletteWithPicker(rows, L"Text color", std::vector<COLORREF>(kGlassTexts, kGlassTexts + kGlassTextCount),
                          glassTextIndex, glassTextHsv, 3, 60, 100);
        rows.push_back(PercentSlider(L"Menu opacity", menuOpacity, kMenuOpacityMin, 100));
        rows.push_back(PercentSlider(L"Drop shadow strength", glassShadow, 0, 100));
        rows.push_back(HeaderSetting(L"Presets"));
        PresetRows(rows);
        ShareUi::UndoRow(rows);
        ShareUi::Rows(rows);
        rows.push_back(HeaderSetting(L"HUD"));
        rows.push_back(ChoiceSetting(L"HUD style", {L"Minecraft", L"Classic"},
                                     []() { return hudStyle; }, [](int i) { hudStyle = i; SaveConfig(); }));
        rows.push_back(ButtonSetting(L"Reset HUD layout", L"Reset", []() { ResetHudLayout(); }));
        rows.push_back(SwitchSetting(L"Show in recordings", showInRecordings));
        return rows;
    }
    if (selectedCategory == MenuCategory::Presets)
    {
        PresetRows(rows);
        return rows;
    }

    const DetailFeature f = detailFeature;
    // 2026-12-17: no ON/OFF on the page; the list's toggle does it.
    if (f == DetailFeature::Minimap)
    {
        rows.push_back(KeySetting(f));
        rows.back().label = L"Keybind";
        rows.back().keySlot = 0;
    }
    if (GetShortcutPtr(f)) rows.push_back(KeySetting(f));

    // Hive Utils: each part has its own switch (they run together) and an arrow button that opens its
    // settings under it.
    if (f == DetailFeature::HiveUtils)
    {
        static const DetailFeature parts[3] = {DetailFeature::PartyAutoAccept, DetailFeature::AutoRq, DetailFeature::HiveStats};
        static const wchar_t* const names[3] = {L"Party Auto Accept", L"Auto RQ", L"Hive Statistic"};
        for (int i = 0; i < 3; i++)
        {
            GlassSetting s = EnabledSetting(parts[i], names[i]);
            if (parts[i] == DetailFeature::HiveStats && !kHiveStatsAvailable)
                s.note = L"Unavailable for now: Hive's stats API needs a key", s.warn = true;
            s.expanded = [i]() { return ((hiveOpen >> i) & 1) != 0; };
            s.toggleExpand = [i]() { hiveOpen ^= 1 << i; };
            rows.push_back(s);
            if (!((hiveOpen >> i) & 1)) continue;
            if (GetShortcutPtr(parts[i])) rows.push_back(KeySetting(parts[i]));
            HivePartRows(rows, parts[i]);
        }
    }

    const auto stateTone = [](bool enabled, bool good, bool bad) { return !enabled ? 0 : good ? 1 : bad ? 3 : 2; };
    switch (f)
    {
    case DetailFeature::Zoom:
    {
        GlassSetting s;
        s.kind = GlassRowKind::Slider;
        s.label = L"Zoom level";
        // 1.2x .. 20x, even steps on a log scale (the wheel multiplies by 1.15)
        s.value = []() { return (float)(std::log(zoomFactorX100.load() / 120.0) / std::log(20.0 / 1.2)); };
        s.setValue = [](float t)
        {
            zoomFactorX100 = (int)std::lround(120.0 * std::pow(20.0 / 1.2, (double)t));
            zoomFactorDirty = true;
        };
        s.text = []()
        {
            wchar_t text[16];
            swprintf(text, 16, L"%.1fx", zoomFactorX100.load() / 100.0);
            return std::wstring(text);
        };
        rows.push_back(s);
        rows.push_back(InfoSetting(L"Status", []()
        {
            return std::wstring(MinecraftDataProvider::IsZoomApplied() ? L"Applied" : (zoomActive ? L"Waiting for the game" : L"Ready"));
        }, []() { return MinecraftDataProvider::IsZoomApplied() ? 1 : 0; }));
        break;
    }
    case DetailFeature::HealthWarning:
    {
        GlassSetting s;
        s.kind = GlassRowKind::Slider;
        s.label = L"Warn at";
        s.value = []() { return (healthWarningAt - 1) / 19.0f; };
        s.setValue = [](float t) { healthWarningAt = std::clamp(1 + (int)std::lround(t * 19), 1, 20); };
        s.text = []() { return HeartsText(healthWarningAt); };
        rows.push_back(s);
        PaletteWithPicker(rows, L"Color", std::vector<COLORREF>(kHealthPalette, kHealthPalette + kHealthPaletteCount), healthWarningIndex,
                          healthWarningHsv, 320);
        rows.push_back(PercentSlider(L"Strength", healthWarningStrength, 20, 100));
        rows.push_back(SwitchSetting(L"Pulse", healthWarningPulse));
        rows.push_back(ButtonSetting(L"Preview", L"Show",
                                     []() { healthWarningPreviewUntil = GetTickCount64() + 3000; }));
        rows.push_back(InfoSetting(L"Your health", []()
        {
            int points = 0;
            if (!MinecraftDataProvider::GetPlayerHealth(points)) return std::wstring(L"Not in a world");
            return HeartsText(points);
        }, []()
        {
            int points = 0;
            if (!MinecraftDataProvider::GetPlayerHealth(points)) return 0;
            return points <= healthWarningAt ? 3 : 1;
        }));
        break;
    }
    case DetailFeature::Fullbright:
        rows.push_back(InfoSetting(L"Status", []()
        {
            if (!fullbrightEnabled) return std::wstring(L"Off");
            if (!MinecraftDataProvider::IsFullbrightAvailable()) return std::wstring(L"Not on this version");
            return std::wstring(MinecraftDataProvider::IsFullbrightApplied() ? L"Applied" : L"Waiting for the game");
        }, [stateTone]() { return stateTone(fullbrightEnabled, MinecraftDataProvider::IsFullbrightApplied(), !MinecraftDataProvider::IsFullbrightAvailable()); }));
        break;
    case DetailFeature::Nametag:
        rows.push_back(InfoSetting(L"Status", []()
        {
            if (!nametagEnabled) return std::wstring(L"Off");
            if (!MinecraftDataProvider::IsNametagAvailable()) return std::wstring(L"Not on this version");
            return std::wstring(MinecraftDataProvider::IsNametagApplied() ? L"Applied" : L"Waiting (switch to third person)");
        }, [stateTone]() { return stateTone(nametagEnabled, MinecraftDataProvider::IsNametagApplied(), !MinecraftDataProvider::IsNametagAvailable()); }));
        break;
    case DetailFeature::BlockOutline:
    {
        PaletteWithPicker(rows, L"Outline color", std::vector<COLORREF>(kOutlinePalette, kOutlinePalette + kOutlineCount), blockOutlineIndex, blockOutlineHsv, 300);
        rows.push_back(InfoSetting(L"Status", []()
        {
            if (!blockOutlineEnabled) return std::wstring(L"Off");
            if (!MinecraftDataProvider::IsOutlineAvailable()) return std::wstring(L"Not on this version");
            if (MinecraftDataProvider::IsOutlineColored()) return std::wstring(L"Applied");
            return std::wstring(MinecraftDataProvider::IsOutlineRunning() ? L"Running" : L"Waiting (look at a block)");
        }, [stateTone]() { return stateTone(blockOutlineEnabled, MinecraftDataProvider::IsOutlineColored(), !MinecraftDataProvider::IsOutlineAvailable()); }));
        break;
    }
    case DetailFeature::Armor:
        rows.push_back(SwitchSetting(L"Show durability", armorShowDurability));
        rows.push_back(SwitchSetting(L"Horizontal", armorHorizontal));
        break;
    case DetailFeature::Arrows:
        CounterSettings(rows, HudElementId::Arrows, arrowBackground, arrowTranslucent, arrowCounterEnabled);
        break;
    case DetailFeature::Resources:
        CounterSettings(rows, HudElementId::Resources, resourceBackground, resourceTranslucent, resourceCounterEnabled);
        break;
    case DetailFeature::Keystrokes:
        {
            // The keys it shows, as key caps.
            GlassSetting keys;
            keys.kind = GlassRowKind::Custom;
            keys.label = L"Keys";
            keys.draw = [](HDC hdc, const GlassRowCtx& x)
            {
                static const wchar_t* const caps[5] = {L"W", L"A", L"S", L"D", L"Space"};
                const int d = x.g.L(26), wide = x.g.L(64), gap = x.g.L(6), cy = (x.row.top + x.row.bottom) / 2;
                FontStyle bold(FW_BOLD);
                for (int i = 0; i < 5; i++)
                {
                    const int left = x.row.right - x.g.L(20) - wide - (4 - i) * (d + gap), w = i == 4 ? wide : d;
                    const RECT r{left, cy - d / 2, left + w, cy - d / 2 + d};
                    // A key cap: a darker bottom edge under a light top.
                    const int edge = std::max(2, x.g.L(2)), rad = x.g.L(5);
                    DrawRoundBox(hdc, r.left, r.top, w - 1, d - 1, rad, glassDark ? RGB(24,28,40) : RGB(196,204,220));
                    DrawRoundBox(hdc, r.left + 1, r.top + 1, w - 3, d - 3 - edge, rad, glassDark ? RGB(58,66,88) : RGB(253,254,255));
                    // On a solid cap: not noted as text on glass (its light pixels would be made see-through).
                    const bool tracking = inkTracking;
                    inkTracking = false;
                    DrawTextCentered(hdc, r.left, r.top, w, d - std::max(2, x.g.L(2)), caps[i], x.c.text, std::max(12, x.g.L(11)));
                    inkTracking = tracking;
                }
            };
            rows.push_back(keys);
        }
        break;
    case DetailFeature::Combo:
        rows.push_back(SwitchSetting(L"Hide zero", comboHideZero));
        rows.push_back(InfoSetting(L"Status", []() {
            return MinecraftDataProvider::Combo().available ? ComboText() : std::wstring(L"Not on this version");
        }, []() { return MinecraftDataProvider::Combo().available ? 1 : 2; }));
        break;
    case DetailFeature::Ping:
        rows.push_back(InfoSetting(L"Server", []()
        {
            std::string host;
            int port = 0;
            return MinecraftDataProvider::GetPingTarget(host, port) ? Utf8ToWide(host) + L":" + std::to_wstring(port) : std::wstring(L"---");
        }));
        rows.push_back(InfoSetting(L"Ping", []()
        {
            int ms = 0;
            if (!pingEnabled) return std::wstring(L"Off");
            std::string host;
            int port = 0;
            if (!MinecraftDataProvider::GetPingTarget(host, port)) return std::wstring(L"Waiting (join a server)");
            return PingMonitor::Get(ms) ? std::to_wstring(ms) + L" ms" : std::wstring(L"No reply (the server may ignore pings)");
        }, []() { int ms = 0; return !pingEnabled ? 0 : PingMonitor::Get(ms) ? 1 : 2; }));
        break;
    case DetailFeature::DebugMenu:
        rows.push_back(PercentSlider(L"Text size", debugTextSize, 50, 200));
        rows.push_back(InfoSetting(L"Status", []()
        {
            if (!debugMenuEnabled) return std::wstring(L"Off");
            if (!shortcuts.debugMenu) return std::wstring(L"No key set");
            return debugScreenShown ? Lang::T(L"表示中（", L"Shown (") + KeyName(shortcuts.debugMenu) + Lang::T(L" で隠す）", L" hides it)")
                                    : Lang::T(L"隠れています（", L"Hidden (") + KeyName(shortcuts.debugMenu) + Lang::T(L" で表示）", L" shows it)");
        }, []() { return !debugMenuEnabled || !shortcuts.debugMenu ? 0 : 1; }));
        break;
    case DetailFeature::DayTimer:
        rows.push_back(InfoSetting(L"Status", []()
        {
            int32_t time = 0;
            bool moving = false;
            if (!dayTimerEnabled) return std::wstring(L"Off");
            if (!MinecraftDataProvider::GetWorldClock(time, moving)) return std::wstring(L"Waiting (join a world)");
            const std::wstring tick = Lang::T(L"（時刻 ", L" (time ") + std::to_wstring(MyClientFeatures::TimeOfDay(time)) + Lang::T(L"）", L")");
            if (!moving) return Lang::T(L"時間が止まっています", L"Time is not moving (daylight cycle off)") + tick;
            return (MyClientFeatures::IsNight(time) ? Lang::T(L"夜：朝まで ", L"Night: morning in ") + FormatMinSec(MyClientFeatures::SecondsUntilMorning(time))
                                                    : Lang::T(L"昼：夜まで ", L"Day: night in ") + FormatMinSec(MyClientFeatures::SecondsUntilNight(time))) + tick;
        }, []()
        {
            int32_t time = 0;
            bool moving = false;
            return !dayTimerEnabled ? 0 : MinecraftDataProvider::GetWorldClock(time, moving) && moving ? 1 : 2;
        }));
        rows.push_back(SwitchSetting(L"Show both", dayTimerBoth));
        break;
    case DetailFeature::Coordinates:
        rows.push_back(SwitchSetting(L"Decimals", coordinatesDecimals));
        rows.push_back(SwitchSetting(L"Facing", coordinatesFacing));
        break;
    case DetailFeature::Timer:
    {
        const auto numberSlider = [](const wchar_t* label, int& value, int low, int high,
                                     std::function<std::wstring(int)> show)
        {
            GlassSetting r;
            r.kind = GlassRowKind::Slider;
            r.label = label;
            r.value = [&value, low, high]() { return (value - low) / (float)(high - low); };
            r.setValue = [&value, low, high](float t) { value = low + (int)std::lround(t * (high - low)); };
            r.text = [&value, show]() { return show(value); };
            return r;
        };
        rows.push_back(InfoSetting(L"Status", []()
        {
            if (!timerEnabled) return std::wstring(L"Off");
            const std::wstring t = TimerText();
            if (timerDoneAt && timerMode == 0) return Lang::T(L"時間です（", L"Time is up (") + t + Lang::T(L"）", L")");
            return (timerClock.running ? Lang::T(L"動いています：", L"Running: ") : timerClock.Fresh() ? Lang::T(L"準備OK：", L"Ready: ") : Lang::T(L"止めています：", L"Paused: ")) + t;
        }, []() { return !timerEnabled ? 0 : timerDoneAt && timerMode == 0 ? 3 : timerClock.running ? 1 : 2; }));
        GlassSetting startPause = ButtonSetting(L"Start / Pause", L"Start", []() { TimerStartPause(); });
        startPause.text = []() { return timerClock.running ? std::wstring(L"Pause") : std::wstring(L"Start"); };
        rows.push_back(startPause);
        rows.push_back(ButtonSetting(L"Reset", L"Reset", []() { TimerReset(); }));
        rows.push_back(ChoiceSetting(L"Mode", {L"Timer", L"Stopwatch"},
                                     []() { return timerMode; }, [](int i) { if (i != timerMode) { timerMode = i; TimerReset(); } SaveConfig(); }));
        if (timerMode == 0)
        {
            rows.push_back(numberSlider(L"Minutes", timerMinutes, 0, 60,
                                        [](int v) { return std::to_wstring(v) + L" min"; }));
            rows.push_back(numberSlider(L"Seconds", timerSeconds, 0, 59,
                                        [](int v) { return std::to_wstring(v) + L" s"; }));
            rows.push_back(SwitchSetting(L"Blink", timerFlash));
            rows.push_back(SwitchSetting(L"Sound", timerSound));
        }
        rows.push_back(HeaderSetting(L"Keys"));
        for (int i = 0; i < 2; i++)
        {
            GlassSetting key;
            key.kind = GlassRowKind::Key;
            key.label = i == 0 ? L"Start / Pause key" : L"Reset key";
            key.keyOf = DetailFeature::Timer;
            key.keySlot = i;
            rows.push_back(key);
        }
        break;
    }
    case DetailFeature::CpsLimiter:
    {
        const auto cpsSlider = [](const wchar_t* label, int& value)
        {
            GlassSetting r;
            r.kind = GlassRowKind::Slider;
            r.label = label;
            r.value = [&value]() { return value / 30.0f; };
            r.setValue = [&value](float t) { value = (int)std::lround(t * 30); };
            r.text = [&value]() { return value == 0 ? std::wstring(L"No limit") : std::to_wstring(value) + L" CPS"; };
            return r;
        };
        rows.push_back(cpsSlider(L"Left max", cpsLimitLeft));
        rows.push_back(cpsSlider(L"Right max", cpsLimitRight));
        rows.push_back(InfoSetting(L"Status", []()
        {
            if (!cpsLimiterEnabled) return std::wstring(L"Off");
            const auto held = MinecraftDataProvider::ClicksHeldBack();
            return (CpsLimiting() ? Lang::T(L"制限中。止めた数：左 ", L"Limiting. Held back: left ") : Lang::T(L"ワールドの中で効きます。止めた数：左 ", L"Waiting (join a world). Held back: left ")) +
                   std::to_wstring(held.left) + Lang::T(L"、右 ", L", right ") + std::to_wstring(held.right);
        }, []() { return !cpsLimiterEnabled ? 0 : CpsLimiting() ? 1 : 2; }));
        break;
    }
    case DetailFeature::PackDisplay:
        rows.push_back(SwitchSetting(L"Show icons", packDisplayIcons));
        rows.push_back(InfoSetting(L"Packs", []()
        {
            const size_t n = PackDisplayRows().size();
            if (n == 1 && PackDisplayRows()[0].isDefault) return std::wstring(L"Default textures");
            return std::to_wstring(n) + Lang::T(L" 個使用中", n == 1 ? L" pack on" : L" packs on");
        }, []() { return 1; }));
        break;
    case DetailFeature::ItemCounter:
        rows.push_back(SwitchSetting(L"Show stacks", itemCounterStacks));
        rows.push_back(InfoSetting(L"Status", []()
        {
            if (!itemCounterEnabled) return std::wstring(L"Off");
            return MinecraftDataProvider::ItemCounterReady() ? std::wstring(L"Hold Alt on an item in your inventory or a chest") : std::wstring(L"Waiting for the game");
        }, []() { return !itemCounterEnabled ? 0 : MinecraftDataProvider::ItemCounterReady() ? 1 : 2; }));
        break;
    case DetailFeature::CommandHotkeys:
        rows.push_back(InfoSetting(L"Last sent", []() { return !commandHotkeysEnabled ? std::wstring(L"Off")
                                                 : commandHotkeyStatus.empty() ? std::wstring(L"Nothing yet") : commandHotkeyStatus; },
                                   []() { return !commandHotkeysEnabled ? 0 : commandHotkeyStatus.empty() ? 0 : commandHotkeyTone; }));
        for (int i = 0; i < QuickCommands::kCount; i++)
        {
            const QuickCommands::Command& command = QuickCommands::kAll[i];
            if (!i || std::wcscmp(command.group, QuickCommands::kAll[i - 1].group) != 0) rows.push_back(HeaderSetting(command.group));
            GlassSetting key;
            key.kind = GlassRowKind::Key;
            key.label = command.label;
            key.keyOf = DetailFeature::CommandHotkeys;
            key.keySlot = kCommandHotkeyCount + i;
            rows.push_back(key);
        }
        rows.push_back(HeaderSetting(L"Your own lines"));
        for (int i = 0; i < kCommandHotkeyCount; i++)
        {
            GlassSetting line;
            line.kind = GlassRowKind::Text;
            line.label = L"Line " + std::to_wstring(i + 1);
            line.text = [i]()
            {
                const std::wstring& t = commandHotkeys[i].text;
                return t.size() > 34 ? L"\u2026" + t.substr(t.size() - 33) : t;
            };
            line.on = [i]() { return commandHotkeyEditing == i; };
            line.press = [i]() { commandHotkeyEditing = i; };
            if (!commandHotkeys[i].text.empty())
            {
                line.options = {L"Clear"};
                line.choose = [i](int) { commandHotkeys[i].text.clear(); commandHotkeyEditing = -1; SaveConfig(); };
            }
            rows.push_back(line);
            GlassSetting key;
            key.kind = GlassRowKind::Key;
            key.label = L"Key";
            key.keyOf = DetailFeature::CommandHotkeys;
            key.keySlot = i;
            rows.push_back(key);
        }
        break;
    case DetailFeature::BlockDetails:
        rows.push_back(InfoSetting(L"Status", []()
        {
            if (!blockDetailsEnabled) return std::wstring(L"Off");
            BlockDetailsInfo info;
            if (!CurrentBlockDetails(info)) return std::wstring(L"Not looking at a block");
            return info.id.empty() ? info.name : Utf8ToWide(info.id);
        }, []() { BlockDetailsInfo info; return !blockDetailsEnabled ? 0 : CurrentBlockDetails(info) ? 1 : 2; }));
        rows.push_back(SwitchSetting(L"Show source", blockDetailsSource));
        rows.push_back(SwitchSetting(L"Show tool", blockDetailsTool));
        rows.push_back(SwitchSetting(L"Show mobs", blockDetailsMobs));
        rows.push_back(SwitchSetting(L"Show chest items", blockDetailsChests));
        break;
    case DetailFeature::Textures:
        TextureRows(rows);
        break;
    case DetailFeature::ChunkBorder:
        rows.push_back(SwitchSetting(L"Slime chunks", chunkBorderSlime));
        break;
    case DetailFeature::Hitbox:
    {
        static const wchar_t* const names[4] = {L"Players", L"Items", L"Entities", L"Mobs"};
        for (int i = 0; i < 4; i++)
        {
            GlassSetting s;
            s.kind = GlassRowKind::Switch;
            s.label = names[i];
            s.on = [i]() { return ((hitboxFilter >> i) & 1) != 0; };
            s.press = [i]() { hitboxFilter ^= (1 << i); SaveConfig(); };
            rows.push_back(s);
        }
        static const wchar_t* const lines[2] = {L"Eye line", L"Look line"};
        rows.push_back(SwitchSetting(lines[0], hitboxLines[0].on));
        rows.push_back(SwitchSetting(lines[1], hitboxLines[1].on));
        rows.push_back(HeaderSetting(L"Colors"));
        for (int i = 0; i < 4; i++)
        {
            const size_t at = rows.size();
            PaletteWithPicker(rows, std::wstring(names[i]) + L" color", HitboxPalette(RGB(255, 255, 255)), hitboxColorIndex[i], hitboxHsv[i], 310 + i);
            rows[at].moving = HitboxRainbow;
        }
        {
            GlassSetting s;
            s.kind = GlassRowKind::Slider;
            s.label = L"Rainbow speed";
            constexpr int low = MyClientHitboxLook::kSlowest, high = MyClientHitboxLook::kFastest;
            s.value = []() { return (hitboxSpeed - low) / (float)(high - low); };
            s.setValue = [](float t) { hitboxSpeed = low + (int)std::lround(t * (high - low)); };
            s.text = []() { return std::to_wstring(hitboxSpeed); };
            rows.push_back(s);
        }
        for (int i = 0; i < 2; i++)
        {
            HitboxLine& line = hitboxLines[i];
            PaletteWithPicker(rows, std::wstring(lines[i]) + L" color", HitboxPalette(line.own), line.index, line.hsv, 314 + i);
        }
        rows.push_back(ButtonSetting(L"Reset colors", L"Reset", []()
        {
            for (int& index : hitboxColorIndex) index = 0;
            for (HitboxLine& line : hitboxLines) line.index = 0;
            hitboxSpeed = MyClientHitboxLook::kDefaultSpeed;
            glassPickerOpen = -1;
            SaveConfig();
        }));
        break;
    }
    case DetailFeature::Nick:
    {
        GlassSetting s;
        s.kind = GlassRowKind::Text;
        s.label = L"Name";
        s.text = []() { return nickText; };
        s.on = []() { return nickEditing; };
        s.press = []() { nickEditing = true; };
        rows.push_back(s);
        break;
    }
    case DetailFeature::Minimap:
        rows.push_back(ChoiceSetting(L"Size", {L"Small",L"Medium",L"Large"},[](){return minimapSize;},[](int i){minimapSize=i;SaveConfig();}));
        rows.push_back(ChoiceSetting(L"Zoom", {L"1",L"2",L"4",L"8"},[](){return minimapZoom;},[](int i){minimapZoom=i;SaveConfig();}));
        rows.push_back(SwitchSetting(L"Rotate with you", minimapRotate));
        rows.push_back(SwitchSetting(L"Coordinates", minimapCoordinates));
        rows.push_back(SwitchSetting(L"Slime chunks", minimapSlime));
        rows.push_back(SwitchSetting(L"Show mobs", minimapMobs));
        {
            GlassSetting world=SwitchSetting(L"Show mobs in this world", minimapWorldMobs);
            world.press=[](){if(!MinimapHud::ready)return;minimapWorldMobs=!minimapWorldMobs;std::error_code ec;std::filesystem::create_directories(MinimapHud::Maps().WorldFolder(),ec);if(!ec){std::ofstream out(MinimapHud::Maps().WorldFolder()/L"mobs.flag");out<<minimapWorldMobs;}};rows.push_back(world);
        }
        rows.push_back(SwitchSetting(L"Waypoints on screen", waypointsOnScreen));
        rows.push_back(SwitchSetting(L"Death point", deathPointEnabled));
        rows.push_back(SwitchSetting(L"Nether coordinates", netherCoords));
        rows.push_back(SwitchSetting(L"Hostile border", minimapBorder));
        PaletteWithPicker(rows, L"Border color", std::vector<COLORREF>(kMinimapBorders, kMinimapBorders + kMinimapBorderCount), minimapBorderIndex, minimapBorderHsv, 340);
        rows.push_back(ButtonSetting(L"Clear this world's map", L"Clear",[](){if(MinimapHud::ready && MessageBoxW(overlayWindow,Lang::T(L"このワールドの地図を消しますか？", L"Delete this world's explored map?"),L"Minimap",MB_YESNO|MB_ICONQUESTION)==IDYES){MinimapHud::Maps().ClearWorld();MinimapHud::Biomes().ClearWorld();MinimapHud::Blocks().ClearWorld();}}));
        rows.push_back(InfoSetting(L"Status", [](){return MinimapHud::hive?std::wstring(L"Off on The Hive (its rules)"):MinimapHud::saveFailed?std::wstring(L"Map save failed"):MinimapHud::ready?std::wstring(L"Ready"):std::wstring(L"Waiting for the game");}));
        break;
    case DetailFeature::Replay:
        rows.push_back(InfoSetting(L"Recording", []()
        {
            MinecraftDataProvider::ReplayStatus st{};
            if (!replayEnabled) return std::wstring(L"Off");
            if (!MinecraftDataProvider::GetReplayStatus(st)) return std::wstring(L"Waiting for the game");
            wchar_t buf[64];
            swprintf(buf, 64, L"%02u:%02u   %.1f MB", st.seconds / 60, st.seconds % 60, st.bytes / 1048576.0);
            return std::wstring(buf);
        }, []() { MinecraftDataProvider::ReplayStatus st{}; return !replayEnabled ? 0 : MinecraftDataProvider::GetReplayStatus(st) ? 1 : 2; }));
        rows.push_back(ButtonSetting(L"Replays", L"Open Replays", []() { OpenReplays(false); }));
        rows.push_back(ButtonSetting(L"Replay folder", L"Open folder", []() { OpenReplayFolder(); }));
        rows.push_back(HeaderSetting(L"Playback keys"));
        for (int i = 0; i < 3; i++)
        {
            GlassSetting key;
            key.kind = GlassRowKind::Key;
            key.label = i == 0 ? L"Pause / Resume" : i == 1 ? L"Add camera point" : L"Remove last camera point";
            key.keyOf = DetailFeature::Replay;
            key.keySlot = i;
            rows.push_back(key);
        }
        break;
    case DetailFeature::Lite:
        FrameGenRows(rows);   // first, right under Optimization's own switch (2026-11-03 user request)
        LiteSettings(rows);
        break;
    case DetailFeature::FastInventory:
        if (!liteStatus.empty()) rows.push_back(InfoSetting(L"Pack", liteStatus));
        break;
    case DetailFeature::HomeScreen:
    {
        GlassSetting pause = SwitchSetting(L"Pause screen", homeScreenPause);
        pause.press = []() { homeScreenPause = !homeScreenPause; if (homeScreenEnabled) ApplyLite(); SaveConfig(); };
        rows.push_back(pause);
        if (!liteStatus.empty()) rows.push_back(InfoSetting(L"Pack", liteStatus));
        break;
    }
    case DetailFeature::CustomInventory:
        if (!liteStatus.empty()) rows.push_back(InfoSetting(L"Pack", liteStatus));
        break;
    case DetailFeature::LeftHand:
        if (!liteStatus.empty()) rows.push_back(InfoSetting(L"Pack", liteStatus));
        break;
    case DetailFeature::HitEffect:
    {
        rows.push_back(SwitchSetting(L"Crit effect", hitEffectCrit));
        if (hitEffectCrit && liteEnabled && liteNoCrit)
        {
            rows.back().note = Lang::T(L"軽量化の「No Critical Hit Effect」がオンなので出ません", L"Hidden: \"No Critical Hit Effect\" is on in Optimization");
            rows.back().warn = true;
        }
        GlassSetting magic = SwitchSetting(L"Enchant effect", hitEffectMagic);
        magic.press = []() { hitEffectMagic = !hitEffectMagic; if (hitEffectEnabled) ApplyLite(); SaveConfig(); };
        rows.push_back(magic);
        if (!hitEffectCrit && !hitEffectMagic)
            rows.push_back(InfoSetting(L"Nothing shows", L"Both effects are off", []() { return 2; }));
        break;
    }
    case DetailFeature::AutoJump:
        ToolStateRow(rows, MyClientTools::AutoJump);
        break;
    case DetailFeature::AutoSneak:
        rows.push_back(ChoiceSetting(L"Mode", {L"Always", L"Toggle"},
                                     []() { return autoSneakToggle ? 1 : 0; }, [](int i) { autoSneakToggle = i == 1; SaveConfig(); }));
        if (autoSneakToggle) HiveOffRow(rows, L"Back when you leave");
        break;
    case DetailFeature::Schematic:
        SchematicUi::Rows(rows);
        break;
    case DetailFeature::CameraTilt:
        ToolStateRow(rows, MyClientTools::TiltOn);
        rows.push_back(PercentSlider(L"Tilt", cameraTiltWalk, 0, 100));
        rows.push_back(PercentSlider(L"Tilt with an elytra", cameraTiltElytra, 0, 100));
        HiveOffRow(rows, L"Back when you leave");
        break;
    case DetailFeature::AutoSprint:
        rows.push_back(ChoiceSetting(L"Mode", {L"Hold W", L"Auto run"},
                                     []() { return autoSprintMode; }, [](int i) { autoSprintMode = i == 1 ? 1 : 0; SaveConfig(); }));
        if (autoSprintMode == 1)
        {
            rows.back().note = L"On servers this works as Hold W";
            rows.back().warn = true;
        }
        break;
    case DetailFeature::ConnectedGlass:
        ToolStateRow(rows, MyClientTools::GlassJoined);
        break;
    case DetailFeature::DeathCoords:
        ToolStateRow(rows, MyClientTools::DeathChat);
        break;
    case DetailFeature::InventoryHud:
        if (HudBoxOn(HudElementId::InventoryHud)) rows.push_back(SwitchSetting(L"Cell lines", inventoryHudLines));
        HudBoxSettings(rows, HudElementId::InventoryHud, inventoryHudEnabled);
        HudColorRows(rows, HudElementId::InventoryHud, HudBoxOn(HudElementId::InventoryHud));
        break;
    case DetailFeature::PotionEffects:
        ToolStateRow(rows, MyClientTools::EffectsWanted);
        rows.push_back(SwitchSetting(L"Name", potionEffectsName));
        rows.push_back(SwitchSetting(L"Time left", potionEffectsTime));
        rows.push_back(SwitchSetting(L"Red when ending", potionEffectsWarn));
        HudBoxSettings(rows, HudElementId::PotionEffects, potionEffectsEnabled);
        HudColorRows(rows, HudElementId::PotionEffects, HudBoxOn(HudElementId::PotionEffects));
        break;
    case DetailFeature::FovChanger:
    {
        GlassSetting s = PercentSlider(L"FOV", fovValue, (int)MyClientTools::FovMin, (int)MyClientTools::FovMax);
        s.text = []() { return std::to_wstring(fovValue) + L"\u00B0"; };
        rows.push_back(s);
        rows.push_back(SwitchSetting(L"Same FOV when sprinting", fovSteady));
        break;
    }
    case DetailFeature::PaperDoll:
    {
        ToolStateRow(rows, MyClientTools::DollOn);
        GlassSetting s;
        s.kind = GlassRowKind::Slider;
        s.label = L"Size";
        s.value = []() { return (paperDollHud.scale - 0.5f) / 2.5f; };
        s.setValue = [](float t) { paperDollHud.scale = 0.5f + std::lround(std::clamp(t, 0.0f, 1.0f) * 50) / 20.0f; };
        s.text = []() { return std::to_wstring((int)std::lround(paperDollHud.scale * 100)) + L"%"; };
        rows.push_back(s);
        rows.push_back(SwitchSetting(L"Always show", paperDollAlways));
        rows.push_back(ButtonSetting(L"Reset position", L"Reset", []() { paperDollHud = kHudPlaces.paperDoll; SaveConfig(); }));
        break;
    }
    case DetailFeature::FogColor:
    {
        ToolStateRow(rows, MyClientTools::FogOn);
        PaletteWithPicker(rows, L"Color", std::vector<COLORREF>(kHudInks, kHudInks + kHudInkCount), fogColorIndex, fogColorHsv, 330);
        rows.push_back(PercentSlider(L"Thickness", fogDensity, 100, 500));
        break;
    }
    case DetailFeature::Freelook:
        rows.push_back(ChoiceSetting(L"Mode", {L"Hold", L"Toggle"},
                                     []() { return freelookToggle ? 1 : 0; }, [](int i) { freelookToggle = i == 1; SaveConfig(); }));
        HiveOffRow(rows, L"Its rules forbid it. Back when you leave");
        break;
    case DetailFeature::MotionBlur:
        rows.push_back(ChoiceSetting(L"Strength", {L"Low", L"Normal", L"High"},
                                     []() { return motionBlurStrength; }, [](int i) { motionBlurStrength = std::clamp(i, 0, 2); SaveConfig(); }));
        break;
    case DetailFeature::BlockAnimation:
        rows.push_back(ChoiceSetting(L"Amount", {L"Low", L"Normal", L"High"},
                                     []() { return blockAnimationAmount; }, [](int i) { blockAnimationAmount = std::clamp(i, 0, 2); SaveConfig(); }));
        if (MinecraftDataProvider::BlockAnimationState() == 2) rows.push_back(NotAvailableSetting());
        break;
    case DetailFeature::FloatingPanels:
    {
        GlassSetting logo = SwitchSetting(L"Logo on chest", floatPanelsLogo);
        logo.press = []() { floatPanelsLogo = !floatPanelsLogo; if (floatPanelsEnabled) ApplyLite(); SaveConfig(); };
        rows.push_back(logo);
        if (!liteStatus.empty()) rows.push_back(InfoSetting(L"Pack", liteStatus));
        rows.push_back(HeaderSetting(L"Theme"));
        for (int k = 0; k < (int)FloatTheme::Id::Count; k++)
            rows.push_back(RadioSetting(FloatTheme::Name((FloatTheme::Id)k), [k]() { return floatPanelsTheme == k; },
                                        [k]() { floatPanelsTheme = k; if (floatPanelsEnabled) ApplyLite(); SaveConfig(); }));
        break;
    }
    case DetailFeature::GameLanguage:
    {
        using namespace MyClientGameLanguage;
        const int state = MinecraftDataProvider::GameLanguageState();
        rows.push_back(HeaderSetting(L"Quick switch"));
        rows.push_back(InfoSetting(L"Switches between", []() {
            const int now = Find(MinecraftDataProvider::GameLanguageCurrent()), before = Find(gameLanguagePrevious);
            if (now < 0 || before < 0 || now == before) return std::wstring(L"\u2014");
            return std::wstring(kLanguages[now].native) + L"  \u21C4  " + kLanguages[before].native;
        }));
        rows.push_back(HeaderSetting(L"All languages"));
        if (const wchar_t* note = StateNote(state))
            rows.push_back(InfoSetting(L"Status", note, []() { return 2; }));
        const bool usable = CanSwitch(state);
        for (int k = 0; k < kLanguageCount; k++)
        {
            GlassSetting row = RadioSetting(kLanguages[k].native, [k]() { return Find(MinecraftDataProvider::GameLanguageCurrent()) == k; },
                                            [k]() { SwitchGameLanguage(kLanguages[k].code); });
            if (std::wcscmp(kLanguages[k].native, kLanguages[k].english) != 0) row.note = kLanguages[k].english;
            row.dim = !usable;   // greyed out where the game cannot be asked (2026-11-28 review)
            rows.push_back(row);
        }
        if (!usable)
            for (auto& row : rows)
                if (row.kind == GlassRowKind::Key) row.dim = true;
        break;
    }
    default:
        HivePartRows(rows, f);   // a part of Hive Utils opened on its own
        break;
    }
    switch (f)
    {
    case DetailFeature::Keystrokes:
        rows.push_back(SwitchSetting(L"Mouse buttons and CPS", keystrokesMouse));
        HudBoxSettings(rows, HudElementId::Keystrokes, keystrokesEnabled);
        HudColorRows(rows, HudElementId::Keystrokes, HudBoxOn(HudElementId::Keystrokes));
        break;
    case DetailFeature::Combo:
        HudBoxSettings(rows, HudElementId::Combo, comboEnabled);
        HudColorRows(rows, HudElementId::Combo, HudBoxOn(HudElementId::Combo));
        break;
    case DetailFeature::CPS:
        rows.push_back(SwitchSetting(L"Show \"CPS\"", cpsLabel));
        HudBoxSettings(rows, HudElementId::CPS, cpsEnabled);
        HudColorRows(rows, HudElementId::CPS, HudBoxOn(HudElementId::CPS));
        break;
    case DetailFeature::FPS:
        if (CapeService::Owns(5)) rows.push_back(SwitchSetting(L"Real FPS", fpsReal));   // moderators only
        HudBoxSettings(rows, HudElementId::FPS, fpsEnabled);
        HudColorRows(rows, HudElementId::FPS, HudBoxOn(HudElementId::FPS));
        break;
    case DetailFeature::DayTimer:
        HudBoxSettings(rows, HudElementId::DayTimer, dayTimerEnabled);
        HudColorRows(rows, HudElementId::DayTimer, HudBoxOn(HudElementId::DayTimer));
        break;
    case DetailFeature::JavaChat:
        rows.push_back(InfoSetting(L"Status", []() {
            if (javaChatEnabled && MinecraftDataProvider::JavaChatAvailability() == 0)
                return std::wstring(Lang::T(L"使用不可：この環境では利用できません。標準チャットを維持します。", L"Unavailable: cannot be used here. Keeping the standard chat."));
            return !javaChatEnabled ? (MinecraftDataProvider::JavaChatReady() ? std::wstring(Lang::T(L"OFF要求済み・反映待ち", L"OFF requested, waiting for apply")) : std::wstring(L"Off")) : MinecraftDataProvider::JavaChatReady() ?
                std::wstring(Lang::T(L"標準欄を置換", L"Replacing the standard box")) : std::wstring(Lang::T(L"準備待ち・標準表示を維持", L"Waiting, keeping the standard display"));
        }));
        if (!MinecraftDataProvider::IsLiveTexturesAvailable())
        {
            rows.back().note = Lang::T(L"この版ではタイトル画面で切り替わります", L"Changes apply on the title screen on this version");
            rows.back().warn = true;
        }
        HudBoxSettings(rows, HudElementId::JavaChat, javaChatEnabled);
        HudColorRows(rows, HudElementId::JavaChat, HudBoxOn(HudElementId::JavaChat));
        break;
    case DetailFeature::PackDisplay:
        HudBoxSettings(rows, HudElementId::PackDisplay, packDisplayEnabled);
        HudColorRows(rows, HudElementId::PackDisplay, HudBoxOn(HudElementId::PackDisplay));
        break;
    case DetailFeature::Timer:
        HudBoxSettings(rows, HudElementId::Timer, timerEnabled);
        HudColorRows(rows, HudElementId::Timer, HudBoxOn(HudElementId::Timer));
        break;
    case DetailFeature::Coordinates:
        HudBoxSettings(rows, HudElementId::Coordinates, coordinatesEnabled);
        HudColorRows(rows, HudElementId::Coordinates, HudBoxOn(HudElementId::Coordinates));
        break;
    case DetailFeature::BlockDetails:
        HudBoxSettings(rows, HudElementId::BlockDetails, blockDetailsEnabled);
        HudColorRows(rows, HudElementId::BlockDetails, HudBoxOn(HudElementId::BlockDetails));
        break;
    case DetailFeature::Ping:
        HudBoxSettings(rows, HudElementId::Ping, pingEnabled);
        HudColorRows(rows, HudElementId::Ping, HudBoxOn(HudElementId::Ping));
        break;
    case DetailFeature::Armor:
        HudBoxSettings(rows, HudElementId::Armor, armorHudEnabled);
        HudColorRows(rows, HudElementId::Armor, HudBoxOn(HudElementId::Armor));
        break;
    case DetailFeature::Arrows:
        HudColorRows(rows, HudElementId::Arrows, arrowBackground);
        break;
    case DetailFeature::Resources:
        HudColorRows(rows, HudElementId::Resources, resourceBackground);
        break;
    case DetailFeature::FeatureList:
        HudBoxSettings(rows, HudElementId::FeatureList, featureListEnabled);
        HudColorRows(rows, HudElementId::FeatureList, HudBoxOn(HudElementId::FeatureList));
        break;
    case DetailFeature::TabList:
        rows.push_back(InfoSetting(L"Status", []()
        {
            if (!tabListEnabled) return std::wstring(L"Off");
            if (!shortcuts.tabList) return std::wstring(L"No key set");
            return Lang::T(L"", L"Hold ") + KeyName(shortcuts.tabList) + Lang::T(L" を押している間だけ表示", L" to show it");
        }, []() { return !tabListEnabled || !shortcuts.tabList ? 0 : 1; }));
        HudBoxSettings(rows, HudElementId::TabList, tabListEnabled);
        HudColorRows(rows, HudElementId::TabList, HudBoxOn(HudElementId::TabList));
        break;
    default:
        break;
    }
    if (FeatureIsHud(f) && f != DetailFeature::ShulkerPreview)   // that one is at the pointer, as big as the game's own slots
        rows.push_back(ButtonSetting(L"Position and size", L"Edit HUD", []() { OpenHudEditor(); }));
    return rows;
}

// Optimization: the same rows as before (LiteRows), as glass rows.
// Frame Generation, at the top of the Optimization page (2026-10-28: "no need to keep it apart"; moved up 2026-11-03). It keeps its own
// switch, key and settings, and runs only while Optimization is on too (FrameGenActive).
bool FrameGenActive() { return liteEnabled && frameGenEnabled; }

void FrameGenRows(std::vector<GlassSetting>& rows)
{
    rows.push_back(HeaderSetting(L"Frame Generation"));
    rows.push_back(EnabledSetting(DetailFeature::FrameGen, L"Frame Generation"));
    rows.back().dim = !liteEnabled;
    rows.back().expanded = []() { return frameGenOpen; };
    rows.back().toggleExpand = []() { frameGenOpen = !frameGenOpen; };
    if (!frameGenOpen) return;
    GlassSetting key = KeySetting(DetailFeature::FrameGen);
    key.label = L"Frame Generation key";
    rows.push_back(key);
    const size_t first = rows.size();
    rows.push_back(InfoSetting(L"Status", []()
    {
        float shown = 0, game = 0;
        uint32_t state = 0;
        if (!frameGenEnabled) return std::wstring(L"Off");
        if (!liteEnabled) return std::wstring(L"Off (switch Optimization on)");
        if (!MinecraftDataProvider::GetFrameGen(shown, state)) return std::wstring(L"Waiting for the game");
        if (state == MyClientFeatures::FrameGenRunning)
        {
            if (!CapeService::Owns(5)) return std::wstring(L"On");   // the real numbers: moderators only (author 2026-12-22)
            const uint32_t real = MinecraftDataProvider::FrameGenRealFps();
            if (!MinecraftDataProvider::GetFps(game)) return std::wstring(L"On");
            return real ? L"Real " + std::to_wstring(real) + L" FPS (" + std::to_wstring(std::lround(game)) + L")"
                        : L"Real " + std::to_wstring(std::lround(game)) + L" FPS";
        }
        if (state == MyClientFeatures::FrameGenPaused) return std::wstring(L"Paused (menu, loading or a hitch)");
        if (state == MyClientFeatures::FrameGenUnavailable) return std::wstring(L"Unavailable on this PC");
        return std::wstring(L"Waiting for the game");
    }, []()
    {
        float shown = 0;
        uint32_t state = 0;
        if (!FrameGenActive()) return 0;
        if (!MinecraftDataProvider::GetFrameGen(shown, state)) return 2;
        return state == MyClientFeatures::FrameGenRunning ? 1 : state == MyClientFeatures::FrameGenUnavailable ? 3 : 2;
    }));
    rows.push_back(ChoiceSetting(L"Method", {L"Motion", L"Blend", L"Repeat"},
                                 []() { return frameGenMethod; }, [](int i) { frameGenMethod = i; SaveConfig(); }));
    for (size_t i = first; i < rows.size(); i++)
        rows[i].dim = !FrameGenActive();
}

void LiteSettings(std::vector<GlassSetting>& rows)
{
    for (const LiteRow& row : LiteRows())
    {
        const int key = row.key;
        if (LiteParentOf(key) >= 0 && !LiteOpen(LiteParentOf(key))) continue;   // under a closed arrow
        switch (row.kind)
        {
        case LiteRowKind::Header:
            rows.push_back(HeaderSetting(row.label));
            break;
        case LiteRowKind::Presets:
        {
            std::vector<std::wstring> names(kLitePresetNames, kLitePresetNames + kLitePresetCount);
            rows.push_back(ChoiceSetting(L"Preset", names,
                                         []() { return CurrentLitePreset(); }, [](int i) { ApplyLitePreset(i); }));
            if (CurrentLitePreset() < 0) rows.back().note = Lang::T(L"自分で選んだ組み合わせ", L"Custom");
            break;
        }
        case LiteRowKind::Switch:
        {
            GlassSetting s;
            s.kind = GlassRowKind::Switch;
            s.label = row.label;
            s.dim = !LiteRowActive(key);
            if (LiteHasChildren(key))
            {
                s.expanded = [key]() { return LiteOpen(key); };
                s.toggleExpand = [key]() { liteOpen ^= 1ull << key; };
            }
            s.on = [key]() { bool* p = LiteSwitchPtr(key); return p && *p; };
            s.press = [key]()
            {
                bool* p = LiteSwitchPtr(key);
                if (!p) return;
                *p = !*p;
                if (LiteKeyUsesPack(key) && liteEnabled) ApplyLite();
                if (key == LiteRender) RequestRenderDistance();   // on: apply the chosen distance now
                SaveConfig();
            };
            rows.push_back(s);
            break;
        }
        case LiteRowKind::Slider:
        {
            GlassSetting s;
            s.kind = GlassRowKind::Slider;
            s.label = row.label;
            s.dim = !LiteRowActive(key);
            s.value = [key]() { const LiteSliderInfo i = LiteSlider(key); return (*i.value - i.min) / (float)(i.max - i.min); };
            s.setValue = [key](float t)
            {
                const LiteSliderInfo i = LiteSlider(key);
                const int steps = (i.max - i.min) / i.step;
                *i.value = i.min + (int)std::lround(t * steps) * i.step;
            };
            s.text = [key]() { return LiteSliderText(key); };
            if (key == LiteRenderDistance) s.released = []() { RequestRenderDistance(); };   // applied when the knob is let go
            rows.push_back(s);
            break;
        }
        case LiteRowKind::Status:
            if (!liteStatus.empty()) rows.push_back(InfoSetting(L"Pack", liteStatus));
            if (!processTweakStatus.empty()) rows.push_back(InfoSetting(L"System", processTweakStatus));
            break;
        }
    }
}

// Textures: the buttons and the state, then one row per pack (Default textures first): click to add it on
// top of the stack or take it out; #n, move up / down, a gear for its subpacks (their rows open under it) and
// a trash button. Changes wait for Done.
COLORREF GlassTone(int tone, const GlassColors& c);   // defined with the glass rows

// ---- Textures page: two lists like the game's own resource pack screen (2026-11-03) ----------------------------
// Left "Available" (packs not in use, A-Z), right "Active" (the edited stack, top = highest priority). Clicking a
// card moves it to the other list; changes wait for Done (texPendingStack / ApplyPendingTextures) like before.
int texAvailScroll = 0, texActiveScroll = 0;   // first item shown in each list
constexpr float kTexCardH = 52, kTexSubH = 30, kTexItemGap = 6, kTexHeadH = 30, kTexFootH = 40, kTexPad = 12;

struct TexItem { int pack = -1; bool sub = false; std::string subpack; };   // pack = index in texState.packs

int TexPackIndex(const std::string& uuid)
{
    for (int i = 0; i < (int)texState.packs.size(); i++)
        if (texState.packs[i].uuid == uuid) return i;
    return -1;
}
std::vector<TexItem> TexAvailItems()
{
    std::vector<TexItem> items;
    const auto& stack = TexShownStack();
    for (int i = 0; i < (int)texState.packs.size(); i++)
        if (TexStackPos(stack, texState.packs[i].uuid) < 0) items.push_back(TexItem{i, false, std::string()});
    return items;
}
// Active packs in priority order; under the pack whose subpack list is open, one line per subpack.
std::vector<TexItem> TexActiveItems()
{
    std::vector<TexItem> items;
    for (const auto& e : TexShownStack())
    {
        const int i = TexPackIndex(e.uuid);
        if (i < 0) continue;
        items.push_back(TexItem{i, false, std::string()});
        const TexturePacks::Pack& p = texState.packs[i];
        if (!p.subpacks.empty() && texSubpackFor == p.folder.wstring())
            for (const auto& sp : p.subpacks) items.push_back(TexItem{i, true, sp.folder});
    }
    return items;
}
float TexItemH(const TexItem& t) { return t.sub ? kTexSubH : kTexCardH; }

struct TexParts { RECT avail, active, availList, activeList, foot; };
TexParts TexPickerParts(const GlassLayout& g, const RECT& row)
{
    const int pad = g.L(kTexPad), mid = (row.left + row.right) / 2, half = g.L(6);
    const int top = row.top + pad, bottom = row.bottom - pad - g.L(kTexFootH);
    TexParts t;
    t.avail = RECT{row.left + pad, top, mid - half, bottom};
    t.active = RECT{mid + half, top, row.right - pad, bottom};
    t.availList = RECT{t.avail.left, top + g.L(kTexHeadH), t.avail.right, bottom};
    t.activeList = RECT{t.active.left, top + g.L(kTexHeadH), t.active.right, bottom};
    t.foot = RECT{row.left + pad, bottom + g.L(6), row.right - pad, row.bottom - pad};
    return t;
}
// The last first item that still shows the end of the list.
int TexMaxScroll(const GlassLayout& g, const RECT& list, const std::vector<TexItem>& items)
{
    int used = 0, first = (int)items.size();
    while (first > 0 && used + g.L(TexItemH(items[first - 1])) <= list.bottom - list.top)
        used += g.L(TexItemH(items[--first]) + kTexItemGap);
    return first;
}
// Where each item is drawn (an empty RECT when it is scrolled out of view).
std::vector<RECT> TexItemRects(const GlassLayout& g, const RECT& list, const std::vector<TexItem>& items, int& scroll)
{
    scroll = std::clamp(scroll, 0, TexMaxScroll(g, list, items));
    std::vector<RECT> rects(items.size(), RECT{0, 0, 0, 0});
    int y = list.top;
    for (int i = scroll; i < (int)items.size(); i++)
    {
        const int h = g.L(TexItemH(items[i]));
        if (y + h > list.bottom) break;
        const int indent = items[i].sub ? g.L(52) : 0;
        rects[i] = RECT{list.left + indent, y, list.right, y + h};
        y += h + g.L(kTexItemGap);
    }
    return rects;
}
// Buttons at a card's right end, i = 0 the rightmost.
RECT TexCardButton(const GlassLayout& g, const RECT& card, int i)
{
    const int size = g.L(26), gap = g.L(6), cy = (card.top + card.bottom) / 2, right = card.right - g.L(10) - i * (size + gap);
    return RECT{right - size, cy - size / 2, right, cy - size / 2 + size};
}
// Active card buttons from the right: [gear (packs with subpacks)] [down] [up].
int TexGearSlot(const TexturePacks::Pack& p) { return p.subpacks.empty() ? -1 : 0; }
int TexMoveSlot(const TexturePacks::Pack& p, bool up) { return (p.subpacks.empty() ? 0 : 1) + (up ? 1 : 0); }

// `text` cut to `width` pixels with "..." at the end when it does not fit.
std::wstring TexFit(HDC hdc, const std::wstring& text, int size, int width)
{
    if (TextWidth(hdc, text, size) <= width) return text;
    std::wstring cut = text;
    while (!cut.empty() && TextWidth(hdc, cut + L"…", size) > width) cut.pop_back();
    while (!cut.empty() && cut.back() == L' ') cut.pop_back();
    return cut + L"…";
}
// Up to `lines` lines of `text` in `width` pixels (breaks at a space when there is one; Japanese breaks anywhere).
std::vector<std::wstring> TexWrap(HDC hdc, const std::wstring& text, int size, int width, int lines)
{
    std::vector<std::wstring> out;
    size_t at = 0;
    while (at < text.size() && (int)out.size() < lines)
    {
        while (at < text.size() && text[at] == L' ') at++;
        if ((int)out.size() == lines - 1) { out.push_back(TexFit(hdc, text.substr(at), size, width)); break; }
        size_t end = at;
        while (end < text.size() && TextWidth(hdc, text.substr(at, end - at + 1), size) <= width) end++;
        if (end < text.size())
        {
            const size_t space = text.rfind(L' ', end);
            if (space != std::wstring::npos && space > at) end = space;
        }
        if (end == at) end = at + 1;
        out.push_back(text.substr(at, end - at));
        at = end;
    }
    return out;
}

ItemIcons::FileCache& TexPackIcons() { static ItemIcons::FileCache cache; return cache; }
// The pack's picture (pack_icon.png), or a tile with its first letter.
void DrawTexPackIcon(HDC hdc, const GlassLayout& g, const GlassColors& c, const std::filesystem::path& file, const std::wstring& name,
                     int x, int y, int size)
{
    if (const ItemIcons::Icon* icon = file.empty() ? nullptr : TexPackIcons().Get(file, std::max(16, size)))
    {
        ItemIcons::Draw(hdc, *icon, x, y, size);
        return;
    }
    GlassBox(hdc, RECT{x, y, x + size, y + size}, g.L(8), c.chip, c.chipA);
    const std::wstring letter = name.empty() ? L"?" : std::wstring(1, (wchar_t)towupper(name[0]));
    FontStyle bold(FW_BOLD);
    DrawTextCentered(hdc, x, y, size, size, letter, c.muted, std::max(12, size / 2));
}
std::filesystem::path VanillaPackIcon()
{
    const std::wstring game = MinecraftDataProvider::GameTextureDirectory();
    return game.empty() ? std::filesystem::path() : std::filesystem::path(game) / L"data" / L"resource_packs" / L"vanilla" / L"pack_icon.png";
}

// One pack card: icon, name, description (2 lines), the controls on the right.
void DrawTexCard(HDC hdc, const GlassLayout& g, const GlassColors& c, const RECT& r, const TexturePacks::Pack& p, int pos, int count)
{
    const bool active = pos >= 0;
    GlassBox(hdc, r, g.L(10), c.panel, c.panelA);
    if (active)
        DrawRoundBox(hdc, r.left + g.L(4), r.top + g.L(12), std::max(2, g.L(3)) - 1, r.bottom - r.top - g.L(24) - 1, g.L(1), GlassAccent());
    const int icon = g.L(kTexCardH - 14), ix = r.left + g.L(12), iy = (r.top + r.bottom - icon) / 2;
    DrawTexPackIcon(hdc, g, c, p.folder / L"pack_icon.png", Utf8ToWide(p.name), ix, iy, icon);

    int buttons = 1;   // the trash (available) or the moves / gear (active)
    if (active) buttons = (count > 1 ? 2 : 0) + (p.subpacks.empty() ? 0 : 1);
    const int textX = ix + icon + g.L(10);
    const int textR = (buttons ? TexCardButton(g, r, buttons - 1).left : r.right) - g.L(8) - (active ? g.L(26) : 0);
    const int nameSize = std::max(12, g.L(12.5f)), noteSize = std::max(11, g.L(10));
    const std::wstring description = Utf8ToWide(p.description);
    std::vector<std::wstring> lines;
    {
        FontStyle semi(FW_SEMIBOLD);
        lines = TexWrap(hdc, description, noteSize, textR - textX, 2);
    }
    if (!p.subpacks.empty())
    {
        const std::wstring sub = L"Subpack: " + TexSubpackLabel(p, TexSubpackChosen(p));
        if (lines.size() > 1) lines.resize(1);
        lines.push_back(sub);
    }
    const int lineH = noteSize + g.L(2);
    const int blockH = nameSize + g.L(3) + (int)lines.size() * lineH;
    int y = (r.top + r.bottom - blockH) / 2;
    {
        FontStyle bold(FW_BOLD);
        DrawTextSimple(hdc, textX, y, TexFit(hdc, Utf8ToWide(p.name), nameSize, textR - textX), c.text, nameSize);
    }
    y += nameSize + g.L(3);
    {
        FontStyle semi(FW_SEMIBOLD);
        for (const auto& line : lines)
        {
            DrawTextSimple(hdc, textX, y, line, c.muted, noteSize);
            y += lineH;
        }
    }

    if (!active)
    {
        DrawGlassTrash(hdc, TexCardButton(g, r, 0), TexDeleteArmed(p), c);
        return;
    }
    // #priority, then [up][down] [gear]
    const RECT left = TexCardButton(g, r, std::max(0, buttons - 1));
    {
        FontStyle bold(FW_BOLD);
        const std::wstring n = L"#" + std::to_wstring(pos + 1);
        const int size = std::max(11, g.L(11));
        DrawTextSimple(hdc, (buttons ? left.left : r.right - g.L(10)) - g.L(6) - TextWidth(hdc, n, size), (r.top + r.bottom) / 2 - TextMiddle(hdc, size),
                       n, pos == 0 ? GlassAccent() : c.muted, size);
    }
    if (count > 1)
        for (const bool up : {true, false})
        {
            const RECT m = TexCardButton(g, r, TexMoveSlot(p, up));
            const bool can = up ? pos > 0 : pos + 1 < count;
            GlassBox(hdc, m, g.L(8), c.chip, c.chipA);
            DrawChevron(hdc, (m.left + m.right) / 2, (m.top + m.bottom) / 2, up, can ? c.text : c.muted, std::max(3, g.L(4)));
        }
    if (TexGearSlot(p) >= 0)
    {
        const RECT m = TexCardButton(g, r, TexGearSlot(p));
        const bool open = texSubpackFor == p.folder.wstring();
        GlassBox(hdc, m, g.L(8), open ? GlassAccentLight() : c.chip, open ? kGlassAccentAlpha : c.chipA);
        DrawHomeIcon(hdc, HomeItem::Settings, (m.left + m.right) / 2.0f, (m.top + m.bottom) / 2.0f, (float)g.L(18), c.text);
    }
}

void DrawTexSubpack(HDC hdc, const GlassLayout& g, const GlassColors& c, const RECT& r, const TexturePacks::Pack& p, const std::string& folder)
{
    const bool chosen = TexSubpackChosen(p) == folder;
    GlassBox(hdc, r, g.L(8), chosen ? GlassAccent() : c.panel, chosen ? kGlassAccentAlpha : c.panelA);
    const int size = std::max(11, g.L(11));
    FontStyle semi(FW_SEMIBOLD);
    DrawTextSimple(hdc, r.left + g.L(12), (r.top + r.bottom) / 2 - TextMiddle(hdc, size),
                   TexFit(hdc, TexSubpackLabel(p, folder), size, r.right - r.left - g.L(24)), chosen ? RGB(255,255,255) : c.text, size);
}

void DrawTexColumnHead(HDC hdc, const GlassLayout& g, const GlassColors& c, const RECT& col, const std::wstring& title, size_t count)
{
    std::wstring caps = title;
    for (wchar_t& ch : caps) ch = (wchar_t)towupper(ch);
    const int size = std::max(8, g.L(12));
    DrawCaps(hdc, col.left + g.L(4), col.top + g.L(8), caps + L"  " + std::to_wstring(count), c.muted, size, g.L(2));
}

// A thin scrollbar at a list's right edge when it does not fit.
void DrawTexListBar(HDC hdc, const GlassLayout& g, const GlassColors& c, const RECT& list, int scroll, int maxScroll)
{
    if (maxScroll <= 0) return;
    const int h = list.bottom - list.top, thumb = std::max(g.L(24), h / (maxScroll + 1));
    const int y = list.top + (h - thumb) * scroll / maxScroll;
    GlassBox(hdc, RECT{list.right + g.L(2), y, list.right + g.L(5), y + thumb}, g.L(2), c.muted, 160);
}

void DrawTexPicker(HDC hdc, const GlassRowCtx& x)
{
    const GlassLayout& g = x.g;
    const GlassColors& c = x.c;
    const TexParts t = TexPickerParts(g, x.row);
    const auto& stack = TexShownStack();

    const std::vector<TexItem> avail = TexAvailItems(), active = TexActiveItems();
    DrawTexColumnHead(hdc, g, c, t.avail, L"Available", avail.size());
    DrawTexColumnHead(hdc, g, c, t.active, L"Active", stack.size());
    {
        const int size = std::max(11, g.L(10));
        const std::wstring hint = L"Top wins";
        FontStyle semi(FW_SEMIBOLD);
        DrawTextSimple(hdc, t.active.right - g.L(4) - TextWidth(hdc, hint, size), t.active.top + g.L(8), hint, c.muted, size);
    }

    const int noteSize = std::max(11, g.L(10.5f));
    if (!texState.found || texState.packs.empty())
    {
        FontStyle semi(FW_SEMIBOLD);
        const std::wstring note = texState.found ? std::wstring(Lang::T(L"テクスチャパックがありません", L"No resource packs found")) : HudJapanese::Note(Utf8ToWide(texState.note), !Lang::English());
        DrawTextCentered(hdc, t.availList.left, t.availList.top, t.availList.right - t.availList.left, g.L(60), note, c.muted, noteSize);
    }
    else if (avail.empty())
    {
        FontStyle semi(FW_SEMIBOLD);
        DrawTextCentered(hdc, t.availList.left, t.availList.top, t.availList.right - t.availList.left, g.L(60), Lang::T(L"全部使っています", L"Every pack is active"), c.muted, noteSize);
    }

    std::vector<RECT> rects = TexItemRects(g, t.availList, avail, texAvailScroll);
    for (size_t i = 0; i < avail.size(); i++)
        if (rects[i].right > rects[i].left)
            DrawTexCard(hdc, g, c, rects[i], texState.packs[avail[i].pack], -1, 0);
    DrawTexListBar(hdc, g, c, t.availList, texAvailScroll, TexMaxScroll(g, t.availList, avail));

    if (active.empty())
    {
        // Nothing active: the game's own textures, the way the game lists them.
        const RECT r{t.activeList.left, t.activeList.top, t.activeList.right, t.activeList.top + g.L(kTexCardH)};
        GlassBox(hdc, r, g.L(10), c.panel, c.panelA);
        const int icon = g.L(kTexCardH - 14), ix = r.left + g.L(12), iy = (r.top + r.bottom - icon) / 2;
        const auto file = VanillaPackIcon();
        static uint64_t revision = 0;
        RefreshGameTextureCache(TexPackIcons(), revision);
        DrawTexPackIcon(hdc, g, c, file, L"Minecraft", ix, iy, icon);
        const int nameSize = std::max(12, g.L(12.5f));
        {
            FontStyle bold(FW_BOLD);
            DrawTextSimple(hdc, ix + icon + g.L(10), (r.top + r.bottom) / 2 - g.L(15), L"Default textures", c.text, nameSize);
        }
        FontStyle semi(FW_SEMIBOLD);
        DrawTextSimple(hdc, ix + icon + g.L(10), (r.top + r.bottom) / 2 + g.L(1), Lang::T(L"左のパックを押すと使えます", L"Click a pack on the left to use it"), c.muted, std::max(11, g.L(10)));
    }
    rects = TexItemRects(g, t.activeList, active, texActiveScroll);
    for (size_t i = 0; i < active.size(); i++)
    {
        if (rects[i].right <= rects[i].left) continue;
        const TexturePacks::Pack& p = texState.packs[active[i].pack];
        if (active[i].sub) DrawTexSubpack(hdc, g, c, rects[i], p, active[i].subpack);
        else DrawTexCard(hdc, g, c, rects[i], p, TexStackPos(stack, p.uuid), (int)stack.size());
    }
    DrawTexListBar(hdc, g, c, t.activeList, texActiveScroll, TexMaxScroll(g, t.activeList, active));

    // Footer: what happened / what to do, and Cancel / Done while there are changes.
    const int mid = (t.foot.top + t.foot.bottom) / 2, size = std::max(11, g.L(11));
    std::wstring line = HudJapanese::Note(texStatus, !Lang::English());
    int tone = 0;
    if (line.empty())
    {
        unsigned int reloads = 0;
        if (!MinecraftDataProvider::IsTexturesAvailable()) { line = L"Waiting for the game"; tone = 2; }
        else if (MinecraftDataProvider::GetTextureReloads(reloads) && reloads)
            line = Lang::T(L"反映済み（サーバーのパックがある時は、そちらが優先されます）", L"Applied. A server's own pack can still win");
        else line = Lang::T(L"パックを押すと左右に動きます（サーバーのパックがある時は、そちらが優先されます）", L"Click a pack to move it to the other list. A server's own pack can still win");
    }
    int right = t.foot.right;
    if (texEditing)
    {
        const RECT done{t.foot.right - g.L(84), mid - g.L(15), t.foot.right, mid + g.L(15)};
        const RECT cancel{done.left - g.L(8) - g.L(84), done.top, done.left - g.L(8), done.bottom};
        DrawGlassSmallButton(hdc, g, cancel, L"Cancel", false, c);
        DrawGlassSmallButton(hdc, g, done, L"Done", true, c);
        right = cancel.left - g.L(12);
    }
    if (texEditing && texNotApplied) tone = 2;
    FontStyle semi(FW_SEMIBOLD);
    DrawTextSimple(hdc, t.foot.left + g.L(4), mid - TextMiddle(hdc, size), TexFit(hdc, line, size, right - t.foot.left - g.L(4)),
                   tone ? GlassTone(tone, c) : c.muted, size);
}

bool ClickTexPicker(const GlassRowCtx& x, int mx, int my, bool right)
{
    if (right) return false;
    const GlassLayout& g = x.g;
    const TexParts t = TexPickerParts(g, x.row);
    const auto begin = [&]() { if (!texEditing) texPendingStack = texState.stack; };

    if (texEditing)
    {
        const int mid = (t.foot.top + t.foot.bottom) / 2;
        const RECT done{t.foot.right - g.L(84), mid - g.L(15), t.foot.right, mid + g.L(15)};
        const RECT cancel{done.left - g.L(8) - g.L(84), done.top, done.left - g.L(8), done.bottom};
        if (ContainsPoint(done, mx, my)) { ApplyPendingTextures(); return true; }
        if (ContainsPoint(cancel, mx, my))
        {
            texEditing = false;
            texPendingStack.clear();
            texStatus = L"Changes cancelled";
            return true;
        }
    }

    const std::vector<TexItem> avail = TexAvailItems();
    std::vector<RECT> rects = TexItemRects(g, t.availList, avail, texAvailScroll);
    for (size_t i = 0; i < avail.size(); i++)
    {
        if (!ContainsPoint(rects[i], mx, my)) continue;
        const TexturePacks::Pack p = texState.packs[avail[i].pack];
        if (ContainsPoint(TexCardButton(g, rects[i], 0), mx, my))
        {
            if (TexDeleteArmed(p)) { texDeleteArmed.clear(); DeleteTexturePack(p); }
            else
            {
                texDeleteArmed = p.folder.wstring();
                texDeleteArmedAt = GetTickCount64();
                texStatus = Lang::T(L"もう一度ごみ箱を押すと消えます：", L"Click the trash again to delete: ") + Utf8ToWide(p.name);
            }
            return true;
        }
        texDeleteArmed.clear();
        begin();
        texPendingStack.insert(texPendingStack.begin(), TexturePacks::EntryFor(p));   // like the game: on top
        texActiveScroll = 0;
        UpdatePendingStatus();
        return true;
    }

    const std::vector<TexItem> active = TexActiveItems();
    rects = TexItemRects(g, t.activeList, active, texActiveScroll);
    for (size_t i = 0; i < active.size(); i++)
    {
        if (!ContainsPoint(rects[i], mx, my)) continue;
        const TexturePacks::Pack p = texState.packs[active[i].pack];
        texDeleteArmed.clear();
        begin();
        const int pos = TexStackPos(texPendingStack, p.uuid);
        if (pos < 0) return true;
        if (active[i].sub)
        {
            texPendingStack[pos] = TexturePacks::WithSubpack(texPendingStack[pos], active[i].subpack);
            UpdatePendingStatus();
            if (texEditing) texStatus = Lang::T(L"サブパック：", L"Subpack: ") + TexSubpackLabel(p, active[i].subpack) + Lang::T(L"（Done を押すと使います）", L" (click Done to use it)");
            return true;
        }
        if (TexGearSlot(p) >= 0 && ContainsPoint(TexCardButton(g, rects[i], TexGearSlot(p)), mx, my))
        {
            texSubpackFor = texSubpackFor == p.folder.wstring() ? std::wstring() : p.folder.wstring();
            if (!texSubpackFor.empty()) texActiveScroll = (int)i;   // the pack at the top, its subpacks under it
            UpdatePendingStatus();
            return true;
        }
        if (texPendingStack.size() > 1)
            for (const bool up : {true, false})
            {
                if (!ContainsPoint(TexCardButton(g, rects[i], TexMoveSlot(p, up)), mx, my)) continue;
                const int to = up ? pos - 1 : pos + 1;
                if (to >= 0 && to < (int)texPendingStack.size())
                {
                    std::swap(texPendingStack[pos], texPendingStack[to]);
                    UpdatePendingStatus();
                }
                return true;
            }
        texPendingStack.erase(texPendingStack.begin() + pos);   // the card itself: back to Available
        if (texSubpackFor == p.folder.wstring()) texSubpackFor.clear();
        UpdatePendingStatus();
        return true;
    }
    return true;
}

// Mouse wheel over one of the two lists scrolls that list (true = handled).
bool WheelTexPicker(const GlassLayout& g, const RECT& row, int mx, int my, int steps)
{
    const TexParts t = TexPickerParts(g, row);
    if (ContainsPoint(t.avail, mx, my)) { texAvailScroll -= steps; TexItemRects(g, t.availList, TexAvailItems(), texAvailScroll); return true; }
    if (ContainsPoint(t.active, mx, my)) { texActiveScroll -= steps; TexItemRects(g, t.activeList, TexActiveItems(), texActiveScroll); return true; }
    return false;
}

GlassSetting TexPickerSetting(const std::vector<GlassSetting>& above)
{
    GlassSetting s;
    s.kind = GlassRowKind::Custom;
    float used = 0;   // everything under the rows above (Enabled, Keybind, Packs)
    for (const auto& row : above) used += GlassRowPitch(row);
    s.pitch = std::max(240.0f, kGlassRowBottom - GlassRowTop() - used - 0.5f);
    s.draw = [](HDC hdc, const GlassRowCtx& x) { DrawTexPicker(hdc, x); };
    s.click = [](HWND, const GlassRowCtx& x, int mx, int my, bool right) { return ClickTexPicker(x, mx, my, right); };
    return s;
}

void TextureRows(std::vector<GlassSetting>& rows)
{
    if (!texScanned)
        RefreshTextures();
    FollowGameTextureList();

    {
        GlassSetting s = InfoSetting(L"Packs", std::wstring());
        s.kind = GlassRowKind::Choice;
        s.options = {L"Refresh", L"Open inbox", L"Install all"};
        s.chosen = []() { return -1; };
        s.choose = [](int i)
        {
            if (i == 0) RefreshTextures();
            else if (i == 1)
            {
                std::error_code ec;
                std::filesystem::create_directories(PackInboxFolder(), ec);
                ShellExecuteW(nullptr, L"open", PackInboxFolder().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                texStatus = L"Put .mcpack / .mcaddon / .zip files in the folder, then press Install all";
            }
            else InstallInboxPacks();
        };
        rows.push_back(s);
    }
    rows.push_back(TexPickerSetting(rows));
}

#include "SchematicUi.h"

// Party Auto Accept: the GameTag box with Add, then the saved players (trash to remove).
void PartyRows(std::vector<GlassSetting>& rows)
{
    {
        GlassSetting s;
        s.kind = GlassRowKind::Text;
        s.label = L"Add a GameTag";
        s.text = []() { return partyInput; };
        s.on = []() { return partyAddingPlayer; };
        s.press = []() { partyAddingPlayer = true; };
        s.options = {L"Add"};
        s.choose = [](int)
        {
            if (partyInput.empty()) partyAddingPlayer = true;   // nothing typed yet: start typing in the box
            else AddPartyPlayerFromInput();
        };
        rows.push_back(s);
    }
    rows.push_back(InfoSetting(L"Status", MinecraftDataProvider::GetPartyStatusText()));
    rows.push_back(HeaderSetting(partyPlayers.empty() ? Lang::T(L"まだ誰も登録していません", L"No players saved yet") : L"Saved players"));
    for (const std::wstring& name : partyPlayers)
    {
        GlassSetting s;
        s.kind = GlassRowKind::Custom;
        s.label = name;
        const auto trash = [](const GlassRowCtx& x)
        {
            const int size = x.g.L(32), cy = (x.row.top + x.row.bottom) / 2, right = x.row.right - x.g.L(16);
            return RECT{right - size, cy - size / 2, right, cy - size / 2 + size};
        };
        s.draw = [name, trash](HDC hdc, const GlassRowCtx& x) { DrawGlassTrash(hdc, trash(x), TrashArmed(L"party:" + name), x.c); };
        s.click = [name, trash](HWND, const GlassRowCtx& x, int mx, int my, bool right)
        {
            if (right || !ContainsPoint(trash(x), mx, my)) return false;
            if (TrashConfirm(L"party:" + name))
            {
                const auto it = std::find(partyPlayers.begin(), partyPlayers.end(), name);
                if (it != partyPlayers.end()) partyPlayers.erase(it);
                SaveConfig();
            }
            return true;
        };
        rows.push_back(s);
    }
}

// A preset is in use when every module it stores is on or off exactly as it is now, and its places, colours and settings are
// the ones now (after moving something, Apply puts it back).
bool PresetInUse(const Presets::Preset& preset)
{
    static Presets::Preset now;   // asked for each row of each frame
    static std::string config;
    if (!presetNowAt || GetTickCount64() - presetNowAt > 100) { now = CapturePreset(""); config = ConfigNow(); presetNowAt = GetTickCount64(); }
    if (!Presets::SameDetails(preset, config)) return false;
    for (const auto& [key, on] : preset.states)
    {
        bool found = false;
        for (const auto& [k, v] : now.states)
            if (k == key) { found = true; if (v != on) return false; break; }
        if (!found) return false;
    }
    return !preset.states.empty();
}

// Presets: the name box with Save, then one row per preset (Apply, Update, trash).
void PresetRows(std::vector<GlassSetting>& rows)
{
    if (!presetsLoaded) LoadPresets();
    {
        GlassSetting s;
        s.kind = GlassRowKind::Text;
        s.label = L"New preset";
        s.note = presetStatus;
        s.text = []() { return presetNameText; };
        s.on = []() { return presetEditing; };
        s.press = []() { presetEditing = true; };
        s.options = {L"Save"};
        s.choose = [](int) { presetEditing = false; SavePresetFromBox(); };
        rows.push_back(s);
    }
    rows.push_back(HeaderSetting(presets.empty() ? std::wstring(Lang::T(L"まだプリセットがありません", L"No presets yet"))
                                                 : L"Presets (up to " + std::to_wstring(Presets::MaxPresets) + L")"));
    for (const auto& preset : presets)
    {
        GlassSetting s;
        s.kind = GlassRowKind::Custom;
        const std::string name = preset.name;
        s.label = Utf8ToWide(name);
        const wchar_t* const kept = preset.details.empty() ? Lang::T(L" 個オン", L" modules on") : Lang::T(L" 個オン＋設定", L" modules on + settings");   // the first: made before test350
        s.note = std::to_wstring(Presets::CountOn(preset)) + kept;
        // From the right: trash, Update, Apply.
        const auto part = [](const GlassRowCtx& x, int i)
        {
            const int cy = (x.row.top + x.row.bottom) / 2, h = x.g.L(32), right = x.row.right - x.g.L(16);
            if (i == 0) return RECT{right - h, cy - h / 2, right, cy - h / 2 + h};
            const int r = right - h - x.g.L(10) - (i - 1) * x.g.L(110);
            return RECT{r - x.g.L(100), cy - h / 2, r, cy - h / 2 + h};
        };
        s.draw = [name, part](HDC hdc, const GlassRowCtx& x)
        {
            bool inUse = false;
            for (const auto& p : presets)
                if (p.name == name && PresetInUse(p))
                {
                    // In use: a blue bar at the row's left, and Apply becomes an outlined "Active" with a tick
                    // (2026-12-17: the author found an "IN USE" tag ugly).
                    const COLORREF accent = GlassAccent();
                    const int bw = std::max(2, x.g.L(3));
                    DrawRoundBox(hdc, x.row.left, x.row.top + x.g.L(8), bw - 1, x.row.bottom - x.row.top - x.g.L(16) - 1, bw / 2, accent);
                    inUse = true;
                    break;
                }
            DrawGlassTrash(hdc, part(x, 0), TrashArmed(L"preset:" + Utf8ToWide(name)), x.c);
            DrawGlassSmallButton(hdc, x.g, part(x, 1), L"Update", false, x.c);
            if (!inUse)
                DrawGlassSmallButton(hdc, x.g, part(x, 2), L"Apply", true, x.c);
            else
            {
                const RECT r = part(x, 2);
                const COLORREF accent = GlassAccent();
                GlassRingBox(hdc, r, x.g.L(8), x.c.chip, x.c.chipA, accent, 255, std::max(1, x.g.L(1)), OverlayAlpha::AllRound);
                const std::wstring word = Lang::T(L"適用中", L"Active");
                const int size = std::max(12, x.g.L(11));
                FontStyle semi(FW_SEMIBOLD);
                const int tw = TextWidth(hdc, word, size), tick = x.g.L(10), gap = x.g.L(7);
                const int left = (r.left + r.right - tw - tick - gap) / 2, cy = (r.top + r.bottom) / 2;
                const float t = std::max(1.5f, x.g.L(18) / 10.0f);
                DrawLineSmooth(hdc, (float)left, cy + 0.0f, left + tick * 0.38f, cy + tick * 0.36f, t, accent);
                DrawLineSmooth(hdc, left + tick * 0.38f, cy + tick * 0.36f, (float)(left + tick), cy - tick * 0.42f, t, accent);
                DrawTextSimple(hdc, left + tick + gap, cy - TextMiddle(hdc, size), word, accent, size);
            }
        };
        s.click = [name, part](HWND, const GlassRowCtx& x, int mx, int my, bool right)
        {
            if (right) return false;
            for (size_t i = 0; i < presets.size(); i++)
            {
                if (presets[i].name != name) continue;
                if (ContainsPoint(part(x, 2), mx, my))
                {
                    ApplyPreset(presets[i]);
                    presetStatus = Lang::T(L"使いました：", L"Applied: ") + Utf8ToWide(name);
                }
                else if (ContainsPoint(part(x, 1), mx, my))
                {
                    presets[i] = CapturePreset(name);
                    SavePresets();
                    presetStatus = Lang::T(L"今の設定で上書きしました：", L"Updated with how things are now: ") + Utf8ToWide(name);
                }
                else if (ContainsPoint(part(x, 0), mx, my))
                {
                    if (!TrashConfirm(L"preset:" + Utf8ToWide(name)))
                        presetStatus = Lang::T(L"もう一度ごみ箱を押すと消えます：", L"Click the trash again to delete: ") + Utf8ToWide(name);
                    else
                    {
                        presetStatus = Lang::T(L"消しました：", L"Deleted: ") + Utf8ToWide(name);
                        presets.erase(presets.begin() + i);
                        SavePresets();
                    }
                }
                else
                    return false;
                return true;
            }
            return false;
        };
        rows.push_back(s);
    }
}

// ---- Layout ----
// The rows' rects from the scroll position (empty for rows out of view).
std::vector<RECT> GlassRowRects(const GlassLayout& g, const std::vector<GlassSetting>& rows)
{
    std::vector<RECT> rects(rows.size(), RECT{0, 0, 0, 0});
    if (!glassSidePanel) UpdateDawnColumns();   // (while drawing, DrawDawnPage has set them, maybe sliding)
    float y = GlassRowTop(), before = 0;   // before = the rows scrolled past
    for (int i = 0; i < glassRowScroll && i < (int)rows.size(); i++) before += GlassRowPitch(rows[i]);
    float above = before;
    for (int i = std::max(0, glassRowScroll); i < (int)rows.size(); i++)
    {
        const float h = GlassRowPitch(rows[i]) - kGlassRowGap;
        if (y + h > kGlassRowBottom) break;
        rects[i] = g.R(glassMainX, y, glassMainR - glassMainX, h);
        // On whole pixels counted from the page's first row, like the moving strip (SmoothScroll.h).
        rects[i].top = g.y + g.L(GlassRowTop()) + g.L(above) - g.L(before);
        above += GlassRowPitch(rows[i]);
        rects[i].bottom = g.y + g.L(GlassRowTop()) + g.L(above) - g.L(before);
        y += GlassRowPitch(rows[i]);
    }
    return rects;
}

// The last first row that still shows the end of the page.
int GlassRowMaxScroll(const std::vector<GlassSetting>& rows)
{
    float used = 0;
    int first = (int)rows.size();
    while (first > 0 && used + GlassRowPitch(rows[first - 1]) - kGlassRowGap <= kGlassRowBottom - GlassRowTop())
        used += GlassRowPitch(rows[--first]);
    return first;
}

void ClampGlassRowScroll(const std::vector<GlassSetting>& rows)
{
    glassRowScroll = std::clamp(glassRowScroll, 0, GlassRowMaxScroll(rows));
}

// Part `i` of a row's control: the switch / key / button box (i = 0), a slider's track, swatch or choice i,
// a text box (i = 0) and its button (i = 1), a radio mark.
RECT GlassControlRect(const GlassLayout& g, const RECT& row, const GlassSetting& s, int i)
{
    const int cy = (row.top + row.bottom) / 2, right = row.right - g.L(16), half = g.L(14);
    switch (s.kind)
    {
    case GlassRowKind::Switch:
    {
        const RECT sw{right - g.L(36), cy - g.L(10), right, cy + g.L(10)};
        if (i == 1)   // the arrow button left of the switch (opens the row's settings)
            return RECT{sw.left - g.L(12) - g.L(28), cy - half, sw.left - g.L(12), cy + half};
        return sw;
    }
    case GlassRowKind::Slider:
        return RECT{right - g.L(190), cy - g.L(10), right, cy + g.L(10)};
    case GlassRowKind::Colors:
    {
        // slot i (the rainbow button is slot 0 when there is one). Every palette starts at the same x (the hue ring
        // first), so the rows line up; room for 12 slots. A longer palette (Block Outline has 14) narrows its gaps
        // so its last swatch still ends at the row's right edge (2026-12-03: it ran past the card).
        const int slots = (int)s.colors.size() + (s.rainbow ? 1 : 0);
        const int size = g.L(22), span = 12 * size + 11 * g.L(8);
        const int gap = slots > 12 ? std::max(g.L(2), (span - slots * size) / (slots - 1)) : g.L(8);
        const int used = slots > 12 ? slots * size + (slots - 1) * gap : span;
        const int left = right - used + i * (size + gap);
        return RECT{left, cy - size / 2, left + size, cy - size / 2 + size};
    }
    case GlassRowKind::Choice:
    {
        const int w = g.L(s.options.size() > 3 ? 80 : 88), n = (int)s.options.size();
        const int left = right - n * w + i * w;
        return RECT{left, cy - half, left + w, cy + half};
    }
    case GlassRowKind::Key: case GlassRowKind::Button:
        return RECT{right - g.L(124), cy - half, right, cy + half};
    case GlassRowKind::Text:
    {
        const int button = s.options.empty() ? 0 : g.L(78) + g.L(8);
        if (i == 1) return RECT{right - g.L(78), cy - half, right, cy + half};
        return RECT{right - button - g.L(250), cy - half, right - button, cy + half};
    }
    case GlassRowKind::Radio:
    {
        const int size = g.L(20);
        return RECT{right - size, cy - size / 2, right, cy - size / 2 + size};
    }
    default:
        return RECT{0, 0, 0, 0};
    }
}

std::wstring GlassPageTitle()
{
    if (selectedCategory == MenuCategory::Settings) return RailName(3);   // the page is called what its button says
    if (selectedCategory == MenuCategory::Presets) return L"Presets";
    return FeatureTitle(detailFeature);
}

COLORREF GlassTone(int tone, const GlassColors& c)
{
    switch (tone)
    {
    case 1:  return glassDark ? RGB(96,226,196) : RGB(20,130,110);    // fine: teal (2026-12-03: cool colours)
    case 2:  return glassDark ? RGB(160,174,204) : RGB(80,94,120);    // a notice (e.g. not on this version): quiet grey-blue, not amber
    case 3:  return glassDark ? RGB(235,120,100) : RGB(190,50,40);
    default: return c.muted;
    }
}


extern ULONGLONG homeAnimUntil;

void DrawGlassRows(HDC hdc);

// The panel slides in from the right in about 0.15 s; the module list stays behind it, darker.
// ---- A module's page inside the menu (2026-12-17 design) ----
// The back button, "Modules / VISUAL" and the name at the top; a preview of how it looks in game on the left (HUD
// modules: their real drawing; Block Outline: a block with the outline); the settings on the right.
struct PreviewHud { HudElementId id; HudElement* e; bool* enabled; void (*draw)(HDC); };
bool PreviewHudOf(DetailFeature f, PreviewHud& out)
{
    switch (f)
    {
    case DetailFeature::Keystrokes:   out = {HudElementId::Keystrokes, &keystrokesHud, &keystrokesEnabled, DrawKeystrokes}; return true;
    case DetailFeature::Combo:        out = {HudElementId::Combo, &comboHud, &comboEnabled, DrawCombo}; return true;
    case DetailFeature::CPS:          out = {HudElementId::CPS, &cpsHud, &cpsEnabled, DrawCPS}; return true;
    case DetailFeature::Armor:        out = {HudElementId::Armor, &armorHud, &armorHudEnabled, DrawArmor}; return true;
    case DetailFeature::Arrows:       out = {HudElementId::Arrows, &arrowHud, &arrowCounterEnabled, DrawArrows}; return true;
    case DetailFeature::FPS:          out = {HudElementId::FPS, &fpsHud, &fpsEnabled, DrawFPS}; return true;
    case DetailFeature::Resources:    out = {HudElementId::Resources, &resourceHud, &resourceCounterEnabled, DrawResources}; return true;
    case DetailFeature::Ping:         out = {HudElementId::Ping, &pingHud, &pingEnabled, DrawPing}; return true;
    case DetailFeature::FeatureList:  out = {HudElementId::FeatureList, &featureListHud, &featureListEnabled, DrawFeatureList}; return true;
    case DetailFeature::DayTimer:     out = {HudElementId::DayTimer, &dayTimerHud, &dayTimerEnabled, DrawDayTimer}; return true;
    case DetailFeature::Coordinates:  out = {HudElementId::Coordinates, &coordinatesHud, &coordinatesEnabled, DrawCoordinates}; return true;
    case DetailFeature::PotionEffects: out = {HudElementId::PotionEffects, &potionEffectsHud, &potionEffectsEnabled, DrawPotionEffects}; return true;
    case DetailFeature::InventoryHud: out = {HudElementId::InventoryHud, &inventoryHudPlace, &inventoryHudEnabled, DrawInventoryHud}; return true;
    case DetailFeature::Timer:        out = {HudElementId::Timer, &timerHud, &timerEnabled, DrawTimer}; return true;
    case DetailFeature::TabList:      out = {HudElementId::TabList, &tabListHud, &tabListEnabled, DrawTabList}; return true;
    case DetailFeature::PackDisplay:  out = {HudElementId::PackDisplay, &packDisplayHud, &packDisplayEnabled, DrawPackDisplay}; return true;
    case DetailFeature::BlockDetails: out = {HudElementId::BlockDetails, &blockDetailsHud, &blockDetailsEnabled, DrawBlockDetails}; return true;
    default: return false;
    }
}
bool PageHasPreview()
{
    if (selectedCategory != MenuCategory::Feature || detailFeature == DetailFeature::None) return false;
    PreviewHud h{};
    return detailFeature == DetailFeature::BlockOutline || PreviewHudOf(detailFeature, h);
}
constexpr float kPreviewW = 420, kPageTop = 104;
float PreviewHeight() { return detailFeature == DetailFeature::BlockOutline ? 300.0f : 240.0f; }
// The settings' column: right of the preview, or the whole page.
void UpdateDawnColumns()
{
    glassMainX = PageHasPreview() ? kModX + kPreviewW + 16 : kModX;
    glassMainR = kModR;
}

// Draws HUD module `h` once with its element at (x, y) at scale `scale`, shown as if switched on.
void DrawPreviewHudAt(HDC hdc, const PreviewHud& h, int x, int y, float scale)
{
    const HudElement keep = *h.e;
    const HudPlace keepPlace = hudPlaces[(int)h.id];
    const bool keepOn = *h.enabled, keepEdit = hudEditMode;
    h.e->x = x; h.e->y = y; h.e->scale = scale;
    *h.enabled = true;
    hudEditMode = true;   // the HUD draws itself while the menu is open only in the editor
    h.draw(hdc);
    hudEditMode = keepEdit;
    *h.enabled = keepOn;
    *h.e = keep;
    hudPlaces[(int)h.id] = keepPlace;
}

void DrawModulePreview(HDC hdc, const GlassLayout& g, const GlassColors& c, const RECT& box)
{
    // A dark sky-to-ground box behind it.
    KeepSolid(box, g.L(12));
    GlassBox(hdc, box, g.L(12), MixRgb(c.chip, RGB(20,40,80), 20), 255);
    {
        const int h = box.bottom - box.top, top = box.top + h * 58 / 100;
        GlassBox(hdc, RECT{box.left, top, box.right, box.bottom}, g.L(12), MixRgb(c.chip, RGB(40,70,40), 22), 255,
                 OverlayAlpha::Corners(OverlayAlpha::Square, OverlayAlpha::Round, OverlayAlpha::Square, OverlayAlpha::Round));
    }
    {
        FontStyle semi(FW_SEMIBOLD);
        const int small = std::max(12, g.L(12));
        DrawTextSimple(hdc, box.left + g.L(14), box.top + g.L(12), Lang::T(L"ゲーム内の表示", L"In game"), c.muted, small);
    }
    const int cx = (box.left + box.right) / 2, cy = (box.top + box.bottom) / 2 + g.L(8);
    if (detailFeature == DetailFeature::BlockOutline)
    {
        const float u = (float)g.L(80);
        const float top[4][2] = {{0, -1}, {0.87f, -0.5f}, {0, 0}, {-0.87f, -0.5f}};
        const float left[4][2] = {{-0.87f, -0.5f}, {0, 0}, {0, 1}, {-0.87f, 0.5f}};
        const float right[4][2] = {{0, 0}, {0.87f, -0.5f}, {0.87f, 0.5f}, {0, 1}};
        const auto face = [&](const float (*p)[2], COLORREF col)
        {
            float xs[4], ys[4];
            for (int k = 0; k < 4; k++) { xs[k] = cx + p[k][0] * u; ys[k] = cy + p[k][1] * u; }
            FillPolygonSmooth(hdc, xs, ys, 4, col);
        };
        face(top, RGB(107,171,62)); face(left, RGB(138,90,51)); face(right, RGB(110,70,40));
        const float hex[6][2] = {{0, -1}, {0.87f, -0.5f}, {0.87f, 0.5f}, {0, 1}, {-0.87f, 0.5f}, {-0.87f, -0.5f}};
        const COLORREF ink = BlockOutlineColor();
        const float w = std::max(2.0f, (float)g.L(2.5f));
        for (int k = 0; k < 6; k++)
            DrawLineSmooth(hdc, cx + hex[k][0] * u, cy + hex[k][1] * u, cx + hex[(k + 1) % 6][0] * u, cy + hex[(k + 1) % 6][1] * u, w, ink);
        return;
    }
    PreviewHud h{};
    if (!PreviewHudOf(detailFeature, h)) return;
    // Measure it first in a scratch picture (the HUD's size depends on its settings), then draw it centred.
    const int sw = box.right - box.left, sh = box.bottom - box.top - g.L(36);
    const float scale = std::clamp(g.s, 0.6f, 1.6f);
    RECT ink{0, 0, 0, 0};
    {
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = sw * 2; bi.bmiHeader.biHeight = -sh * 2;
        bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        HDC mem = CreateCompatibleDC(hdc);
        HBITMAP bmp = mem ? CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
        if (bmp && bits)
        {
            HGDIOBJ old = SelectObject(mem, bmp);
            uint32_t* px = (uint32_t*)bits;
            const int W = sw * 2, H = sh * 2;
            for (int k = 0; k < W * H; k++) px[k] = 0xFF00FF;
            HDC keepDc = smoothDc; uint32_t* keepBits = smoothBits; const int keepW = smoothW, keepH = smoothH;
            const size_t t1 = translucentRects.size(), t2 = glassShapes.size();
            smoothDc = mem; smoothBits = px; smoothW = W; smoothH = H;
            DrawPreviewHudAt(mem, h, 8, 8, scale);
            smoothDc = keepDc; smoothBits = keepBits; smoothW = keepW; smoothH = keepH;
            translucentRects.resize(t1); glassShapes.resize(t2);
            int l = W, t = H, r = 0, b = 0;
            for (int y = 0; y < H; y++)
                for (int x = 0; x < W; x++)
                    if ((px[(size_t)y * W + x] & 0xFFFFFF) != 0xFF00FF)
                    { l = std::min(l, x); t = std::min(t, y); r = std::max(r, x + 1); b = std::max(b, y + 1); }
            if (r > l) ink = RECT{l, t, r, b};
            SelectObject(mem, old);
        }
        if (bmp) DeleteObject(bmp);
        if (mem) DeleteDC(mem);
    }
    const int iw = ink.right - ink.left, ih = ink.bottom - ink.top;
    const int x = cx - iw / 2 - (ink.left - 8), y = box.top + g.L(36) + std::max(0, sh - ih) / 2 - (ink.top - 8);   // a longer one: from its top
    const int saved = SaveDC(hdc);
    IntersectClipRect(hdc, box.left + 2, box.top + 2, box.right - 2, box.bottom - 2);
    int width = 0, height = 0;
    const uint32_t* const bits = DibPixels(hdc, width, height);
    const RECT inside{std::max<LONG>(0, box.left + 2), std::max<LONG>(0, box.top + 2), std::min<LONG>(width, box.right - 2), std::min<LONG>(height, box.bottom - 2)};
    if (bits && inside.right > inside.left && inside.bottom > inside.top)
    {
        GdiFlush();
        previewGround.box = inside;
        previewGround.pixels.clear();
        for (int row = inside.top; row < inside.bottom; row++)
            previewGround.pixels.insert(previewGround.pixels.end(), bits + (size_t)row * width + inside.left, bits + (size_t)row * width + inside.right);
        previewGround.on = true;
    }
    const bool tracking = inkTracking;
    if (previewGround.on) inkTracking = false;
    DrawPreviewHudAt(hdc, h, x, y, scale);
    inkTracking = tracking;
    previewGround.on = false;
    RestoreDC(hdc, saved);
}

// The module page / Settings page inside the menu window.
void DrawDawnPage(HDC hdc)
{
    const GlassLayout g = GetGlassLayout();
    const GlassColors c = GlassTheme();
    DrawListFrame(hdc, g, c);
    UpdateDawnColumns();
    const float t = MenuPageT(160);
    const float shift = menuPageDir > 0 ? (1 - t) * 32 : 0;
    const float keepX = glassMainX, keepR = glassMainR;
    glassMainX += shift; glassMainR += shift;
    if (PageHasPreview())
        DrawModulePreview(hdc, g, c, g.R(kModX + shift, kPageTop, kPreviewW, PreviewHeight()));
    glassSidePanel = true;   // no old frame
    DrawGlassRows(hdc);
    glassSidePanel = false;
    glassMainX = keepX; glassMainR = keepR;
}

// One row of a settings page in `row`; `first` / `last` = it begins / ends its card.
void DrawGlassRow(HDC hdc, const GlassLayout& g, const GlassColors& c, const GlassSetting& s, const RECT& row, bool first, bool last)
{
    const int labelSize = std::max(12, g.L(12.5f)), noteSize = std::max(12, g.L(10)), smallSize = std::max(12, g.L(11));
    const int mid = (row.top + row.bottom) / 2;
    if (s.kind == GlassRowKind::Header)
    {
        std::wstring caps = s.label;
        for (wchar_t& ch : caps) ch = (wchar_t)towupper(ch);
        // Close to the card it names, away from the one above (2026-12-03 review).
        DrawCaps(hdc, row.left + g.L(4), row.bottom - g.L(8) - TextMiddle(hdc, std::max(8, g.L(12))) * 2, caps, MixRgb(c.muted, c.text, 18),
                 std::max(8, g.L(12)), g.L(2));
        return;
    }
    const bool lit = s.lit && s.lit();
    {
        using namespace OverlayAlpha;
        const RECT box = row;
        GlassBox(hdc, box, g.L(12), c.fill, c.fillA,
                 Corners(first ? Round : Square, first ? Round : Square, last ? Round : Square, last ? Round : Square));
        if (!first)
        {
            HBRUSH line = CreateSolidBrush(c.line);
            const RECT hair{row.left + g.L(16), row.top, row.right - g.L(16), row.top + std::max(1, g.L(1))};
            FillRect(hdc, &hair, line);
            DeleteObject(line);
        }
        if (lit)   // in use (an active texture pack): an accent bar at its left edge
            DrawRoundBox(hdc, row.left + g.L(6), row.top + g.L(14), std::max(2, g.L(3)) - 1, row.bottom - row.top - g.L(28) - 1, g.L(1),
                         GlassAccent());
    }
    const COLORREF ink = s.dim ? c.muted : c.text;
    const COLORREF soft = c.muted;
    const bool showNote = !s.note.empty();   // only ever how things are now, or why something does not work (2026-12-17)
    int textX = row.left + g.L(16);
    if (s.kind == GlassRowKind::Custom && s.label.empty()) textX = row.left;
    {
        FontStyle bold(FW_SEMIBOLD);
        if (!showNote)
            DrawTextSimple(hdc, textX, mid - TextMiddle(hdc, labelSize), s.label, ink, labelSize);
        else
            DrawTextSimple(hdc, textX, mid - g.L(15), s.label, ink, labelSize);
    }
    if (showNote)
    {
        FontStyle semi(FW_SEMIBOLD);
        DrawTextSimple(hdc, textX, mid + g.L(1), HudJapanese::Note(s.note, !Lang::English()), soft, noteSize);
    }

    switch (s.kind)
    {
    case GlassRowKind::Switch:
        DrawGlassSwitch(hdc, GlassControlRect(g, row, s, 0), s.on && s.on(), c, false);
        if (s.toggleExpand)
        {
            const RECT r = GlassControlRect(g, row, s, 1);
            const bool open = s.expanded && s.expanded();
            GlassBox(hdc, r, g.L(10), open ? GlassAccent() : c.panel, open ? kGlassAccentAlpha : c.panelA);
            DrawChevron(hdc, (r.left + r.right) / 2, (r.top + r.bottom) / 2, open, open ? RGB(255,255,255) : c.text, std::max(3, g.L(5)));
        }
        break;
    case GlassRowKind::Slider:
    {
        const RECT r = GlassControlRect(g, row, s, 0);
        const float t = std::clamp(s.value ? s.value() : 0.0f, 0.0f, 1.0f);
        const int th = std::max(4, g.L(6)), ty = mid - th / 2, knob = g.L(20);
        const int kx = r.left + knob / 2 + (int)std::lround(t * (r.right - r.left - knob));
        if (s.gradient)
        {
            // A colour track: thicker, filled with the colours it picks (2 px strips).
            const int gh = std::max(8, g.L(12)), gy = mid - gh / 2, w = r.right - r.left;
            KeepSolid(RECT{r.left, gy, r.right, gy + gh});
            for (int x = 0; x < w; x += 2)
            {
                HBRUSH brush = CreateSolidBrush(s.gradient(x / (float)std::max(1, w - 1)));
                const RECT strip{r.left + x, gy, std::min((int)r.right, (int)(r.left + x + 2)), gy + gh};
                FillRect(hdc, &strip, brush);
                DeleteObject(brush);
            }
        }
        else
        {
            DrawRoundBox(hdc, r.left, ty, r.right - r.left - 1, th - 1, th / 2, c.track);
            DrawRoundBox(hdc, r.left, ty, std::max(th, (int)(kx - r.left)) - 1, th - 1, th / 2, s.dim ? c.muted : GlassAccent());
        }
        if (s.gradient)
            DrawRoundBox(hdc, kx - knob / 2 - 2, mid - knob / 2 - 2, knob + 3, knob + 3, knob / 2 + 2, RGB(60,64,78));
        DrawRoundBox(hdc, kx - knob / 2, mid - knob / 2, knob - 1, knob - 1, knob / 2, RGB(255,255,255));
        if (s.text)
        {
            const std::wstring text = s.text();
            DrawTextSimple(hdc, r.left - g.L(16) - TextWidth(hdc, text, smallSize), mid - TextMiddle(hdc, smallSize), text, ink, smallSize);
        }
        break;
    }
    case GlassRowKind::Colors:
    {
        const int chosen = s.chosen ? s.chosen() : -1;
        const int off = s.rainbow ? 1 : 0, count = (int)s.colors.size();
        for (int slot = 0; slot < count + off; slot++)
        {
            const int k = slot == 0 && s.rainbow ? count : slot - off;   // palette index (count = your own colour)
            const RECT r = GlassControlRect(g, row, s, slot);
            const int w = r.right - r.left, ring = std::max(2, g.L(1.5f));
            const bool round = k == count || (k == 0 && s.moving);
            const int corner = round ? w / 2 : g.L(6);
            if (k == chosen)   // an accent ring with a light gap
            {
                const int gapPx = std::max(1, g.L(1.5f)), o = ring + gapPx;
                DrawRoundBox(hdc, r.left - o, r.top - o, w + 2 * o - 1, w + 2 * o - 1, corner + o, GlassAccent());
                DrawRoundBox(hdc, r.left - gapPx, r.top - gapPx, w + 2 * gapPx - 1, w + 2 * gapPx - 1, corner + gapPx,
                             glassDark ? RGB(30,36,50) : RGB(252,253,255));
            }
            if (k == count)
            {
                // Your own colour: a ring of twelve hues.
                const float cx = (r.left + r.right) / 2.0f, cy = (r.top + r.bottom) / 2.0f, outer = w / 2.0f, inner = w * 0.22f;
                for (int q = 0; q < 12; q++)
                {
                    float xs[8], ys[8];
                    const float a0 = (q * 30 - 90 - 0.5f) * 3.14159265f / 180, a1 = ((q + 1) * 30 - 90 + 0.5f) * 3.14159265f / 180;
                    for (int k = 0; k < 4; k++)
                    {
                        const float a = a0 + (a1 - a0) * k / 3;
                        xs[k] = cx + outer * std::cos(a); ys[k] = cy + outer * std::sin(a);
                        xs[7 - k] = cx + inner * std::cos(a); ys[7 - k] = cy + inner * std::sin(a);
                    }
                    FillPolygonSmooth(hdc, xs, ys, 8, HsvToRgb(GlassHsv{q * 30, 78, 96}));
                }
                continue;
            }
            // A swatch can be a glass colour of this page (the panel's tint): nudge it so it stays solid.
            const COLORREF col = round && k == 0 ? s.moving() : s.colors[k];
            if (k != chosen)   // a hairline so dark (or light) swatches stay visible on the panel
                DrawRoundBox(hdc, r.left - 1, r.top - 1, w + 1, w + 1, corner + 1, MixRgb(c.fill, c.text, 22));
            DrawRoundBox(hdc, r.left, r.top, w - 1, w - 1, corner, RGB(GetRValue(col), GetGValue(col), GetBValue(col) ^ 1));
            KeepSolid(RECT{r.left, r.top, r.left + w, r.top + w}, corner);
        }
        break;
    }
    case GlassRowKind::Choice:
    {
        // One segmented control: a track, the chosen part in the accent colour, hairlines between the others.
        const int chosen = s.chosen ? s.chosen() : -1, n = (int)s.options.size();
        if (n == 0) break;
        const RECT first = GlassControlRect(g, row, s, 0), lastR = GlassControlRect(g, row, s, n - 1);
        GlassBox(hdc, RECT{first.left, first.top, lastR.right, lastR.bottom}, g.L(5), c.chip, c.chipA);
        const int pad = std::max(2, g.L(3));
        for (int k = 0; k < n; k++)
        {
            const RECT r = GlassControlRect(g, row, s, k);
            if (k == chosen)
                GlassBox(hdc, RECT{r.left + pad, r.top + pad, r.right - pad, r.bottom - pad}, g.L(4), GlassAccent(), kGlassAccentAlpha);
            else if (k > 0 && k - 1 != chosen)
            {
                HBRUSH line = CreateSolidBrush(c.line);
                const RECT d{r.left, r.top + g.L(9), r.left + std::max(1, g.L(1)), r.bottom - g.L(9)};
                FillRect(hdc, &d, line);
                DeleteObject(line);
            }
            FontStyle semi(k == chosen ? FW_BOLD : FW_SEMIBOLD);
            DrawTextCentered(hdc, r.left, r.top, r.right - r.left, r.bottom - r.top, s.options[k],
                             k == chosen ? RGB(255,255,255) : c.text, std::max(12, g.L(11)));
        }
        break;
    }
    case GlassRowKind::Key: case GlassRowKind::Button:
    {
        const RECT r = GlassControlRect(g, row, s, 0);
        std::wstring caption;
        bool waiting = false;
        if (s.kind == GlassRowKind::Key)
        {
            const int* key = KeyTargetOf(s.keyOf, s.keySlot);
            waiting = waitingForShortcut && shortcutFeature == s.keyOf && shortcutSlot == s.keySlot;
            caption = waiting ? std::wstring(Lang::T(L"キーを押す", L"Press a key...")) : KeyName(key ? *key : 0);
        }
        else
            caption = s.text ? s.text() : L"";
        DrawGlassSmallButton(hdc, g, r, caption, waiting, c);
        break;
    }
    case GlassRowKind::Text:
    {
        const RECT r = GlassControlRect(g, row, s, 0);
        const bool typing = s.on && s.on();
        const int ring = std::max(1, g.L(2));
        if (typing)
            GlassBox(hdc, r, g.L(10), GlassAccent(), kGlassAccentAlpha);
        GlassBox(hdc, typing ? RECT{r.left + ring, r.top + ring, r.right - ring, r.bottom - ring} : r, g.L(10) - (typing ? ring : 0),
                 c.panel, c.panelA);
        const std::wstring text = s.text ? s.text() : L"";
        const bool caret = typing && (GetTickCount64() / 500) % 2;
        DrawTextSimple(hdc, r.left + g.L(12), (r.top + r.bottom) / 2 - TextMiddle(hdc, smallSize),
                       text.empty() && !typing ? std::wstring(Lang::T(L"クリックして入力", L"Click to type")) : text + ImeTail(typing, caret),
                       text.empty() && !typing ? c.muted : c.text, smallSize);
        if (typing)   // the IME's candidate list opens under the caret
            imeAnchor = {r.left + g.L(12) + TextWidth(hdc, text + imeComposing, smallSize), r.bottom + g.L(4)};
        if (!s.options.empty())
            DrawGlassSmallButton(hdc, g, GlassControlRect(g, row, s, 1), s.options[0], true, c);
        break;
    }
    case GlassRowKind::Radio:
    {
        const RECT r = GlassControlRect(g, row, s, 0);
        const int size = r.right - r.left, ring = std::max(2, g.L(2.5f));
        const bool on = s.on && s.on();
        DrawRoundBox(hdc, r.left, r.top, size - 1, size - 1, size / 2, on ? GlassAccent() : c.track);
        if (on)
        {
            const int dot = size / 2 - 1;
            DrawRoundBox(hdc, r.left + (size - dot) / 2, r.top + (size - dot) / 2, dot - 1, dot - 1, dot / 2, RGB(255,255,255));
        }
        else
            DrawRoundBox(hdc, r.left + ring, r.top + ring, size - 2 * ring - 1, size - 2 * ring - 1, size / 2 - ring, c.text == RGB(34,38,52) ? RGB(250,251,253) : RGB(40,44,58));
        break;
    }
    case GlassRowKind::Info:
        if (s.text)
        {
            const std::wstring text = HudJapanese::Note(s.text(), !Lang::English());   // a status line
            DrawTextSimple(hdc, row.right - g.L(20) - TextWidth(hdc, text, smallSize), mid - TextMiddle(hdc, smallSize), text,
                           GlassTone(s.tone ? s.tone() : 0, c), smallSize);
        }
        break;
    case GlassRowKind::Custom:
        if (s.draw) s.draw(hdc, GlassRowCtx{g, row, c, lit});
        break;
    default:
        break;
    }
}

void DrawGlassRows(HDC hdc)
{
    const GlassLayout g = GetGlassLayout();
    const GlassColors c = GlassTheme();
    if (!glassSidePanel)
        DrawGlassFrame(hdc, g, c, selectedCategory == MenuCategory::Settings ? GlassRail::Settings
                                  : selectedCategory == MenuCategory::Presets ? GlassRail::Presets : GlassRail::Mods);

    DrawGlassTitle(hdc, g, c, GlassPageTitle());

    // Frame Generation has no page of its own any more (it is at the top of Optimization's): whatever opened it
    // (the home chips, 2026-10-28) shows Optimization's page at its Frame Generation part.
    bool toFrameGen = glassToFrameGen;
    glassToFrameGen = false;
    if (selectedCategory == MenuCategory::Feature && detailFeature == DetailFeature::FrameGen)
    {
        detailFeature = DetailFeature::Lite;
        toFrameGen = true;
    }
    if (toFrameGen) frameGenOpen = true;   // opened for its settings: show them

    // Another page than last time: start at its top.
    static int shownPage = -3;
    const int page = selectedCategory == MenuCategory::Settings ? -1 : selectedCategory == MenuCategory::Presets ? -2 : (int)detailFeature;
    if (page != shownPage)
    {
        shownPage = page;
        glassRowScroll = 0;
    }

    const std::vector<GlassSetting> rows = GlassSettings();
    if (toFrameGen)
        for (int i = 0; i < (int)rows.size(); i++)
            if (rows[i].kind == GlassRowKind::Header && rows[i].label == L"Frame Generation")
            {
                glassRowScroll = i;
                break;
            }
    ClampGlassRowScroll(rows);
    const std::vector<RECT> rects = GlassRowRects(g, rows);
    // Rows sit together in groups (one card, hairlines between rows) split by the headers. A switch's own settings
    // join its card (shown under it while its arrow is open; 2026-12-20, no longer indented).
    const auto visible = [&](int k) { return k >= 0 && k < (int)rows.size() && rects[k].right > rects[k].left; };
    const auto sameGroup = [&](int a, int b)
    {
        return visible(a) && visible(b) && rows[a].kind != GlassRowKind::Header && rows[b].kind != GlassRowKind::Header;
    };
    for (int i = 0; i < (int)rows.size(); i++)
        if (visible(i)) DrawGlassRow(hdc, g, c, rows[i], rects[i], !sameGroup(i - 1, i), !sameGroup(i, i + 1));

    // Scrollbar, when some rows are out of view.
    const int maxScroll = GlassRowMaxScroll(rows);
    if (maxScroll > 0)
    {
        int shown = 0;
        for (const RECT& r : rects) shown += r.right > r.left;
        DrawGlassScrollbar(hdc, g, c, GlassRowTop(), kGlassRowBottom - GlassRowTop(), glassRowScroll, maxScroll + shown, shown);
    }
}

// A slider follows the mouse while its row is dragged; `done` (button released) saves it.
void DragGlassSlider(int mx, bool done)
{
    const std::vector<GlassSetting> rows = GlassSettings();
    if (glassSliderDrag < 0 || glassSliderDrag >= (int)rows.size() || rows[glassSliderDrag].kind != GlassRowKind::Slider)
    {
        glassSliderDrag = -1;
        ReleaseCapture();
        return;
    }
    const GlassLayout g = GetGlassLayout();
    const GlassSetting& s = rows[glassSliderDrag];
    const RECT row = GlassRowRects(g, rows)[glassSliderDrag];
    const RECT r = GlassControlRect(g, row, s, 0);
    const int knob = g.L(20), span = std::max(1, (int)(r.right - r.left - knob));
    if (s.setValue && r.right > r.left)
        s.setValue(std::clamp((mx - r.left - knob / 2) / (float)span, 0.0f, 1.0f));
    if (done)
    {
        glassSliderDrag = -1;
        ReleaseCapture();
        SaveConfig();
        if (s.released) s.released();
    }
}

// ---- Smooth scrolling (SmoothScroll.h; design 2026-12-22) ----
// Everything a running scroll needs: the page's rows (tops and heights in pixels from the content's top), the
// strip they are drawn into once each, and the finished picture around them.
struct ScrollStrip
{
    int left = 0, width = 0, height = 0;                 // columns of the window; the content's height
    std::vector<float> tops, bottoms;                    // per row: its scroll offset, and the view's bottom when it is first
    std::vector<int> drawAt, drawH;                      // per row: where it sits in the strip
    std::vector<char> ready;
    std::vector<GlassSetting> rows;                      // Rows
    std::vector<OverlayAlpha::Kept> kept;   // pictures in the rows (KeepSolid), in strip rows
    std::vector<uint32_t> px, picture;
    int viewW = 0, viewH = 0;
    int page = 0;
    bool valid = false;
} scrollStrip;

int MenuScrollPageId() { return (int)selectedCategory << 16 | (int)detailFeature; }
int MenuScrollTarget() { return menuScroll.page == ScrollPage::List ? featureScrollRow : glassRowScroll; }

void StopMenuScroll()
{
    menuScroll.page = ScrollPage::None;
    menuScroll.spring = {};
    scrollStrip = ScrollStrip{};
    cardMotion.Clear();
}

// A whole menu frame is being drawn while the list moves (a click, a toast, not drawn in the game): the module
// list draws itself where it is; a settings page is shown where it is going.
void MenuScrollFullFrame()
{
    const double now = ToastClockMs();
    scrollStrip.valid = false;
    menuScroll.spring.Step(MenuScrollTarget(), now - menuScroll.at);
    menuScroll.at = now;
    if (menuScroll.page == ScrollPage::Rows || !menuScroll.spring.moving) StopMenuScroll();
}

double MonitorFrameMs()
{
    MONITORINFOEXW monitor{};
    monitor.cbSize = sizeof(monitor);
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    if (GetMonitorInfoW(MonitorFromWindow(overlayWindow, MONITOR_DEFAULTTONEAREST), &monitor) &&
        EnumDisplaySettingsW(monitor.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1)
        return 1000.0 / std::clamp((int)mode.dmDisplayFrequency, 60, 240);
    return 1000.0 / 60;
}

bool UpdateListHover(int mx, int my);
// The wheel moved the shown page by `by` rows. True = it scrolls there (no whole menu frame is needed).
bool ScrollMenu(ScrollPage page, int by)
{
    if (by == 0) return true;
    const int id = MenuScrollPageId();
    if (MenuScrolling() && (menuScroll.page != page || scrollStrip.page != id)) StopMenuScroll();
    int& row = page == ScrollPage::List ? featureScrollRow : glassRowScroll;
    const int from = row;
    row += by;
    if (page == ScrollPage::List) ClampListScroll();
    else ClampGlassRowScroll(GlassSettings());
    if (row == from) return true;
    if (!menuAnimation) { StopMenuScroll(); return false; }
    if (!MenuScrolling())
    {
        cardMotion.Clear();   // the strip has the cards at rest
        menuScroll.page = page;
        menuScroll.spring.Rest(from);
        menuScroll.at = menuScroll.next = ToastClockMs();
        menuScroll.period = MonitorFrameMs();
        scrollStrip.page = id;
        modsHover = -1;
    }
    menuScroll.spring.moving = true;
    return true;
}

// Measures the page's rows and takes the finished picture around them.
bool PrepareScrollStrip(const GlassLayout& g, int w, int h)
{
    ScrollStrip& t = scrollStrip;
    t.kept.clear(); t.tops.clear(); t.bottoms.clear(); t.drawAt.clear(); t.drawH.clear(); t.rows.clear();
    float right = kModR, x = kModX;
    const auto at = [&](float y) { return (int)std::lround(y * g.s); };
    if (menuScroll.page == ScrollPage::List)
    {
        const int rows = ListRowCount(), pinned = ListPinnedCount();
        const int split = pinned > 0 && pinned < (int)GlassFeatures().size() ? (pinned + kListCols - 1) / kListCols : rows;
        for (int k = 0; k < rows; k++)
        {
            t.tops.push_back((float)at(k * kTilePitch));
            t.bottoms.push_back((ListViewBottom() - kModTop) * g.s);
            t.drawAt.push_back(at(k * kTilePitch + (k >= split ? kPinGap : 0)));
            t.drawH.push_back(g.L(kTileH));
        }
    }
    else
    {
        t.rows = GlassSettings();
        UpdateDawnColumns();
        x = glassMainX; right = glassMainR;
        const float room = kGlassRowBottom - GlassRowTop();
        float y = 0;
        for (size_t k = 0; k < t.rows.size(); k++)
        {
            float bottom = 0;
            for (size_t n = k; n < t.rows.size() && bottom + GlassRowPitch(t.rows[n]) - kGlassRowGap <= room; n++) bottom += GlassRowPitch(t.rows[n]);
            t.tops.push_back((float)at(y));
            t.bottoms.push_back((float)(at(y + bottom) - at(y)));
            t.drawAt.push_back(at(y));
            y += GlassRowPitch(t.rows[k]);
            t.drawH.push_back(at(y) - t.drawAt.back());
        }
    }
    if (t.tops.empty()) return false;
    const int edge = g.L(2);
    t.left = std::max(0, g.x + g.L(x) - edge);
    t.width = std::min(w, g.x + g.L(right) + edge) - t.left;
    t.height = t.drawAt.back() + t.drawH.back();
    if (t.width <= 0 || t.height <= 0 || t.height > 60000) return false;
    const COLORREF p = GlassTheme().panel;
    const uint32_t panel = 0xFF000000u | (uint32_t)GetRValue(p) << 16 | (uint32_t)GetGValue(p) << 8 | GetBValue(p);
    t.px.assign((size_t)t.width * t.height, panel);
    t.ready.assign(t.tops.size(), 0);
    if (menuScroll.page == ScrollPage::List)
        for (size_t k = 1; k < t.drawAt.size(); k++)   // the hairline under the pinned ones
            if (t.drawAt[k] - t.drawAt[k - 1] > g.L(kTilePitch) + 1)
            {
                const COLORREF l = GlassTheme().line;
                const uint32_t ink = 0xFF000000u | (uint32_t)GetRValue(l) << 16 | (uint32_t)GetGValue(l) << 8 | GetBValue(l);
                const int line = t.drawAt[k] - g.L((kTileGap + kPinGap) / 2);
                for (int y = line; y < line + std::max(1, g.L(1)); y++)
                    std::fill_n(t.px.data() + (size_t)y * t.width + edge, std::max(0, t.width - 2 * edge), ink);
            }
    const uint32_t* now = MyClientHudFrame::Pixels(hudFrame.Data());   // only the HUD writes it
    if (MenuVeiled())
    {
        if (menuSolid.size() != (size_t)w * h) return false;
        now = menuSolid.data();
    }
    t.picture.assign(now, now + (size_t)w * h);
    t.viewW = w; t.viewH = h;
    t.valid = true;
    // At rest the whole rows on screen are in that picture already: only the ones coming in are drawn. On a settings
    // page the first and last shown have a cut card's round corners, so they are drawn again.
    const int first = (int)menuScroll.spring.x;
    if (first == menuScroll.spring.x && menuScroll.spring.v == 0 && GetTickCount64() >= switchAnimUntil)
    {
        const bool list = menuScroll.page == ScrollPage::List;
        const int top = g.y + g.L(list ? kModTop : GlassRowTop()), count = (int)t.tops.size();
        int end = first;
        while (end < count && t.drawAt[end] + t.drawH[end] - (int)t.tops[first] <= (int)std::lround(t.bottoms[first])) end++;
        for (int k = first + (list ? 0 : 1); k < end - (list ? 0 : 1); k++)
        {
            const int y0 = top + t.drawAt[k] - (int)t.tops[first];
            if (y0 < 0 || y0 + t.drawH[k] > h) continue;
            for (int y = 0; y < t.drawH[k]; y++)
                std::copy_n(t.picture.data() + (size_t)(y0 + y) * w + t.left, t.width, t.px.data() + (size_t)(t.drawAt[k] + y) * t.width);
            t.ready[k] = 1;
            for (auto r : menuKept)
                if (r.top >= y0 && r.bottom <= y0 + t.drawH[k] && r.left >= t.left)
                {
                    r.top += t.drawAt[k] - y0; r.bottom += t.drawAt[k] - y0;
                    t.kept.push_back(r);
                }
        }
    }
    return true;
}

// Draws row k of the page into the strip, finished like the whole menu's picture (round corners, text edges).
void DrawScrollStripRow(const GlassLayout& g, const GlassColors& c, int k)
{
    ScrollStrip& t = scrollStrip;
    if (k < 0 || k >= (int)t.ready.size() || t.ready[k]) return;
    t.ready[k] = 1;
    static HDC dc = nullptr;
    static HBITMAP bitmap = nullptr;
    static uint32_t* bits = nullptr;
    static int w = 0, h = 0;
    const int height = t.drawH[k];
    if (!dc) dc = CreateCompatibleDC(nullptr);
    if (!bitmap || w != t.viewW || h < height)
    {
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = t.viewW;
        info.bmiHeader.biHeight = -std::max(height, h);
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* pixels = nullptr;
        HBITMAP made = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
        if (!made) return;
        SelectObject(dc, made);
        if (bitmap) DeleteObject(bitmap);
        bitmap = made; bits = static_cast<uint32_t*>(pixels);
        h = std::max(height, h); w = t.viewW;
    }
    // Drawn with the menu's own code, on this small picture instead of the window's.
    const HDC keepDc = smoothDc;
    uint32_t* const keepBits = smoothBits;
    const int keepW = smoothW, keepH = smoothH;
    std::vector<OverlayAlpha::Translucent> rects;
    std::vector<OverlayAlpha::Glass> shapes;
    std::vector<OverlayAlpha::Ink> inks;
    std::vector<OverlayAlpha::Kept> kept;
    rects.swap(translucentRects); shapes.swap(glassShapes); inks.swap(textInks); kept.swap(menuKept);
    smoothDc = dc; smoothBits = bits; smoothW = w; smoothH = height;
    scrollStripDrawing = true;
    GlassBox(dc, RECT{0, 0, w, height}, 0, c.panel, 255);
    GlassLayout at = g;   // the row at the top of the small picture
    at.y = 0;
    if (menuScroll.page == ScrollPage::List)
    {
        const std::vector<DetailFeature> list = GlassFeatures();
        const int pinned = ListPinnedCount();
        for (int pos = 0; pos < (int)list.size(); pos++)
            if (ListRowOf(pos, pinned) == k)
                DrawModTile(dc, at, c, ListTileRectAt(at, pos, 0), list[pos], false);
    }
    else
    {
        const auto card = [&](int n) { return n >= 0 && n < (int)t.rows.size() && t.rows[n].kind != GlassRowKind::Header; };
        const RECT row = at.R(glassMainX, 0, glassMainR - glassMainX, GlassRowPitch(t.rows[k]) - kGlassRowGap);
        const bool side = glassSidePanel;
        glassSidePanel = true;
        DrawGlassRow(dc, at, c, t.rows[k], RECT{row.left, 0, row.right, height}, !card(k - 1), !card(k + 1));
        glassSidePanel = side;
    }
    GdiFlush();
    OverlayAlpha::Convert(bits, w, height, translucentRects);
    OverlayAlpha::SoftenInk(bits, w, height, translucentRects, textInks);
    OverlayAlpha::SmoothGlass(bits, w, height, glassShapes);
    scrollStripDrawing = false;
    smoothDc = keepDc; smoothBits = keepBits; smoothW = keepW; smoothH = keepH;
    rects.swap(translucentRects); shapes.swap(glassShapes); inks.swap(textInks); kept.swap(menuKept);
    for (auto& r : kept) { r.top += t.drawAt[k]; r.bottom += t.drawAt[k]; t.kept.push_back(r); }
    for (int y = 0; y < height && t.drawAt[k] + y < t.height; y++)
        std::copy_n(bits + (size_t)y * w + t.left, t.width, t.px.data() + (size_t)(t.drawAt[k] + y) * t.width);
}

// The view of the scrolling page in window rows: where its first row starts and, now, where it is cut.
void MenuScrollView(const GlassLayout& g, int& top, int& bottom)
{
    top = g.y + g.L(menuScroll.page == ScrollPage::List ? kModTop : GlassRowTop());
    bottom = top + (int)std::lround(SmoothScroll::At(scrollStrip.bottoms, menuScroll.spring.x));
}

// A click at window row `my` while a settings page still moves: how far the row seen there is from where it will be.
int MenuScrollClickShift(const GlassLayout& g, int my)
{
    if (menuScroll.page != ScrollPage::Rows || !scrollStrip.valid) return 0;
    int top = 0, bottom = 0;
    MenuScrollView(g, top, bottom);
    if (my < top || my >= bottom) return 0;
    return (int)std::lround(SmoothScroll::At(scrollStrip.tops, menuScroll.spring.x) - SmoothScroll::At(scrollStrip.tops, glassRowScroll));
}

// One frame of the scroll, straight into the picture the game shows. False = a whole menu frame is needed.
bool DrawMenuScrollFrame(int w, int h)
{
    ScrollStrip& t = scrollStrip;
    const double start = ToastClockMs();
    const GlassColors c = GlassTheme();
    const bool list = menuScroll.page == ScrollPage::List;
    if (c.panelA != 255 || t.page != MenuScrollPageId() || !(list ? GlassModsShown() : GlassContentShown()) ||
        MenuOpenMs() < MenuMotion::OpenDoneMs(kListRows, kListCols) || MenuPageT(160) < 1)
        return false;
    const GlassLayout g = GetGlassLayout();
    const bool fresh = !t.valid || t.viewW != w || t.viewH != h;
    if (fresh && !PrepareScrollStrip(g, w, h)) return false;

    if (!fresh) menuScroll.spring.Step(MenuScrollTarget(), start - menuScroll.at);
    const double x = menuScroll.spring.x, offset = SmoothScroll::At(t.tops, x);
    int top = 0, bottom = 0;
    MenuScrollView(g, top, bottom);
    // Rows cut by the edges fade out over a band: the list's own bands, or on a settings page (whole rows at rest,
    // nothing between them) bands that grow with the speed and are gone when it stands.
    const double go = std::min(1.0, std::fabs(menuScroll.spring.v) / 4);
    const double over = list ? g.L(kModTop - kTilesTop) : g.L(10) * go, under = list ? g.L(kListBottomFade) : g.L(12) * go;
    const int bandTop = std::max(0, top - g.L(list ? kModTop - kTilesTop : 10));
    const int bandBottom = std::min(h, g.y + g.L(list ? kListBottom + 4 : kGlassRowBottom + 12));
    const double endFade = list ? bottom : bottom + under;
    const auto keep = [&](int y)
    {
        const double m = y + 0.5;
        if (m < top) return over > 0 ? (int)(256 * std::clamp((m - (top - over)) / over, 0.0, 1.0)) : 0;
        if (m >= endFade) return 0;
        return under > 0 ? (int)(256 * std::min(1.0, (endFade - m) / under)) : 256;
    };
    const double from = offset - over, to = offset + (endFade - top);
    for (int k = 0; k < (int)t.ready.size(); k++)
        if (t.drawAt[k] + t.drawH[k] >= from && t.drawAt[k] <= to + 1) DrawScrollStripRow(g, c, k);

    const auto solid = [](COLORREF v) { return 0xFF000000u | (uint32_t)GetRValue(v) << 16 | (uint32_t)GetGValue(v) << 8 | GetBValue(v); };
    const uint32_t panel = solid(c.panel);
    SmoothScroll::Blit(t.picture.data(), w, t.left, bandTop, bandBottom, t.px.data(), t.width, t.height, offset + (bandTop - top), panel, keep);

    // The scrollbar's thumb.
    {
        const int count = (int)t.tops.size();
        const int last = list ? count - ListShownRows() : GlassRowMaxScroll(t.rows);
        const RECT bar = list ? g.R(kGlassW - 12, kModTop, 3, kListBottom - kModTop)
                              : g.R(glassMainR + 16, GlassRowTop(), 3, kGlassRowBottom - GlassRowTop());
        const int full = bar.bottom - bar.top, wide = list ? std::max(2, g.L(3)) : (int)(bar.right - bar.left);
        int shown = list ? ListShownRows() : 0;
        if (!list)
            for (float y = 0; glassRowScroll + shown < count; shown++)
                if ((y += GlassRowPitch(t.rows[glassRowScroll + shown])) - kGlassRowGap > kGlassRowBottom - GlassRowTop()) break;
        const int total = list ? count : last + shown;
        const double thumb = std::max(g.L(24), full * shown / std::max(1, total)), y0 = bar.top + (full - thumb) * x / std::max(1, last);
        const uint32_t ink = solid(list ? MixRgb(c.muted, c.panel, 40) : MixRgb(c.panel, c.text, 28));
        for (int y = std::max(0, (int)bar.top); y < std::min(h, (int)bar.bottom); y++)
        {
            const double cover = std::clamp(std::min(y + 1.0, y0 + thumb) - std::max((double)y, y0), 0.0, 1.0);
            std::fill_n(t.picture.data() + (size_t)y * w + bar.left - 1, wide + 2, panel);
            std::fill_n(t.picture.data() + (size_t)y * w + bar.left, wide, SmoothScroll::Mix(panel, ink, (uint32_t)(cover * 256)));
        }
    }
    const uint32_t* send = t.picture.data();
    if (MenuVeiled())
    {
        static std::vector<uint32_t> veiled;
        if (veiled.size() != t.picture.size()) veiled.resize(t.picture.size());
        const size_t off = (size_t)bandTop * w, n = (size_t)std::max(0, bandBottom - bandTop) * w;
        std::copy_n(t.picture.data() + off, n, veiled.data() + off);
        const RECT& r = menuVeilRect;
        std::vector<OverlayAlpha::Kept> kept;   // the page's own beside the moving rows, and the rows' where they are now
        for (const auto& k : menuKept) if (k.right <= t.left || k.left >= t.left + t.width) kept.push_back(k);
        const int moved = top - (int)std::lround(offset);
        for (auto k : t.kept)
        {
            k.top = std::max(k.top + moved, top); k.bottom = std::min(k.bottom + moved, bottom);
            if (k.bottom > k.top) kept.push_back(k);
        }
        OverlayAlpha::Veil(veiled.data(), w, h, r.left, bandTop, r.right, bandBottom, MenuSurfaces(), MenuBackdropDim(), kept);
        send = veiled.data();
    }
    MyClientHudFrame::Write(hudFrame.Data(), send, (uint32_t)w, (uint32_t)h, (uint32_t)bandTop, (uint32_t)bandBottom, GetTickCount64());

    const double end = ToastClockMs();
    menuScroll.at = fresh ? end : start;   // the time spent drawing the rows the first time is not part of the motion
    if (!menuScroll.spring.moving)
    {
        StopMenuScroll();   // the menu's own frame (50 ms at most) draws the page at rest
        POINT cursor{};
        if (list && GetCursorPos(&cursor) && ScreenToClient(overlayWindow, &cursor)) UpdateListHover(cursor.x, cursor.y);
    }
    return true;
}

// Mouse on a row page (window coordinates). `right`: right button (resets a key).
void HandleGlassRowsClick(HWND hwnd, int mx, int my, bool right)
{
    const GlassLayout g = GetGlassLayout();
    my += MenuScrollClickShift(g, my);   // the row seen there, even while the page still moves
    if (!right)
        partyAddingPlayer = false;   // a click anywhere ends typing; the GameTag box turns it back on
    if (!right && HandleGlassFrameClick(g, mx, my))
    {
        glassRowScroll = 0;
        return;
    }
    const std::vector<GlassSetting> rows = GlassSettings();
    const std::vector<RECT> rects = GlassRowRects(g, rows);
    for (int i = 0; i < (int)rows.size(); i++)
    {
        const RECT row = rects[i];
        if (!ContainsPoint(row, mx, my)) continue;
        const GlassSetting& s = rows[i];
        if (s.kind != GlassRowKind::Key)
            waitingForShortcut = false;
        switch (s.kind)
        {
        case GlassRowKind::Switch: case GlassRowKind::Radio:
            if (right) break;
            if (s.toggleExpand && ContainsPoint(GlassControlRect(g, row, s, 1), mx, my))
                s.toggleExpand();
            else if (s.press)
                s.press();   // anywhere else on the row
            break;
        case GlassRowKind::Button:
            if (!right && s.press && ContainsPoint(GlassControlRect(g, row, s, 0), mx, my)) s.press();
            break;
        case GlassRowKind::Slider:
        {
            RECT r = GlassControlRect(g, row, s, 0);
            InflateRect(&r, g.L(10), 0);
            if (!right && ContainsPoint(r, mx, my))
            {
                glassSliderDrag = i;
                SetCapture(hwnd);
                DragGlassSlider(mx, false);
            }
            break;
        }
        case GlassRowKind::Colors: case GlassRowKind::Choice:
        {
            const int off = s.kind == GlassRowKind::Colors && s.rainbow ? 1 : 0;
            const int n = s.kind == GlassRowKind::Colors ? (int)s.colors.size() + off : (int)s.options.size();
            for (int slot = 0; slot < n && !right; slot++)
            {
                RECT r = GlassControlRect(g, row, s, slot);
                InflateRect(&r, g.L(4), g.L(4));
                const int k = off && slot == 0 ? (int)s.colors.size() : slot - off;
                if (ContainsPoint(r, mx, my) && s.choose) { s.choose(k); break; }
            }
            break;
        }
        case GlassRowKind::Text:
            if (right) break;
            if (!s.options.empty() && ContainsPoint(GlassControlRect(g, row, s, 1), mx, my))
            {
                if (s.choose) s.choose(0);
            }
            else if (s.press)
                s.press();
            SetFocus(hwnd);
            break;
        case GlassRowKind::Key:
        {
            if (!ContainsPoint(GlassControlRect(g, row, s, 0), mx, my)) break;
            if (right)
            {
                if (int* key = KeyTargetOf(s.keyOf, s.keySlot))
                {
                    *key = s.keySlot >= 0 ? 0 : FirstKeyOf(s.keyOf);
                    SaveConfig();
                }
                waitingForShortcut = false;
            }
            else
            {
                const bool same = waitingForShortcut && shortcutFeature == s.keyOf && shortcutSlot == s.keySlot;
                waitingForShortcut = !same;
                shortcutFeature = s.keyOf;
                shortcutSlot = s.keySlot;
                SetFocus(hwnd);
            }
            break;
        }
        case GlassRowKind::Custom:
            if (s.click) s.click(hwnd, GlassRowCtx{g, row, GlassTheme(), s.lit && s.lit()}, mx, my, right);
            break;
        default:
            break;
        }
        return;
    }
    if (!right)
        waitingForShortcut = false;
}

// The blur under the glass: a window just below the overlay, the size of the panel, that Windows fills with
// the blurred game (SetWindowCompositionAttribute, blur behind). None when Windows' transparency effects are off
// or the call is missing: the glass is then plain translucent.
HWND blurWindow = nullptr;

LRESULT CALLBACK BlurProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void CreateBlurWindow(HINSTANCE instance)
{
    DWORD transparency = 1, size = sizeof(transparency);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"EnableTransparency", RRF_RT_REG_DWORD, nullptr, &transparency, &size) == ERROR_SUCCESS &&
        transparency == 0)
        return;

    struct AccentPolicy { int state; int flags; DWORD gradient; int animation; };
    struct CompositionData { int attribute; void* data; SIZE_T size; };
    using SetAttribute = BOOL (WINAPI*)(HWND, CompositionData*);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    const SetAttribute set = user32 ? (SetAttribute)(void*)GetProcAddress(user32, "SetWindowCompositionAttribute") : nullptr;
    if (!set)
        return;

    WNDCLASSW wc{};
    wc.lpfnWndProc = BlurProc;
    wc.hInstance = instance;
    wc.lpszClassName = L"MyClientBlur";
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);   // black = nothing painted: only the blur shows
    RegisterClassW(&wc);
    blurWindow = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TRANSPARENT,
                                 L"MyClientBlur", L"MyClientBlur", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, instance, nullptr);
    if (!blurWindow)
        return;
    AccentPolicy accent{3, 0, 0, 0};   // ACCENT_ENABLE_BLURBEHIND
    CompositionData data{19, &accent, sizeof(accent)};   // WCA_ACCENT_POLICY
    if (!set(blurWindow, &data))
    {
        DestroyWindow(blurWindow);   // without the blur it would be a black box
        blurWindow = nullptr;
    }
}

// Shows the blur under the Mods page's panel, or hides it.
void UpdateGlassBlur(bool show)
{
    static bool shown = false;
    static RECT last{};
    if (!blurWindow || !overlayWindow)
        return;
    if (!show)
    {
        if (shown) ShowWindow(blurWindow, SW_HIDE);
        shown = false;
        return;
    }
    // Behind the panel (the home screen has no panel: its veil does the job).
    const GlassLayout g = GetGlassLayout();
    const RECT box{g.x, g.y, g.x + g.w, g.y + g.h};
    const int radius = g.L(kPanelRadius);
    const int bw = box.right - box.left, bh = box.bottom - box.top;
    POINT o{0, 0};
    ClientToScreen(overlayWindow, &o);
    const RECT r{o.x + box.left, o.y + box.top, o.x + box.right, o.y + box.bottom};
    if (shown && EqualRect(&r, &last))
        return;
    SetWindowRgn(blurWindow, CreateRoundRectRgn(0, 0, bw + 1, bh + 1, radius * 2, radius * 2), FALSE);   // Windows owns the region
    SetWindowPos(blurWindow, overlayWindow, r.left, r.top, bw, bh, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    last = r;
    shown = true;
}

// The art under the home screen (premultiplied, the DIB's size). Its still parts (HomeArt::Layers) are made ahead on
// a worker while the menu is closed (homeLayers.Prepare in the main loop, HomeArtCache.h) and again only when the
// window, the accent or the button under the mouse changes; each frame then only redraws the strip around the beam
// (it grows for 0.6 s when the home screen opens, its streaks flow up and the motes rise; author's pick 2026-12-04).
// homeUnderlay points at it while the home screen is drawn this frame.
std::vector<uint32_t> homeArt;
const uint32_t* homeUnderlay = nullptr;
uint64_t homeArtVersion = 0;
ULONGLONG homeAnimUntil = 0;   // the home screen is moving: the menu repaints about every 16 ms
HomeArt::LayerCache homeLayers;
HomeArt::AnimClock homeClock;   // OpenMenu restarts it: every G open grows the beam again

const uint32_t* HomeArtFor(const HomeArt::Params& p)
{
    const ULONGLONG now = GetTickCount64();
    bool all = false, first = false;
    const float t = homeClock.Seconds(now, first);
    const HomeArt::Layers& layers = homeLayers.Get(p, all);
    HomeArt::Frame(homeArt, layers, p, t, all || first);
    homeArtVersion++;
    homeAnimUntil = now + 40;
    return homeArt.data();
}

COLORREF HomeInk(uint32_t mock)   // a mock-up colour in the accent's hue
{
    const uint32_t v = HomeArt::TintRgb(mock, HomeArtParams().accent);
    return RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
}

void DrawHomeChips(HDC hdc)
{
    const HomeLayout l = GetHomeLayout();
    const std::vector<HomeChip> chips = HomeChips(hdc);
    const int textSize = std::max(12, (int)std::lround(13.4f * l.s));
    FontStyle medium(FW_MEDIUM);
    for (size_t i = 0; i < chips.size(); i++)
    {
        const HomeChip& c = chips[i];
        const RECT& r = c.rect;
        const bool hover = (int)i == homeChipHover;
        const int mid = (r.top + r.bottom) / 2;
        const COLORREF ink = hover ? RGB(255,255,255) : HomeInk(0xCFEFF5);
        if (c.more)
        {
            DrawTextSimple(hdc, r.left, mid - TextMiddle(hdc, textSize), L"+" + std::to_wstring(c.more), ink, textSize);
            continue;
        }
        const int dot = std::max(4, (int)std::lround(5 * l.s));
        DrawBox(hdc, r.left, mid - dot / 2, dot, dot, HomeInk(0xA8F7FF));
        DrawTextSimple(hdc, r.left + (int)std::lround(13 * l.s), mid - TextMiddle(hdc, textSize), FeatureTitle(c.feature), ink, textSize);
    }
}

// The home screen (2026-12-03 design, docs/superpowers/specs/2026-12-03-home-beacon-design.md): over the game, a
// dark veil, a beacon and its beam (HomeArt, put under this picture by OverlayAlpha::Underlay), four buttons
// beside the beam, "OriginX · N modules on" at the top left, the switched-on modules at the bottom left and
// "G or Esc to close" at the bottom right. All in the menu's accent colour.
constexpr COLORREF kHomeBase = RGB(3,9,18);   // see-through under the text (the art shows there)

void DrawHome(HDC hdc)
{
    const HomeLayout l = GetHomeLayout();
    const auto S = [&](float u) { return (int)std::lround(u * l.s); };
    {
        int width = 0, height = 0;
        DibPixels(hdc, width, height);
        RECT full{0, 0, std::max(width, (int)std::lround(l.cx * 2)), std::max(height, (int)std::lround(l.cy * 2))};
        HBRUSH base = CreateSolidBrush(kHomeBase);
        FillRect(hdc, &full, base);
        DeleteObject(base);
        const uint32_t rgb = ((uint32_t)GetRValue(kHomeBase) << 16) | ((uint32_t)GetGValue(kHomeBase) << 8) | GetBValue(kHomeBase);
        translucentRects.push_back({full.left, full.top, full.right, full.bottom, rgb, 0});
        HomeArt::Params p = HomeArtParams();
        for (int i = 0; i < 4; i++) if (homeHover == kHomeTileItems[i]) p.hover = i;
        if (width == p.w && height == p.h) homeUnderlay = HomeArtFor(p);
    }
    const bool was = inkTracking;
    inkTracking = true;   // the base is see-through: so are the text's soft edges

    // Top left: the mark, the name and how many modules are on.
    {
        const int x = S(kHomeEdge), mid = S(80), logo = std::max(14, S(17.6f));
        if (!DrawLogo(hdc, x, mid - logo / 2, logo))
            DrawBrandStar(hdc, x + logo / 2.0f, (float)mid, (float)logo, HomeInk(0xA8F7FF));
        const int size = std::max(12, S(15.4f));
        int tx = x + logo + S(9.6f);
        {
            FontStyle semi(FW_SEMIBOLD);
            DrawTextSimple(hdc, tx, mid - TextMiddle(hdc, size), L"OriginX", HomeInk(0xCFEFF5), size);
            tx += TextWidth(hdc, L"OriginX", size) + S(9.6f);
        }
        int on = 0;
        for (int i = 0; i < kFeatureCount; i++) on += FeatureEnabled(kFeatureList[i]) && FeatureHasSwitch(kFeatureList[i]);
        FontStyle regular(FW_NORMAL);
        DrawTextSimple(hdc, tx, mid - TextMiddle(hdc, size), L"·", RGB(111,152,160), size);
        tx += TextWidth(hdc, L"·", size) + S(9.6f);
        const int dot = std::max(4, S(5));
        DrawBox(hdc, tx, mid - dot / 2, dot, dot, HomeInk(0xA8F7FF));
        tx += dot + S(9.6f);
        DrawTextSimple(hdc, tx, mid - TextMiddle(hdc, size), std::to_wstring(on) + Lang::T(L" 個オン", on == 1 ? L" module on" : L" modules on"), HomeInk(0x8FC9D2), size);
    }

    // The four buttons: the frames are in the art; here the icons and the titles (no captions since 2026-12-09).
    {
        const HomeArt::Params p = HomeArtParams();
        const int titleSize = std::max(14, S(25));
        for (int i = 0; i < 4; i++)
        {
            const HomeArt::Box ic = HomeArt::IconBox(p, i);
            const bool hover = homeHover == kHomeTileItems[i], right = i % 2;
            const float ix = ic.x + ic.w / 2, iy = ic.y + ic.h / 2, u = 17.6f * l.s;
            const COLORREF iconInk = hover ? RGB(255,255,255) : HomeInk(0x9FE6EE);
            DrawRailIcon(hdc, i, ix, iy, u, iconInk);   // the pictures of the bar on the left: one page, one icon
            {
                FontStyle weight(hover ? FW_BOLD : FW_MEDIUM);
                const int w = TextWidth(hdc, RailName(i), titleSize);
                const int x = right ? (int)std::lround(ic.x + ic.w) + S(11.2f) : (int)std::lround(ic.x) - S(11.2f) - w;
                DrawTextSimple(hdc, x, (int)std::lround(iy) - TextMiddle(hdc, titleSize), RailName(i), hover ? RGB(255,255,255) : RGB(236,243,247), titleSize);   // white (2026-12-09, author): blue frames, white names
            }
        }
    }

    DrawHomeChips(hdc);

    // Bottom right: G or Esc to close, the keys as key caps.
    {
        const int size = std::max(12, S(13.4f)), keySize = std::max(11, S(11.5f));
        const int mid = (int)std::lround(l.cy * 2) - S(kHomeChipsMid), capH = std::max(keySize + 8, S(20.8f));
        const COLORREF capLine = MixRgb(kHomeBase, HomeInk(0xA8F7FF), 40), text = HomeInk(0xBFE3EA);
        struct Part { std::wstring t; bool key; };
        const Part parts[] = {{KeyName(shortcuts.menuKey), true}, {Lang::T(L"か", L"or"), false}, {L"Esc", true}, {Lang::T(L"で閉じる", L"to close"), false}};
        int total = 0;
        std::vector<int> widths;
        for (const Part& part : parts)
        {
            FontStyle weight(part.key ? FW_BOLD : FW_NORMAL);
            const int w = part.key ? std::max(capH + S(1), TextWidth(hdc, part.t, keySize) + S(12.8f)) : TextWidth(hdc, part.t, size);
            widths.push_back(w);
            total += w;
        }
        total += S(8) * 3;
        int x = (int)std::lround(l.cx * 2) - S(kHomeEdge) - total;
        for (size_t k = 0; k < 4; k++)
        {
            const Part& part = parts[k];
            const int w = widths[k];
            if (part.key)
            {
                const int top = mid - capH / 2, edge = std::max(1, S(0.8f)), bottom = std::max(2, S(2.4f));
                DrawBox(hdc, x, top, w, capH, capLine);
                DrawBox(hdc, x + edge, top + edge, w - 2 * edge, capH - edge - bottom, kHomeBase);
                FontStyle bold(FW_BOLD);
                DrawTextCentered(hdc, x, top, w, capH - bottom + edge, part.t, HomeInk(0xE8FAFF), keySize);
            }
            else
            {
                FontStyle regular(FW_NORMAL);
                DrawTextSimple(hdc, x, mid - TextMiddle(hdc, size), part.t, text, size);
            }
            x += w + S(8);
        }
    }
    inkTracking = was;
}

void OpenHomeItem(HomeItem item);   // defined with OpenMenu / OpenHudEditor below


// ------------------------- Closet ----------------------------
// A glass page like Mods (same frame, Closet lit in the left column). Left card: the skin worn now.
// Right: the skins saved on this PC (SkinLibrary: Minecraft's custom_skins and
// skin packs); a click wears one through the game DLL, which also sends it to the server so everyone
// sees it. A pick made outside a world is worn when the next world loads.
std::vector<SkinLibrary::Entry> closetSkins;
int closetTab = 0; // Independent Closet sections: skins / capes.
bool closetAskingCape = false;
const std::vector<uint8_t>& ClosetCapePixels(uint32_t id)
{
    static std::vector<uint8_t> images[CapeLibrary::MaxId + 1];
    static bool loaded[CapeLibrary::MaxId + 1] = {};
    static std::mutex loading;   // the Closet (UI thread) and CapeService (its own thread) both ask (review I4)
    std::lock_guard lock(loading);
    if (id > 0 && id <= CapeLibrary::MaxId && !loaded[id]) {
        loaded[id] = true;
        CapeLibrary::Load(id, images[id]);
    }
    return images[id <= CapeLibrary::MaxId ? id : 0];
}

// --- OriginX capes between OriginX users (docs/superpowers/specs/2026-11-12-capes-design.md) -----------------
// A thread here talks to the Worker with the launcher's login key (account.json, kept in memory only): which capes
// this account may wear (/launcher/status), which cape you wear (/capes/register) and the capes of the players in
// your world (/capes/lookup). The game DLL lists the players and puts the capes on, in your game only (CapeChannel.h).
// The cape pictures go to %LOCALAPPDATA%\MyClient\capes\<id>.rgba (MyClientSkin::CapeWidth x CapeHeight RGBA) for the DLL.
namespace CapeService {
std::mutex mutex;
std::vector<uint32_t> owned{2};   // capes this account may wear (Standard until the Worker says more)
bool loggedIn = false;
std::atomic<bool> marksDenied{false};   // the Worker said: not a member (or the login ended)

std::filesystem::path Folder()
{
    wchar_t base[MAX_PATH]{};
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    return n && n < MAX_PATH ? std::filesystem::path(base) / L"MyClient" : std::filesystem::path();
}
bool Owns(uint32_t cape) { std::lock_guard g(mutex); return cape == 0 || std::find(owned.begin(), owned.end(), cape) != owned.end(); }

void WritePictures()
{
    const auto folder = Folder() / L"capes";
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    for (uint32_t id = 1; id <= CapeLibrary::MaxId; ++id) {
        const auto& pixels = ClosetCapePixels(id);
        if (pixels.size() != MyClientSkin::CapeBytes) continue;
        const auto file = folder / (std::to_wstring(id) + L".rgba");
        if (std::filesystem::file_size(file, ec) == pixels.size() && !ec) {
            std::ifstream old(file, std::ios::binary);
            if (old && std::equal(pixels.begin(), pixels.end(), std::istreambuf_iterator<char>(old),
                                  std::istreambuf_iterator<char>{},
                                  [](uint8_t pixel, char saved) { return pixel == static_cast<uint8_t>(saved); })) continue;
        }
        const auto temp = folder / (std::to_wstring(id) + L".tmp");
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
        out.close();
        if (!out || !MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING))
            std::filesystem::remove(temp, ec);
    }
    // The HD board spike's capes\hd\<id>.png (r58-test72..75) is no longer used: remove it.
    std::filesystem::remove_all(folder / L"hd", ec);
}

void Run()
{
    WritePictures();
    MyClientCapes::Channel channel;
    DWORD openedFor = 0;
    std::map<std::string, uint64_t> askedAt;
    std::map<std::string, uint32_t> known, knownMarks;
    std::map<std::string, uint64_t> answeredAt;
    std::string previousToken; // memory only; never logged
    std::string registered;   // "<xuid>:<cape>" last sent
    uint64_t statusAt = 0, registerFailedAt = 0, lookupFailedAt = 0;
    const auto clearAnswer = [&] {
        known.clear(); knownMarks.clear(); answeredAt.clear();
        if (channel.Data() && channel.Lock()) {
            auto& data = *channel.Data();
            if (MyClientCapes::Valid(data, openedFor)) {
                std::memset(data.flags, 0, sizeof data.flags);
                std::memset(data.capes, 0, sizeof data.capes);
                data.ownTier = 0;
                data.hudAt = 0;
            }
            channel.Unlock();
        }
    };
    const auto endLogin = [&](int status) {
        if (!CapeClient::EndsLogin(status)) return false;
        marksDenied.store(true);
        clearAnswer();
        std::lock_guard g(mutex); owned = {2}; loggedIn = false; return true;
    };
    for (;;) {
        bool changed;
        {
            std::unique_lock lock(capeWakeMutex);
            capeWake.wait_for(lock, std::chrono::seconds(2), [] { return capeSettingsPending; });
            changed = capeSettingsPending; capeSettingsPending = false;
        }
        if (changed) { registered.clear(); registerFailedAt = 0; askedAt.clear(); }
        const uint32_t visibility = capeVisibility.load();
        const uint64_t now = GetTickCount64();
        const std::string token = CapeClient::ReadToken(Folder() / L"account.json");
        if (token != previousToken) {
            marksDenied.store(false);
            clearAnswer(); askedAt.clear(); registered.clear();
            statusAt = registerFailedAt = lookupFailedAt = 0;
            previousToken = token;
            { std::lock_guard g(mutex); loggedIn = false; owned = {2}; }
        }
        if (token.empty()) { clearAnswer(); std::lock_guard g(mutex); owned = {2}; loggedIn = false; continue; }
        if (!statusAt || now - statusAt > 5 * 60 * 1000) {
            statusAt = now;
            int status = 0; std::string answer; std::vector<uint32_t> capes;
            if (CapeClient::Call(L"GET", L"/launcher/status", token, "", status, answer)) {
                std::lock_guard g(mutex);
                loggedIn = status == 200;
                const auto profile = nlohmann::json::parse(answer, nullptr, false);
                const bool verified = loggedIn && profile.is_object() && profile.contains("roles") &&
                    profile["roles"].is_object() && profile["roles"].contains("verified") &&
                    profile["roles"]["verified"] == true;
                if (status == 200 || status == 401) marksDenied.store(!verified);
                if (status == 200 && CapeClient::ParseOwned(answer, capes)) owned = capes.empty() ? std::vector<uint32_t>{2} : capes;
                if (status == 401) { owned = {2}; clearAnswer(); }
            }
        }
        if (!loggedIn) continue;
        const DWORD pid = MinecraftDataProvider::GamePid();
        if (!pid) { clearAnswer(); channel.Close(); openedFor = 0; continue; }
        if (openedFor != pid || !channel.Data()) { clearAnswer(); if (!channel.Open(pid, false)) continue; openedFor = pid; known.clear(); knownMarks.clear(); answeredAt.clear(); askedAt.clear(); registered.clear(); }
        if (!channel.Lock()) continue;
        auto& shared = *channel.Data();
        const bool fresh = MyClientCapes::Valid(shared, pid) && MyClientCapes::Fresh(shared.dllAt, now);
        const std::string own = fresh ? std::string(shared.ownXuid) : std::string();
        std::vector<std::string> present;
        if (fresh) for (uint32_t i = 0; i < shared.count; ++i) if (shared.xuids[i][0]) present.push_back(shared.xuids[i]);
        channel.Unlock();
        if (!fresh) continue;
        uint32_t chosen = MinecraftDataProvider::CapeChoice();
        if (!Owns(chosen)) chosen = 0;
        const std::string registration = CapeClient::RegisterBody(own, chosen, (visibility & 1) != 0, (visibility & 2) != 0);
        if (!own.empty() && std::find(present.begin(), present.end(), own) == present.end()) present.insert(present.begin(), own);
        if (!own.empty() && registered != registration && CapeClient::RetryDue(registerFailedAt, now)) {
            int status = 0; std::string answer;
            const bool answered = CapeClient::Call(L"POST", L"/capes/register", token, registration, status, answer);
            if (answered && status == 200) { registered = registration; registerFailedAt = 0; }
            else { registerFailedAt = now; if (endLogin(status)) continue; }
        }
        const auto due = CapeClient::DueForLookup(present, askedAt, now);
        if (!due.empty() && CapeClient::RetryDue(lookupFailedAt, now)) {
            int status = 0; std::string answer; std::map<std::string, uint32_t> capes, marks;
            if (CapeClient::Call(L"POST", L"/capes/lookup", token, CapeClient::LookupBody(due), status, answer) && status == 200 &&
                CapeClient::ParseLookup(answer, capes, marks)) {
                lookupFailedAt = 0;
                for (const auto& xuid : due) { askedAt[xuid] = now; known[xuid] = capes.count(xuid) ? capes[xuid] : 0; knownMarks[xuid] = marks.count(xuid) ? marks[xuid] : 0; answeredAt[xuid] = now; }
            }
            else { lookupFailedAt = now; if (endLogin(status)) continue; }
        }
        if (!channel.Lock()) continue;
        if (MyClientCapes::Valid(shared, pid)) {
            std::memset(shared.flags, 0, sizeof shared.flags);
            for (uint32_t i = 0; i < shared.count; ++i) {
                const auto it = known.find(shared.xuids[i]);
                const bool freshAnswer = CapeClient::CachedAnswerFresh(answeredAt[shared.xuids[i]], GetTickCount64());
                shared.capes[i] = static_cast<uint8_t>(freshAnswer && it != known.end() ? it->second : 0);
                const auto mark = knownMarks.find(shared.xuids[i]);
                if (freshAnswer && mark != knownMarks.end()) shared.flags[i] = static_cast<uint8_t>(mark->second & 0x0Fu);
            }
            const auto currentVisibility = capeVisibility.load();
            shared.ownHideCape = (currentVisibility & 1) != 0;
            shared.ownHideMark = (currentVisibility & 2) != 0;
            shared.showMarks = (currentVisibility & 4) != 0;
            const auto selfAnswer = answeredAt.find(own);
            const auto selfMark = knownMarks.find(own);
            shared.ownTier = own == shared.ownXuid && selfAnswer != answeredAt.end() &&
                selfMark != knownMarks.end() && CapeClient::CachedAnswerFresh(selfAnswer->second, GetTickCount64())
                ? selfMark->second : 0;
            shared.ownCape = chosen;
            shared.hudAt = GetTickCount64();
        }
        channel.Unlock();
    }
}
void Start() { static bool started = false; if (started) return; started = true; std::thread(Run).detach(); }
} // namespace CapeService
// r57-test53: the pack waited for /launcher/status, which answered after the title-screen pack reload, so the game
// never had OriginX Marks on its stack (the name colour showed, the icon did not). The launcher's MemberGate only
// starts the game for a logged-in member (spec §1), so a saved login is enough to want the pack from the start.
// A status answer that says "not a member" (or a 401) still turns it off.
bool FloatPackWanted() { return false; }   // Floating Panels hidden for now (author 2026-12-15); the pack is removed
// The pack's options; the logo is the HUD's own picture (RCDATA 3, assets/logo-mark.png), read once.
FloatPack::Options FloatOptions()
{
    static std::string logo;
    static bool tried = false;
    if (!tried)
    {
        tried = true;
        HMODULE module = GetModuleHandleW(nullptr);
        if (HRSRC res = FindResourceW(module, MAKEINTRESOURCEW(3), MAKEINTRESOURCEW(10)))   // 10 = RT_RCDATA
            if (HGLOBAL mem = LoadResource(module, res))
                if (const void* data = LockResource(mem))
                    logo.assign(static_cast<const char*>(data), SizeofResource(module, res));
    }
    FloatPack::Options o;
    o.theme = FloatTheme::Clamp(floatPanelsTheme);
    o.logo = floatPanelsLogo;
    o.logoPng = logo;
    return o;
}
bool MarksPackWanted() {
    static ULONGLONG checkedAt = 0;
    static bool haveToken = false;
    const ULONGLONG now = GetTickCount64();
    if (!checkedAt || now - checkedAt >= 5000) {
        checkedAt = now;
        haveToken = !CapeClient::ReadToken(CapeService::Folder() / L"account.json").empty();
    }
    return haveToken && !CapeService::marksDenied.load();
}
bool closetScanned = false;
int closetScroll = 0;                   // in rows
std::wstring closetStatus;              // the line under the buttons (empty = the hint)
std::wstring closetWearing;             // name of the last skin asked for
ULONGLONG closetAskedAt = 0;            // when it was asked for (0 = no answer awaited)
std::function<void()> closetNext;       // the pick clicked while the game was still changing into the last one
MinecraftDataProvider::SkinRequestState closetShown = MinecraftDataProvider::SkinRequestState::None;

// Panel units (GlassLayout, 1100 x 600): the grid of skins right of the "now wearing" card.
constexpr int kClosetCols = 5, kClosetRows = 3;   // 5 columns: the whole window (2026-12-16)
// Tile height 120 (was 128, 2026-11-30): three rows and the skin card end at 544, inside the 560-high panel (they ran past
// its bottom edge).
// The Skins page uses the whole window like the module list (2026-12-16): no sidebar.
constexpr float kClosetX = kModX, kClosetR = kGlassW - 24;
constexpr float kClosetTileW = 100, kClosetTileH = 120, kClosetGap = 12, kClosetGridX = kClosetX + 248, kClosetGridY = 160;
RECT ClosetTileRect(const GlassLayout& g, int slot)   // slot = visible position 0 .. cols*rows-1
{
    return g.R(kClosetGridX + (slot % kClosetCols) * (kClosetTileW + kClosetGap),
               kClosetGridY + (slot / kClosetCols) * (kClosetTileH + kClosetGap), kClosetTileW, kClosetTileH);
}
constexpr float kClosetButtonsR = kGlassW - 28;   // the title row's buttons end at the window's right edge
RECT ClosetFolderRect(const GlassLayout& g) { return g.R(kClosetButtonsR - 110, kChipY, 110, 34); }
RECT ClosetRefreshRect(const GlassLayout& g) { return g.R(kClosetButtonsR - 110 - 8 - 84, kChipY, 84, 34); }
// Takes the Closet's skin off: the game's own skin again, and it is no longer put back on in every world.
RECT ClosetOwnRect(const GlassLayout& g) { return g.R(kClosetButtonsR - 110 - 8 - 84 - 8 - 96, kChipY, 96, 34); }
RECT ClosetTabRect(const GlassLayout& g, int tab) { return g.R(kClosetX + tab * 94, 76, 86, 30); }
// None (0, your own cape), Member (2), Founder (1), Patron (3), Creator (4), Moderator (5), Nebula (6), Partner (7),
// Developer (8): everyone sees them all, with a padlock on those they do not have (author 2026-12-29).
RECT ClosetRect(const GlassLayout& g, const ClosetLayout::Card& card) { return g.R(card.x, card.y, card.width, card.height); }
ClosetLayout::Card ClosetCapeTile(int cape) { return ClosetLayout::CapeTile(kClosetX, kClosetR, ClosetLayout::CapeSlot(cape)); }
RECT ClosetCapeRect(const GlassLayout& g, int cape) { return ClosetRect(g, ClosetCapeTile(cape)); }
RECT ClosetVisibilityRect(const GlassLayout& g, int row) { return ClosetRect(g, ClosetLayout::SwitchRow(kClosetX, kClosetR, row)); }
void DrawClosetTabs(HDC hdc, const GlassLayout& g, const GlassColors& c)
{
    for (int i = 0; i < 2; ++i) {
        const RECT r = ClosetTabRect(g, i);
        // The chosen one like the other selections (deep blue, accent ring); solid accent is for actions (2026-12-03).
        if (closetTab == i)
            GlassRingBox(hdc, r, g.L(9), c.sel, c.selA, GlassAccent(), kGlassAccentAlpha, std::max(1, g.L(1)), OverlayAlpha::AllRound);
        else
            GlassBox(hdc, r, g.L(9), c.chip, c.chipA);
        FontStyle weight(closetTab == i ? FW_BOLD : FW_SEMIBOLD);
        DrawTextCentered(hdc, r.left, r.top, r.right - r.left, r.bottom - r.top,
            i ? L"Cape" : L"Skin", closetTab == i ? RGB(255,255,255) : c.icon, std::max(12, g.L(12)));
    }
    const std::wstring note = closetStatus.empty() ? (closetTab ? L"" : Lang::T(L"スキンを選んで着替えられます。", L"Choose a skin to change into it.")) : closetStatus;
    const RECT area = g.R(kClosetX + 202, 76, kClosetR - kClosetX - 202, 30);
    const int saved = SaveDC(hdc);
    if (saved) {
        IntersectClipRect(hdc, area.left, area.top, area.right, area.bottom);
        DrawTextSimple(hdc, area.left, area.top + g.L(6), note, c.muted, std::max(12, g.L(11)));
        RestoreDC(hdc, saved);
    }
}

int ClosetMaxScroll()
{
    const int rows = ((int)closetSkins.size() + kClosetCols - 1) / kClosetCols;
    return std::max(0, rows - kClosetRows);
}

void ScanClosetSkins()
{
    std::vector<std::wstring> log;
    closetSkins = SkinLibrary::Scan(MinecraftDataProvider::GameDirectory(), log);
    closetScanned = true;
    closetScroll = std::min(closetScroll, ClosetMaxScroll());
    // Which folders were looked at, for when a skin the user expects is missing.
    if (FILE* f = _wfopen((GetExecutableDirectory() + L"\\closet_scan.txt").c_str(), L"wb"))
    {
        log.push_back(std::to_wstring(closetSkins.size()) + L" skins found");
        for (const std::wstring& line : log) { const std::string u = WideToUtf8(line) + "\r\n"; fwrite(u.data(), 1, u.size(), f); }
        fclose(f);
    }
}

// A 16x32 front doll (SkinLibrary::FrontDoll) at (x, y), `cell` pixels per skin pixel. Runs of one colour
// in a row are one rectangle, so a thumbnail costs a few dozen GDI calls. Colours the overlay treats
// specially (the colour key, the glass colours) are nudged by one so they stay solid.
void DrawSkinDoll(HDC hdc, const std::vector<uint32_t>& doll, int x, int y, int cell)
{
    if (doll.size() < 16 * 32) return;
    const GlassColors c = GlassTheme();
    for (int j = 0; j < 32; j++)
        for (int i = 0; i < 16;)
        {
            const uint32_t v = doll[(size_t)j * 16 + i];
            int run = 1;
            while (i + run < 16 && doll[(size_t)j * 16 + i + run] == v) run++;
            if (v >> 24)
            {
                COLORREF rgb = RGB((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
                if (rgb == RGB(255,0,255) || rgb == c.border || rgb == c.panel || rgb == c.fill || rgb == GlassAccent())
                    rgb = RGB(GetRValue(rgb), GetGValue(rgb) ^ 1, GetBValue(rgb));
                HBRUSH b = CreateSolidBrush(rgb);
                RECT r{x + i * cell, y + j * cell, x + (i + run) * cell, y + (j + 1) * cell};
                FillRect(hdc, &r, b);
                KeepSolid(r);
                DeleteObject(b);
            }
            i += run;
        }
}

// The left card's player turns when dragged (right-click: back to the start). Degrees; yaw + = the front
// turned to our right, pitch + = seen from above.
constexpr float kClosetYaw = -28, kClosetPitch = 10;
constexpr float kClosetCapeYaw = 157;   // the Cape tab starts from behind
float closetYaw = kClosetYaw, closetPitch = kClosetPitch;
float closetCapeYaw = kClosetCapeYaw, closetCapePitch = kClosetPitch;
float& ClosetYaw() { return closetTab == 1 ? closetCapeYaw : closetYaw; }
float& ClosetPitch() { return closetTab == 1 ? closetCapePitch : closetPitch; }
bool closetSpinning = false;
POINT closetSpinFrom{};
float closetSpinYaw = 0, closetSpinPitch = 0;
RECT ClosetCardRect(const GlassLayout& g) { return g.R(kClosetX, kClosetGridY, 230, 3 * kClosetTileH + 2 * kClosetGap); }
RECT ClosetModelRect(const GlassLayout& g) { return g.R(kClosetX + 10, kClosetGridY + 14, 230 - 20, 3 * kClosetTileH + 2 * kClosetGap - 14 - 92); }

// The whole player (SkinModel's boxes, both layers) inside `area`, turned by yaw / pitch, lit like the home
// head. Software ray casting with 2x2 samples per pixel; a ray only tests the boxes whose screen box it is in.
// A plain classic skin (64x64 RGBA) for the Closet preview before the player's own skin is known: Steve's face,
// hair, a cyan shirt, blue trousers and grey shoes, flat colours on every face.
const std::vector<uint8_t>& DefaultSkin()
{
    static std::vector<uint8_t> skin;
    if (!skin.empty()) return skin;
    skin.assign(64 * 64 * 4, 0);
    const auto put = [&](int x, int y, uint32_t rgb)
    {
        uint8_t* p = &skin[((size_t)y * 64 + x) * 4];
        p[0] = (uint8_t)(rgb >> 16); p[1] = (uint8_t)(rgb >> 8); p[2] = (uint8_t)rgb; p[3] = 255;
    };
    // Every face of the box at (u, v) of size w x h x d, coloured by colour(face, x, y) (face: 0 top, 1 bottom, 2 sides).
    const auto box = [&](int u, int v, int w, int h, int d, auto colour)
    {
        for (int y = 0; y < d; y++) for (int x = 0; x < w; x++) { put(u + d + x, v + y, colour(0, x, y)); put(u + d + w + x, v + y, colour(1, x, y)); }
        for (int y = 0; y < h; y++) for (int x = 0; x < 2 * (w + d); x++) put(u + x, v + d + y, colour(2, x, y));
    };
    const uint32_t skinTone = 0xB4846D, hair = 0x2B1E0D, shirt = 0x00A8A8, trousers = 0x46409A, shoes = 0x5A5A5A;
    box(0, 0, 8, 8, 8, [&](int face, int, int y) { return face == 0 ? hair : face == 1 ? skinTone : (y < 2 ? hair : skinTone); });
    for (int i = 0; i < 64; i++) put(8 + i % 8, 8 + i / 8, kDefaultFace[i]);   // the face (front of the head)
    box(16, 16, 8, 12, 4, [&](int, int, int) { return shirt; });
    const auto arm = [&](int face, int, int y) { return face == 0 ? shirt : face == 1 ? skinTone : (y < 4 ? shirt : skinTone); };
    const auto leg = [&](int face, int, int y) { return face == 0 ? trousers : face == 1 ? shoes : (y < 10 ? trousers : shoes); };
    box(40, 16, 4, 12, 4, arm);
    box(32, 48, 4, 12, 4, arm);
    box(0, 16, 4, 12, 4, leg);
    box(16, 48, 4, 12, 4, leg);
    return skin;
}

// `cape`: a cape picture (MyClientSkin::CapeWidth x CapeHeight RGBA) worn on the back, or none.
void DrawSkin3D(HDC hdc, const RECT& area, const std::vector<uint8_t>& skin, uint32_t w, uint32_t h, bool slim,
                float yawDeg, float pitchDeg, const std::vector<uint8_t>* cape = nullptr)
{
    if (cape && cape->size() != MyClientSkin::CapeBytes) cape = nullptr;
    int width = 0, height = 0;
    uint32_t* px = DibPixels(hdc, width, height);
    if (!px || skin.empty() || w < 64 || w % 64 || (h != w && h != w / 2)) return;
    const std::vector<SkinModel::Box> boxes = SkinModel::Boxes(slim, h == w);

    const float yaw = yawDeg * 3.14159265f / 180, pitch = pitchDeg * 3.14159265f / 180;
    const float cyw = std::cos(yaw), syw = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
    constexpr float kMidY = 16;   // the model turns about its middle
    // World = Rx(pitch) * Ry(yaw) * (local - middle).
    const auto toWorld = [&](float x, float y, float z, float out[3]) {
        const float x1 = x * cyw + z * syw, z1 = -x * syw + z * cyw;
        out[0] = x1; out[1] = y * cp - z1 * sp; out[2] = y * sp + z1 * cp;
    };
    const auto toLocal = [&](const float in[3], float out[3]) {
        const float y1 = in[1] * cp + in[2] * sp, z1 = -in[1] * sp + in[2] * cp;
        out[0] = in[0] * cyw - z1 * syw; out[1] = y1; out[2] = in[0] * syw + z1 * cyw;
    };
    const float L[3] = {-0.35f, 0.55f, 0.76f};
    const auto shade = [&](int axis, int sign, bool inside) {
        float n[3] = {0, 0, 0}, wn[3];
        n[axis] = (float)(inside ? -sign : sign);
        toWorld(n[0], n[1], n[2], wn);
        return 0.58f + 0.42f * std::max(0.0f, wn[0] * L[0] + wn[1] * L[1] + wn[2] * L[2]);
    };

    POINT o{0, 0};
    LPtoDP(hdc, &o, 1);
    const float areaW = (float)(area.right - area.left), areaH = (float)(area.bottom - area.top);
    const float unit = std::min(areaH / 36, areaW / 20);   // pixels per skin pixel, the same at every turn
    if (unit < 1) return;
    const float cx = area.left + o.x + areaW / 2, cy = area.top + o.y + areaH / 2;

    // Each box's screen box (its 8 corners turned), and all of them together.
    struct Span { float x0, x1, y0, y1; };
    std::vector<Span> spans(boxes.size());
    Span all{1e9f, -1e9f, 1e9f, -1e9f};
    for (size_t i = 0; i < boxes.size(); i++)
    {
        const SkinModel::Box& b = boxes[i];
        Span s{1e9f, -1e9f, 1e9f, -1e9f};
        for (int c = 0; c < 8; c++)
        {
            float wp[3];
            toWorld(c & 1 ? b.x1 : b.x0, (c & 2 ? b.y1 : b.y0) - kMidY, c & 4 ? b.z1 : b.z0, wp);
            const float sx = cx + wp[0] * unit, sy = cy - wp[1] * unit;
            s.x0 = std::min(s.x0, sx); s.x1 = std::max(s.x1, sx); s.y0 = std::min(s.y0, sy); s.y1 = std::max(s.y1, sy);
        }
        spans[i] = s;
        all.x0 = std::min(all.x0, s.x0); all.x1 = std::max(all.x1, s.x1); all.y0 = std::min(all.y0, s.y0); all.y1 = std::max(all.y1, s.y1);
    }
    Span capeSpan{1e9f, -1e9f, 1e9f, -1e9f};
    if (cape)
    {
        for (int c = 0; c < 8; c++)
        {
            const float q[3] = {c & 1 ? CapeModel::High[0] : CapeModel::Low[0], c & 2 ? CapeModel::High[1] : CapeModel::Low[1], c & 4 ? CapeModel::High[2] : CapeModel::Low[2]};
            float p[3], wp[3];
            CapeModel::FromCape(q, p);
            toWorld(p[0], p[1] - kMidY, p[2], wp);
            const float sx = cx + wp[0] * unit, sy = cy - wp[1] * unit;
            capeSpan = {std::min(capeSpan.x0, sx), std::max(capeSpan.x1, sx), std::min(capeSpan.y0, sy), std::max(capeSpan.y1, sy)};
        }
        all = {std::min(all.x0, capeSpan.x0), std::max(all.x1, capeSpan.x1), std::min(all.y0, capeSpan.y0), std::max(all.y1, capeSpan.y1)};
    }
    const int left = std::max({0, (int)std::floor(all.x0) - 1, (int)(area.left + o.x)});
    const int right = std::min({width, (int)std::ceil(all.x1) + 1, (int)(area.right + o.x)});
    const int top = std::max({0, (int)std::floor(all.y0) - 1, (int)(area.top + o.y)});
    const int bottom = std::min({height, (int)std::ceil(all.y1) + 1, (int)(area.bottom + o.y)});

    float dir[3];
    { const float dw[3] = {0, 0, -1}; toLocal(dw, dir); }
    float capeLight[3][2] = {};   // each side of the cape as it faces the light
    for (int a = 0; a < 3; a++)
        for (int s = 0; s < 2; s++)
        {
            float n[3] = {0, 0, 0}, p[3], wn[3];
            n[a] = s ? 1.0f : -1.0f;
            CapeModel::TurnOut(n, p);
            toWorld(p[0], p[1], p[2], wn);
            capeLight[a][s] = 0.58f + 0.42f * std::max(0.0f, wn[0] * L[0] + wn[1] * L[1] + wn[2] * L[2]);
        }
    const GlassColors colors = GlassTheme();
    constexpr int kSub = 2;
    // Every row stands alone: a few threads share them (the big player of the Cape tab, turned with the mouse). Each notes
    // its own solid runs; they go to KeepSolid below, on this thread.
    const int workers = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) / 2, 1, 4);
    std::vector<std::vector<RECT>> solid(workers);
    const auto rows = [&](int worker) {
    std::vector<RECT>& runs = solid[worker];
    for (int py = top + worker; py < bottom; py += workers)
        for (int pxl = left; pxl < right; pxl++)
        {
            uint32_t r = 0, gr = 0, bl = 0, hits = 0;
            for (int sy = 0; sy < kSub; sy++)
                for (int sx = 0; sx < kSub; sx++)
                {
                    const float fx = pxl + (sx + 0.5f) / kSub, fy = py + (sy + 0.5f) / kSub;
                    const float ow[3] = {(fx - cx) / unit, -(fy - cy) / unit, 100};
                    float ol[3];
                    toLocal(ow, ol);
                    ol[1] += kMidY;
                    float bestT = 1e9f, light = 1;
                    uint32_t best = 0;
                    for (size_t i = 0; i < boxes.size(); i++)
                    {
                        const Span& s = spans[i];
                        if (fx < s.x0 || fx > s.x1 || fy < s.y0 || fy > s.y1) continue;
                        const SkinModel::Box& b = boxes[i];
                        const float lo[3] = {b.x0, b.y0, b.z0}, hi[3] = {b.x1, b.y1, b.z1};
                        float tNear = -1e9f, tFar = 1e9f;
                        int nearAxis = 0, farAxis = 0, nearSign = 1, farSign = 1;
                        bool miss = false;
                        for (int a = 0; a < 3 && !miss; a++)
                        {
                            if (std::fabs(dir[a]) < 1e-6f) { miss = ol[a] < lo[a] || ol[a] > hi[a]; continue; }
                            float t1 = (lo[a] - ol[a]) / dir[a], t2 = (hi[a] - ol[a]) / dir[a];
                            int s1 = -1, s2 = 1;
                            if (t1 > t2) { std::swap(t1, t2); std::swap(s1, s2); }
                            if (t1 > tNear) { tNear = t1; nearAxis = a; nearSign = s1; }
                            if (t2 < tFar) { tFar = t2; farAxis = a; farSign = s2; }
                        }
                        if (miss || tNear > tFar || tNear >= bestT) continue;
                        uint32_t rgb = 0;
                        const auto texel = [&](float t, int axis, int sign) {
                            return SkinModel::Texel(skin, w, h, b, axis, sign, ol[0] + dir[0] * t, ol[1] + dir[1] * t, ol[2] + dir[2] * t, rgb);
                        };
                        if (texel(tNear, nearAxis, nearSign))
                        { bestT = tNear; best = rgb; light = shade(nearAxis, nearSign, false); }
                        else if (b.outer && tFar < bestT && texel(tFar, farAxis, farSign))
                        { bestT = tFar; best = rgb; light = shade(farAxis, farSign, true) * 0.8f; }   // the layer's inside
                    }
                    if (cape && fx >= capeSpan.x0 && fx <= capeSpan.x1 && fy >= capeSpan.y0 && fy <= capeSpan.y1)
                    {
                        CapeModel::Hit hit;
                        uint32_t rgb = 0;
                        if (CapeModel::Trace(ol, dir, hit) && hit.t < bestT && CapeModel::Texel(*cape, MyClientSkin::CapeWidth, MyClientSkin::CapeHeight, hit, rgb))
                        { bestT = hit.t; best = rgb; light = capeLight[hit.axis][hit.sign > 0]; }
                    }
                    if (bestT >= 1e9f) continue;
                    r += (uint32_t)(((best >> 16) & 0xFF) * light);
                    gr += (uint32_t)(((best >> 8) & 0xFF) * light);
                    bl += (uint32_t)((best & 0xFF) * light);
                    hits++;
                }
            if (hits * 2 < kSub * kSub) continue;   // less than half covered: leave the card
            COLORREF c = RGB(r / hits, gr / hits, bl / hits);
            // Never a colour the overlay treats specially (it would turn see-through).
            if (c == RGB(255,0,255) || c == colors.border || c == colors.panel || c == colors.fill || c == GlassAccent() || c == kHudClear)
                c = RGB(GetRValue(c), GetGValue(c) ^ 1, GetBValue(c));
            px[(size_t)py * width + pxl] = ((uint32_t)GetRValue(c) << 16) | ((uint32_t)GetGValue(c) << 8) | GetBValue(c);
            if (!runs.empty() && runs.back().top == py && runs.back().right == pxl) runs.back().right++;
            else runs.push_back(RECT{(LONG)pxl, (LONG)py, (LONG)pxl + 1, (LONG)py + 1});
        }
    };
    std::vector<std::thread> others;
    for (int i = 1; i < workers; i++)
    {
        try { others.emplace_back(rows, i); }
        catch (const std::system_error&) { rows(i); }   // no thread to be had: here, then
    }
    rows(0);
    for (std::thread& t : others) t.join();
    for (const std::vector<RECT>& runs : solid)
        for (const RECT& run : runs) KeepSolid(run);
}

RECT ClosetTurnCard(const GlassLayout& g) { return closetTab == 1 ? ClosetRect(g, ClosetLayout::DollCard(kClosetX)) : ClosetCardRect(g); }

// Left button down on the card: start turning the player. False when the card has no skin to turn.
bool ClosetStartSpin(HWND hwnd, int mx, int my)
{
    if (!ContainsPoint(ClosetTurnCard(GetGlassLayout()), mx, my)) return false;   // the default body turns too
    closetSpinning = true;
    closetSpinFrom = {mx, my};
    closetSpinYaw = ClosetYaw();
    closetSpinPitch = ClosetPitch();
    SetCapture(hwnd);
    return true;
}

// The mouse moved while turning; `done` (button released) ends it.
void ClosetSpin(int mx, int my, bool done)
{
    const float s = std::max(0.25f, GetGlassLayout().s);
    ClosetYaw() = std::fmod(closetSpinYaw + (mx - closetSpinFrom.x) * 0.7f / s, 360.0f);
    ClosetPitch() = std::clamp(closetSpinPitch + (my - closetSpinFrom.y) * 0.4f / s, -40.0f, 40.0f);
    if (done)
    {
        closetSpinning = false;
        ReleaseCapture();
    }
}

// Right-click on the card: face the start angle again.
bool ClosetResetSpin(int mx, int my)
{
    if (!ContainsPoint(ClosetTurnCard(GetGlassLayout()), mx, my)) return false;
    ClosetYaw() = closetTab == 1 ? kClosetCapeYaw : kClosetYaw;
    ClosetPitch() = kClosetPitch;
    return true;
}

// Follows the game's answer to the last pick; true when the shown status changed (redraw).
bool FollowClosetAnswer()
{
    using State = MinecraftDataProvider::SkinRequestState;
    if (!closetAskedAt) return false;
    State state = MinecraftDataProvider::SkinRequestAnswer();
    if (state == closetShown && state != State::Waiting) return false;
    const ULONGLONG waited = GetTickCount64() - closetAskedAt;
    std::wstring text;
    switch (state)
    {
    case State::Unsupported:
        text = Lang::T(L"マントはクラシックスキンで試着できます。スキンを読み込んでから選び直してください。", L"Capes can be tried on with a classic skin. Load the skin, then choose again.");
        closetAskedAt = 0;
        break;
    case State::Saved:
        text = closetWearing.empty() ? std::wstring(Lang::T(L"アカウントのスキンに戻しました。", L"Your account skin is selected again."))
                                     : Lang::T(L"保存しました：", L"Saved for your avatar and the next world: ") + closetWearing;
        closetAskedAt = 0;
        break;
    case State::Sent:
        text = closetWearing.empty() ? std::wstring(Lang::T(L"自分のスキンに戻しました。", L"Back to your own skin."))
                                     : Lang::T(L"着替えました（ほかの人にも見えます）：", L"Wearing (everyone sees it): ") + closetWearing;
        closetAskedAt = 0;
        break;
    case State::Failed:
        text = closetWearing.empty() ? std::wstring(Lang::T(L"自分のスキンに戻せませんでした。", L"Could not put your own skin back."))
                                     : Lang::T(L"着替えられませんでした：", L"Could not wear: ") + closetWearing;
        closetAskedAt = 0;
        break;
    case State::NoPlayer: text = Lang::T(L"先にワールドに入ってください。", L"Join a world first."); closetAskedAt = 0; break;
    case State::Waiting:
        if (waited < 1500) return false;
        text = closetWearing.empty() ? std::wstring(Lang::T(L"ワールドに入ると、自分のスキンに戻ります。", L"Your own skin comes back when you join a world."))
                                     : Lang::T(L"ワールドに入ると着替えます：", L"Worn when you join a world: ") + closetWearing;
        break;
    default: closetAskedAt = 0; closetNext = nullptr; return false;   // the game is gone
    }
    if (closetAskingCape) {
        if (state == State::Saved) text = Lang::T(L"マントの選択を保存しました。モデルの反映を待っています。", L"Saved the cape choice. Waiting for the model to update.");
        else if (state == State::Sent) text = Lang::T(L"マントの変更を適用しました。サーバー側の設定により他の人からの見え方は異なります。", L"Applied the cape. How others see it depends on the server's settings.");
        else if (state == State::Failed) text = Lang::T(L"マントを変更できませんでした。", L"Could not change the cape.");
        else if (state == State::Waiting) text = Lang::T(L"マントの反映を待っています…", L"Waiting for the cape to apply…");
    }
    closetShown = state;
    if (text == closetStatus) return false;
    closetStatus = text;
    return true;
}
// The game changes into one pick at a time (it makes the new look before it takes the old one off, test341). The last
// one clicked meanwhile is asked for as soon as it has answered, also when the menu is closed by then.
bool PollClosetAnswer()
{
    const bool changed = FollowClosetAnswer();
    if (closetAskedAt || !closetNext) return changed;
    std::exchange(closetNext, nullptr)();
    return true;
}
bool WaitsForCloset(MinecraftDataProvider::SkinRequestState state, std::function<void()> pick)
{
    if (state != MinecraftDataProvider::SkinRequestState::Failed || !closetAskedAt) return false;
    closetNext = std::move(pick);
    return true;
}

// The outside of a cape (classic pixels x 1..10, y 1..16: the face seen from behind) at full detail, averaged
// down to w x h. r58-test77 (author: the Closet's capes looked wrong): the card showed the inside (x 12..21), dark on
// most capes, one sample per classic pixel. Kept per cape and size.
void DrawClosetCapeFace(HDC hdc, uint32_t id, const std::vector<uint8_t>& pixels, int x, int y, int w, int h, bool locked)
{
    if (w <= 0 || h <= 0 || id > CapeLibrary::MaxId) return;
    struct Cached { int w = 0, h = 0; bool locked = false; std::vector<uint32_t> bgra; };
    static Cached cache[CapeLibrary::MaxId + 1];
    Cached& c = cache[id];
    const GlassColors theme = GlassTheme();
    if (c.w != w || c.h != h || c.locked != locked || c.bgra.empty()) {
        const uint32_t f = MyClientSkin::CapeWidth / MyClientSkin::ClassicCapeWidth;
        const uint32_t sx0 = 1 * f, sy0 = 1 * f, sw = 10 * f, sh = 16 * f;
        c.w = w; c.h = h; c.locked = locked;
        c.bgra.assign(static_cast<size_t>(w) * h, 0);
        for (int ty = 0; ty < h; ++ty)
            for (int tx = 0; tx < w; ++tx) {
                const uint32_t ax = sx0 + tx * sw / w, bx = std::max(ax + 1, sx0 + (tx + 1) * sw / w);
                const uint32_t ay = sy0 + ty * sh / h, by = std::max(ay + 1, sy0 + (ty + 1) * sh / h);
                uint64_t r = 0, g = 0, b = 0, a = 0, n = 0;
                for (uint32_t yy = ay; yy < by; ++yy)
                    for (uint32_t xx = ax; xx < bx; ++xx) {
                        const uint8_t* p = &pixels[(static_cast<size_t>(yy) * MyClientSkin::CapeWidth + xx) * 4];
                        r += p[0] * p[3]; g += p[1] * p[3]; b += p[2] * p[3]; a += p[3]; ++n;
                    }
                uint32_t v = 0;   // 0 = leave the card as it is
                if (a * 2 >= n * 255) {
                    COLORREF rgb = RGB(static_cast<BYTE>(r / a), static_cast<BYTE>(g / a), static_cast<BYTE>(b / a));
                    if (locked) {   // one you do not have: dark and nearly grey, the padlock over it
                        const int grey = (GetRValue(rgb) * 30 + GetGValue(rgb) * 59 + GetBValue(rgb) * 11) / 100;
                        rgb = MixRgb(RGB(0,0,0), MixRgb(RGB(grey,grey,grey), rgb, 55), 38);
                    }
                    // The same colours DrawSkinDoll avoids (the overlay's key and the glass colours).
                    if (rgb == RGB(255,0,255) || rgb == theme.border || rgb == theme.panel || rgb == theme.fill || rgb == GlassAccent())
                        rgb = RGB(GetRValue(rgb), GetGValue(rgb) ^ 1, GetBValue(rgb));
                    v = 0xff000000u | (uint32_t(GetRValue(rgb)) << 16) | (uint32_t(GetGValue(rgb)) << 8) | GetBValue(rgb);
                }
                c.bgra[static_cast<size_t>(ty) * w + tx] = v;
            }
    }
    // Opaque runs only, so transparent parts keep the card behind them.
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    for (int ty = 0; ty < h; ++ty)
        for (int tx = 0; tx < w;) {
            if (!(c.bgra[static_cast<size_t>(ty) * w + tx] >> 24)) { ++tx; continue; }
            int run = 1;
            while (tx + run < w && (c.bgra[static_cast<size_t>(ty) * w + tx + run] >> 24)) ++run;
            info.bmiHeader.biWidth = run;
            info.bmiHeader.biHeight = -1;
            SetDIBitsToDevice(hdc, x + tx, y + ty, run, 1, 0, 0, 0, 1, &c.bgra[static_cast<size_t>(ty) * w + tx], &info, DIB_RGB_COLORS);
            KeepSolid(RECT{x + tx, y + ty, x + tx + run, y + ty + 1});
            tx += run;
        }
}

void DrawClosetChrome(HDC hdc, const GlassLayout& g, const GlassColors& c);

// The cape under the mouse is tried on by the player at the left; a click wears it. -1 = none. Forgotten when the menu
// opens again (it may open with the mouse somewhere else).
int closetCapeHover = -1;
ULONGLONG closetCapeHoverIn = 0;
int ClosetCapeAt(int mx, int my)
{
    const GlassLayout g = GetGlassLayout();
    for (uint32_t id = 0; id <= CapeLibrary::MaxId; ++id)
        if (ContainsPoint(ClosetCapeRect(g, id), mx, my)) return static_cast<int>(id);
    return -1;
}
// True = another cape than before (repaint).
bool UpdateClosetHover(int mx, int my)
{
    const int hit = closetTab == 1 ? ClosetCapeAt(mx, my) : -1;
    const bool same = hit == closetCapeHover && closetCapeHoverIn == menuOpenedAt;
    closetCapeHover = hit;
    closetCapeHoverIn = menuOpenedAt;
    return !same;
}

// A soft light behind the player, so dark skins stand out from the card. On a see-through menu the game shows through it
// a little less where it is brighter (OverlayAlpha::Veil).
void DrawClosetGlow(HDC hdc, const RECT& area, COLORREF base)
{
    int width = 0, height = 0;
    uint32_t* px = DibPixels(hdc, width, height);
    if (!px) return;
    POINT o{0, 0};
    LPtoDP(hdc, &o, 1);
    const float cx = (area.left + area.right) / 2.0f + o.x, cy = (area.top + area.bottom) / 2.0f + o.y;
    const float rx = (area.right - area.left) * 0.58f, ry = (area.bottom - area.top) * 0.55f;
    const COLORREF light = ClosetGlowLight(base);
    for (int y = std::max(0, static_cast<int>(area.top + o.y)); y < std::min(height, static_cast<int>(area.bottom + o.y)); ++y)
        for (int x = std::max(0, static_cast<int>(area.left + o.x)); x < std::min(width, static_cast<int>(area.right + o.x)); ++x)
        {
            const float dx = (x + 0.5f - cx) / rx, dy = (y + 0.5f - cy) / ry, d = dx * dx + dy * dy;
            if (d >= 1) continue;
            const float k = (1 - d) * (1 - d);
            const float grain = ((x * 5 + y * 3) & 7) / 8.0f;   // no rings of one colour
            const auto mix = [&](int a, int b) { return static_cast<uint32_t>(a + (b - a) * k + grain); };
            const uint32_t v = (mix(GetRValue(base), GetRValue(light)) << 16) | (mix(GetGValue(base), GetGValue(light)) << 8) | mix(GetBValue(base), GetBValue(light));
            px[static_cast<size_t>(y) * width + x] = v;
        }
}

// A small padlock, `size` high, centred at (x, y), on a dark disc.
void DrawPadlock(HDC hdc, float x, float y, float size, COLORREF ink)
{
    DrawLineSmooth(hdc, x, y, x, y, size * 1.8f, RGB(11,16,30));
    const float t = std::max(1.5f, size * 0.12f), w = size * 0.36f, top = y - size * 0.02f, bottom = y + size * 0.44f;
    DrawLineSmooth(hdc, x - w, top, x + w, top, t, ink);
    DrawLineSmooth(hdc, x - w, bottom, x + w, bottom, t, ink);
    DrawLineSmooth(hdc, x - w, top, x - w, bottom, t, ink);
    DrawLineSmooth(hdc, x + w, top, x + w, bottom, t, ink);
    const float r = size * 0.23f, arch = y - size * 0.24f;
    DrawLineSmooth(hdc, x - r, top, x - r, arch, t, ink);
    DrawLineSmooth(hdc, x + r, top, x + r, arch, t, ink);
    for (int i = 0; i < 8; ++i) {
        const float a = 3.14159265f * i / 8, b = 3.14159265f * (i + 1) / 8;
        DrawLineSmooth(hdc, x - r * std::cos(a), arch - r * std::sin(a), x - r * std::cos(b), arch - r * std::sin(b), t, ink);
    }
}

void DrawClosetCapes(HDC hdc)
{
    using namespace ClosetLayout;
    const GlassLayout g = GetGlassLayout();
    const GlassColors c = GlassTheme();
    DrawClosetChrome(hdc, g, c);
    DrawClosetTabs(hdc, g, c);
    const uint32_t worn = MinecraftDataProvider::CapeChoice();
    const int hover = closetCapeHoverIn == menuOpenedAt && !closetSpinning ? closetCapeHover : -1;
    const wchar_t* const none = Lang::T(L"なし", L"None");
    const auto text = [&](const Card& at, const std::wstring& what, COLORREF ink, float size, int weight) {
        const RECT r = ClosetRect(g, at);
        FontStyle style(weight);
        DrawTextCentered(hdc, r.left, r.top, r.right - r.left, r.bottom - r.top, what, ink, std::max(11, g.L(size)));
    };

    // The player, wearing the cape under the mouse or else the chosen one.
    {
        const uint32_t shown = hover >= 0 ? static_cast<uint32_t>(hover) : worn;
        const RECT card = ClosetRect(g, DollCard(kClosetX));
        const int line = std::max(1, g.L(1));
        GlassRingBox(hdc, card, g.L(kCardCut), c.fill, c.fillA, c.line, 255, line);
        const RECT model = ClosetRect(g, DollModel(kClosetX));
        DrawClosetGlow(hdc, model, c.fill);
        uint32_t w = 0, h = 0;
        const std::vector<uint8_t>& skin = CurrentSkin(w, h);
        static std::vector<uint8_t> slimOf;   // LooksSlim reads the arms: once per skin
        static bool slim = false;
        if (!skin.empty() && slimOf != skin) { slimOf = skin; slim = MyClientSkin::LooksSlim(skin.data(), w, h); }
        DrawSkin3D(hdc, model, skin.empty() ? DefaultSkin() : skin, skin.empty() ? 64 : w, skin.empty() ? 64 : h,
                   !skin.empty() && slim, closetCapeYaw, closetCapePitch, shown ? &ClosetCapePixels(shown) : nullptr);
        text(DollHint(kClosetX), Lang::T(L"ドラッグで回せます", L"Drag to turn"), c.muted, 10.5f, FW_SEMIBOLD);
        text(DollName(kClosetX), shown ? CapeLibrary::Name(shown) : none, c.text, 19, FW_BOLD);
        const bool mine = CapeService::Owns(shown);
        text(DollState(kClosetX), shown == worn ? (shown ? Lang::T(L"着用中", L"Wearing") : Lang::T(L"選択中", L"Selected"))
                                  : !mine ? Lang::T(L"未所持", L"Not owned") : Lang::T(L"クリックで着る", L"Click to wear"),
             shown == worn ? GlassAccent() : c.muted, 12, FW_BOLD);
    }

    for (uint32_t id = 0; id <= CapeLibrary::MaxId; ++id) {
        const Card tile = ClosetCapeTile(id);
        const RECT r = ClosetRect(g, tile), face = ClosetRect(g, CapeFace(tile));
        const bool locked = !CapeService::Owns(id), selected = id == worn, lit = hover == static_cast<int>(id);
        GlassRingBox(hdc, r, g.L(12), c.fill, c.fillA, selected ? GlassAccent() : lit ? c.muted : c.line,
            selected ? kGlassAccentAlpha : 255, std::max(1, g.L(selected ? 1.5f : 1)));
        const int w = face.right - face.left, h = face.bottom - face.top;
        if (!id) {
            // "None": no OriginX cape (your account's own one, if it has one): an empty place in a cape's shape.
            const COLORREF ink = selected ? GlassAccent() : c.muted;
            LOGBRUSH plain{BS_SOLID, ink, 0};
            const DWORD dash[2] = {static_cast<DWORD>(std::max(3, g.L(5))), static_cast<DWORD>(std::max(3, g.L(4)))};
            HPEN pen = ExtCreatePen(PS_GEOMETRIC | PS_USERSTYLE | PS_ENDCAP_FLAT, std::max(1, g.L(1)), &plain, 2, dash);
            HGDIOBJ oldPen = SelectObject(hdc, pen), oldBrush = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, face.left, face.top, face.right, face.bottom);
            SelectObject(hdc, oldBrush);
            SelectObject(hdc, oldPen);
            DeleteObject(pen);
            const float cx = (face.left + face.right) / 2.0f, cy = (face.top + face.bottom) / 2.0f, d = g.L(11);
            DrawLineSmooth(hdc, cx - d, cy + d, cx + d, cy - d, std::max(1.5f, g.s * 2), ink);
        }
        else if (const auto& pixels = ClosetCapePixels(id); pixels.size() == MyClientSkin::CapeBytes) {
            DrawClosetCapeFace(hdc, id, pixels, face.left, face.top, w, h, locked);
            if (locked) DrawPadlock(hdc, (face.left + face.right) / 2.0f, (face.top + face.bottom) / 2.0f, 15 * g.s, RGB(224,230,247));
        }
        else DrawTextCentered(hdc, r.left, face.top, r.right - r.left, h, Lang::T(L"画像を読み込めませんでした", L"Could not load the image"), c.muted, std::max(11, g.L(10)));
        text(TileName(tile), id ? CapeLibrary::Name(id) : none, locked ? c.muted : c.text, 13, FW_BOLD);
        if (selected || locked)
            text(TileState(tile), locked ? Lang::T(L"未所持", L"Not owned") : id ? Lang::T(L"着用中", L"Wearing") : Lang::T(L"選択中", L"Selected"),
                 locked ? c.muted : GlassAccent(), 10.5f, FW_SEMIBOLD);
    }

    const wchar_t* labels[] = { Lang::T(L"自分のマントを見せない", L"Hide my cape"), Lang::T(L"自分のアイコンを見せない", L"Hide my icon"), Lang::T(L"他の人のアイコンを表示", L"Show others' icons") };
    const uint32_t visibility = capeVisibility.load();
    const int size = std::max(12, g.L(12.5f));
    for (int i = 0; i < 3; ++i) {
        const RECT r = ClosetVisibilityRect(g, i);
        const int middle = (r.top + r.bottom) / 2;
        FontStyle semi(FW_SEMIBOLD);
        DrawTextSimple(hdc, r.left, middle - TextMiddle(hdc, size), labels[i], c.text, size);
        DrawGlassSwitch(hdc, RECT{r.right - g.L(42), middle - g.L(11), r.right, middle + g.L(11)}, (visibility & (1u << i)) != 0, c, false);
    }
}

// The Skins page's window: the module list's frame, "/ SKINS" after the mark, the bottom bar.
void DrawClosetChrome(HDC hdc, const GlassLayout& g, const GlassColors& c)
{
    DrawListFrame(hdc, g, c);
    DrawDawnTitle(hdc, g, c, Lang::T(L"スキン", L"Skins"));
}

void DrawCloset(HDC hdc)
{
    if (closetTab == 1) { DrawClosetCapes(hdc); return; }
    if (!closetScanned) ScanClosetSkins();
    const GlassLayout g = GetGlassLayout();
    const GlassColors c = GlassTheme();
    DrawClosetChrome(hdc, g, c);

    // Top row: Refresh and Open folder.
    DrawClosetTabs(hdc, g, c);
    const int buttonText = std::max(12, g.L(11));
    for (int k = 0; k < 3; k++)
    {
        const RECT r = k == 1 ? ClosetFolderRect(g) : k == 2 ? ClosetOwnRect(g) : ClosetRefreshRect(g);
        const bool primary = k == 1 && closetSkins.empty();
        GlassBox(hdc, r, g.L(5), primary ? GlassAccent() : c.chip, primary ? kGlassAccentAlpha : c.chipA);
        FontStyle semi(FW_SEMIBOLD);
        DrawTextCentered(hdc, r.left, r.top, r.right - r.left, r.bottom - r.top,
                         k == 1 ? L"Open folder" : k == 2 ? L"My own skin" : L"Refresh",
                         primary ? RGB(255,255,255) : c.text, buttonText);
    }
    const int small = std::max(12, g.L(11.5f));

    // Left card: the skin worn now.
    uint32_t w = 0, h = 0;
    const std::vector<uint8_t>& skin = CurrentSkin(w, h);
    const bool persona = MinecraftDataProvider::SkinHasNoPicture();
    const bool shownDefault = skin.empty();   // the preview then shows a plain default body
    {
        const RECT card = ClosetCardRect(g);
        GlassRingBox(hdc, card, g.L(kCardCut), c.fill, c.fillA, c.line, 255, std::max(1, g.L(1)));
        {
            // The whole model (the player's skin, or a plain default one until it is known); drag to turn it.
            // Cached: LooksSlim reads the arm pixels, and the card is redrawn on every drag step.
            static std::vector<uint8_t> slimOf;
            static bool slim = false;
            if (!shownDefault && slimOf != skin) { slimOf = skin; slim = MyClientSkin::LooksSlim(skin.data(), w, h); }
            DrawSkin3D(hdc, ClosetModelRect(g), shownDefault ? DefaultSkin() : skin, shownDefault ? 64 : w, shownDefault ? 64 : h,
                       !shownDefault && slim, closetYaw, closetPitch);
            DrawTextCentered(hdc, card.left, card.bottom - g.L(82), card.right - card.left, g.L(18),
                             Lang::T(L"ドラッグで回せます", L"Drag to turn"), c.muted, std::max(12, g.L(10)));
        }
        DrawTextCentered(hdc, card.left, card.bottom - g.L(56), card.right - card.left, g.L(20),
                         skin.empty() && !persona ? Lang::T(L"まだ読めていません", L"Not seen yet") : Lang::T(L"今のスキン", L"Now wearing"), c.text, std::max(12, g.L(13)));
        DrawTextCentered(hdc, card.left, card.bottom - g.L(34), card.right - card.left, g.L(18),
                         skin.empty() ? std::wstring(persona ? Lang::T(L"キャラクタークリエイターのスキン", L"a character creator skin") : Lang::T(L"ワールドに入ると読みこみます", L"Join a world to load your skin")) : std::to_wstring(w) + L" x " + std::to_wstring(h),
                         c.muted, std::max(12, g.L(10.5f)));
    }

    if (closetSkins.empty())
    {
        const int x = g.x + g.L(kClosetGridX + 4), y = g.y + g.L(kClosetGridY + 10), line = g.L(36);
        {
            FontStyle bold(FW_BOLD);
            DrawTextSimple(hdc, x, y, Lang::T(L"このパソコンにはまだスキンがありません", L"No skins on this PC yet"), c.text, std::max(14, g.L(16)));
        }
        const wchar_t* const steps[3] = {
            Lang::T(L"Minecraft のドレッシングルーム \u2192 クラシックスキン \u2192 インポート", L"In Minecraft: Dressing Room \u2192 Classic skins \u2192 Import"),
            Lang::T(L"または Open folder を押して、スキンの PNG を入れる", L"Or press Open folder and put skin PNGs there"),
            Lang::T(L"Refresh を押すと、ここに出ます", L"Press Refresh: they show up here"),
        };
        for (int i = 0; i < 3; i++)
        {
            const int top = y + g.L(40) + i * line, d = g.L(24);
            GlassBox(hdc, RECT{x, top, x + d, top + d}, d / 2, c.chip, c.chipA);
            FontStyle bold(FW_BOLD);
            DrawTextCentered(hdc, x, top, d, d, std::to_wstring(i + 1), GlassAccent(), std::max(12, g.L(11)));
            FontStyle semi(FW_SEMIBOLD);
            DrawTextSimple(hdc, x + d + g.L(14), top + d / 2 - TextMiddle(hdc, small), steps[i], c.text, small);
        }
        FontStyle semi(FW_SEMIBOLD);
        DrawTextSimple(hdc, x, y + g.L(40) + 3 * line + g.L(6), Lang::T(L"マーケットプレイスとキャラクタークリエイターのスキンは、ゲームの決まりで使えません。", L"Marketplace and Character Creator skins stay locked by the game."), c.muted,
                       std::max(12, g.L(10.5f)));
        return;
    }

    // The skins: worn one in blue, like a switched-on module.
    // The doll is 32 whole-pixel cells high: as many pixels per cell as fit above the name at this size.
    const int cell = std::max(2, (g.L(kClosetTileH) - g.L(23)) / 32), nameSize = std::max(9, g.L(13));
    for (int slot = 0; slot < kClosetCols * kClosetRows; slot++)
    {
        const int index = closetScroll * kClosetCols + slot;
        if (index >= (int)closetSkins.size()) break;
        const SkinLibrary::Entry& e = closetSkins[index];
        const RECT r = ClosetTileRect(g, slot);
        const bool worn = !skin.empty() && e.w == w && e.h == h && e.rgba == skin;
        GlassRingBox(hdc, r, g.L(12), c.fill, c.fillA, worn ? GlassAccent() : c.line, worn ? kGlassAccentAlpha : 255,
                     std::max(1, worn ? g.L(1.5f) : g.L(1)));
        const int dollTop = r.top + std::max(g.L(4), static_cast<int>(r.bottom - g.L(19) - r.top - 32 * cell) / 2);   // centred above the name
        DrawSkinDoll(hdc, e.doll, (r.left + r.right) / 2 - 8 * cell, dollTop, cell);
        const int tileW = r.right - r.left;
        std::wstring name = e.name;
        while (name.size() > 1 && TextWidth(hdc, name, nameSize) > tileW - g.L(10)) name.pop_back();
        if (name.size() < e.name.size() && name.size() > 1) { name.pop_back(); name += L"\u2026"; }
        DrawTextCentered(hdc, r.left, r.bottom - g.L(19), tileW, g.L(16), name, worn ? GlassAccent() : c.text, nameSize);
    }

    // Scrollbar, when some rows are out of view (like the Mods page's).
    const int rows = ((int)closetSkins.size() + kClosetCols - 1) / kClosetCols;
    DrawGlassScrollbar(hdc, g, c, kClosetGridY, kClosetRows * (kClosetTileH + kClosetGap) - kClosetGap, closetScroll, rows, kClosetRows);
}

// Asks the game to wear a skin (0x0 with no name: take the Closet's skin off) and shows that it was asked.
void AskClosetSkin(const std::vector<uint8_t>& rgba, uint32_t w, uint32_t h, bool slim, const std::wstring& name)
{
    closetAskingCape = false;
    closetWearing = name;
    const std::wstring asked = name.empty() ? std::wstring(Lang::T(L"自分のスキンに戻しています…", L"Putting your own skin back…"))
                                            : Lang::T(L"着替えています：", L"Putting on: ") + name;
    using State = MinecraftDataProvider::SkinRequestState;
    const State state = MinecraftDataProvider::RequestSkin(rgba, w, h, slim, WideToUtf8(name));
    if (WaitsForCloset(state, [=] { AskClosetSkin(rgba, w, h, slim, name); })) { closetStatus = asked; return; }
    closetAskedAt = 0;
    closetShown = State::None;
    switch (state)
    {
    case State::Waiting:
        closetAskedAt = GetTickCount64();
        closetShown = State::Waiting;
        closetStatus = asked;
        break;
    case State::NoGame: closetStatus = Lang::T(L"Minecraftを起動してください。", L"Start Minecraft."); break;
    case State::OldDll: closetStatus = Lang::T(L"使うには Minecraft を開き直してください。", L"Restart Minecraft to use this."); break;
    default: closetStatus = Lang::T(L"うまくいきませんでした。もう一度押してください。", L"Could not reach the game. Try again."); break;
    }
}

// Asks the game for a cape (0 = none) and shows that it was asked.
void AskClosetCape(uint32_t cape)
{
    const auto& pixels = ClosetCapePixels(cape);
    if (cape && pixels.empty()) { closetStatus = Lang::T(L"マントの画像を読み込めませんでした。", L"Could not load the cape image."); return; }
    closetAskingCape = true;
    closetWearing = CapeLibrary::Name(cape);
    const std::wstring asked = Lang::T(L"マントを変更しています…", L"Changing the cape…");
    using State = MinecraftDataProvider::SkinRequestState;
    const State answer = MinecraftDataProvider::RequestCape(cape, pixels);
    if (WaitsForCloset(answer, [cape] { AskClosetCape(cape); })) { closetStatus = asked; return; }
    closetShown = answer;
    closetAskedAt = answer == State::Waiting ? GetTickCount64() : 0;
    closetStatus = answer == State::Waiting ? asked : answer == State::OldDll ?
        Lang::T(L"使うには Minecraft を開き直してください。", L"Restart Minecraft to use this.") : answer == State::NoGame ? Lang::T(L"Minecraftを起動してください。", L"Start Minecraft.") : Lang::T(L"マントを変更できませんでした。", L"Could not change the cape.");
}

// Mouse on the Closet page (window coordinates).
void HandleClosetClick(int mx, int my)
{
    const GlassLayout g = GetGlassLayout();
    if (HandleListBarClick(g, mx, my)) return;   // no sidebar any more (2026-12-16)
    for (int tab = 0; tab < 2; ++tab)
        if (ContainsPoint(ClosetTabRect(g, tab), mx, my)) { closetTab = tab; closetStatus.clear(); UpdateClosetHover(mx, my); return; }
    if (closetTab == 1) {
        for (int row = 0; row < 3; ++row) {
            if (!ContainsPoint(ClosetVisibilityRect(g, row), mx, my)) continue;
            capeVisibility.fetch_xor(1u << row);
            NotifyCapeSettings();
            SaveConfig();
            return;
        }
        const uint32_t cape = static_cast<uint32_t>(ClosetCapeAt(mx, my));   // nothing clicked: past MaxId
        if (cape >= 7 && cape <= CapeLibrary::MaxId && !CapeService::Owns(cape)) {   // given by hand, nothing to buy: no page
            closetStatus = cape == 7 ? Lang::T(L"Partner のマントは、パートナーの人だけのマントです。", L"The Partner cape is for partners only.") :
                Lang::T(L"Developer のマントは、開発やテストをする人だけのマントです。", L"The Developer cape is for developers and testers only.");
            return;
        }
        if (cape >= 1 && cape <= 6 && !CapeService::Owns(cape)) {
            closetStatus = cape >= 5 ? Lang::T(L"このマントは、moderator の人だけのマントです。", L"This cape is for moderators only.") :
                cape == 4 ? Lang::T(L"Creator のマントは、クリエイターの人だけのマントです。", L"The Creator cape is for creators only.") :
                Lang::T(L"このマントは、supporter として支援すると手に入ります（サイトのサポートのページ）。", L"This cape comes with supporting as a supporter (see the Support page on the site).");
            ShellExecuteW(nullptr, L"open", L"https://originx.originx-client.workers.dev/support/", nullptr, nullptr, SW_SHOWNORMAL);
            return;
        }
        if (cape <= CapeLibrary::MaxId) AskClosetCape(cape);
        return;
    }
    if (ContainsPoint(ClosetRefreshRect(g), mx, my)) { ScanClosetSkins(); closetStatus.clear(); return; }
    if (ContainsPoint(ClosetOwnRect(g), mx, my)) { AskClosetSkin({}, 0, 0, false, L""); return; }   // 0x0 = take it off
    if (ContainsPoint(ClosetFolderRect(g), mx, my))
    {
        const std::filesystem::path folder = SkinLibrary::CustomSkinsFolder();
        std::error_code ec;
        if (folder.empty()) { closetStatus = Lang::T(L"Minecraft のデータフォルダが見つかりません。", L"Minecraft's data folder was not found."); return; }
        std::filesystem::create_directories(folder, ec);
        ShellExecuteW(nullptr, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }
    for (int slot = 0; slot < kClosetCols * kClosetRows; slot++)
    {
        const int index = closetScroll * kClosetCols + slot;
        if (index >= (int)closetSkins.size()) break;
        if (!ContainsPoint(ClosetTileRect(g, slot), mx, my)) continue;
        const SkinLibrary::Entry& e = closetSkins[index];
        AskClosetSkin(e.rgba, e.w, e.h, e.slim, e.name);
        return;
    }
}


void DrawMenu(HDC hdc)
{
    // Text on a glass page is noted for OverlayAlpha::SoftenInk (every return below ends the scope).
    struct InkScope { explicit InkScope(bool on) { inkTracking = on; } ~InkScope() { inkTracking = false; } } inkScope(GlassPageShown());
    menuVeilRect = RECT{};   // set again when the panel is drawn
    menuKept.clear();
    if (hudEditMode)
    {
        menuDrawing = false;   // the real in-game HUD is shown and edited here

        DrawHudEditor(hdc);

        return;
    }

    if (selectedCategory == MenuCategory::Home && !replaysOpen)
    {
        menuDrawing = false;   // drawn straight on the game, in window coordinates
        DrawHome(hdc);
        return;
    }

    if (GlassModsShown())
    {
        menuDrawing = false;   // the glass panel, in window coordinates
        DrawGlassMods(hdc);
        return;
    }

    if (GlassClosetShown())
    {
        menuDrawing = false;   // a glass page, in window coordinates
        DrawCloset(hdc);
        return;
    }

    if (GlassContentShown())
    {
        menuDrawing = false;   // Settings, Presets, a module's page: in the menu window (2026-12-17)
        modsHover = -1;
        DrawDawnPage(hdc);
        return;
    }

    // Replays: the page with the layout from before the glass pages.
    int offsetX = 0, offsetY = 0;
    MenuOffset(offsetX, offsetY);
    menuDrawing = true;
    SetViewportOrgEx(hdc, offsetX, offsetY, nullptr);
    DrawRoundBox(hdc, 10, 10, 920, 590, 18, CurrentTheme().bg);
    DrawReplaysPanel(hdc);
    menuDrawing = false;
    SetViewportOrgEx(hdc, 0, 0, nullptr);
}


// ------------------------- Overlay control ------------------

// SetForegroundWindow alone is often refused for a background process; attaching
// to the foreground window's input thread for a moment makes it succeed.
void ForceForeground(HWND hwnd)
{
    HWND foreground =
        GetForegroundWindow();

    DWORD foregroundThread =
        foreground
            ? GetWindowThreadProcessId(
                  foreground,
                  nullptr
              )
            : 0;

    DWORD thisThread =
        GetCurrentThreadId();

    const bool attach =
        foregroundThread != 0 &&
        foregroundThread != thisThread;

    if (attach)
    {
        AttachThreadInput(
            thisThread,
            foregroundThread,
            TRUE
        );
    }

    BringWindowToTop(hwnd);
    SetForegroundWindow(hwnd);

    if (attach)
    {
        AttachThreadInput(
            thisThread,
            foregroundThread,
            FALSE
        );
    }
}


void ActivateOverlay()
{
    if (!overlayWindow)
        return;

    overlayFocus = true;
    CloakOverlay(false);

    LONG_PTR style =
        GetWindowLongPtrW(
            overlayWindow,
            GWL_EXSTYLE
        );

    style &= ~WS_EX_NOACTIVATE;

    SetWindowLongPtrW(
        overlayWindow,
        GWL_EXSTYLE,
        style
    );

    SetWindowPos(
        overlayWindow,
        HWND_TOPMOST,
        0,
        0,
        0,
        0,
        SWP_NOMOVE |
        SWP_NOSIZE |
        SWP_SHOWWINDOW
    );

    // Cover the whole game window so the mouse stays with the menu.
    if (catcherWindow && minecraftWindow)
    {
        RECT gr;

        if (GetWindowRect(
                minecraftWindow,
                &gr))
        {
            SetWindowPos(
                catcherWindow,
                overlayWindow,
                gr.left,
                gr.top,
                gr.right - gr.left,
                gr.bottom - gr.top,
                SWP_NOACTIVATE |
                SWP_SHOWWINDOW
            );
        }
    }

    ForceForeground(
        overlayWindow
    );

    SetFocus(
        overlayWindow
    );

    ShowMouseCursor();
}


// Another app is in front: the overlay leaves the top of everything and sits right above the game window, so the
// app covers the HUD and the menu just as it covers the game, and both still show where the game shows (2026-11-22
// author request; before, the overlay was hidden, and with it the in-game HUD, whose picture it paints).
// Called every tick while lowered: windows put between the game and the overlay later are stepped over again.
void KeepOverlayAboveGame()
{
    if (!overlayWindow || !minecraftWindow) return;
    const auto topmost = [](HWND h) { return (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0; };
    const auto ours = [](HWND h) { return h == overlayWindow || (catcherWindow && h == catcherWindow) || (blurWindow && h == blurWindow); };
    // Our shown windows, bottom to top: the catcher (the menu put away takes the click back, MenuPark.h), the blur
    // behind the panel (kept, so going behind the app does not change the picture), the overlay.
    HWND stack[3]{};
    int n = 0;
    if (catcherWindow && IsWindowVisible(catcherWindow)) stack[n++] = catcherWindow;
    if (blurWindow && IsWindowVisible(blurWindow)) stack[n++] = blurWindow;
    stack[n++] = overlayWindow;
    // In place when exactly these, in this order, sit right above the game, under any other shown window.
    HWND otherAbove = nullptr;   // nearest shown window above the game that is not ours
    int seen = 0;
    bool inOrder = true;
    for (HWND h = GetWindow(minecraftWindow, GW_HWNDPREV); h && !otherAbove; h = GetWindow(h, GW_HWNDPREV))
    {
        if (!IsWindowVisible(h)) continue;
        if (!ours(h)) otherAbove = h;
        else if (seen < n && h == stack[seen]) ++seen;
        else inOrder = false;
    }
    // A topmost game (some fullscreen modes) keeps ours in the topmost band, else they would go under the game.
    const bool gameTopmost = topmost(minecraftWindow);
    bool sameBand = true;
    for (int i = 0; i < n; ++i) sameBand = sameBand && topmost(stack[i]) == gameTopmost;
    if (inOrder && seen == n && sameBand) return;   // already in place
    // The overlay right under the window above the game (when that one is in the other band, the game is the top
    // of its band), then each of the others right under the one placed before it.
    HWND after = (otherAbove && topmost(otherAbove) == gameTopmost) ? otherAbove : (gameTopmost ? HWND_TOPMOST : HWND_TOP);
    for (int i = n - 1; i >= 0; --i)
    {
        if (topmost(stack[i]) != gameTopmost)
            SetWindowPos(stack[i], gameTopmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOSENDCHANGING);
        SetWindowPos(stack[i], after, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOSENDCHANGING);
        after = stack[i];
    }
}

// Back in front: the catcher and the blur go back on top of everything, right under the overlay.
void RaiseOverlayHelpers()
{
    for (HWND h : {catcherWindow, blurWindow})
    {
        if (!h || !IsWindowVisible(h)) continue;
        SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        SetWindowPos(h, overlayWindow, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

// The menu put away behind another app: it keeps its picture (no redraw, blur and catcher stay; 2026-12-09 author
// report: the visible redraw flickered), lets go of the focus, and waits for a click on it or on the game area.
void ParkMenu()
{
    menuParked = true;
    if (!overlayWindow) return;
    SetWindowLongPtrW(overlayWindow, GWL_EXSTYLE, GetWindowLongPtrW(overlayWindow, GWL_EXSTYLE) | WS_EX_NOACTIVATE);
    ReleaseCapture();
}

// A click on the put-away menu (or on the game area around it): the menu comes back in front with the focus and
// the cursor; the click itself does nothing else (MenuPark::TakeWakeClick). The game comes back in front first
// (2026-12-10 author report, test227: the menu came back but the other app stayed over the game, so closing the
// menu showed that app), the same order as switching back to the game with the taskbar or Alt+Tab.
// The first visible window of another process stacked above the game and overlapping it, or null.
HWND WindowCoveringGame(HWND game)
{
    RECT gameRect{};
    if (!GetWindowRect(game, &gameRect)) return nullptr;
    const DWORD self = GetCurrentProcessId();
    for (HWND w = GetWindow(game, GW_HWNDPREV); w; w = GetWindow(w, GW_HWNDPREV)) {
        DWORD pid = 0;
        GetWindowThreadProcessId(w, &pid);
        RECT r{}, overlap{};
        if (pid == self || !IsWindowVisible(w) || IsIconic(w) || !GetWindowRect(w, &r)) continue;
        if (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOPMOST) continue;   // only normal windows can be restacked
        if (IntersectRect(&overlap, &r, &gameRect)) return w;
    }
    return nullptr;
}
void WakeParkedMenu()
{
    if (!overlayWindow) return;
    menuParked = false;
    overlayLowered = false;
    UpdateOverlayClickThrough();
    const HWND before = GetForegroundWindow();
    if (minecraftWindow) {
        ForceForeground(minecraftWindow);
        // Windows may refuse SetForegroundWindow (foreground lock) without a word, which left the other app over
        // the game (test228, author 2026-12-11). Restacking needs no foreground rights: put Minecraft above the
        // other normal windows anyway.
        SetWindowPos(minecraftWindow, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    ActivateOverlay();
    RaiseOverlayHelpers();
    InvalidateRect(overlayWindow, nullptr, FALSE);
    char cls[64] = "-";
    if (const HWND above = minecraftWindow ? WindowCoveringGame(minecraftWindow) : nullptr)
        GetClassNameA(above, cls, sizeof cls);
    const HWND after = GetForegroundWindow();
    char line[256];
    std::snprintf(line, sizeof line, "Menu wake: foreground before=%s after=%s; covering the game: %s",
                  before == minecraftWindow ? "game" : before == overlayWindow ? "overlay" : before ? "other" : "none",
                  after == minecraftWindow ? "game" : after == overlayWindow ? "overlay" : after ? "other" : "none", cls);
    MenuDiag(line);
}


// backToGame = false: another app is in front; leave the focus and the cursor with it (giving the focus back
// to Minecraft made the game take the mouse for its camera while that app covered it).
void DeactivateOverlay(bool backToGame)
{
    if (!overlayWindow)
        return;

    overlayFocus = false;

    if (catcherWindow)
    {
        ShowWindow(
            catcherWindow,
            SW_HIDE
        );
    }

    LONG_PTR style =
        GetWindowLongPtrW(
            overlayWindow,
            GWL_EXSTYLE
        );

    style |= WS_EX_NOACTIVATE;

    SetWindowLongPtrW(
        overlayWindow,
        GWL_EXSTYLE,
        style
    );

    ReleaseCapture();

    if (!backToGame)
        return;

    if (minecraftWindow)
    {
        SetForegroundWindow(
            minecraftWindow
        );
    }

    HideMouseCursor();
}


// What the menu showed when it was last closed: G opens it there again (2026-12-22 author request; its scroll,
// tab and search are kept too). A fresh start of the client opens the module list.
MenuPlace::Last<MenuCategory, DetailFeature> menuPlace{MenuCategory::Feature, DetailFeature::None};
void NoteMenuPlace() { menuPlace.Note(menuOpen, hudEditMode, replaysOpen, selectedCategory, detailFeature); }

void OpenMenu()
{
    StopMenuScroll();
    menuOpen = true;
    menuOpenedAt = GetTickCount64();
    menuParked = false;
    hudEditMode = false;

    selectedCategory = menuPlace.category;   // no home screen (2026-12-16 design)
    homeHover = HomeItem::None;
    homeChipHover = -1;

    detailFeature = menuPlace.detail;

    selectedHud =
        HudElementId::None;

    draggingHud =
        HudElementId::None;

    waitingForShortcut = false;
    partyAddingPlayer = false;

    homeClock.Restart();   // the beam grows again, however soon after the last close
    MinecraftDataProvider::SetHudMenuOpen(true);   // before the focus moves (see TrackGameScreens in the DLL)
    ActivateOverlay();
}


// ---- Schematic's list of materials by its key ----
// A module, a command line or a tool that was given the same key keeps it.
bool SchematicKeyTaken(int vk)
{
    for (int i = 0; i < kFeatureCount; i++)
        if (const int* other = GetShortcutPtr(kFeatureList[i]); other && *other == vk) return true;
    for (const auto& line : commandHotkeys)
        if (commandHotkeysEnabled && line.key == vk) return true;
    for (const int key : quickCommandKeys)
        if (commandHotkeysEnabled && key == vk) return true;
    return timerEnabled && (timerStartKey == vk || timerResetKey == vk);
}
namespace SchematicUi {
bool HasMaterials() { return schematicEnabled && !shown.empty(); }
void OpenMaterials()
{
    const auto before = menuPlace;   // G opens the menu where it was, not here
    menuPlace.category = MenuCategory::Feature;
    menuPlace.detail = DetailFeature::Schematic;
    OpenMenu();
    menuPlace = before;
    materialsOpen = openedByKey = true;
    materialScroll = 0;
}
// The menu closes: was it only opened for the list?
bool LeaveMaterials()
{
    const bool only = std::exchange(openedByKey, false) && detailFeature == DetailFeature::Schematic && MaterialsShown();
    if (only) materialsOpen = false;
    return only;
}
}


void OpenHudEditor()
{
    NoteMenuPlace();
    StopMenuScroll();
    menuOpen = true;
    menuParked = false;
    hudEditMode = true;

    selectedCategory =
        MenuCategory::HUD;

    detailFeature =
        DetailFeature::None;

    selectedHud =
        HudElementId::None;

    draggingHud =
        HudElementId::None;

    waitingForShortcut = false;
    partyAddingPlayer = false;

    MinecraftDataProvider::SetHudMenuOpen(true);   // before the focus moves (see TrackGameScreens in the DLL)
    ActivateOverlay();
}


void OpenHomeItem(HomeItem item)
{
    homeHover = HomeItem::None;
    switch (item)
    {
    case HomeItem::Mods:
        selectedCategory = MenuCategory::Feature;
        featureScrollRow = 0; StopMenuScroll();
        detailFeature = DetailFeature::None;
        modsTab = pinnedFeatures.empty() ? ModsTab::Visual : ModsTab::Quick;
        break;
    case HomeItem::Hud: OpenHudEditor(); break;
    case HomeItem::Closet: selectedCategory = MenuCategory::Closet; break;
    case HomeItem::Settings: selectedCategory = MenuCategory::Settings; break;
    default: break;
    }
}


// A text box of the menu has the keyboard (typed keys and Japanese input go to it, G does not close the menu).
bool TypingInMenu()
{
    return menuOpen &&
           (searchActive || nickEditing || commandHotkeyEditing >= 0 || presetEditing || partyAddingPlayer || SchematicUi::Typing() ||
            (replaysOpen && (replaySearching || !replayRenaming.empty())));
}

// The text of the box being typed in: the box WM_CHAR types into. Null when there is none.
std::wstring* TypedText()
{
    if (WaypointTyping()) return &WaypointHud::editName;
    if (!TypingInMenu()) return nullptr;
    if (replaysOpen && !replayRenaming.empty()) return &replayRenameText;
    if (replaysOpen && replaySearching) return &replaySearchText;
    if (presetEditing) return &presetNameText;
    if (SchematicUi::Typing()) return SchematicUi::box == SchematicUi::Box::Search ? &SchematicUi::search : &SchematicUi::typed;
    if (commandHotkeyEditing >= 0) return commandHotkeyEditing < kCommandHotkeyCount ? &commandHotkeys[commandHotkeyEditing].text : nullptr;
    if (nickEditing) return &nickText;
    return searchActive ? &searchQuery : &partyInput;
}

// Ctrl+V, Ctrl+C and Ctrl+X in whichever box is being typed in (the author, 2026-12-23: only the command box took a paste).
// The boxes have no selection, so copy and cut take the whole text. What is pasted or cut goes through the box as keys.
bool ClipboardKey(HWND hwnd, wchar_t key)
{
    constexpr wchar_t kCopy = 0x03, kPaste = 0x16, kCut = 0x18;
    if (key != kCopy && key != kPaste && key != kCut) return false;
    std::wstring* const text = TypedText();
    if (!text) return false;
    if (key == kPaste)
    {
        std::string pasted;
        if (ShareUi::ReadClipboard(pasted))
            for (wchar_t c : MyClientIme::Typed(Utf8ToWide(pasted)).substr(0, 255)) SendMessageW(hwnd, WM_CHAR, c, 1);
    }
    else if (!text->empty() && ShareUi::CopyToClipboard(WideToUtf8(*text)) && key == kCut)
        for (size_t left = text->size(); left > 0 && !text->empty(); left--) SendMessageW(hwnd, WM_CHAR, L'\b', 1);
    return true;
}

// Throws away the text being converted: the box it was for stopped taking text.
void ImeCancel(HWND hwnd)
{
    if (hwnd)
        if (HIMC himc = ImmGetContext(hwnd))
        {
            ImmNotifyIME(himc, NI_COMPOSITIONSTR, CPS_CANCEL, 0);
            ImmReleaseContext(hwnd, himc);
        }
    imeComposing.clear();
}

// The IME's candidate list (and its own conversion window, which the HUD hides) at the caret of the box typed in.
void ImePlace(HWND hwnd)
{
    if (imeAnchor.x < 0) return;
    if (HIMC himc = ImmGetContext(hwnd))
    {
        COMPOSITIONFORM composition{CFS_POINT, imeAnchor, {}};
        ImmSetCompositionWindow(himc, &composition);
        CANDIDATEFORM candidates{0, CFS_CANDIDATEPOS, imeAnchor, {}};
        ImmSetCandidateWindow(himc, &candidates);
        ImmReleaseContext(hwnd, himc);
    }
}

void CloseMenu(bool backToGame)
{
    if (!SchematicUi::LeaveMaterials()) NoteMenuPlace();
    StopMenuScroll();
    ImeCancel(overlayWindow);
    menuOpen = false;
    menuParked = false;
    UpdateGlassBlur(false);
    replaysOpen = false;
    replaySearching = false;
    replayRenaming.clear();
    searchActive = false;
    presetEditing = false;
    StopCommandHotkeyEditing();
    SchematicUi::StopTyping();
    if (nickEditing)
    {
        nickEditing = false;
        if (nickText.empty())
            nickText = L"Nick";
        SaveConfig();
    }
    hudEditMode = false;

    detailFeature =
        DetailFeature::None;

    selectedHud =
        HudElementId::None;

    draggingHud =
        HudElementId::None;

    waitingForShortcut = false;
    partyAddingPlayer = false;

    SaveConfig();

    DeactivateOverlay(backToGame);
    MinecraftDataProvider::SetHudMenuOpen(false);   // the DLL closes the pause screen opening the menu caused
}


// F1 toggles hideAllUi, like the game's own F1 (pressed in play, not in a game screen or this menu). Pressed while
// the replay bar had the keyboard (replayBarMode), the game did not see it: it gets an F1 of its own once it is in
// front again, so its HUD goes too. That F1 is not counted here (a short quiet time).
void PollHideAllUi(bool usable)
{
    static bool previous = false, forward = false;
    static ULONGLONG quietUntil = 0;
    const ULONGLONG now = GetTickCount64();
    if (forward && minecraftWindow && GetForegroundWindow() == minecraftWindow)
    {
        forward = false;
        INPUT keys[2]{};
        keys[0].type = keys[1].type = INPUT_KEYBOARD;
        keys[0].ki.wVk = keys[1].ki.wVk = VK_F1;
        keys[1].ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(2, keys, sizeof(INPUT));
        quietUntil = now + 400;
    }
    const bool down = usable && now >= quietUntil && IsKeyDown(VK_F1);
    if (down && !previous)
    {
        hideAllUi = !hideAllUi;
        if (replayBarMode) forward = true;
        if (overlayWindow) InvalidateRect(overlayWindow, nullptr, FALSE);
    }
    previous = down;
}


// The replay bar's own mouse (replayBarMode): the overlay takes the mouse the way the menu does (the DLL is told the
// HUD menu is open, so the game neither pauses nor turns the camera), but only the bar is drawn and clickable.
// The keys the replay bar reads itself (by polling); every other key goes to the game.
bool IsReplayBarOwnKey(int vk)
{
    switch (vk)
    {
    case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
    case VK_MENU: case VK_LMENU: case VK_RMENU: case VK_CONTROL: case VK_F1:
        return true;
    default:
        return vk == replayPauseKey || vk == replayPointKey || vk == replayUndoKey || vk == shortcuts.menuKey;
    }
}

// Overlay window, a key press while the bar has the keyboard.
void ForwardKeyFromReplayBar(int vk)
{
    if (vk <= 0 || vk > 254 || IsReplayBarOwnKey(vk)) return;
    replayMouse.Release();   // flying on, the chat...: the camera has the mouse again
    replayBarForwardKey = vk;
    replayBarSuspendUntil = GetTickCount64() + 400;
}

void CloseWorldMap(bool focus=true){if(!MinimapHud::open)return;MinimapHud::open=false;MinimapHud::dragging=false;WaypointHud::editing=-1;WaypointHud::popup=false;ReleaseCapture();if(!menuOpen){DeactivateOverlay(focus);MinecraftDataProvider::SetHudMenuOpen(false);}InvalidateRect(overlayWindow,nullptr,FALSE);}
// usable: the game is in front and free; blocked: something in the game takes over (a game screen, typing, an
// export). Going to another app does not close the map: it stays open, and the game is not paused meanwhile
// (the HUD menu flag stays set), until M or Esc (r57-test11 request).
void PollWorldMap(bool usable,bool blocked){
 static bool previous=false;bool down=shortcuts.minimap>0 && IsKeyDown(shortcuts.minimap);
 if(MinimapHud::open && (!minimapEnabled || !MinimapHud::ready || blocked || menuOpen || hideAllUi))CloseWorldMap(usable);
 if(usable && !menuOpen && !waitingForShortcut && !WaypointTyping() && down && !previous && minimapEnabled && MinimapHud::ready){
  if(MinimapHud::open)CloseWorldMap();else{MinimapHud::open=true;MinimapHud::worldView={MinimapHud::snapshot.x,MinimapHud::snapshot.z,2,0};replayBarMode=false;MinecraftDataProvider::SetHudMenuOpen(true);ActivateOverlay();}
 }
 previous=down;
 // Drag and wheel (r57 request: only the area around you could be seen). Read here, not from window messages,
 // which do not always reach the overlay while the game has the mouse (the replay bar had the same problem).
 static bool held=false, ignoreDrag=false; static POINT last{};
 const int wheel=worldMapWheelDelta.exchange(0);
 if(!MinimapHud::open || !overlayWindow){held=false;return;}
 POINT p{};RECT area{};
 if(!GetCursorPos(&p) || !ScreenToClient(overlayWindow,&p) || !GetClientRect(overlayWindow,&area))return;
 const bool left=(GetAsyncKeyState(VK_LBUTTON)&0x8000)!=0 && usable;
 bool changed=false;
 {const RECT b=WorldMapChunksButton(area.right);
  if(left && !held && PtInRect(&b,p)){worldMapChunks=!worldMapChunks;SaveConfig();held=true;last=p;InvalidateRect(overlayWindow,nullptr,FALSE);return;}}
 {const RECT b=WorldMapSlimeButton(area.right);
  if(left && !held && WorldMapSlimeUsable() && PtInRect(&b,p)){worldMapSlime=!worldMapSlime;SaveConfig();held=true;last=p;InvalidateRect(overlayWindow,nullptr,FALSE);return;}}
 {const RECT c=WorldMapCloseButton(area.right);
  if(left && !held && PtInRect(&c,p)){MapDiag("World map: closed with the X button");held=true;CloseWorldMap();return;}}
 {const RECT b=WorldMapBiomesButton(area.right);
  if(left && !held && WaypointHud::Allowed() && PtInRect(&b,p)){worldMapBiomes=!worldMapBiomes;MapDiag("Biomes: view %s",worldMapBiomes?"on":"off");SaveConfig();held=true;last=p;InvalidateRect(overlayWindow,nullptr,FALSE);return;}}
 {static bool rightHeld=false;const bool right=(GetAsyncKeyState(VK_RBUTTON)&0x8000)!=0 && usable;
  if(right && !rightHeld){WaypointHud::WorldRightClick(area.right,area.bottom,p);ForceForeground(overlayWindow);SetFocus(overlayWindow);InvalidateRect(overlayWindow,nullptr,FALSE);}
  rightHeld=right;}
 // 2026-12-09 author report (no letters reached the name box): a click on the map lands on the catcher behind the
 // see-through overlay; the overlay takes the keyboard back, as the menu does, so typed letters reach the editor.
 if(left && !held && WaypointHud::WorldClick(area.right,area.bottom,p)){held=true;last=p;ignoreDrag=true;ForceForeground(overlayWindow);SetFocus(overlayWindow);InvalidateRect(overlayWindow,nullptr,FALSE);return;}
 if(!left)ignoreDrag=false;
 if(left && held && !ignoreDrag && (p.x!=last.x || p.y!=last.y)){MinimapHud::worldView=MyClientMap::PanBy(MinimapHud::worldView,p.x-last.x,p.y-last.y);changed=true;}
 held=left;last=p;
 if(wheel){
  MinimapHud::worldView=MyClientMap::ZoomAt(MinimapHud::worldView,p.x-area.right/2.0,p.y-area.bottom/2.0,std::pow(1.25,wheel/120.0),0.25,16);
  changed=true;
 }
 static bool systemShown=false;const bool shownNow=SystemCursorVisible();
 if(shownNow!=systemShown){systemShown=shownNow;changed=true;}
 if(changed || MinimapHud::cursor.x!=p.x || MinimapHud::cursor.y!=p.y){MinimapHud::cursor=p;InvalidateRect(overlayWindow,nullptr,FALSE);}
}

// Every HUD tick: the button under the mouse, and the progress line while it is held (the jump comes when it is let go:
// going back starts the recording again).
void PollReplayBarMouse()
{
    int hot = -1;
    int64_t scrub = -1;
    if ((replayBarMode || (menuOpen && !hudEditMode)) && ReplayPlayer::Active() && !ReplayEditorShown() && overlayWindow)
    {
        POINT p{};
        RECT client{};
        if (GetCursorPos(&p) && ScreenToClient(overlayWindow, &p) && GetClientRect(overlayWindow, &client))
        {
            const ReplayBarLayout l = ReplayBarRects(client.right, client.bottom);
            const auto buttons = ReplayBarButtons(l);
            for (int i = 0; i < (int)buttons.size(); ++i) if (PtInRect(&buttons[i], p)) hot = i;
            if (replayScrubMs >= 0)
            {
                hot = -1;
                if (GetAsyncKeyState(VK_LBUTTON) & 0x8000)
                    scrub = (int64_t)ReplayMouse::TrackMs(p.x, l.track.left, l.track.right, ReplayPlayer::Get().lengthMs);
                else
                    ReplayPlayer::SeekTo((uint64_t)replayScrubMs);
            }
        }
    }
    if (hot == replayBarHot && scrub == replayScrubMs) return;
    replayBarHot = hot;
    replayScrubMs = scrub;
    if (overlayWindow) InvalidateRect(overlayWindow, nullptr, FALSE);
}

void UpdateReplayBarMode(bool usable)
{
    if (replayBarForwardKey && minecraftWindow && GetForegroundWindow() == minecraftWindow)
    {
        INPUT keys[2]{};
        keys[0].type = keys[1].type = INPUT_KEYBOARD;
        keys[0].ki.wVk = keys[1].ki.wVk = static_cast<WORD>(replayBarForwardKey);
        keys[1].ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(2, keys, sizeof(INPUT));
        replayBarForwardKey = 0;
    }
    if (replayBarForwardKey && GetTickCount64() > replayBarSuspendUntil + 2000) replayBarForwardKey = 0;   // the game never came back
    if(MinimapHud::open)return;
    bool want = false, free = false;
    if (!ReplayPlayer::Active()) replayMouse.Release();
    if (usable && !menuOpen && !hideAllUi && GetTickCount64() >= replayBarSuspendUntil && !replayBarForwardKey &&
        ReplayPlayer::Active() && MinecraftDataProvider::IsInWorld())
    {
        const ReplayPlayer::Status st = ReplayPlayer::Get();
        const bool shown = st.phase == ReplayPlayer::Phase::Playing || st.phase == ReplayPlayer::Phase::Finished;
        want = shown && !st.rewinding && (!st.freeCamera || replayEditorOpen);
        free = shown && !st.rewinding && !want;
    }
    want = replayMouse.Tick(free, IsKeyDown(VK_LMENU), GetTickCount64()) || want;
    if (want == replayBarMode) return;
    replayBarMode = want;
    if (menuOpen) return;   // the G menu took over: it keeps the overlay and the mouse
    if (want)
    {
        MinecraftDataProvider::SetHudMenuOpen(true);   // before the focus moves, as OpenMenu
        ActivateOverlay();
    }
    else
    {
        // Another app in front (Alt+Tab, a click elsewhere): leave it there; give the game the focus back only
        // when the game or this HUD is in front (the G menu does the same, review 2026-11-12).
        DeactivateOverlay(usable);
        MinecraftDataProvider::SetHudMenuOpen(false);
    }
    if (overlayWindow) InvalidateRect(overlayWindow, nullptr, FALSE);
}


// ------------------------- Window Procedure -----------------

// HUD editor toolbar click. Returns true when the click was on the toolbar (and so is consumed).
//   Done  = finish editing and go back to the game (same result as pressing G)
//   Menu  = back to the normal menu
//   Reset = HUD layout back to the defaults
bool HandleEditorClick(int mx, int my)
{
    if (!menuOpen || !hudEditMode)
        return false;

    int tx, ty, tw, th;

    if (!EditorToolbarRect(tx, ty, tw, th))
        return false;

    if (mx < tx || mx >= tx + tw || my < ty || my >= ty + th)
        return false;

    RECT reset, menu, done;
    EditorButtonRects(tx, ty, tw, reset, menu, done);

    const POINT p{mx, my};

    if (PtInRect(&done, p))
        CloseMenu();
    else if (PtInRect(&menu, p))
        OpenMenu();
    else if (PtInRect(&reset, p))
    {
        ResetHudLayout();
        editorNoticeUntil = GetTickCount64() + 1800;
    }

    if (overlayWindow)
        InvalidateRect(overlayWindow, nullptr, FALSE);

    return true;
}


// Adds the typed GameTag to the party list (Enter or the Add nametag button). False (and a beep)
// when the text is not a valid tag.
bool AddPartyPlayerFromInput()
{
    const std::string tag = MyClientParty::TypedTag(partyInput);
    if (tag.empty())
    {
        MessageBeep(MB_ICONWARNING);
        return false;
    }
    const auto same = [&](const std::wstring& p) { return MyClientParty::SameTag(MyClientParty::TypedTag(p), tag); };
    if (std::none_of(partyPlayers.begin(), partyPlayers.end(), same) && partyPlayers.size() < MyClientParty::MaxPlayers)
        partyPlayers.push_back(std::wstring(tag.begin(), tag.end()));
    partyInput.clear();
    partyAddingPlayer = false;
    SaveConfig();
    return true;
}

// Switching the overlay between the colour key and per-pixel alpha takes WS_EX_LAYERED off and on again.
// For that moment the window is an ordinary one and Windows showed its old contents (the magenta key colour
// and black) over the whole game: a pink-and-black flash when G opened the menu. An empty window region hides
// it only while the style changes: a window region also clips painting, so drawing the new picture while it
// was still empty left the window black with the closed menu on it. Instead a colour-keyed window stays fully
// transparent (alpha 0) until its first picture is painted (ShowKeyedPicture); a per-pixel alpha window shows
// nothing before its first UpdateLayeredWindow anyway.
// Going to per-pixel alpha the old contents (the in-game drawing fills the whole window with the magenta key)
// still showed for a frame between the style change and the first UpdateLayeredWindow: a pink flash on G.
// The window first goes fully transparent, and the empty region stays until that first picture has been
// sent (ShowAlphaPicture); UpdateLayeredWindow is not clipped by the region the way GDI painting is.
bool overlayKeyHidden = false;
bool overlayAlphaHidden = false;

void Relayer(HWND hwnd, bool alpha)
{
    if (!hwnd) return;
    if (alpha)   // hide the colour-keyed picture before the style goes
        SetLayeredWindowAttributes(hwnd, RGB(255,0,255), 0, LWA_COLORKEY | LWA_ALPHA);
    HRGN none = CreateRectRgn(0, 0, 0, 0);
    const bool hidden = none && SetWindowRgn(hwnd, none, FALSE);   // Windows owns the region now
    if (none && !hidden) DeleteObject(none);
    const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex & ~WS_EX_LAYERED);
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex | WS_EX_LAYERED);
    overlayKeyHidden = !alpha;
    overlayAlphaHidden = alpha && hidden;
    if (!alpha)
        SetLayeredWindowAttributes(hwnd, RGB(255,0,255), 0, LWA_COLORKEY | LWA_ALPHA);
    if (hidden && !alpha) SetWindowRgn(hwnd, nullptr, FALSE);
}

// After the first UpdateLayeredWindow (or when it failed and the colour key takes over): show the window again.
void ShowAlphaPicture(HWND hwnd)
{
    if (!hwnd || !overlayAlphaHidden) return;
    overlayAlphaHidden = false;
    SetWindowRgn(hwnd, nullptr, FALSE);
}

void ShowKeyedPicture(HWND hwnd)
{
    if (!hwnd || !overlayKeyHidden) return;
    overlayKeyHidden = false;
    SetLayeredWindowAttributes(hwnd, RGB(255,0,255), 255, LWA_COLORKEY);
}

LRESULT CALLBACK WindowProc(
    HWND hwnd,
    UINT msg,
    WPARAM wParam,
    LPARAM lParam)
{
    // The press that brings the put-away menu back, and its release, do nothing on the menu (MenuPark.h).
    if (menuOpen && MenuPark::TakeWakeClick(msg, menuParked, parkedWakeRelease))
    {
        if (MenuPark::IsPress(msg)) WakeParkedMenu();
        return 0;
    }
    // Clicks, drags and keys can change the menu: the next frame draws it whole (a bare mouse move does not).
    const bool fullPaintBefore = fullPaintWanted;   // a scroll of a list puts it back (below)
    if (RepaintPolicy::WantsFullFrame(msg, wParam))
        fullPaintWanted = true;

    switch (msg)
    {
    case WM_ERASEBKGND:
        return 1;


    case WM_PAINT:
    {
        ++overlayPaints;
        // Diagnostics: each paint while a toast bar moves with the menu open, by kind and time (ToastPaintStats.h).
        static ToastPaintStats::Stats toastPaintStats;
        struct ToastPaintNote {
            bool watching = menuOpen && !toasts.empty();
            double start = ToastClockMs();
            ToastPaintStats::Kind kind = fullPaintWanted ? ToastPaintStats::Kind::FullAsked
                                         : toastOnlyPaint ? ToastPaintStats::Kind::FullRefused : ToastPaintStats::Kind::FullOther;
            std::string refusal;
            ~ToastPaintNote()
            {
                const std::string line = toastPaintStats.Note(watching, kind, start, ToastClockMs(), refusal);
                if (!line.empty()) ToastDiag(line);
            }
        } toastPaintNote;

        PAINTSTRUCT ps;

        HDC dc =
            BeginPaint(
                hwnd,
                &ps
            );

        RECT r;

        GetClientRect(
            hwnd,
            &r
        );

        int w = r.right;
        int h = r.bottom;

        // The back buffer is kept between paints (no per-frame allocation) and the window is only
        // blitted when the finished picture really differs from what is already on screen. A colour-keyed
        // layered window flickers when it is redrawn with identical content 60 times a second.
        static HDC back = nullptr;
        static HBITMAP dib = nullptr;
        static HBITMAP oldBitmap = nullptr;
        static uint32_t* bits = nullptr;
        static int bufferW = 0;
        static int bufferH = 0;
        static std::vector<uint32_t> shown;
        static bool shownValid = false;

        if (w > 0 && h > 0 && (!back || w != bufferW || h != bufferH))
        {
            if (back && oldBitmap)
                SelectObject(back, oldBitmap);

            if (dib)
                DeleteObject(dib);

            if (!back)
                back = CreateCompatibleDC(dc);

            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = w;
            info.bmiHeader.biHeight = -h;   // top-down
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;

            void* pixels = nullptr;
            dib = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
            bits = static_cast<uint32_t*>(pixels);
            bufferW = w;
            bufferH = h;
            shownValid = false;
            shown.clear();

            if (dib)
                oldBitmap = (HBITMAP)SelectObject(back, dib);
        }

        // Scrolling the module list or a settings page: only its rows move (SmoothScroll.h).
        static bool afterScroll = false;
        if (MenuScrolling())
        {
            const MyClientHudFrame::Header* frame = hudFrame.Data();
            if (!fullPaintWanted && toasts.empty() && inGameDrawing && overlayMenuInput && shownValid && w == bufferW && h == bufferH &&
                frame && (int)frame->width == w && (int)frame->height == h && HealthWarningAlpha() == 0 && MenuBackdropFade() == 255 &&
                !WorldMapOpen() && !ReplayPlayer::Active() && InGameDrawingUsable(w, h) && DrawMenuScrollFrame(w, h))
            {
                afterScroll = true;   // the picture in the game is no longer `shown`: the next whole frame sends it all
                EndPaint(hwnd, &ps);
                return 0;
            }
            MenuScrollFullFrame();
        }

        // Toast-only frame (menu open, only a toast bar moving). 2026-12-09 author report: the bar stuttered with the
        // menu open, as each of its steps drew and finished the whole menu again (about 70 ms at 1080p measured here).
        // The last full frame keeps its picture before the toasts (`noToastRaw`) and what it noted for the finishing
        // steps; here only the toasts' rows are put back, drawn and finished, and only those rows go to the game.
        static std::vector<uint32_t> noToastRaw;
        static std::vector<OverlayAlpha::Translucent> keptTranslucent;
        static std::vector<OverlayAlpha::Ink> keptInks;
        static std::vector<OverlayAlpha::Glass> keptGlass;
        static bool keptValid = false, keptHomeArt = false;
        static int toastTop = 0, toastBottom = 0;   // the rows toast-only frames sent since the last full one
        const bool toastOnly = toastOnlyPaint && !fullPaintWanted;
        toastOnlyPaint = false;
        fullPaintWanted = false;
        if (toastOnly && keptValid && !afterScroll && back && dib && bits && menuOpen && inGameDrawing && overlayMenuInput && shownValid &&
            noToastRaw.size() == (size_t)bufferW * bufferH && shown.size() == noToastRaw.size() && w == bufferW && h == bufferH &&
            !(keptHomeArt && homeArt.size() != noToastRaw.size()) && HealthWarningAlpha() == 0 && MenuBackdropFade() == 255 && hudFrame.Data())
        {
            toastPaintNote.kind = ToastPaintStats::Kind::ToastOnly;
            int top = 0, bottom = 0;
            ToastBand(bufferH, top, bottom);
            const int rows = bottom - top;
            const size_t off = (size_t)top * bufferW, n = (size_t)rows * bufferW;
            if (rows > 0)
            {
                std::memcpy(bits + off, noToastRaw.data() + off, n * sizeof(uint32_t));
                smoothDc = back; smoothBits = bits; smoothW = bufferW; smoothH = bufferH;
                DrawToasts(back, w, h);
                GdiFlush();
                std::memcpy(shown.data() + off, bits + off, n * sizeof(uint32_t));
                // The window keeps the colour-keyed picture (at alpha 1/255, for the mouse), as a full frame does.
                BitBlt(dc, 0, top, w, rows, back, 0, top, SRCCOPY);
                std::vector<OverlayAlpha::Translucent> t = keptTranslucent;
                std::vector<OverlayAlpha::Ink> inks = keptInks;
                std::vector<OverlayAlpha::Glass> glass = keptGlass;
                for (auto& x : t) { x.top -= top; x.bottom -= top; }
                for (auto& x : inks) { x.top -= top; x.bottom -= top; }
                for (auto& x : glass) { x.top -= top; x.bottom -= top; }
                OverlayAlpha::Convert(bits + off, bufferW, rows, t);
                OverlayAlpha::SoftenInk(bits + off, bufferW, rows, t, inks);
                OverlayAlpha::SmoothGlass(bits + off, bufferW, rows, glass);
                if (keptHomeArt) OverlayAlpha::Underlay(bits + off, bufferW, rows, homeArt.data() + off);
                FinishMenuRows(bits, bufferW, bufferH, top, bottom, MenuBackdropDim(), 255);
                MyClientHudFrame::Write(hudFrame.Data(), bits, (uint32_t)w, (uint32_t)h, (uint32_t)top, (uint32_t)bottom, GetTickCount64());
                toastTop = toastBottom > toastTop ? std::min(toastTop, top) : top;
                toastBottom = std::max(toastBottom, bottom);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        if (toastOnly)
        {
            // why the toast-only frame could not be drawn (diagnostics above)
            const bool sizes = noToastRaw.size() == (size_t)bufferW * bufferH && shown.size() == noToastRaw.size() && w == bufferW &&
                               h == bufferH && !(keptHomeArt && homeArt.size() != noToastRaw.size());
            char why[192];
            std::snprintf(why, sizeof why, "kept=%d buffer=%d menu=%d inGame=%d menuInput=%d shown=%d sizes=%d health=%d frame=%d",
                          keptValid ? 1 : 0, back && dib && bits ? 1 : 0, menuOpen ? 1 : 0, inGameDrawing ? 1 : 0, overlayMenuInput ? 1 : 0,
                          shownValid ? 1 : 0, sizes ? 1 : 0, HealthWarningAlpha() == 0 ? 1 : 0, hudFrame.Data() ? 1 : 0);
            toastPaintNote.refusal = why;
        }
        keptValid = false;

        if (back && dib && bits)
        {
            HBRUSH bg =
                CreateSolidBrush(
                    RGB(255,0,255)
                );

            FillRect(
                back,
                &r,
                bg
            );

            DeleteObject(bg);

            smoothDc = back; smoothBits = bits; smoothW = bufferW; smoothH = bufferH;
            translucentRects.clear();
            glassShapes.clear();
            textInks.clear();
            homeUnderlay = nullptr;
            javaChatLineAlpha.fill(0);

            if (hideAllUi && !menuOpen)
            {
                // F1: nothing of this HUD on the screen (the magenta fill above is the transparent colour).
                MyClientCursorSprite::Hide(CursorSprite());   // nor Shulker Preview's popup, which the DLL draws
            }
            else
            {
            if (hudEditMode || (!menuOpen && !MinecraftDataProvider::IsGameMenuOpen()))
            {
                DrawHitboxes(back, w, h);
            }
            DrawHud(back);
            DrawDebugScreen(back, w, h);
            if (!menuOpen)
            {
                DrawShulkerHover(back, w, h);
                DrawItemCounter(back, w, h);
            }
            else
            {
                MyClientCursorSprite::Hide(CursorSprite());   // the DLL's popup must not sit on the menu
            }
            DrawReplayMarkers(back, w, h);
            DrawHomeReplaysButton(back);
            DrawReplayPlaybackBar(back);

            if (menuOpen)
            {
                DrawMenu(back);
            }
            DrawWorldMap(back,w,h);
            DrawReplayTimeline(back, w, h);   // above the menu: the menu is how the mouse reaches it
            if (!menuOpen) DrawReplayEditor(back, w, h);
            // The menu's picture without the toasts, for the toast-only frames in between (see above).
            if (menuOpen && !toasts.empty())
            {
                GdiFlush();
                noToastRaw.assign(bits, bits + (size_t)bufferW * bufferH);
                keptTranslucent = translucentRects;
                keptInks = textInks;
                keptGlass = glassShapes;
                keptHomeArt = homeUnderlay != nullptr;
                keptValid = true;   // until this frame turns out not to go to the game (below)
            }
            // Above the menu (2026-12-06 author report): a module switched from the menu showed its toast
            // half hidden under the panel on a small window. Last, so the picture above has none.
            DrawToasts(back, w, h);
            }
            // No Windows blur while the menu is drawn into the game: it would blur the game's frame, menu and all.
            UpdateGlassBlur(menuOpen && GlassPageShown() &&
                            !InGameDrawingUsable(w, h));

            GdiFlush();

            const size_t count = (size_t)bufferW * (size_t)bufferH;
            // Only the part of the picture that changed goes to the screen. Sending the whole window every
            // frame (8 MB at 1080p) made the desktop compositor copy it each time and slowed the game down.
            RECT dirty{0, 0, w, h};
            bool same = false;
            if (shownValid && shown.size() == count)
            {
                int top = -1, bottom = -1;
                for (int y = 0; y < bufferH; y++)
                    if (std::memcmp(&shown[(size_t)y * bufferW], bits + (size_t)y * bufferW, (size_t)bufferW * sizeof(uint32_t)) != 0)
                    {
                        if (top < 0) top = y;
                        bottom = y;
                    }
                same = top < 0;
                if (!same)
                {
                    int left = bufferW, right = -1;
                    for (int y = top; y <= bottom; y++)
                    {
                        const uint32_t* a = &shown[(size_t)y * bufferW];
                        const uint32_t* b = bits + (size_t)y * bufferW;
                        int x = 0;
                        while (x < left && a[x] == b[x]) x++;
                        if (x < left) left = x;
                        int r = bufferW - 1;
                        while (r > right && a[r] == b[r]) r--;
                        if (r > right) right = r;
                    }
                    dirty = RECT{left, top, right + 1, bottom + 1};
                }
            }
            // Boxes that only became more or less see-through: their colours above are the same (OverlayAlpha::ChangedRows).
            {
                static std::vector<OverlayAlpha::Translucent> shownRects;
                static std::vector<OverlayAlpha::Ink> shownInks;
                static std::vector<OverlayAlpha::Glass> shownGlass;
                int top = bufferH, bottom = 0;
                OverlayAlpha::ChangedRows(shownRects, translucentRects, bufferH, top, bottom);
                OverlayAlpha::ChangedRows(shownInks, textInks, bufferH, top, bottom);
                OverlayAlpha::ChangedRows(shownGlass, glassShapes, bufferH, top, bottom);
                if (toastBottom > toastTop) { top = std::min(top, toastTop); bottom = std::max(bottom, std::min(toastBottom, bufferH)); }
                toastTop = toastBottom = 0;
                if (bottom > top)
                {
                    dirty = same ? RECT{0, top, w, bottom} : RECT{0, std::min<LONG>(dirty.top, top), w, std::max<LONG>(dirty.bottom, bottom)};
                    same = false;
                }
                shownRects = translucentRects;
                shownInks = textInks;
                shownGlass = glassShapes;
            }
            if (afterScroll)
            {
                afterScroll = false;
                same = false;
                dirty = RECT{0, 0, w, h};
            }
            // The fade changes post-conversion alpha even when the GDI pixels are identical.
            static decltype(javaChatLineAlpha) shownChatAlpha{};
            if (javaChatLineAlpha != shownChatAlpha) {
                shownChatAlpha = javaChatLineAlpha;
                same = false;
                dirty = RECT{0, 0, w, h};
            }
            // Health Warning: the glow is added after Convert (not in `shown`), so a change of it alone sends it all.
            const uint8_t healthGlow = overlayAlphaError ? 0 : HealthWarningAlpha();
            static uint8_t shownHealthGlow = 0;
            static COLORREF shownHealthColor = 0;
            if (healthGlow != shownHealthGlow || (healthGlow && HealthWarningColor() != shownHealthColor))
            {
                shownHealthGlow = healthGlow;
                shownHealthColor = HealthWarningColor();
                same = false;
                dirty = RECT{0, 0, w, h};
            }
            // The home screen's art is put under the picture after Convert (not in `shown`): a new one sends it all.
            static uint64_t shownHomeArt = 0;
            if (homeUnderlay && homeArtVersion != shownHomeArt)
            {
                shownHomeArt = homeArtVersion;
                same = false;
                dirty = RECT{0, 0, w, h};
            }
            // The open menu's darkened game and its fade-in are put on after Convert (not in `shown`): a change sends it all.
            const uint8_t backdropDim = overlayAlphaError ? 0 : MenuBackdropDim();
            const uint8_t backdropFade = backdropDim ? MenuBackdropFade() : 255;
            static uint8_t shownBackdropDim = 0, shownBackdropFade = 255;
            static int shownOpacity = 100;
            const int opacityNow = MenuVeiled() ? menuOpacity : 100;
            if (backdropDim != shownBackdropDim || backdropFade != shownBackdropFade || opacityNow != shownOpacity)
            {
                shownOpacity = opacityNow;
                shownBackdropDim = backdropDim;
                shownBackdropFade = backdropFade;
                same = false;
                dirty = RECT{0, 0, w, h};
            }
            const auto addBackdrop = [&]() { FinishMenuRows(bits, bufferW, bufferH, 0, bufferH, backdropDim, backdropFade); };
            const auto addHomeArt = [&]()
            {
                if (homeUnderlay && homeArt.size() == (size_t)bufferW * bufferH)
                    OverlayAlpha::Underlay(bits, bufferW, bufferH, homeUnderlay);
            };
            const auto addHealthGlow = [&]()
            {
                if (healthGlow)
                {
                    const COLORREF c = HealthWarningColor();
                    OverlayAlpha::Vignette(bits, bufferW, bufferH, (GetRValue(c) << 16) | (GetGValue(c) << 8) | GetBValue(c), healthGlow,
                                           std::max(8, std::min(bufferW, bufferH) * 22 / 100));
                }
            };

            // In-game drawing: while playing (menu closed) the finished picture goes to the game DLL, which
            // draws it inside the game's own frame; this window then shows nothing at all. Any visible pixel
            // in a window on top of the game makes Windows compose the game and caps it at the refresh rate.
            static bool alphaActive = false;
            const bool composite = InGameDrawingUsable(w, h);
            if (composite)
            {
                MyClientHudFrame::Header* frame = hudFrame.Data();
                // G menu open (2026-11-27 author request: OBS's game capture showed the HUD but not the menu): the
                // menu goes into the game's frame too. The window keeps the same keyed picture at alpha 1/255:
                // invisible, but the mouse lands on the menu's pixels exactly as before, and see-through pixels
                // still fall to the catcher.
                const bool menuInput = menuOpen;
                const bool changed = !inGameDrawing || !same || !shownValid;
                const bool modeChanged = !inGameDrawing || overlayMenuInput != menuInput;
                if (modeChanged || (menuInput && changed))
                {
                    const bool relayered = alphaActive;
                    if (alphaActive)
                    {
                        alphaActive = false;
                        Relayer(hwnd, false);
                        overlayAlphaShown = false;
                    }
                    // After a relayer the paint DC still belongs to the old surface: draw on a fresh one.
                    HDC out = relayered ? GetDC(hwnd) : dc;
                    if (menuInput)
                    {
                        // Before Convert below: `back` still holds the colour-keyed GDI picture.
                        const RECT area = (modeChanged || relayered) ? r : dirty;
                        BitBlt(out ? out : dc, area.left, area.top, area.right - area.left, area.bottom - area.top,
                               back, area.left, area.top, SRCCOPY);
                    }
                    else
                    {
                        // Blank the window once (colour key everywhere) and leave it alone while in game drawing.
                        HBRUSH key = CreateSolidBrush(RGB(255,0,255));
                        FillRect(out ? out : dc, &r, key);
                        DeleteObject(key);
                    }
                    if (relayered && out) ReleaseDC(hwnd, out);
                    if (modeChanged || relayered)
                    {
                        overlayKeyHidden = false;
                        SetLayeredWindowAttributes(hwnd, RGB(255,0,255), menuInput ? 1 : 255,
                                                   menuInput ? (LWA_COLORKEY | LWA_ALPHA) : LWA_COLORKEY);
                    }
                    overlayMenuInput = menuInput;
                }
                CloakOverlay(OverlayCloak::Hide(true, menuInput || overlayFocus));   // after the window was blanked, or holds the menu
                if (changed)
                {
                    // Only the rows that go to the game are finished (test334): a switch changes one tile, and finishing
                    // the whole picture for it was most of the click's time. The glow needs the whole picture.
                    const bool all = !inGameDrawing || !shownValid || shown.size() != count || healthGlow;
                    const RECT rows = inGameDrawing ? dirty : RECT{0, 0, w, h};
                    const int top = all ? 0 : std::clamp((int)rows.top, 0, bufferH), bottom = all ? bufferH : std::clamp((int)rows.bottom, top, bufferH);
                    const size_t off = (size_t)top * bufferW, n = (size_t)(bottom - top) * bufferW;
                    if (all) shown.assign(bits, bits + count);
                    else std::copy_n(bits + off, n, shown.data() + off);
                    shownValid = true;
                    OverlayAlpha::Finish(bits, bufferW, bufferH, top, bottom, translucentRects, textInks, glassShapes);
                    if (homeUnderlay && homeArt.size() == count) OverlayAlpha::Underlay(bits + off, bufferW, bottom - top, homeUnderlay + off);
                    addHealthGlow();
                    FinishMenuRows(bits, bufferW, bufferH, top, bottom, backdropDim, backdropFade);
                    MyClientHudFrame::Write(frame, bits, (uint32_t)w, (uint32_t)h, (uint32_t)rows.top, (uint32_t)rows.bottom, GetTickCount64());
                }
                else
                    frame->hudAt = GetTickCount64();   // unchanged picture: keep it alive
                inGameDrawing = true;
                EndPaint(hwnd, &ps);
                return 0;
            }
            keptValid = false;   // the toast-only frames work on the in-game picture only
            CloakOverlay(false);
            if (inGameDrawing)
            {
                // Back to the window (menu opened, editor, left the world, DLL gone): stop the game drawing
                // the old picture and repaint everything here.
                if (hudFrame.Data()) hudFrame.Data()->hudAt = 0;
                inGameDrawing = false;
                if (overlayMenuInput)   // the window held the menu at alpha 1/255: make it visible again
                {
                    overlayMenuInput = false;
                    SetLayeredWindowAttributes(hwnd, RGB(255,0,255), 255, LWA_COLORKEY);
                }
                shownValid = false;
                same = false;
                dirty = RECT{0, 0, w, h};
            }

            // Display method: the colour key (light, as always) or, while a translucent box is on,
            // per-pixel alpha. Switching resets the layered style, which the two methods do not share.
            const bool alpha = OverlayAlphaWanted();
            bool relayered = false;
            if (alpha != alphaActive)
            {
                alphaActive = alpha;
                Relayer(hwnd, alpha);
                relayered = true;
                overlayAlphaShown = false;
                shownValid = false;
                same = false;
                dirty = RECT{0, 0, w, h};   // the re-layered window holds nothing yet: send the whole picture
            }

            if (!same || !shownValid)
            {
                shown.assign(bits, bits + count);
                shownValid = true;

                if (alpha)
                {
                    OverlayAlpha::Convert(bits, bufferW, bufferH, translucentRects);
                    OverlayAlpha::SoftenInk(bits, bufferW, bufferH, translucentRects, textInks);
                    OverlayAlpha::SmoothGlass(bits, bufferW, bufferH, glassShapes);
                    addHomeArt();
                    addHealthGlow();
                    addBackdrop();
                    RECT wr{};
                    GetWindowRect(hwnd, &wr);
                    POINT dst{wr.left, wr.top}, src{0, 0};
                    SIZE size{w, h};
                    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
                    HDC screen = GetDC(nullptr);
                    UPDATELAYEREDWINDOWINFO info{sizeof(info), screen, &dst, &size, back, &src, 0, &blend, ULW_ALPHA, &dirty};
                    BOOL ok = UpdateLayeredWindowIndirect(hwnd, &info);
                    if (!ok && overlayAlphaShown)   // a partial update can be refused: send the whole picture
                        ok = UpdateLayeredWindow(hwnd, screen, &dst, &size, back, &src, 0, &blend, ULW_ALPHA);
                    const DWORD error = ok ? 0 : GetLastError();
                    ReleaseDC(nullptr, screen);
                    overlayAlphaShown = ok != FALSE;
                    ShowAlphaPicture(hwnd);
                    if (!ok)
                    {
                        // Back to the colour key at once (an unconfirmed layered window shows nothing).
                        overlayAlphaError = error ? error : 1;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                }
                else
                {
                    HDC out = relayered ? GetDC(hwnd) : dc;   // see the in-game drawing branch
                    BitBlt(out ? out : dc, dirty.left, dirty.top, dirty.right - dirty.left, dirty.bottom - dirty.top,
                           back, dirty.left, dirty.top, SRCCOPY);
                    if (relayered && out) ReleaseDC(hwnd, out);
                }
            }
            ShowKeyedPicture(hwnd);
        }


        EndPaint(
            hwnd,
            &ps
        );

        return 0;
    }


    case WM_SYSKEYDOWN:
    case WM_SYSKEYUP:
        // Alt held for the replay bar: letting go of it must not put this window into its (empty) menu mode.
        if (replayBarMode && (wParam == VK_MENU || wParam == VK_LMENU))
            return 0;
        if (msg == WM_SYSKEYDOWN && wParam == VK_F10 && waitingForShortcut)   // F10 alone comes this way: a key like any other
            return SendMessageW(hwnd, WM_KEYDOWN, wParam, lParam);
        break;


    case WM_NCHITTEST:
        if (overlayLowered || (!menuOpen && !replayBarMode && !MinimapHud::open))
            return HTTRANSPARENT;

        return HTCLIENT;


    case WM_KEYDOWN:
        if(MinimapHud::open){if(wParam==VK_ESCAPE && !(lParam&(1<<30))){if(WaypointHud::Escape())InvalidateRect(hwnd,nullptr,FALSE);else CloseWorldMap();}return 0;}
        if (!menuOpen && replayBarMode)
        {
            if (replayEditorOpen && wParam == VK_DELETE && !ExportRunning()) { EditorDeleteSelected(); InvalidateRect(hwnd, nullptr, FALSE); return 0; }
            if (replayEditorOpen && wParam == VK_ESCAPE) { CloseReplayEditor(); InvalidateRect(hwnd, nullptr, FALSE); return 0; }
            if (!(lParam & (1 << 30))) ForwardKeyFromReplayBar((int)wParam);   // first press only, not the repeats
            return 0;
        }
        if (menuOpen &&
            hudEditMode)
        {
            const int vk = (int)wParam;

            if (vk == VK_ESCAPE ||
                vk == VK_RETURN)
            {
                CloseMenu();

                InvalidateRect(
                    hwnd,
                    nullptr,
                    FALSE
                );
            }

            return 0;
        }

        if (menuOpen && replaysOpen)
        {
            const int vk = (int)wParam;
            if (!replayRenaming.empty())
            {
                if (vk == VK_RETURN) FinishReplayRename(true);
                else if (vk == VK_ESCAPE) FinishReplayRename(false);
            }
            else if (replaySearching && (vk == VK_RETURN || vk == VK_ESCAPE))
                replaySearching = false;
            else if (vk == VK_ESCAPE)
                CloseReplays();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (menuOpen && presetEditing)
        {
            const int vk = (int)wParam;
            if (vk == VK_RETURN) { presetEditing = false; SavePresetFromBox(); InvalidateRect(hwnd, nullptr, FALSE); }
            else if (vk == VK_ESCAPE) { presetEditing = false; InvalidateRect(hwnd, nullptr, FALSE); }
            return 0;
        }

        if (menuOpen && SchematicUi::Typing())
        {
            SchematicUi::KeyDown((int)wParam);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (menuOpen && commandHotkeyEditing >= 0)
        {
            const int vk = (int)wParam;
            if (vk == VK_ESCAPE || vk == VK_RETURN)
            {
                StopCommandHotkeyEditing();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        if (menuOpen &&
            nickEditing)
        {
            const int vk = (int)wParam;

            if (vk == VK_ESCAPE ||
                vk == VK_RETURN)
            {
                nickEditing = false;
                if (nickText.empty())
                    nickText = L"Nick";
                SaveConfig();
                InvalidateRect(hwnd, nullptr, FALSE);
            }

            return 0;
        }

        if (menuOpen &&
            searchActive)
        {
            const int vk = (int)wParam;

            if (vk == VK_ESCAPE ||
                vk == VK_RETURN)
            {
                searchActive = false;

                InvalidateRect(
                    hwnd,
                    nullptr,
                    FALSE
                );
            }

            return 0;
        }

        if (menuOpen &&
            waitingForShortcut)
        {
            int vk =
                (int)wParam;

            // Esc / Delete / Backspace clear the key ("None"; the menu key goes back to G). Clicking elsewhere cancels.
            // Menu Open's key may be any other key; it then stops being a module's key.
            const bool settingMenuKey = shortcutFeature == DetailFeature::MenuOpen;

            vk = KeyCapture::Result(vk, settingMenuKey, vk != 0 && IsReservedShortcut(vk));
            if (vk < 0)
            {
                MessageBeep(
                    MB_ICONWARNING
                );

                return 0;
            }

            int* target =
                KeyTargetOf(
                    shortcutFeature != DetailFeature::None
                        ? shortcutFeature
                        : detailFeature,
                    shortcutFeature != DetailFeature::None ? shortcutSlot : -1
                );

            if (!target)   // nothing to set: stop waiting, as Esc did before
            {
                waitingForShortcut = false;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }

            if (target)
            {
                if (settingMenuKey)
                    for (int i = 0; i < kFeatureCount; i++)
                        if (kFeatureList[i] != DetailFeature::MenuOpen)
                            if (int* other = GetShortcutPtr(kFeatureList[i]); other && *other == vk)
                                *other = 0;

                *target = vk;
                previousGState = true;   // the key still held must not toggle the menu once it is the menu key

                SaveConfig();

                waitingForShortcut = false;

                InvalidateRect(
                    hwnd,
                    nullptr,
                    FALSE
                );
            }

            return 0;
        }

        // The list of materials: its key and Esc close it when the key opened it; Esc goes back to the page otherwise.
        // (Bit 30: the key is still held from opening it.)
        if (menuOpen && !hudEditMode && !replaysOpen && detailFeature == DetailFeature::Schematic && SchematicUi::MaterialsShown())
        {
            const bool esc = (int)wParam == VK_ESCAPE;
            const bool key = schematicMaterialsKey && (int)wParam == schematicMaterialsKey && !(lParam & (1 << 30));
            if (esc || key)
            {
                if (key) materialsKeyDown = true;   // the press that closes the list must not open it again
                if (SchematicUi::openedByKey) CloseMenu();
                else SchematicUi::materialsOpen = false;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
        }

        // ESC: a module's settings, Presets, Settings or the Closet -> the module list -> closed (no home screen
        // since 2026-12-16).
        if (menuOpen && !hudEditMode && !replaysOpen && (int)wParam == VK_ESCAPE)
        {
            if (selectedCategory == MenuCategory::Feature && detailFeature != DetailFeature::None)
            {
                detailFeature = DetailFeature::None;
                NoteMenuPageChange(-1);
            }
            else if (selectedCategory != MenuCategory::Feature && selectedCategory != MenuCategory::Home)
            {
                selectedCategory = MenuCategory::Feature;
                NoteMenuPageChange();
            }
            else
                CloseMenu();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        break;


    // Japanese input (ImeText.h). Windows' own conversion window would open at the overlay's top-left (the screen's)
    // and keep the text: the HUD draws the text being converted in the box and types the confirmed word into it.
    case WM_IME_SETCONTEXT:
        lParam &= ~ISC_SHOWUICOMPOSITIONWINDOW;
        break;
    case WM_IME_STARTCOMPOSITION:
        if (!TypingInMenu() && !WaypointTyping()) ImeCancel(hwnd);
        else ImePlace(hwnd);
        return 0;
    case WM_IME_COMPOSITION:
    {
        if (!TypingInMenu() && !WaypointTyping()) { ImeCancel(hwnd); return 0; }
        HIMC himc = ImmGetContext(hwnd);
        if (!himc) break;
        const auto read = [&](DWORD kind) {
            std::wstring text;
            const LONG bytes = ImmGetCompositionStringW(himc, kind, nullptr, 0);
            if (bytes > 0)
            {
                text.resize(static_cast<size_t>(bytes) / sizeof(wchar_t));
                ImmGetCompositionStringW(himc, kind, text.data(), static_cast<DWORD>(bytes));
            }
            return text;
        };
        const std::wstring result = (lParam & GCS_RESULTSTR) ? read(GCS_RESULTSTR) : std::wstring();
        imeComposing = (lParam & GCS_COMPSTR) ? read(GCS_COMPSTR) : std::wstring();
        ImmReleaseContext(hwnd, himc);
        for (wchar_t c : MyClientIme::Typed(result)) SendMessageW(hwnd, WM_CHAR, c, 1);   // as if typed
        ImePlace(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_IME_ENDCOMPOSITION:
        imeComposing.clear();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;

    case WM_CHAR:
        if (ClipboardKey(hwnd, (wchar_t)wParam)) { InvalidateRect(hwnd, nullptr, FALSE); return 0; }
        if (MinimapHud::open && WaypointHud::Char((wchar_t)wParam)) { InvalidateRect(hwnd, nullptr, FALSE); return 0; }
        if (menuOpen && replaysOpen && (replaySearching || !replayRenaming.empty()))
        {
            std::wstring& text = replayRenaming.empty() ? replaySearchText : replayRenameText;
            const wchar_t c = (wchar_t)wParam;
            if (c == L'\b') { if (!text.empty()) text.pop_back(); }
            else if (c >= 32 && c != 127 && text.size() < 40) text.push_back(c);
            if (replayRenaming.empty()) replayScroll = 0;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (menuOpen && presetEditing)
        {
            const wchar_t c = (wchar_t)wParam;
            if (c == L'\b') { if (!presetNameText.empty()) presetNameText.pop_back(); }
            else if (c >= 32 && c != 127 && presetNameText.size() < 24) presetNameText.push_back(c);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (menuOpen && SchematicUi::Typing())
        {
            SchematicUi::Char((wchar_t)wParam);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (menuOpen && commandHotkeyEditing >= 0 && commandHotkeyEditing < kCommandHotkeyCount)
        {
            const wchar_t c = (wchar_t)wParam;
            std::wstring& text = commandHotkeys[commandHotkeyEditing].text;
            constexpr size_t kMax = 200;   // well inside the DLL's 255 UTF-8 bytes for most text
            if (c == L'\b')
            {
                if (!text.empty()) text.pop_back();
            }
            else if (c >= 32 && c != 127 && text.size() < kMax)
                text.push_back(c);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (menuOpen &&
            nickEditing)
        {
            const wchar_t c = (wchar_t)wParam;

            if (c == L'\b')
            {
                if (!nickText.empty())
                    nickText.pop_back();
            }
            else if (c >= 32 && c != 127 && nickText.size() < 16)
            {
                nickText.push_back(c);
            }

            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (menuOpen &&
            searchActive)
        {
            const wchar_t c =
                (wchar_t)wParam;

            if (c == L'\b')
            {
                if (!searchQuery.empty())
                    searchQuery.pop_back();
            }
            else if (c >= 32 &&
                     c != 127 &&
                     searchQuery.size() < 24)
            {
                searchQuery.push_back(c);
            }

            featureScrollRow = 0; StopMenuScroll();

            InvalidateRect(
                hwnd,
                nullptr,
                FALSE
            );

            return 0;
        }

        if (menuOpen &&
            partyAddingPlayer)
        {
            wchar_t c =
                (wchar_t)wParam;

            if (c == L'\r')
            {
                AddPartyPlayerFromInput();

                InvalidateRect(
                    hwnd,
                    nullptr,
                    FALSE
                );

                return 0;
            }

            if (c == L'\b')
            {
                if (!partyInput.empty())
                {
                    partyInput.pop_back();
                }

                InvalidateRect(
                    hwnd,
                    nullptr,
                    FALSE
                );

                return 0;
            }

            if (c >= 32 &&
                c != 127 &&
                partyInput.size() < 32)
            {
                partyInput.push_back(c);

                InvalidateRect(
                    hwnd,
                    nullptr,
                    FALSE
                );

                return 0;
            }
        }

        break;


    case WM_LBUTTONDOWN:
        if(MinimapHud::open)return 0;   // dragging is read in PollWorldMap

    {
        if (!menuOpen)
        {
            replayBarClickSeenAt = GetTickCount64();
            if (replayBarMode && replayEditorOpen)
            {
                HandleEditorClickAt(static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)));
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            else if (replayBarMode && HandleReplayTimelineClick(LOWORD(lParam), HIWORD(lParam)))
                InvalidateRect(hwnd, nullptr, FALSE);
            else if (replayBarMode)
                replayMouse.Release();   // beside the bar
            return 0;
        }

        ImeCancel(hwnd);   // a click ends the box being typed in: its unconverted text goes too
        imeAnchor = {static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)) + 20};   // until a box says where its caret is
        presetEditing = false;   // a click anywhere ends typing; the name box turns it back on
        StopCommandHotkeyEditing();   // ...the same for a Command Hotkeys line (its box turns it back on)
        SchematicUi::StopTyping();    // ...and for the Schematic page's boxes
        if (nickEditing)
        {
            // A click anywhere ends the edit; the Nick box re-enables it when it is the target.
            nickEditing = false;
            if (nickText.empty())
                nickText = L"Nick";
            SaveConfig();
        }

        int mx =
            LOWORD(lParam);

        int my =
            HIWORD(lParam);

        if (!hudEditMode && HandleReplayTimelineClick(mx, my))
        {
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (hudEditMode)
        {
            if (HandleEditorClick(mx, my))
                return 0;

            HudElementId hit =
                GetHudAt(
                    mx,
                    my
                );

            if (hit !=
                HudElementId::None)
            {
                selectedHud = hit;
                draggingHud = hit;

                HudElement* e =
                    GetHudElement(hit);

                if (hit == HudElementId::PotionEffects)   // picked up where it is seen
                {
                    e->x = effectsHudShown.x;
                    e->y = effectsHudShown.y;
                }
                else if (const HudPlace* place = HudPlaceOf(hit); place && e)
                {
                    e->x = place->x + place->inX;
                    e->y = place->y + place->inY;
                }

                if (e)
                {
                    dragOffset.x =
                        mx - e->x;

                    dragOffset.y =
                        my - e->y;
                }

                SetCapture(hwnd);
            }
            else
            {
                selectedHud =
                    HudElementId::None;

                draggingHud =
                    HudElementId::None;
            }

            InvalidateRect(
                hwnd,
                nullptr,
                FALSE
            );

            return 0;
        }

        if (selectedCategory == MenuCategory::Home && !replaysOpen)
        {
            // A module chip opens that module's settings page.
            if (overlayWindow)
            {
                const int chip = HomeChipAt(mx, my);
                HDC dc = chip >= 0 ? GetDC(overlayWindow) : nullptr;
                const std::vector<HomeChip> chips = dc ? HomeChips(dc) : std::vector<HomeChip>{};
                if (dc) ReleaseDC(overlayWindow, dc);
                if (chip >= 0 && chip < (int)chips.size())
                {
                    homeHover = HomeItem::None;
                    homeChipHover = -1;
                    selectedCategory = MenuCategory::Feature;
                                detailFeature = chips[chip].more ? DetailFeature::None : chips[chip].feature;   // "+N more": the module grid
                    if (detailFeature == DetailFeature::FrameGen)   // its settings are in Optimization's page
                    {
                        detailFeature = DetailFeature::Lite;
                        glassToFrameGen = true;
                    }
                    waitingForShortcut = false;
                    partyAddingPlayer = false;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
            }
            const HomeItem item = HomeItemAt(mx, my);
            if (item != HomeItem::None)
                OpenHomeItem(item);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (GlassModsShown())
        {
            HandleGlassClick(mx, my, false);
            if (searchActive)
                SetFocus(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (GlassClosetShown())
        {
            if (!ClosetStartSpin(hwnd, mx, my))
                HandleClosetClick(mx, my);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (GlassContentShown())
        {
            HandleGlassRowsClick(hwnd, mx, my, false);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        // Every other page returned above: Replays is left.
        int ox, oy;
        MenuOffset(ox, oy);
        HandleReplaysClick(mx - ox, my - oy);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }


    case WM_RBUTTONDOWN:
    {
        if (menuOpen && GlassModsShown())
        {
            HandleGlassClick((short)LOWORD(lParam), (short)HIWORD(lParam), true);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (menuOpen && GlassClosetShown())
        {
            if (ClosetResetSpin((short)LOWORD(lParam), (short)HIWORD(lParam)))
                InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (menuOpen && GlassContentShown())
        {
            HandleGlassRowsClick(hwnd, (short)LOWORD(lParam), (short)HIWORD(lParam), true);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        return 0;
    }


    case WM_MOUSEMOVE:
        if(MinimapHud::open)return 0;   // the cursor and dragging are read in PollWorldMap

    {
        if (menuOpen && !hudEditMode && !replaysOpen && selectedCategory == MenuCategory::Home)
        {
            const HomeItem item = HomeItemAt((short)LOWORD(lParam), (short)HIWORD(lParam));
            const int chip = HomeChipAt((short)LOWORD(lParam), (short)HIWORD(lParam));
            if (item != homeHover || chip != homeChipHover)
            {
                homeHover = item;
                homeChipHover = chip;
                fullPaintWanted = true;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }

        if (menuOpen && GlassModsShown() && !MenuScrolling() && UpdateListHover((short)LOWORD(lParam), (short)HIWORD(lParam)))
        {
            fullPaintWanted = true;
            InvalidateRect(hwnd, nullptr, FALSE);
        }

        if (menuOpen && GlassClosetShown() && !closetSpinning && UpdateClosetHover((short)LOWORD(lParam), (short)HIWORD(lParam)))
        {
            fullPaintWanted = true;
            InvalidateRect(hwnd, nullptr, FALSE);
        }

        // A drag ending without a button down still moves something: the whole menu.
        if (closetSpinning || glassSliderDrag >= 0 || (hudEditMode && draggingHud != HudElementId::None))
            fullPaintWanted = true;

        if (closetSpinning)
        {
            ClosetSpin((short)LOWORD(lParam), (short)HIWORD(lParam), !(wParam & MK_LBUTTON));
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (glassSliderDrag >= 0)
        {
            DragGlassSlider((short)LOWORD(lParam), !(wParam & MK_LBUTTON));
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (hudEditMode &&
            draggingHud !=
                HudElementId::None)
        {
            if (!(wParam & MK_LBUTTON))
            {
                draggingHud =
                    HudElementId::None;

                ReleaseCapture();

                return 0;
            }

            int mx =
                LOWORD(lParam);

            int my =
                HIWORD(lParam);

            HudElement* e =
                GetHudElement(
                    draggingHud
                );

            if (e)
            {
                const HudPlace* place = HudPlaceOf(draggingHud);   // its frame stays in the window
                e->x =
                    std::max(
                        place ? place->inX : 0,
                        mx -
                            static_cast<int>(dragOffset.x)
                    );

                e->y =
                    std::max(
                        place ? place->inY : 0,
                        my -
                            static_cast<int>(dragOffset.y)
                    );
            }

            InvalidateRect(
                hwnd,
                nullptr,
                FALSE
            );

            return 0;
        }

        return 0;
    }


    case WM_LBUTTONUP:
        if(MinimapHud::open){MinimapHud::dragging=false;ReleaseCapture();return 0;}

        if (closetSpinning)
        {
            ClosetSpin((short)LOWORD(lParam), (short)HIWORD(lParam), true);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (glassSliderDrag >= 0)
        {
            DragGlassSlider((short)LOWORD(lParam), true);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if (hudEditMode)
        {
            draggingHud =
                HudElementId::None;

            ReleaseCapture();

            SaveConfig();

            InvalidateRect(
                hwnd,
                nullptr,
                FALSE
            );

            return 0;
        }

        return 0;


    case WM_MOUSEWHEEL:
        if(MinimapHud::open){MinimapHud::worldView.zoom=std::clamp(MinimapHud::worldView.zoom*(GET_WHEEL_DELTA_WPARAM(wParam)>0?2.0:0.5),0.25,16.0);InvalidateRect(hwnd,nullptr,FALSE);return 0;}

    {
        if (menuOpen && !hudEditMode && replaysOpen)
        {
            replayScroll = std::max(0, replayScroll - (GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? 1 : -1));
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (menuOpen && GlassContentShown())
        {
            if (selectedCategory == MenuCategory::Feature && (detailFeature == DetailFeature::Textures || detailFeature == DetailFeature::Schematic))
            {
                // The Textures and Schematic pages: the wheel scrolls the list under the mouse.
                POINT at{(int)(short)LOWORD(lParam), (int)(short)HIWORD(lParam)};
                ScreenToClient(hwnd, &at);
                const GlassLayout g = GetGlassLayout();
                const std::vector<GlassSetting> rows = GlassSettings();
                const std::vector<RECT> rects = GlassRowRects(g, rows);
                const auto wheel = detailFeature == DetailFeature::Schematic ? &SchematicUi::Wheel : &WheelTexPicker;
                if (!rows.empty() && rows.back().pitch > 0 &&
                    wheel(g, rects.back(), at.x, at.y, GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? 1 : -1))
                {
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
            }
            if (ScrollMenu(ScrollPage::Rows, menuWheel.Rows(GET_WHEEL_DELTA_WPARAM(wParam))))
                fullPaintWanted = fullPaintBefore;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (menuOpen && !hudEditMode && selectedCategory == MenuCategory::Closet)
        {
            closetScroll = std::clamp(closetScroll - (GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? 1 : -1), 0, ClosetMaxScroll());
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }

        if (menuOpen &&
            !hudEditMode &&
            selectedCategory ==
                MenuCategory::Feature &&
            detailFeature ==
                DetailFeature::None)
        {
            if (ScrollMenu(ScrollPage::List, menuWheel.Rows(GET_WHEEL_DELTA_WPARAM(wParam))))
                fullPaintWanted = fullPaintBefore;

            InvalidateRect(
                hwnd,
                nullptr,
                FALSE
            );

            return 0;
        }

        if (!hudEditMode ||
            selectedHud ==
                HudElementId::None)
        {
            return 0;
        }

        int delta =
            GET_WHEEL_DELTA_WPARAM(
                wParam
            );

        HudElement* e =
            GetHudElement(
                selectedHud
            );

        if (e)
        {
            e->scale +=
                delta > 0
                    ? 0.05f
                    : -0.05f;

            e->scale =
                std::clamp(
                    e->scale,
                    0.5f,
                    selectedHud == HudElementId::PaperDoll ? 3.0f : 2.5f
                );

            SaveConfig();
        }

        InvalidateRect(
            hwnd,
            nullptr,
            FALSE
        );

        return 0;
    }


    // Windows shuts down or the user signs out. With the game still open nobody is left afterwards to take the packs out
    // (test371): the next start without OriginX would still show its title screen.
    case WM_ENDSESSION:
        if (wParam)
        {
            windowsEnding = true;
            RemoveClientPacks();
        }
        return 0;

    case WM_DESTROY:
        MinimapHud::FlushAll();
        hiveFetcher.Stop();   // its worker is joined before the HUD goes (2026-11-20)

        ApplyProcessTweaks(true);   // the game's process gets Windows' defaults back
        // A game without a list of its own: out of the shared one at once, before the wait for the game's end below. Another
        // client started meanwhile would read it.
        if (texState.found && texState.playersFile.empty() && !minecraftWindow && !AnotherOfOurs(requestedMinecraftPid)) RemoveClientPacks(HudSession::CleanUp::ListOnly);
        RemoveClientPacks(ClientPacksAfterGame());   // test306
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(
        hwnd,
        msg,
        wParam,
        lParam
    );
}


// ------------------------- Create overlay -------------------

LRESULT CALLBACK CatcherProc(
    HWND hwnd,
    UINT msg,
    WPARAM wParam,
    LPARAM lParam)
{
    // 2026-11-20 author report: with the menu open, a click on the game area outside the menu left the menu
    // dead until it was closed and opened again. A press on the catcher (the game area around the menu) gives
    // the focus back to the menu instead of leaving it wherever the click put it.
    // HUD editor (2026-11-20 author report: elements without a background box could not be grabbed): the overlay's
    // colour key lets a click on a see-through pixel of an element fall through to this window. Hand the press and
    // the release to the overlay at the same point, so the editor hit-tests the element's rectangle as drawn.
    if (menuOpen && MenuPark::TakeWakeClick(msg, menuParked, parkedWakeRelease))
    {
        if (MenuPark::IsPress(msg)) WakeParkedMenu();
        return 0;
    }
    if (hudEditMode && overlayWindow &&
        (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP || msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP))
    {
        POINT p{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        MapWindowPoints(hwnd, overlayWindow, &p, 1);
        if (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN)
        {
            ForceForeground(overlayWindow);
            SetFocus(overlayWindow);
        }
        SendMessageW(overlayWindow, msg, wParam, MAKELPARAM(p.x, p.y));
        return 0;
    }
    if (((menuOpen && !menuParked) || MinimapHud::open) &&
        (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MBUTTONDOWN || msg == WM_XBUTTONDOWN))
    {
        ForceForeground(overlayWindow);
        SetFocus(overlayWindow);
        return 0;
    }
    return DefWindowProcW(
        hwnd,
        msg,
        wParam,
        lParam
    );
}

void CreateOverlay()
{
    HINSTANCE instance =
        GetModuleHandleW(nullptr);

    WNDCLASSW wc{};

    wc.lpfnWndProc =
        WindowProc;

    wc.hInstance =
        instance;

    wc.lpszClassName =
        MyClientPresentation::OverlayClass;

    wc.hIcon =
        LoadIconW(
            instance,
            MAKEINTRESOURCEW(1)
        );

    wc.hCursor =
        LoadCursor(
            nullptr,
            IDC_ARROW
        );

    RegisterClassW(
        &wc
    );


    overlayWindow =
        CreateWindowExW(
            WS_EX_LAYERED |
            WS_EX_TOOLWINDOW |
            WS_EX_NOACTIVATE,

            MyClientPresentation::OverlayClass,
            L"OriginX",
            WS_POPUP,

            0,
            0,
            100,
            100,

            nullptr,
            nullptr,
            instance,
            nullptr
        );


    SetLayeredWindowAttributes(
        overlayWindow,
        RGB(255,0,255),
        255,
        LWA_COLORKEY
    );


    ShowWindow(
        overlayWindow,
        SW_SHOWNOACTIVATE
    );

    // Every key press, whichever window has the keyboard, posts a WM_INPUT here and so ends the main loop's wait
    // at once (2026-12-09 author request: G opens the menu as fast as it can). The keys still go to the game.
    {
        RAWINPUTDEVICE keyboard{0x01, 0x06, RIDEV_INPUTSINK, overlayWindow};   // generic desktop, keyboard
        RegisterRawInputDevices(&keyboard, 1, sizeof(keyboard));   // refused: the keys are read every 16 ms as before
    }

    CreateBlurWindow(instance);
    CapeService::Start();   // OriginX capes between OriginX users (Worker + CapeChannel)


    WNDCLASSW cc{};

    cc.lpfnWndProc =
        CatcherProc;

    cc.hInstance =
        instance;

    cc.lpszClassName =
        MyClientPresentation::CatcherClass;

    cc.hCursor =
        LoadCursor(
            nullptr,
            IDC_ARROW
        );

    cc.hbrBackground =
        (HBRUSH)GetStockObject(
            BLACK_BRUSH
        );

    RegisterClassW(
        &cc
    );

    catcherWindow =
        CreateWindowExW(
            WS_EX_LAYERED |
            WS_EX_TOOLWINDOW |
            WS_EX_NOACTIVATE |
            WS_EX_TOPMOST,

            MyClientPresentation::CatcherClass,
            L"MyClientInput",
            WS_POPUP,

            0,
            0,
            100,
            100,

            nullptr,
            nullptr,
            instance,
            nullptr
        );

    if (catcherWindow)
    {
        // Alpha 1/255: invisible to the eye, but it still receives the mouse.
        SetLayeredWindowAttributes(
            catcherWindow,
            0,
            1,
            LWA_ALPHA
        );
    }
}


// ------------------------- Main ------------------------------

int WINAPI WinMain(
    HINSTANCE,
    HINSTANCE,
    LPSTR,
    int)
{
    // 1 ms timer resolution: the loop's Sleep(16) otherwise lasts 15.6 or 31.2 ms at random, so
    // animations (toast bars) step unevenly.
    timeBeginPeriod(1);
    Lang::Load();   // the launcher's choice (language.txt), else Windows' display language
    HANDLE sessionMutex = nullptr;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;
    std::wstring argument = argc == 2 ? argv[1] : L"";
    LocalFree(argv);
    if (argc != 1 && argc != 2) return 1;
    if (argc == 2)
    {
        uint32_t pid = 0;
        if (!MyClientLauncher::ParsePidOption(argument, pid)) return 1;
        requestedMinecraftPid = pid;
        MinecraftDataProvider::ExpectGame(pid);
        const auto mutexName = Leftovers::HudLockName(requestedMinecraftPid);   // the DLL looks at it too
        sessionMutex = CreateMutexW(nullptr, TRUE, mutexName.c_str());
        const DWORD error = GetLastError();
        if (!sessionMutex) return 1;
        if (error == ERROR_ALREADY_EXISTS) { CloseHandle(sessionMutex); return 0; }
    }
    struct SessionGuard {
        HANDLE handle;
        ~SessionGuard() { if (handle) CloseHandle(handle); }
    } sessionGuard{sessionMutex};
    if (const auto pass = PcPass::CheckSaved(MYCLIENT_RELEASE); pass != PcPass::Check::Ok) { PcPassHud::Tell(pass); return 1; }
    PcPassHud::KeepFresh();
    LoadConfig();
    // Refresh standalone branding even with optimization off, and remove a previous session's JSON for a loader.
    LitePack::HomeBrandRetry homeBrandRetry;
    const bool initialHomeBrand = HomeBrandWanted();
    bool previousMarksPackWanted = MarksPackWanted();
    bool previousChatPackWanted = JavaChatPackWanted();
    const bool initialPackOk = ApplyLite(); // also migrates legacy copies in inactive data roots
    homeBrandRetry.Finished(initialHomeBrand, initialPackOk, GetTickCount64());

    CreateOverlay();

    MSG msg{};

    RECT previousMinecraftRect{};

    bool hasPreviousRect =
        false;


    bool prevKS = false;
    bool prevCPS = false;
    bool prevArmor = false;
    bool prevArrows = false;
    bool prevFPS = false;
    bool prevBlockOutline = false;
    bool prevExtra[53] = {};


    bool previousLeft = false;
    bool previousRight = false;
    bool providerInitialized = false;
    HudSession::Identity gameIdentity;


    while (true)
    {
        if (PcPassHud::stopFor.load() >= 0) PostQuitMessage(0);
        while (PeekMessageW(
            &msg,
            nullptr,
            0,
            0,
            PM_REMOVE))
        {
            if (msg.message ==
                WM_QUIT)
            {
                HideMouseCursor();
                ReplayPlayer::Stop();
                MinecraftDataProvider::Shutdown();
                if (const int why = PcPassHud::stopFor.load(); why >= 0) PcPassHud::Tell(static_cast<PcPass::Check>(why));
                return 0;
            }

            TranslateMessage(
                &msg
            );

            DispatchMessageW(
                &msg
            );
        }


        minecraftWindow =
            FindMinecraft();

        DWORD observedPid = 0;
        if (minecraftWindow) GetWindowThreadProcessId(minecraftWindow, &observedPid);
        const bool gameChangedThisTick = gameIdentity.Observe(observedPid);
        if (gameChangedThisTick) {
            CloseMenu(false);
            CloseWorldMap(false);
            ReleaseCapture();
            ReplayPlayer::Stop();
            homeReplayInput.Reset();
            replayBarMode = false;
            hideAllUi = false;
            previousGState = true; // a held key belongs to the previous game until released
            providerInitialized = false;
            MinecraftDataProvider::Shutdown();
            hasPreviousRect = false;
        }

        const bool nextHomeBrand = HomeBrandWanted();
        const ULONGLONG brandNow = GetTickCount64();
        const bool nextChatPackWanted = JavaChatPackWanted();
        const bool nextMarksPackWanted = MarksPackWanted();
        if (nextChatPackWanted != previousChatPackWanted || nextMarksPackWanted != previousMarksPackWanted) {
            previousMarksPackWanted = nextMarksPackWanted;
            previousChatPackWanted = nextChatPackWanted;
            homeBrandRetry.settled = false; homeBrandRetry.attempted = false;
        }
        if (clientPackRetryWanted && homeBrandRetry.settled) homeBrandRetry.settled = false;
        if (clientPacksHeld && !GameStillReadsPacks()) { clientPacksHeld = false; homeBrandRetry.settled = false; homeBrandRetry.attempted = false; }
        if (homeBrandRetry.Due(nextHomeBrand, brandNow)) {
            // Failed initialization/writes stay pending; a newly seen loader removes stale branding immediately.
            homeBrandRetry.Finished(nextHomeBrand, ApplyLite(), brandNow);
        }

        if (minecraftWindow && !providerInitialized)
        {
            providerInitialized =
                MinecraftDataProvider::Initialize(
                    minecraftWindow
                );
        }


        if (!minecraftWindow)
        {
            if (menuOpen)
            {
                CloseMenu();
            }

            if (catcherWindow)
            {
                DestroyWindow(
                    catcherWindow
                );
            }

            if (overlayWindow)
            {
                DestroyWindow(
                    overlayWindow
                );
            }

            ReplayPlayer::Stop();
            MinecraftDataProvider::Shutdown();
            return 0;
        }

        MinecraftDataProvider::Tick(
            minecraftWindow
        );
        TickShulkerSprite();

        PollReplayJoin();
        if (PollClosetAnswer() && menuOpen && overlayWindow)
            InvalidateRect(overlayWindow, nullptr, FALSE);


        // The overlay covers the game's client area (what the game draws), not its title bar and borders. 2026-11-28
        // author report (test115): in a window the G menu's chips reacted only on their upper half. With in-game drawing
        // the DLL draws the overlay's picture over the game's back buffer (the client area), so an overlay the size of
        // the whole window was shrunk and moved down by the title bar there, while the mouse still hit it where the
        // window had it. Same size and place: the picture is seen exactly where it takes the mouse.
        RECT mr{};
        RECT gameClient{};
        POINT gameOrigin{0, 0};
        if (GetClientRect(minecraftWindow, &gameClient) && gameClient.right > 0 && gameClient.bottom > 0 &&
            ClientToScreen(minecraftWindow, &gameOrigin))
            mr = RECT{gameOrigin.x, gameOrigin.y, gameOrigin.x + gameClient.right, gameOrigin.y + gameClient.bottom};
        else
            GetWindowRect(minecraftWindow, &mr);   // minimized: no client area


        // The overlay is topmost, so hide it whenever Minecraft is not the active
        // window (another app in front, or Minecraft minimized). The overlay itself
        // counts as active while the G menu is open.
        const HWND foregroundWindow = GetForegroundWindow();
        // Any window of the game or of this HUD counts (the IME's windows, the game's own popups...): such a
        // window taking the front for a moment closed the menu, and the game then opened its pause screen.
        DWORD foregroundPid = 0, minecraftPid = 0;
        if (foregroundWindow) GetWindowThreadProcessId(foregroundWindow, &foregroundPid);
        GetWindowThreadProcessId(minecraftWindow, &minecraftPid);
        const bool minecraftActive =
            !IsIconic(minecraftWindow) &&
            (foregroundWindow == minecraftWindow ||
             foregroundWindow == overlayWindow ||
             (catcherWindow &&
              foregroundWindow == catcherWindow) ||
             (foregroundPid != 0 && (foregroundPid == minecraftPid || foregroundPid == GetCurrentProcessId())));
        gameActive = minecraftActive;
        {
            const bool overlayShown = IsWindowVisible(overlayWindow) != FALSE;
            // Hide only after Minecraft has been inactive for a moment: a notification or another
            // window briefly taking focus must not make the overlay vanish and pop back (flicker).
            static ULONGLONG inactiveSince = 0;

            if (minecraftActive)
                inactiveSince = 0;
            else if (inactiveSince == 0)
                inactiveSince = GetTickCount64();

            const bool minimized = IsIconic(minecraftWindow) != FALSE;
            if (!minecraftActive && !minimized && overlayShown)
            {
                // Another app is in front (2026-11-22 author request): the overlay is not hidden any more but
                // lowered right above the game, so that app covers it like it covers the game and the HUD and the
                // menu still show where the game shows. The menu stays open but is put away (2026-11-03 user
                // request: no closing and no pause screen): it lets the mouse through while lowered, and its
                // invisible input window, which covers the game area, is hidden; the DLL keeps holding the game's
                // lost focus while the menu is open, so the game does not pause.
                if (menuOpen && !menuParked)
                    ParkMenu();
                if (!overlayLowered)
                {
                    overlayLowered = true;
                    UpdateOverlayClickThrough();
                    if (catcherWindow && !menuOpen)
                        ShowWindow(catcherWindow, SW_HIDE);
                }
                KeepOverlayAboveGame();
            }
            else if (!minecraftActive && minimized && overlayShown && (menuOpen || GetTickCount64() - inactiveSince >= 400))
            {
                // The game is minimized: nothing of it shows, so neither does the overlay.
                if (menuOpen && !menuParked)
                {
                    menuParked = true;
                    UpdateGlassBlur(false);
                    DeactivateOverlay(false);
                }
                ShowWindow(overlayWindow, SW_HIDE);
                if (catcherWindow)
                    ShowWindow(catcherWindow, SW_HIDE);
            }
            else if (minecraftActive && (!overlayShown || overlayLowered))
            {
                if (overlayLowered)
                {
                    overlayLowered = false;
                    UpdateOverlayClickThrough();
                    SetWindowPos(overlayWindow, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
                }
                if (!overlayShown)
                    ShowWindow(overlayWindow, SW_SHOWNOACTIVATE);
                hasPreviousRect = false; // Force repositioning over the game.
                // Back from the other app: the menu that was put away takes the focus and the mouse again.
                if (menuOpen && menuParked)
                {
                    menuParked = false;
                    UpdateOverlayClickThrough();
                    ActivateOverlay();
                    RaiseOverlayHelpers();
                    InvalidateRect(overlayWindow, nullptr, FALSE);
                }
            }
            // The menu is open and the game is in front, but the game itself (not the menu) has the focus: a click
            // outside the menu went to the game (2026-11-20 author report: the menu stopped responding until it was
            // opened again). Give the focus and the mouse back to the menu, at most every 300 ms.
            else if (minecraftActive && overlayShown && menuOpen && !menuParked && foregroundWindow &&
                     foregroundWindow != overlayWindow && foregroundWindow != catcherWindow &&
                     foregroundPid == minecraftPid)
            {
                static ULONGLONG lastRefocus = 0;
                const ULONGLONG now = GetTickCount64();
                if (now - lastRefocus >= 300)
                {
                    lastRefocus = now;
                    ActivateOverlay();
                    InvalidateRect(overlayWindow, nullptr, FALSE);
                }
            }
        }


        bool changed =
            !hasPreviousRect ||
            mr.left !=
                previousMinecraftRect.left ||
            mr.top !=
                previousMinecraftRect.top ||
            mr.right !=
                previousMinecraftRect.right ||
            mr.bottom !=
                previousMinecraftRect.bottom;


        if (changed)
        {
            int width =
                mr.right -
                mr.left;

            int height =
                mr.bottom -
                mr.top;


            // Lowered behind another app: keep its place right above the game (KeepOverlayAboveGame).
            SetWindowPos(
                overlayWindow,
                HWND_TOPMOST,
                mr.left,
                mr.top,
                width,
                height,
                SWP_NOACTIVATE |
                SWP_NOSENDCHANGING |
                (overlayLowered ? SWP_NOZORDER : 0)
            );


            if (catcherWindow && menuOpen)
            {
                SetWindowPos(
                    catcherWindow,
                    overlayWindow,
                    mr.left,
                    mr.top,
                    width,
                    height,
                    SWP_NOACTIVATE
                );
            }

            previousMinecraftRect =
                mr;

            hasPreviousRect =
                true;


            InvalidateRect(
                overlayWindow,
                nullptr,
                FALSE
            );
        }


        // G is a global key state: ignore it while typing in another app.
        // ...and typing a "g" into a text box must not close the menu.
        const bool typingText = TypingInMenu() || WaypointTyping();

        // In a world, G only opens the menu from play: not while the game's chat (or any other game
        // screen, e.g. a sign or the pause screen) is open, where it is a typed letter.
        const bool gameScreenOpen =
            !menuOpen &&
            MinecraftDataProvider::IsGameMenuOpen();

        bool g =
            minecraftActive &&
            !typingText &&
            !gameScreenOpen &&
            !waitingForShortcut &&   // the key being set (it may become the menu key) must not close the menu
            IsKeyDown(shortcuts.menuKey);


        // The home screen's still art, made on a worker before G is pressed (the first open used to wait ~0.1 s
        // for it with the game's pause screen showing).
        if (!menuOpen && minecraftWindow)
            homeLayers.Prepare(HomeArtParams());

        if (g &&
            !previousGState)
        {
            if (!menuOpen)
            {
                // Not on the title screen: the menu is for a world or a server.
                if (!MinecraftDataProvider::IsOutOfWorld())
                    OpenMenu();
            }
            else
            {
                CloseMenu();
            }

            // Painted now, not after the loop's next wait (up to 16 ms later).
            InvalidateRect(
                overlayWindow,
                nullptr,
                FALSE
            );
            UpdateWindow(overlayWindow);
        }


        PollReplayKeys(minecraftActive && !typingText && !gameScreenOpen && !menuOpen && !MinimapHud::open && !ExportRunning());
        PollHideAllUi(minecraftActive && !typingText && !gameScreenOpen && !menuOpen && !MinimapHud::open);
        PollReplayCameraKeys(minecraftActive && !typingText && !gameScreenOpen && !menuOpen && !MinimapHud::open && !ExportRunning());
        PublishReplayCameraPath();
        TickReplayEditor();
        bool wasMapOpen=MinimapHud::open;
        MinimapHud::Tick(minimapEnabled,minimapMobs && minimapWorldMobs,false);
        for(auto const& note:MinimapHud::Maps().TakeNotes())MapDiag("%s",note.c_str());   // MapMerge.h: old folders merged
        for(auto const& note:MinimapHud::Biomes().TakeNotes())MapDiag("%s",note.c_str());
        for(auto const& note:MinimapHud::Blocks().TakeNotes())MapDiag("%s",note.c_str());
        WaypointHud::Tick();
        if(wasMapOpen && !MinimapHud::open){MinimapHud::open=true;CloseWorldMap(minecraftActive);}
        static std::filesystem::path mapWorld;
        if(mapWorld!=MinimapHud::Maps().WorldFolder()){mapWorld=MinimapHud::Maps().WorldFolder();minimapWorldMobs=true;std::ifstream in(mapWorld/L"mobs.flag");bool value;if(in>>value)minimapWorldMobs=value;}
        // Typing a waypoint's name happens on the map itself: it blocks the M key (PollWorldMap checks it) but must not
        // close the map (#623 added it to typingText, and the map closed as soon as the editor opened: author 2026-12-10)
        // nor stop the map's clicks (the editor's colours, Cancel and Save did nothing: author 2026-12-10).
        PollWorldMap(minecraftActive && !TypingInMenu() && !gameScreenOpen && !ExportRunning(),
                     TypingInMenu() || gameScreenOpen || ExportRunning());
        UpdateReplayBarMode(minecraftActive && !typingText && !gameScreenOpen);
        PollReplayBarMouse();

        // A G still held when the game screen closes (e.g. the last letter typed in chat) must not open the menu.
        previousGState =
            g ||
            (gameScreenOpen && minecraftActive && IsKeyDown(shortcuts.menuKey)) ||
            (waitingForShortcut && IsKeyDown(shortcuts.menuKey));


        // Fallback for the HUD editor toolbar: read the mouse button state directly, in case the
        // click message goes to another window (the shared handler ignores everything except the toolbar).
        {
            static bool previousLeft = false;

            const bool left =
                (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;

            if (left && !previousLeft &&
                menuOpen && hudEditMode && !menuParked && overlayWindow)
            {
                POINT cursor;

                if (GetCursorPos(&cursor) &&
                    ScreenToClient(overlayWindow, &cursor))
                {
                    HandleEditorClick(cursor.x, cursor.y);
                }
            }

            UpdateOverlayClickThrough();

            // Replay bar: when the click message never reaches the overlay (the game kept the mouse: r57-test8, the
            // bar's buttons did nothing while the keys worked), the button state read here does the same on release.
            {
                static bool barPressed = false;
                static uint64_t barPressedAt = 0;
                const bool barLeft = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
                if (barLeft && !barPressed) barPressedAt = GetTickCount64();
                if (!barLeft && barPressed && replayBarMode && !menuOpen && overlayWindow &&
                    replayBarClickSeenAt < barPressedAt)
                {
                    POINT cursor;
                    if (GetCursorPos(&cursor) && ScreenToClient(overlayWindow, &cursor))
                    {
                        if (replayEditorOpen) HandleEditorClickAt(cursor.x, cursor.y);
                        else if (!HandleReplayTimelineClick(cursor.x, cursor.y)) replayMouse.Release();
                        InvalidateRect(overlayWindow, nullptr, FALSE);
                    }
                }
                barPressed = barLeft;
            }

            // Home screen: the top-left "Replays" button opens the Replays panel when the button is let go.
            // Taking the focus while the game still held the press left its title screen drawn shrunk
            // (with black edges) until a world was started.
            if (HudRelease::kReplay) {
                static bool replaysPressed = false;
                if (gameChangedThisTick) { replaysPressed = false; previousLeft = left; }
                const auto overButton = [&] {
                    POINT cursor;
                    const RECT b = HomeReplaysHitRect();
                    return OverlayCursorLogical(cursor) && PtInRect(&b, cursor);
                };
                const bool usable = !menuOpen && overlayWindow && minecraftActive && OnHomeScreen();
                if (!left && homeReplayInput.Take()) {   // the hook hears of the release before the game does
                    HomeReplayDiag("Replays button: hook click (usable=%d)%s", usable ? 1 : 0, usable ? ", opening" : "");
                    if (usable) { replaysPressed = false; OpenReplays(true); }
                }
                if (left && !previousLeft && !menuOpen && OnHomeScreen()) {
                    POINT screen{}, overlay{};
                    const bool cursor = GetCursorPos(&screen) != FALSE;
                    overlay = screen;
                    if (overlayWindow) ScreenToClient(overlayWindow, &overlay);
                    POINT mapped{}; double scale = 0;
                    const bool mappedOk = OverlayCursorClient(mapped, &scale);
                    HomeReplayDiag("Replays button: mapped (%ld,%ld) ok=%d scale=%.3f", mapped.x, mapped.y, mappedOk ? 1 : 0, scale);
                    const RECT b = HomeReplaysButtonRect();
                    HomeReplayDiag("Replays button: press at screen (%ld,%ld) overlay (%ld,%ld)%s; button (%ld,%ld)-(%ld,%ld) screen "
                                   "(%ld,%ld)-(%ld,%ld); over=%d usable=%d minecraftActive=%d overlay=%d hookWanted=%d hook=%d "
                                   "hookDowns=%u hookInside=%u",
                                   screen.x, screen.y, overlay.x, overlay.y, cursor ? "" : " (no cursor)", b.left, b.top, b.right,
                                   b.bottom, homeReplayScreenRect.left, homeReplayScreenRect.top, homeReplayScreenRect.right,
                                   homeReplayScreenRect.bottom, overButton() ? 1 : 0, usable ? 1 : 0, minecraftActive ? 1 : 0,
                                   overlayWindow ? 1 : 0, homeReplayHookWanted ? 1 : 0, mouseHook.Installed() ? 1 : 0, homeReplayHookDowns.load(),
                                   homeReplayHookInside.load());
                }
                if (left && !previousLeft)
                    replaysPressed = usable && overButton();
                else if (!left && previousLeft)
                {
                    if (replaysPressed) HomeReplayDiag("Replays button: release (over=%d usable=%d)%s", overButton() ? 1 : 0,
                                                       usable ? 1 : 0, usable && overButton() ? ", opening" : "");
                    if (replaysPressed && usable && overButton())
                        OpenReplays(true);
                    replaysPressed = false;
                }
            }
            // r57-test53: after Replays was closed the button did not come back. Log what decides it on every change.
            if (HudRelease::kReplay) {
                static int lastShown = -1;
                const int running = MinecraftDataProvider::IsGameRunning() ? 1 : 0, world = MinecraftDataProvider::IsInWorld() ? 1 : 0;
                const int title = MinecraftDataProvider::IsOnTitleScreen();
                const int shown = !menuOpen && running && !world && title == 1 ? 1 : 0;   // as OnHomeScreen
                if (shown != lastShown) {
                    HomeReplayDiag("Replays button: shown=%d (menuOpen=%d replaysOpen=%d fromHome=%d running=%d inWorld=%d title=%d hideAllUi=%d)",
                                   shown, menuOpen ? 1 : 0, replaysOpen ? 1 : 0, replaysFromHome ? 1 : 0, running, world, title, hideAllUi ? 1 : 0);
                    lastShown = shown;
                }
            }
            {   // OriginX's packs, once for each game; they are taken out again when the overlay closes with it (WM_DESTROY)
                static HudSession::PacksForGame packs;
                if (packs.First(MinecraftDataProvider::GamePid(), MinecraftDataProvider::IsGameRunning()) && ClientPackWanted()) { clientPacksApplied.clear(); ApplyLite(); }
                FollowGameFolder();
                FollowHomeSky();
            }
            // Opened from the home screen: closes by itself once a world starts (or the game is gone).
            if (menuOpen && replaysOpen && replaysFromHome &&
                (MinecraftDataProvider::IsInWorld() || !MinecraftDataProvider::IsGameRunning()))
            {
                CloseReplays();
                if (overlayWindow) InvalidateRect(overlayWindow, nullptr, FALSE);
            }

            previousLeft = left;
        }


        CheckShortcut(
            shortcuts.keystrokes,
            prevKS,
            DetailFeature::Keystrokes
        );


        CheckShortcut(
            shortcuts.cps,
            prevCPS,
            DetailFeature::CPS
        );


        CheckShortcut(
            shortcuts.armor,
            prevArmor,
            DetailFeature::Armor
        );


        CheckShortcut(
            shortcuts.arrows,
            prevArrows,
            DetailFeature::Arrows
        );


        CheckShortcut(
            shortcuts.fps,
            prevFPS,
            DetailFeature::FPS
        );



        CheckShortcut(
            shortcuts.blockOutline,
            prevBlockOutline,
            DetailFeature::BlockOutline
        );

        CheckShortcut(shortcuts.resources, prevExtra[0], DetailFeature::Resources);
        CheckShortcut(shortcuts.fullbright, prevExtra[1], DetailFeature::Fullbright);
        CheckShortcut(shortcuts.nametag, prevExtra[2], DetailFeature::Nametag);
        CheckShortcut(shortcuts.ping, prevExtra[3], DetailFeature::Ping);
        CheckShortcut(shortcuts.textures, prevExtra[4], DetailFeature::Textures);
        CheckShortcut(shortcuts.featureList, prevExtra[6], DetailFeature::FeatureList);
        CheckShortcut(shortcuts.shulker, prevExtra[7], DetailFeature::ShulkerPreview);
        {
            // Tab List: the list is shown only while its key is held (it never switches the module itself).
            const int vk = shortcuts.tabList;
            const bool shown = tabListEnabled && vk != 0 && vk != shortcuts.menuKey && vk != VK_ESCAPE && IsKeyDown(vk) &&
                               gameActive && !menuOpen && !waitingForShortcut && GameOwnsKeyboard();
            if (shown != tabListShown)
            {
                tabListShown = shown;
                if (overlayWindow) InvalidateRect(overlayWindow, nullptr, FALSE);
            }
            prevExtra[11] = shown;
        }
        CheckShortcut(shortcuts.hiveStats, prevExtra[12], DetailFeature::HiveStats);
        CheckShortcut(shortcuts.chunkBorder, prevExtra[13], DetailFeature::ChunkBorder);
        CheckShortcut(shortcuts.hitbox, prevExtra[14], DetailFeature::Hitbox);
        CheckShortcut(shortcuts.nick, prevExtra[15], DetailFeature::Nick);
        if (HudRelease::kReplay) CheckShortcut(shortcuts.replay, prevExtra[16], DetailFeature::Replay);
        CheckShortcut(shortcuts.lite, prevExtra[18], DetailFeature::Lite);
        CheckShortcut(shortcuts.fastInventory, prevExtra[19], DetailFeature::FastInventory);
        CheckShortcut(shortcuts.leftHand, prevExtra[20], DetailFeature::LeftHand);
        CheckShortcut(shortcuts.hitEffect, prevExtra[21], DetailFeature::HitEffect);
        CheckShortcut(shortcuts.frameGen, prevExtra[22], DetailFeature::FrameGen);
        CheckShortcut(shortcuts.dayTimer, prevExtra[23], DetailFeature::DayTimer);
        CheckShortcut(shortcuts.blockDetails, prevExtra[24], DetailFeature::BlockDetails);
        CheckShortcut(shortcuts.healthWarning, prevExtra[25], DetailFeature::HealthWarning);
        CheckShortcut(shortcuts.coordinates, prevExtra[26], DetailFeature::Coordinates);
        CheckShortcut(shortcuts.commandHotkeys, prevExtra[27], DetailFeature::CommandHotkeys);
        PollCommandHotkeys(gameActive);
        CheckShortcut(shortcuts.timer, prevExtra[28], DetailFeature::Timer);
        CheckShortcut(shortcuts.cpsLimiter, prevExtra[29], DetailFeature::CpsLimiter);
        CheckShortcut(shortcuts.itemCounter, prevExtra[30], DetailFeature::ItemCounter);
        CheckShortcut(shortcuts.packDisplay, prevExtra[31], DetailFeature::PackDisplay);
        CheckShortcut(shortcuts.combo, prevExtra[32], DetailFeature::Combo);
        CheckShortcut(shortcuts.blockAnimation, prevExtra[33], DetailFeature::BlockAnimation);
        CheckShortcut(shortcuts.gameLanguage, prevExtra[34], DetailFeature::GameLanguage);
        CheckShortcut(shortcuts.floatPanels, prevExtra[35], DetailFeature::FloatingPanels);
        CheckShortcut(shortcuts.motionBlur, prevExtra[36], DetailFeature::MotionBlur);
        CheckShortcut(shortcuts.autoJump, prevExtra[37], DetailFeature::AutoJump);
        CheckShortcut(shortcuts.autoSneak, prevExtra[38], DetailFeature::AutoSneak);
        CheckShortcut(shortcuts.autoSprint, prevExtra[39], DetailFeature::AutoSprint);
        CheckShortcut(shortcuts.deathCoords, prevExtra[40], DetailFeature::DeathCoords);
        CheckShortcut(shortcuts.potionEffects, prevExtra[41], DetailFeature::PotionEffects);
        CheckShortcut(shortcuts.fov, prevExtra[42], DetailFeature::FovChanger);
        CheckShortcut(shortcuts.paperDoll, prevExtra[43], DetailFeature::PaperDoll);
        CheckShortcut(shortcuts.fogColor, prevExtra[44], DetailFeature::FogColor);
        CheckShortcut(shortcuts.customInventory, prevExtra[45], DetailFeature::CustomInventory);
        CheckShortcut(shortcuts.cameraTilt, prevExtra[46], DetailFeature::CameraTilt);
        CheckShortcut(shortcuts.schematic, prevExtra[47], DetailFeature::Schematic);
        CheckShortcut(shortcuts.inventoryHud, prevExtra[48], DetailFeature::InventoryHud);
        CheckShortcut(shortcuts.connectedGlass, prevExtra[49], DetailFeature::ConnectedGlass);
        CheckShortcut(shortcuts.minimapToggle, prevExtra[50], DetailFeature::Minimap);
        CheckShortcut(shortcuts.javaChat, prevExtra[51], DetailFeature::JavaChat);
        CheckShortcut(shortcuts.homeScreen, prevExtra[52], DetailFeature::HomeScreen);
        MinecraftDataProvider::SetItemCounterWanted(itemCounterEnabled);
        if (inventoryHudEnabled) MinecraftDataProvider::WantInventoryHud();
        SchematicUi::Tick();
        PollTimerKeys(gameActive);
        PollMaterialsKey(gameActive);
        SchematicUi::PollKeys(gameActive && !menuOpen && !waitingForShortcut && GameOwnsKeyboard() && !ReplayPlayer::Active());
        {
            // Debug Menu: its key shows / hides the debug screen (it never switches the module itself).
            static bool previousDebugKey = false;
            const int vk = shortcuts.debugMenu;
            const bool down = debugMenuEnabled && vk != 0 && vk != shortcuts.menuKey && IsKeyDown(vk);
            if (down && !previousDebugKey && gameActive && !menuOpen && !waitingForShortcut && GameOwnsKeyboard() &&
                MinecraftDataProvider::IsInWorld())
            {
                debugScreenShown = !debugScreenShown;
                if (overlayWindow) InvalidateRect(overlayWindow, nullptr, FALSE);
            }
            previousDebugKey = down;
        }
        CheckShortcut(shortcuts.party, prevExtra[9], DetailFeature::PartyAutoAccept);
        CheckShortcut(shortcuts.autoRq, prevExtra[10], DetailFeature::AutoRq);
        CheckShortcut(shortcuts.hive, prevExtra[8], DetailFeature::HiveUtils);

        // Zoom is a hold action rather than a toggle.
        // Heartbeat expires in the DLL if the HUD stops or loses focus.
        zoomActive =
            IsZoomRequested();

        // The mouse hook is a low-level hook: every mouse event on the PC passes through this process while it is in. It has a
        // thread of its own, and is in only while the Zoom key is held, the world map is open, or the cursor is close to the
        // home screen's Replays button.
        worldMapWheel = WorldMapOpen();
        homeShownSince = !OnHomeScreen() ? 0 : homeShownSince ? homeShownSince : GetTickCount64();
        homeReplayHookWanted = HomeReplaysShown() > 0 && HudRelease::kReplay && !menuOpen && minecraftActive && overlayWindow && OnHomeScreen();
        if (homeReplayHookWanted) {
            homeReplayScreenRect = HomeReplaysHitRect();   // overlay client pixels, as the hook maps the cursor
            homeReplayInput.Place(homeReplayScreenRect.left, homeReplayScreenRect.top, homeReplayScreenRect.right, homeReplayScreenRect.bottom);
        } else homeReplayInput.Reset();
        {
            static float drawnUnit = 0;
            POINT cursor{};
            const bool overlayCursor = homeReplayHookWanted && OverlayCursorLogical(cursor);
            const bool over = overlayCursor && PtInRect(&homeReplayScreenRect, cursor);
            const float unit = homeReplayHookWanted ? HomeReplaysUnit() : drawnUnit;
            static float drawnShown = 0;
            const float shownNow = HudRelease::kReplay ? HomeReplaysShown() : 0.0f;
            if (over != homeReplaysOver || unit != drawnUnit || shownNow != drawnShown) InvalidateRect(overlayWindow, nullptr, FALSE);
            homeReplaysOver = over;
            drawnUnit = unit;
            drawnShown = shownNow;
            mouseHook.Want(zoomActive || worldMapWheel || (homeReplayHookWanted && overlayCursor && homeReplayInput.Near(cursor.x, cursor.y)));
        }

        MinecraftDataProvider::SetZoomRequested(
            zoomActive, static_cast<uint32_t>(shortcuts.zoom),
            static_cast<uint32_t>(zoomFactorX100.load())
        );
        if (!zoomActive && zoomFactorDirty.exchange(false))
            SaveConfig();
        // Full Bright is a level, not a hold: refreshed every tick so the
        // DLL's 250ms lease expires if this HUD stops or crashes.
        MinecraftDataProvider::SetFullbrightRequested(
            fullbrightEnabled
        );
        {
            const std::string nickUtf8 = WideToUtf8(nickText);
            MinecraftDataProvider::SetNickRequested(nickEnabled && !nickUtf8.empty(), nickUtf8.c_str());
        }
        // Recording can always start mid-game; never while a replay plays back (it would record itself).
        const bool replayPlaying = ReplayPlayer::Active();
        MinecraftDataProvider::SetReplayBuffer(HudRelease::kReplay && !replayPlaying);
        MinecraftDataProvider::SetHitEffect(hitEffectEnabled, hitEffectCrit, hitEffectMagic);
        MinecraftDataProvider::SetBlockAnimation(blockAnimationEnabled, blockAnimationAmount);
        SendPlayerTools();
        MinecraftDataProvider::SetMotionBlur(MyClientMotionBlur::Active(motionBlurEnabled, MinecraftDataProvider::IsInWorld(),
                                                                        MinecraftDataProvider::IsGameMenuOpen() || menuOpen,
                                                                        MinecraftDataProvider::GameChatState() == 1),
                                             static_cast<uint32_t>(motionBlurStrength));
        MinecraftDataProvider::SetGameLanguageWatch(gameLanguageEnabled || (menuOpen && detailFeature == DetailFeature::GameLanguage));
        TickGameLanguagePress();
        // A replay export reads the real game frames: Frame Generation pauses while it runs and comes back by itself
        // afterwards (the setting itself is not changed; 2026-11-12 user request).
        MinecraftDataProvider::SetFrameGen(liteEnabled && frameGenEnabled && !ExportRunning(), frameGenMultiplier, frameGenMethod, frameGenPacing);
        MinecraftDataProvider::SetLeftHand(leftHandEnabled);
        MinecraftDataProvider::SetShulkerHover(shulkerEnabled);
        MinecraftDataProvider::SetHudMenuOpen(menuOpen || MinimapHud::open || replayBarMode);
        MinecraftDataProvider::SetReplayRequested(replayEnabled && !replayPlaying);
        MinecraftDataProvider::SetRenderDistance(
            liteEnabled && liteRenderEnabled ? (uint32_t)liteRenderDistance : 0u, renderRequestCounter);
        MinecraftDataProvider::SetEntityDistance(liteEnabled && liteEntityLimit ? (uint32_t)liteEntityDistance : 0u, false);
        {
            MyClientFeatures::OptimizeExtras extras;   // only while Optimization is on
            extras.fastScreens = fastInventoryEnabled;   // on its own, not part of Optimization
            extras.noClouds = liteEnabled && liteClouds;
            extras.noSky = liteEnabled && liteNoSkyFull;
            extras.cullBehind = liteEnabled && liteCullBehind;
            extras.cullWalls = liteEnabled && liteCullWalls;
            extras.cullWallPlayers = extras.cullWalls && liteCullWallPlayers;
            extras.blockEntityBlocks = liteEnabled && liteBlockEntityLimit ? (uint32_t)liteBlockEntityDistance : 0u;
            extras.verticalRows = liteEnabled && liteVerticalLimit ? (uint32_t)liteVerticalRows : 0u;
            MinecraftDataProvider::SetOptimize(liteCullMobs, liteCullItems, liteCullMisc, liteEnabled && liteNoNameTags,
                                               liteEnabled && litePlayerLimit ? (uint32_t)litePlayerDistance : 0u,
                                               liteEnabled,   // the game's V-Sync OFF goes uncapped only while this is on (PresentPolicy.h)
                                               MyClientFeatures::EncodeOptimizeExtras(extras) |
                                               (liteEnabled && liteFpsLimit ? MyClientFeatures::EncodeFpsLimit((uint32_t)liteFpsLimitCode) : 0u));
        }
        if (const bool byPack = MinecraftDataProvider::FastScreensMissing(); byPack && !fastInventoryByPack)
        {
            fastInventoryByPack = true;   // this game version: the old way, for the rest of the session
            if (fastInventoryEnabled) ApplyLite();
        }
        {
            std::wstring failed;
            if (ConfigSaver().TakeFailure(failed)) NotifySaveFailed(failed);
        }
        {
            static ULONGLONG lastTweak = 0;   // Windows settings on the game's process: about once a second
            if (GetTickCount64() - lastTweak >= 1000) { lastTweak = GetTickCount64(); ApplyProcessTweaks(); }
        }
        {
            MinecraftDataProvider::HitboxLook look;
            for (int k = 0; k < 4; k++)
                look.colors[k] = hitboxColorIndex[k] <= 0 ? 0u : HitboxField(HitboxColor(k));
            const auto line = [](const HitboxLine& l) { return l.on ? HitboxField(HitboxChosen(l.index, l.hsv, l.own)) : 0u; };
            look.eye = line(hitboxLines[0]);
            look.look = line(hitboxLines[1]);
            look.periodMs = MyClientHitboxLook::PeriodMs(hitboxSpeed);
            MinecraftDataProvider::SetChunkLook(chunkBorderEnabled ? MyClientFeatures::ChunkGrid | (chunkBorderSlime ? MyClientFeatures::ChunkSlime : 0u) : 0u);
            MinecraftDataProvider::SetHitboxRequested(hitboxEnabled && !menuOpen && !hudEditMode, (uint32_t)hitboxFilter, look);
        }
        MinecraftDataProvider::SetNametagRequested(
            nametagEnabled
        );
        MinecraftDataProvider::SetTextures(
            texturesEnabled || ClientPackWanted() || GetTickCount64() < clientPackReloadUntil,
            texturesSeq
        );
        MinecraftDataProvider::SetAutoRq(
            !(hiveEnabled && autoRqEnabled) ? 0u : autoRqMode < 0 ? MyClientAutoRq::kAuto : (unsigned int)autoRqMode + 1u
        );
        {
            std::string pingHost;
            int pingPort = 0;
            const bool havePingTarget =
                pingEnabled &&
                MinecraftDataProvider::GetPingTarget(pingHost, pingPort);

            PingMonitor::SetTarget(
                havePingTarget ? pingHost : std::string(),
                pingPort,
                havePingTarget
            );
        }
        blockOutlineSettings.color = BlockOutlineColor();
        MinecraftDataProvider::SetOutlineRequested(
            blockOutlineEnabled,
            (unsigned)GetRValue(blockOutlineSettings.color) << 16 |
            (unsigned)GetGValue(blockOutlineSettings.color) << 8 |
            (unsigned)GetBValue(blockOutlineSettings.color)
        );
        MinecraftDataProvider::SetPartyRequested(hiveEnabled && partyAutoAcceptEnabled, partyPlayers);


        bool left =
            IsKeyDown(
                VK_LBUTTON
            );

        bool right =
            IsKeyDown(
                VK_RBUTTON
            );


        // Mouse buttons are polled globally: only count clicks made in Minecraft.
        if (!menuOpen && minecraftActive)
        {
            if (left &&
                !previousLeft)
            {
                AddLeftClick();
            }

            if (right &&
                !previousRight)
            {
                AddRightClick();
            }
        }


        previousLeft =
            left;

        previousRight =
            right;


        bool repaintAsked = false;
        // Repaint pacing. Keys and mouse are still polled every 16 ms above, and clicks, drags and typing
        // repaint at once from the window messages; this timer only keeps things moving between them.
        // In game the HUD redraws ~60 times a second (keystrokes, hitboxes follow the camera); the menu,
        // the home screen and a background game need far fewer, which keeps the HUD light on slow PCs.
        {
            static ULONGLONG lastRepaint = 0;
            static int lastState = -1;
            const ULONGLONG now = GetTickCount64();
            const bool inWorld = MinecraftDataProvider::IsInWorld();
            const ULONGLONG interval =
                !minecraftActive ? 250 :
                // A switch is sliding: every pass until it stops.
                (menuOpen && now < switchAnimUntil) ? 0 :
                // The home screen's beam moves: about 60 frames a second.
                (menuOpen && now < homeAnimUntil) ? 16 :
                (menuOpen && !hudEditMode) ? 50 :
                (!menuOpen && !inWorld) ? 100 :
                0;
            // Any change of what is on screen (menu opened / closed, editor, world joined or left, game back
            // in front) repaints at once, so the old picture never lingers for a slow interval.
            const int state = (minecraftActive ? 1 : 0) | (menuOpen ? 2 : 0) | (hudEditMode ? 4 : 0) | (inWorld ? 8 : 0);
            // While a toast bar moves the menu's own 50 ms frame waits (a whole Modules frame made the bar stutter).
            const bool timedMenuFrame = minecraftActive && menuOpen && !hudEditMode && interval == 50;
            const bool timedWaits = RepaintPolicy::TimedMenuFrameWaits(timedMenuFrame, !toasts.empty());
            if (MenuScrolling() && state == lastState)
            {
                // At the monitor's rate, painted now rather than after the wait below.
                const double at = ToastClockMs();
                if (at >= menuScroll.next)
                {
                    menuScroll.next = std::max(menuScroll.next + menuScroll.period, at);
                    lastRepaint = now;
                    InvalidateRect(overlayWindow, nullptr, FALSE);
                    UpdateWindow(overlayWindow);
                }
            }
            else if (interval == 0 || state != lastState || (!timedWaits && now - lastRepaint >= interval))
            {
                lastState = state;
                lastRepaint = now;
                toastOnlyPaint = false;
                repaintAsked = true;
                InvalidateRect(overlayWindow, nullptr, FALSE);
            }
            else if (!toasts.empty())
            {
                // A toast bar is moving: every pass, wherever the HUD is, so it glides (the menu's 50 ms made it
                // jerky). With the menu open only the toasts are drawn again between the menu's own frames
                // (2026-12-09 author report: redrawing the whole menu each time still made the bar stutter).
                toastOnlyPaint = menuOpen;
                repaintAsked = true;
                InvalidateRect(overlayWindow, nullptr, FALSE);
            }
        }


        // 16 ms, or less when a key is pressed (WM_INPUT, registered after the overlay window is made): the keys
        // read above (G and the module shortcuts) act without waiting out the rest of the 16 ms.
        // Also at once when the DLL says a new box is hovered (Shulker Preview's picture, TickShulkerSprite).
        static HANDLE shulkerWake = nullptr;
        static DWORD shulkerWakeFor = 0;
        static ULONGLONG shulkerWakeTry = 0;
        if (const DWORD pid = MinecraftDataProvider::GamePid(); pid != shulkerWakeFor || (!shulkerWake && shulkerEnabled))
        {
            const ULONGLONG now = GetTickCount64();
            if (pid != shulkerWakeFor || now - shulkerWakeTry >= 2000)
            {
                if (shulkerWake) CloseHandle(shulkerWake);
                shulkerWake = pid ? OpenEventW(SYNCHRONIZE, FALSE, MyClientCursorSprite::WakeEventName(pid).c_str()) : nullptr;
                shulkerWakeFor = pid;
                shulkerWakeTry = now;
            }
        }
        // What this pass changed (a shortcut, a pressed key on Keystrokes, the camera) is painted now, not after the wait
        // below (up to 16 ms later, test334). Nothing asked for = nothing painted.
        const unsigned paintsBefore = overlayPaints;
        UpdateWindow(overlayWindow);
        if (OverlayCloak::PaintAnyway(overlayCloaked, repaintAsked, paintsBefore, overlayPaints))
            SendMessageW(overlayWindow, WM_PAINT, 0, 0);
        // The menu's lists scrolling: until the next frame is due; the wheel and clicks on the menu are seen at once.
        const DWORD wait = MenuScrolling() ? (DWORD)std::clamp((int)(menuScroll.next - ToastClockMs()), 1, 16) : 16;
        MsgWaitForMultipleObjects(shulkerWake ? 1 : 0, shulkerWake ? &shulkerWake : nullptr, FALSE, wait,
                                  menuOpen ? QS_RAWINPUT | QS_MOUSEBUTTON : QS_RAWINPUT);
    }

    ConfigSaver().Flush();
    return 0;
}
