#pragma once
#include "JavaChatChannel.h"

#include "BridgeApi.h"
#include "FeatureData.h"
#include "ResourceChannel.h"
#include "ShulkerChannel.h"
#include "MapChannel.h"
#include "MapFaces.h"
#include "SchematicChannel.h"
#include "InventoryHud.h"
#include "ItemCountChannel.h"
#include "TabListChannel.h"
#include "PartyData.h"
#include "PlayerTools.h"
#include "ReplayCamera.h"
#include "ReplayVideoChannel.h"
#include <functional>
#include <string>
#include <vector>

namespace MinecraftDataProvider {
struct ComboState { bool available = false; uint32_t combo = 0; };
ComboState Combo();
struct BlockOutlineData {
    bool valid = false;
    float minX = 0, minY = 0, minZ = 0;
    float maxX = 1, maxY = 1, maxZ = 1;
};

struct BlockOutlineScreenData {
    bool valid = false;
    POINT points[8]{};
};

struct TargetBlockData {
    bool valid = false;
    int32_t x = 0, y = 0, z = 0;
};

enum class Status { Disconnected, WaitingForData, Live, Stale, InvalidData };

// These functions are called only by the overlay's UI thread.
bool Initialize(HWND minecraftWindow);
bool GetMap(MyClientMap::Shared& out);
// The players' faces the map's Mob.pad points at (MapFaces.h), read with the map. False: none (white dots).
bool GetMapFaces(MyClientMapFaces::Shared& out);
void SetMapWanted(bool map, bool mobs, bool cave);
void Tick(HWND minecraftWindow);
void Shutdown();
bool GetArrowCount(uint32_t& count);
bool IsInWorld();
bool IsOutOfWorld();
// True while the game DLL is rendering frames (also on the title screen, where no world ticks and the
// frame channel goes stale).
bool IsGameRunning();
// The game's title screen is on top (newer DLLs); -1 = the DLL does not say (older DLLs), 0 / 1 otherwise.
int IsOnTitleScreen();
Status GetStatus();
const wchar_t* GetStatusText();
const TargetBlockData& GetTargetBlockData();
const BlockOutlineData& GetBlockOutlineData();
const BlockOutlineScreenData& GetBlockOutlineScreenData();
void UpdateBlockOutlineData(const BlockOutlineData& data);
void UpdateBlockOutlineScreenData(const BlockOutlineScreenData& data);
void ClearBlockOutlineData();

bool GetFps(float& fps);
bool GetResources(MyClientResources::Counts& counts);
// The local player's skin picture (RGBA, rows top to bottom; empty = none seen yet). `changes` goes up
// whenever it changed. SetSkin puts back the one saved by the HUD (shown before the game sends one).
const std::vector<uint8_t>& GetSkin(uint32_t& width, uint32_t& height, uint32_t& changes);
void SetSkin(std::vector<uint8_t> rgba, uint32_t width, uint32_t height);
bool SkinHasNoPicture();   // the skin worn is a persona / own-model one (no classic picture to show)
// The Closet: asks the game to wear this skin (shown to everyone: it is sent to the server like a
// Dressing Room change). SkinRequestAnswer follows the last request until the game answers.
enum class SkinRequestState { None, NoGame, OldDll, Waiting, Sent, NoPlayer, Failed, Saved, Unsupported };
SkinRequestState RequestSkin(const std::vector<uint8_t>& rgba, uint32_t width, uint32_t height, bool slim, const std::string& name);
SkinRequestState SkinRequestAnswer();
SkinRequestState RequestCape(uint32_t id, const std::vector<uint8_t>& rgba);
uint32_t CapeChoice();
bool JavaChatSnapshot(bool enabled, MyClientJavaChat::Snapshot& out);
bool JavaChatReady();
int JavaChatJsonSupport(); // -1 unknown, 0 no JSON profile protocol, 1 supported
int JavaChatAvailability(); // -1 unknown/old DLL, 0 checked unavailable, 1 available
// Command Hotkeys: a line for the game's chat ('/...' = a command), sent by the DLL on its next tick.
// Busy = the last line has not been sent yet; ChatLineAnswer follows the last line written.
enum class ChatRequestState { None, NoGame, OldDll, Busy, Empty, Waiting, Sent, NoPlayer, Failed };
ChatRequestState SendChatLine(const std::string& utf8);
ChatRequestState ChatLineAnswer();
// Replay Mod: asks the DLL to take the game to the local replay server on 127.0.0.1:<port> (leaving a world first).
// OldDll / Busy / Failed: the HUD opens the minecraft:// link instead. Joining = the game was asked to connect.
enum class ReplayJoinState { None, NoGame, OldDll, Busy, Waiting, Joining, Failed };
ReplayJoinState RequestReplayJoin(uint16_t port);
ReplayJoinState ReplayJoinAnswer();
bool GetShulkers(MyClientShulker::Shared& out);
// Replay camera path for the DLL (ReplayCameraChannel.h). active = the camera follows the path now.
// timeAtMicros: when timeMs was taken (ReplayPlayer::Status::positionAtMicros).
void PublishReplayCamera(const std::vector<MyClientReplayCamera::Keyframe>& path, bool active, double timeMs, float speed, bool paused,
                         uint64_t timeAtMicros);
// The replay editor / export channel (ReplayVideoChannel.h), under its lock; false without a game.
bool ReplayVideo(const std::function<void(MyClientReplayVideo::Shared&)>& f);
// The shulker box under the mouse in an inventory / container screen (fresh within ~300 ms).
// `guiScale100`: the game's GUI scale x100 sent with the box, 0 = unknown.
bool GetShulkerHover(MyClientShulker::HoverBox& out, uint32_t* guiScale100 = nullptr);
// Item Counter (ItemCountChannel.h): tell the DLL the feature is on (every tick), read the counts while Alt is held.
void SetItemCounterWanted(bool on);
// Schematic: what the game shows (load 0 = nothing), sent while the module is on, and how far it is.
// Inventory HUD: asks the DLL for the 27 slots (while the module is on); false when it has none now.
void WantInventoryHud();
bool GetInventoryHud(MyClientInventoryHud::Slot (&out)[MyClientInventoryHud::Slots]);
void SetSchematic(const MyClientSchematic::Request& want);
bool GetSchematic(MyClientSchematic::Status& out);
// The right blocks by the file's palette number (empty: nothing known about `load`) and what the player carries, by item name.
bool GetSchematicCounts(std::uint32_t load, std::vector<std::uint32_t>& placed, std::map<std::string, std::uint32_t>& held);
bool GetItemCount(MyClientItemCount::Shared& out);
bool ItemCounterReady();   // the DLL has the Item Counter channel
bool GetTabList(MyClientTabList::Shared& out);
// Local camera for Chunk Border (fresh within ~250 ms): eye position, yaw/pitch degrees, vertical FOV degrees.
struct Camera { float x, y, z, yaw, pitch, fov; };
bool GetCamera(Camera& out);
MyClientFeatures::Armor GetArmor(unsigned slot);
// Item id in that armor slot ("diamond_helmet"; empty when the slot is empty or there is no fresh data).
std::string GetArmorItem(unsigned slot);
// Day Timer: the world's time of day in ticks (fresh within ~1.5 s, i.e. in a world that is ticking);
// moving = false when it has not changed for a few seconds (daylight cycle off, as on most minigame servers).
bool GetWorldClock(int32_t& time, bool& moving);
// Health Warning: your health in points (1 = half a heart), fresh with the clock; false = not in a world or an older DLL.
bool GetPlayerHealth(int& points);
// Debug Menu: the looked-at block, biome and light from the DLL (fresh with the clock). Strings are NUL-terminated.
bool GetDebug(MyClientFeatures::Debug& out);
// Block Details: the name / tags / tool of the block in GetDebug's lookBlock (false = none or an older DLL).
bool GetLook(MyClientFeatures::Look& out);
// Debug Menu: the GPU the game draws with (name UTF-8); false until the DLL has seen the game's first frame.
struct Gpu { std::string name; uint32_t directX, featureLevel, videoMb, vendor; uint64_t driver; };
bool GetGpu(Gpu& out);
// Folder of the running Minecraft.Windows.exe (its data\resource_packs hold the game's own textures).
std::wstring GameDirectory();
// Where the HUD reads the game's textures and .lang files: the game folder, or the DLL's copy when it is protected.
std::wstring GameTextureDirectory();
// Read after GameTextureDirectory() on the HUD thread.
uint64_t GameTextureRevision();
bool IsZoomApplied();
void SetZoomRequested(bool requested, uint32_t key = 'C', uint32_t factorX100 = 300);
bool IsZoomRequested();
bool IsFullbrightApplied();
bool IsFullbrightAvailable();
void SetFullbrightRequested(bool requested);
bool IsNametagApplied();
bool GetPingTarget(std::string& host, int& port);
bool GetHookRates(MyClientFeatures::Stats& rates);
bool GetOutlineEcho(bool& leaseFresh, unsigned int& rgb);
void SetTextures(bool on, unsigned int sequence);
void SetAutoRq(unsigned int mode);  // 0 = off, 1..10 = AutoRq.h mode
bool IsTexturesAvailable();
bool IsLiveTexturesAvailable();
bool FastScreensMissing();   // the DLL answers, and it cannot switch the game's screen animations (Fast Inventory by the pack)
bool GetTextureReloads(unsigned int& count);
bool IsNametagAvailable();
void SetNametagRequested(bool requested);
// Replay recorder (stage 1: raw packet log). The HUD asks for recording; the DLL reports what it writes.
struct ReplayStatus { uint64_t bytes; uint32_t packets, seconds; char path[264]; };
void SetReplayRequested(bool requested);
// Keep each session from joining (deleted unless recorded), so recording can be switched on mid-game.
void SetReplayBuffer(bool keep);
DWORD GamePid();   // the connected game process (0 = none)
void SetHitEffect(bool on, bool crit, bool magic);   // reserved bits 30 (crit sparks) / 31 (magic sparks)
void SetMotionBlur(bool on, uint32_t strength);       // Shared.motionBlur (strength 0 Low, 1 Normal, 2 High)
void SetTools(const MyClientFeatures::Tools& tools);  // Shared.tools: Auto Jump ... Paper Doll (PlayerTools.h)
const MyClientTools::HeldBack& ClicksHeldBack();         // CPS Limiter: how many clicks did not reach the game
uint32_t ToolsReady();                                // the Tools.flags bits this game build can do (0 = no answer yet)
bool GetEffects(MyClientFeatures::Effects& out);      // your potion effects, false outside a world
void SetBlockAnimation(bool on, int amount);         // Shared.blockAnimation (amount 0 Low, 1 Normal, 2 High)
int BlockAnimationState();   // 0 unknown (no world / DLL), 1 the placement hook is in, 2 not available in this game build
bool RequestToggleSound(uint32_t sound);   // toggle sound played inside the game (OBS records it); false: play it here
uint32_t RequestGameLanguage(const char* code);   // Game Language: asks the DLL to switch; the request's number (0: not sent)
std::string GameLanguageCurrent();            // the game's language code ("ja_JP"); empty when not known
int GameLanguageState();                      // MyClientGameLanguage::HudState: 0 unknown, 1 switchable, 2 not available, 3 last refused, 4 restart
void GameLanguageAnswer(uint32_t& appliedSeq, uint32_t& flags);   // the last request the DLL ran and its LangFailed (0 when not fresh)
void SetGameLanguageWatch(bool on);           // langWatch: the DLL reads the game's language only while this is on
void SetLeftHand(bool on);   // bit 24 of the autoRq field: the first-person held item drawn on the left
// Frame Generation: bits 27..31 of the autoRq field (multiplier 2/3, MyClientFeatures::FrameGenMethod, pacing).
void SetFrameGen(bool on, int multiplier, int method, bool pacing);
// What Frame Generation could add on this PC (FPS) and MyClientFeatures::FrameGenState; false when unknown.
bool GetFrameGen(float& addedFps, uint32_t& state);
// The pictures really shown per second while made-up frames are added (0 = none now: the game's own FPS is the real one).
uint32_t FrameGenRealFps();
void SetShulkerHover(bool on);   // bit 26 of the autoRq field: Shulker Preview's popup replaces the game's tooltip
void SetHudMenuOpen(bool open);   // bit 25 of the autoRq field: the HUD menu is open
// In a world with a game screen open (chat, inventory, pause, signs...); false when unknown (old DLL, no data).
bool IsGameMenuOpen();
int GameChatState(); // -1 unknown, 0 closed, 1 open
// Optimization > Render Distance: `chunks` (0 = leave the game alone); each new `counter` applies it once.
void SetRenderDistance(uint32_t chunks, uint32_t counter);
// Optimization: do not draw entities farther than `blocks` (0 = off, 8..128 in steps of 8); `players` hides far players too.
void SetEntityDistance(uint32_t blocks, bool players);
// Optimization: which kinds the entity distance hides, other actors' name tags hidden, and a separate distance for
// players (`playerBlocks`, 0 = players are always drawn).
// uncapFps: the game's FPS is not held to the refresh rate (Optimization on).
// `extras`: MyClientFeatures::EncodeOptimizeExtras (render-hook rows), ORed in as they are.
void SetOptimize(bool cullMobs, bool cullItems, bool cullMisc, bool hideNameTags, uint32_t playerBlocks, bool uncapFps, uint32_t extras = 0);
bool GetReplayStatus(ReplayStatus& out);   // false = the DLL reports nothing (not recording or old DLL)
void SetNickRequested(bool requested, const char* utf8Name);   // name shown above your own character
// filter: 1 players, 2 items, 4 entities, 8 mobs; look: the fields of Shared (FeatureData.h): hitboxRgb by kind, hitboxEye,
// hitboxLook, hitboxPeriodMs
struct HitboxLook { uint32_t colors[4] = {}, eye = 0, look = 0, periodMs = 0; };
void SetHitboxRequested(bool requested, uint32_t filter = 1, const HitboxLook& look = {});
bool IsOutlineAvailable();
bool IsOutlineRunning();
bool IsOutlineColored();
void SetOutlineRequested(bool requested, unsigned int rgb);
void SetPartyRequested(bool enabled, const std::vector<std::wstring>& tags);
const wchar_t* GetPartyStatusText();
}
