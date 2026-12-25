#include "game/GameOptions.h"
#include "game/PackRead.h"
#include "RepositoryVirtualPolicy.h"
#include "GameLanguage.h"
#include "WholeName.h"
#include "OriginMarks.h"
#include "CrashDiagnostics.h"
#include "TextureReloadPolicy.h"
#include "SelfCheck.h"
#include "FeatureAdapter.h"
#include "ToggleSound.h"
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#include "MouseGate.h"
#include "GameRva.h"
#include "VtableSibling.h"
#include "FullbrightEffect.h"
#include "Schematic.h"
#include "JavaChatAdapter.h"
#include "JavaChatPack.h"
#include "ResourceReloadCompletion.h"
#include "OwnHook.h"
#include "GameVersion.h"
#include "GameState.h"
#include "game/GameModeView.h"
#include "game/LevelRead.h"
#include "game/PartyNetwork.h"
#include "game/WorldMap.h"
#include "game/RouterView.h"
#include "game/RenderFields.h"
#include "game/GameCalls.h"
#include "game/NameTags.h"
#include "game/WorldTypes.h"
#include "game/DrawView.h"
#include "game/Inventory.h"
#include "game/PeerTypes.h"
#include "game/ScreenBinding.h"
#include "game/NbtRead.h"
#include "GameAccess.h"
#include "Log.h"
#include "FpsBenchmarkStage1.h"
#include "FeatureChannel.h"
#include "ReplayFormat.h"
#include <thread>
#include <set>
#include "ChatChannel.h"
#include "Profile.h"
#include "Compositor.h"
#include "CompositorGeometry.h"
#include "HitboxLook.h"
#include "HitboxWorld.h"
#include "GameSymbols.h"
#include "AutoRq.h"
#include "ComboCounter.h"
#include "ComboPackets.h"
#include "PartyAdapter.h"
#include "PlayerTools.h"
#include "ClientSlots.h"
#include "LitePack.h"
#include <random>
#include "LeftHand.h"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <map>
#include <variant>
#include <fstream>
#include <iterator>
#include <vector>
#include <new>
#include <cmath>
#include <cstring>
#include <string>
#include <memory>
#include <mutex>
#include <optional>
#include <type_traits>
#include "../ReplayCameraChannel.h"
#include "../ReplayVideoChannel.h"
#include "../ReplayEffects.h"
#include "../WallCulling.h"
#include "../PlayerTools.h"
#include "../ScreenAnimations.h"
#include "game/BlockInfo.h"
#include "VideoExport.h"
#include "RakNetAllow.h"
#include <algorithm>

// Game classes the HUD cost hooks only pass through (by reference).
class MinecraftUIFrameUpdateContext;
struct FrameRenderObject;
class MinecraftUIRenderContext;
class IClientInstance;
class UIControl;
class UIScene;
class TextureAtlas;

// Minecraft 1.26.45: the 26.51 SDK's ClientInstance::getOptions slot is not the options object there (the call
// into it jumped to address 0 and crashed the game). The ClientInstance call is now routed through
// ClientSlots, but the IOptionRegistry and Option virtual calls still need 1.26.45 verification.
namespace Calls = MyClientGame::Calls;   // the game's calls without the SDK (game/GameCalls.h)
namespace GameWorld = MyClientGame::World;   // the game's small world types (game/WorldTypes.h)
namespace Draw = MyClientGame::Draw;     // the renderer objects (game/DrawView.h)
// The game's classes MyClient only points at (leaving LeviLamina, unit 4d: FeatureAdapter.cpp stops needing their
// definitions part by part).
class DirectoryPackSource;
class IContentManager;
class IMinecraftGame;
class IResourcePackRepository;
class ISceneStack;
class LevelData;
class LevelRenderer;
class PackSourceFactory;
class RenderChunkCoordinator;
class RepositorySources;
class ResourceLoadManager;
class ResourcePackListener;
class ResourcePackManager;
class ResourcePackStack;
class ScreenContext;
class TextureAtlas;
struct FrameRenderObject;
struct LevelRenderPreRenderUpdateParameters;
struct NameTagRenderObjectCollection;
// Unit 4d-2 (replay camera to Left Hand)
class Actor;
class BaseActorRenderContext;
class Block;
class BlockPos;
class BlockSource;
class Dimension;
class GameMode;
class ItemInHandRenderer;
class ItemRenderCall;
class ItemStack;
class IVanillaRenderBlockActorComponent;
class Level;
class LocalPlayer;
class Matrix;
class Player;
class RenderChunkInstanced;
class RenderChunkShared;
class ShaderColor;
class TerrainMaterialVariationManager;
struct BaseSceneDirectionalLightRenderData;
struct ChunkRenderObjectCollection;
struct ViewRenderObject;
namespace mce {
class MaterialPtr;
class Mesh;
class MeshContext;
struct ClientTexture;
}  // namespace mce
namespace dragon {
struct RenderMetadata;
}  // namespace dragon
// Unit 4d-3 (replay join to the end)
class BaseLightData;
class IClientInstance;
class IntOption;
class IOptionRegistry;
class Item;
class ItemStackBase;
class Option;
namespace mce {
struct Image;
}  // namespace mce
enum class ResourcePackStackType : int;   // Level = 0 (tests/layout_check_game_calls.h)
// Hook stand-ins: a hook's `this` is the game object of the target's class, only passed on or compared; the hooks stand
// on these empty types instead of the SDK's classes (as in MyClientData.cpp).
struct MouseDeviceGate {};
struct MinecraftGameGate {};
struct RepositorySourcesGate {};
struct PackListenerGate {};
struct LevelRendererGate {};
struct ChunkCoordinatorGate {};
struct PackManagerGate {};
struct LevelRendererPlayerGate {};
struct GameRendererGate {};
struct TessellatorGate {};
struct ActorGate {};
struct ActorRenderDispatcherGate {};
struct LevelRendererCameraGate {};
struct BlockActorRenderDispatcherGate {};
struct GameModeGate {};
struct ItemInHandRendererGate {};
struct MeshGate {};
struct LightBuilderGate {};
struct ScreenControllerGate {};
struct BatchedPeerGate {};
struct LocalPeerGate {};
using MyClientGame::Calls::GameUnique;
constexpr bool kGameOptionsUsable = std::string_view(MYCLIENT_GAME_VERSION) != "1.26.45";
// 26.45.1 runs with the 26.51 headers. The title reload crashed there on 2026-11-26 because ClientInstance's
// getResourcePackRepository slot is one lower on 26.45.1 (ClientSlots.h): the call returned another object. The
// repository itself was checked against 26.51 (test107 logs, 2026-11-27): its slots 36 (refreshPacksAsync) and 37
// (requestReloadUserPacks) are the same functions, its sources stay at +0x58, but members from the pack source
// factory on are 0x18 lower, and MinecraftGame's slots are shifted too. So on 26.45.1 OriginX asks the repository to
// re-read the packs, but only when its table is the known one, and leaves out what still uses the unchecked parts:
// attaching the generated pack directory (PackSourceFactory), the settings screen refresh and the chat stack check.
constexpr bool kPackLayoutKnown = std::string_view(MYCLIENT_GAME_VERSION) != "1.26.45";
constexpr std::uintptr_t kRepositoryTable2645 = 0xE7BC230;   // 26.45.1's repository vtable (rva), test107 + 0x80
// The repository may be used: on 26.45.1 only when its vtable is the one the slots were checked against.
bool RepositoryUsable(IResourcePackRepository& repository)
{
    if constexpr (kPackLayoutKnown) return true;
    const auto image = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    const auto table = *reinterpret_cast<const std::uintptr_t*>(&repository) - image;
    static bool told = false;
    if (table != kRepositoryTable2645 && !told) {
        told = true;
        MyClientLog::Get().warn("Texture packs: repository table rva=0x{:X} is not the checked one; reload skipped", table);
    }
    return table == kRepositoryTable2645;
}

namespace {
std::atomic<bool> active{false};
std::mutex featureMutex;
MyClientFeatures::Channel channel;
MyClientFeatures::FrameRate frames;
bool nickHooked = false;
bool renderHooked = false, fovHooked = false, brightHooked = false, nametagHooked = false;
bool outlineHooked = false, tessColorHooked = false;
// Texture packs: MinecraftGame::_loadLastGlobalResourcePacksFromFile(bool) re-reads
// global_resource_packs.json and reloads the textures. The HUD rewrites that file, then bumps a counter.
using TextureReloadFn = void (*)(void* game, bool waitForUiReload);
TextureReloadFn textureReload = nullptr;
std::atomic<bool> textureReloadPending{false};
// The in-world apply is how a pack switch is applied in a world (2026-11-10, user: always, no switch). Its hooks sit on
// the world's render path, so they are installed when a switch is first applied in a world (EnsureLiveTextureHooks),
// not at start; liveTextureKnown = this game build is identified and the functions exist (reported to the HUD as
// FlagLiveTextures). Where it is not known, a switch made in a world is saved and applied at the title screen.
bool liveTextureReady = false, liveTextureKnown = false, liveDrawingComposited = false;
std::atomic<bool> liveTextureWanted{false};
std::atomic<bool> liveTextureLocalAllowed{false};
bool javaChatChecked = false, javaChatAvailable = false;
std::atomic<bool> liveTextureBusy{false};
std::atomic<LevelRenderer*> liveRendererHeld{nullptr};
// The render callbacks must never wait behind sampling/replay work holding featureMutex. Copy the
// zoom command once per frame; the timestamp preserves the same HUD lease on every subsequent read.
std::atomic<uint64_t> zoomCommandAt{0};
std::atomic<uint32_t> zoomCommandFields{0};
// What has to follow a reload while you are in a world (the game re-read the list, but blocks and animations
// kept their old look until the world was joined again). Counters come from hooks on the game's own reload steps.
std::atomic<uint32_t> statPacksChanged{0};
std::atomic<uint32_t> statPacksChangedInner{0};   // MinecraftGame::_onActiveResourcePacksChanged only     // MinecraftGame::onActiveResourcePacksChanged: the game reloads the packs
std::atomic<bool> atlasReloaded{false};        // MinecraftGame::_onTerrainAtlasReloaded: the block textures are new
std::atomic<uint32_t> terrainAtlasUpdates{0}, legacyAtlasSignals{0};
bool packsChangedHooked = false, atlasHooked = false, commonTerrainHooked = false;
std::atomic<uint32_t> hitboxFilterValue{0};       // bits 17..20 of command.reserved: 1 players, 2 items, 4 entities, 8 mobs
std::atomic<bool> hitboxRequestedValue{false};     // Hitbox: bit 16 of command.reserved (the low 16 bits are the zoom factor)
std::atomic<uint32_t> frameGenWide{0};             // Shared.frameGenMultiplier (x2..x10), refreshed once per frame
std::atomic<uint32_t> hitboxRgbValue[4] = {}, hitboxEyeValue{0}, hitboxLookValue{0}, hitboxPeriodValue{0};   // Shared's fields
// The actor of each hitbox of the last game tick and its position then (written at the tick, read every frame).
std::mutex hitboxActorsMutex;
std::vector<Actor*> hitboxActors;
std::vector<GameWorld::Vec3> hitboxActorPositions;
uint32_t hitboxBoxCount = 0;   // the first of them have a box in the Compositor's list
std::atomic<uint32_t> autoRqModeValue{0};          // 0 = off; refreshed once per frame from the HUD's command lease
// Render Distance: chunks to apply on the game thread (0 = nothing pending); counter state like textures.
std::atomic<uint32_t> renderDistancePending{0};
std::atomic<uint32_t> fpsLimitWanted{0};
std::atomic<bool> renderDistanceRestoreWanted{false};
int renderDistanceOriginal = -1;
int renderDistanceOriginalValue = -1;   // the setting's own value (blocks) before IntOption::set   // the player's own distance before Optimization changed it (-1 = not changed)
std::atomic<int> optimizationAuditMaster{-1};
uint32_t renderDistanceSeen = 0;
bool renderDistancePrimed = false;
std::atomic<uint32_t> statTextureReloads{0};
uint32_t textureSeen = 0;
bool texturePrimed = false;
std::atomic<bool> outlineWanted{false};             // refreshed once per frame from the HUD's command lease
std::atomic<uint32_t> outlineRgbValue{0x50B4FF};    // 0xRRGGBB chosen in the HUD
std::atomic<ULONGLONG> outlineRanAt{0}, outlineColoredAt{0};
thread_local bool insideOutline = false;
// Diagnostics: how often the game ran each hooked function (shown by the HUD).
std::atomic<uint32_t> statLightBuild{0}, statLightSplit{0}, statLightCreate{0}, statNameTag{0}, statNameTagLocal{0},
                      statOutline{0}, statTessColor{0};            // true only while the game runs its own outline code
// Replay recorder: every packet the game receives is appended to a .mcrec file while the HUD asks for it.
std::atomic<bool> replayWanted{false};             // bit 22 of command.reserved, refreshed once per frame
std::mutex replayMutex;
MyClientReplay::Writer replayWriter;
std::wstring replayPathW;
std::string replayPathUtf8;
uint64_t replayStartedAt = 0;
std::atomic<bool> replayOpen{false};
uint64_t replayWantedUntil = 0;                  // the command record is wiped on level exit; the request is sticky for 1.5 s
bool replayHooked = false;
bool replaySendHooked = false;
// Hit Effect: Java-style critical-hit particles on every hit, plus blue "enchanted hit" sparks with an
// enchanted weapon (bits 30 / 31 of command.reserved). Spawned in this client only.
std::atomic<bool> hitEffectCrit{false}, hitEffectMagic{false};   // Hit Effect: crit sparks / enchanted sparks, each on its own
std::atomic<uint32_t> motionBlurField{0};   // Motion Blur: MyClientMotionBlur::Encode, 0 while the lease is stale
std::atomic<uint32_t> blockAnimationField{0};   // Block Animation: MyClientFeatures::EncodeBlockAnimation, 0 while the lease is stale
bool hitHooked = false;
bool blockAnimationHooked = false;
// Game Language (docs/superpowers/specs/2026-11-28-game-language-design.md): a request taken from the channel under its
// lock (PublishFps) waits here for the game tick (TickGameLanguage); the game's language goes back the same way.
std::mutex gameLanguageMutex;
std::string gameLanguagePending, gameLanguageCurrent;
uint32_t gameLanguagePendingSeq = 0, gameLanguageAppliedSeq = 0;   // the request waiting / the last one carried out
bool gameLanguageFailed = false, gameLanguageWatch = false;       // watch: the HUD shows the language (module On or page open)
// Combo Counter (docs/superpowers/specs/2026-11-17-combo-counter-design.md): read from the packets the Replay hooks
// already see — the attack the client sends (InventoryTransaction / UseItemOnEntity / Attack) and the server's
// ActorEvent Hurt / SetActorMotion. Network-thread events; comboMutex serializes them (never taken with others held
// except featureMutex -> comboMutex in SampleClock).
std::mutex comboMutex;
MyClientCombo::Counter comboCounter;
uint64_t comboLocalId = 0;            // the local player's runtime id, from StartGame
uint32_t comboAttackPackets = 0;      // attacks read from sent packets (with comboMutex)
int comboHurtLogs = 0, comboHitLogs = 0;
std::atomic<uint32_t> comboAttackCalls{0};   // GameMode::attack calls, to notice when no attack packet is ever read
// Left Hand: the item in your first-person hand is mirrored to the left (bit 24 of command.autoRq).
std::atomic<bool> leftHandWanted{false};
// Shulker Preview: the HUD's popup replaces the game's tooltip over shulker boxes (bit 26 of command.autoRq).
std::atomic<bool> shulkerHoverWanted{false};
// The game's screens, for the HUD's G key (bit 25 of command.autoRq = the HUD menu is open) and published in
// stats.reserved (MyClientFeatures::GameScreenKnown / GameMenuOpen / GamePaused / GameWorldKnown / GameInWorld /
// GameTitleKnown / GameOnTitle).
std::atomic<bool> hudMenuWanted{false};
// The HUD menu flag counts as gone only after this long without a fresh command: with the usual 1 s lease a short
// stall of the HUD made the menu look closed, and the held lost focus then brought up the pause screen behind the
// open menu. Closing the menu still arrives at once (the HUD writes the cleared flag immediately).
constexpr uint64_t kHudMenuLeaseMs = 5000;
std::atomic<uint32_t> statMouseHeld{0};   // mouse moves kept from the game while the HUD menu was open (10 s total)
std::atomic<uint32_t> statRawHeld{0};     // ...and mouse moves not fed to the game's MouseDevice (GameInput)
std::atomic<uint32_t> gameScreenBits{0};
bool focusLostHooked = false;
// The game whose lost focus FocusLostHook held back while the HUD menu was open.
std::atomic<void*> heldFocusLost{nullptr};
// Frame Generation: bits 27..31 of command.autoRq as last read under a fresh lease (0 = off); the Compositor reads it.
std::atomic<uint32_t> frameGenField{0};
bool leftHandHooked = false;
bool objectHooked = false;   // ItemInHandRenderer::renderObject, which Schematic draws with
std::atomic<uint32_t> statLeftHand{0};
// Left Hand check (10 s totals, logged with the Perf line): item draws while it is on / of those in the
// first-person pass / matrix put back afterwards.
std::atomic<uint32_t> statLeftHandCalls{0}, statLeftHandFirst{0}, statLeftHandRestored{0}, statFirstPersonPasses{0};
std::atomic<uint32_t> statLeftHandOwn{0};   // item draws for your own player (any view)
// Your own player and whether the camera is first person, taken once a frame (UpdateLeftHandView): in first
// person your player is not drawn in the world, so an item drawn for it outside the UI is the one in your hand.
std::atomic<const void*> leftHandOwnPlayer{nullptr};
std::atomic<bool> leftHandFirstPersonView{false};
std::atomic<uint32_t> statFirstPersonMeshes{0};   // meshes drawn inside renderFirstPerson (Left Hand on)
// InGamePlayScreen::_renderItemInHand passes seen / mirrored (Left Hand on)
std::atomic<uint32_t> statItemInHandPasses{0}, statItemInHandMirrored{0};
// Join buffer: from each StartGame the session is written to a ".part" file even while not recording, so
// recording can be switched on mid-game and still has the world data the server sent at the start. Pressing
// record writes a mark and the file is kept (renamed to .mcrec); a session that is never recorded is deleted.
std::atomic<bool> replayBufferAllowed{false};    // bit 29 of command.reserved (the HUD's "Keep from join" option)
bool replayMarked = false;                        // the player pressed record in this session file
// In your own world (LocalNetworkPeer) and a world you host, the server's end of the connection passes the same
// hooks: only the client's end is recorded (ReplayFormat.h ConnectionFilter), and the Login (sign-in tokens) never.
MyClientReplay::ConnectionFilter replayConnection;
bool replaySawStartGame = false;                  // this session file already holds a StartGame
uint32_t replayChunkPackets = 0;                  // LevelChunk / SubChunk received in this session file (for the log)
uint64_t replayMarkedAt = 0;
std::wstring replayPartW;                         // the session file while it is being written
constexpr uint64_t kReplayBufferMax = 512ull << 20;   // an unrecorded buffer larger than this is dropped
// Entity render distance (Optimization): refreshed once per frame; the per-actor hooks only read it.
// cullRange2 == 0 means off. cullLocal is compared with the rendered actor, never dereferenced there.
std::atomic<float> cullRange2{0.f}, cullX{0.f}, cullY{0.f}, cullZ{0.f};
std::atomic<const void*> cullLocal{nullptr};
std::atomic<bool> cullPlayers{false};
// Optimization extras (Shared.optimize): which kinds the range above hides, the players' own range (0 = never)
// and "hide other actors' name tags".
std::atomic<uint32_t> cullKinds{0};
std::atomic<float> cullPlayerRange2{0.f};
std::atomic<bool> hideNameTagsWanted{false};
std::atomic<bool> uncapFpsWanted{false};   // Optimization is ON: the game's V-Sync OFF goes uncapped (PresentPolicy.h)
std::atomic<uint32_t> statCulled{0};
bool cullHooked = false;
// Optimization rows that need render hooks (Shared.optimize bits 10..20, DecodeOptimizeExtras), refreshed once per
// frame like the entity distance: sub-chunk rows kept above/below the camera (0 = all), block entities farther than
// this from the player (0 = off), the sky itself, actors behind the camera.
std::atomic<uint32_t> verticalRowsWanted{0};
std::atomic<float> blockEntityRange2{0.f};
std::atomic<bool> noSkyWanted{false}, cullBehindWanted{false}, noCloudsWanted{false};
std::atomic<bool> fastScreensWanted{false}, fastScreensUsable{true};   // Fast Inventory; not usable = the setting was not found here
std::atomic<bool> cullWallsWanted{false}, cullWallPlayersWanted{false};   // actors behind walls (bits 25, 26)
std::atomic<uint32_t> statChunksSkipped{0}, statBlockEntitiesSkipped{0}, statSkySkipped{0}, statBehindSkipped{0};
std::atomic<uint32_t> statWallSkipped{0};
bool queueChunkHooked = false, blockActorHooked = false, skyHooked = false;
float cameraForward[3] = {};                       // render thread: view direction of the last captured frame
bool cameraForwardKnown = false;
std::atomic<bool> nickWanted{false};               // Nick on (bit 21 of command.reserved)
std::atomic<char> localTagColor{0};                // colour of the local player's REAL name tag, seen by the Nick hook
std::string nickName;                              // written only by the per-frame hook, read by the name hook (same thread)
std::atomic<uint64_t> renderedFrames{0};           // frames counted by the frame hook
std::atomic<uint32_t> statSetupCamera{0}, statCameraCaptures{0}, statNameTagLists{0};
std::atomic<bool> nameLogoWidenedLogged{false};     // report the first native width adjustment
float lastCameraPos[3] = {};                       // render thread: camera position of the last captured frame
std::mutex realNameMutex;
std::string localRealName;                         // the local player's own name tag text (before Nick), for the name tag list
std::atomic<bool> nametagWanted{false};            // refreshed once per frame from the HUD's command lease

// Your own name tag (Nametag, and Nick which renames it): LevelRendererPlayer::extractNameTags skips the camera's
// own player before any check (26.51: "cmp r12,rbx / je next"; 26.60: "cmp [rbp+B8],rbx / je next"), so the
// canShowNameTag hook never sees it (r57-test12: Nametag and Nick did nothing). While Nametag or Nick is on, that one
// short jump is replaced by a 2-byte no-op (66 90); it is put back when both are off. Found in the stored game
// images (Release game-dumps); per exe build, with the bytes around it compared first.
struct OwnTagSkip { uint32_t timestamp, rva; uint8_t before[7]; uint8_t beforeLength; uint8_t jump[2]; };
constexpr OwnTagSkip kOwnTagSkip[] = {
    {0x6AA482FDu, 0x46B3134u, {0x4C,0x39,0xE3}, 3, {0x74,0xDA}},
    {0x6AD79EE4u, 0x5397AB3u, {0x48,0x3B,0x9D,0xB8,0x00,0x00,0x00}, 7, {0x74,0xDB}},
    // 2026-11-29 (author, 26.62.1: no own name tag; "own-tag skip ... unknown on this build"). The same 36 bytes around
    // the jump as 26.60.5 / 26.51.1, once each, inside each build's extractNameTags (GameRvaTable NameTagsHook).
    {0x6AEA437Eu, 0x5397E23u, {0x48,0x3B,0x9D,0xB8,0x00,0x00,0x00}, 7, {0x74,0xDB}},   // 26.62.1
    {0x6A8378BAu, 0x318F4E4u, {0x4C,0x39,0xE3}, 3, {0x74,0xDA}},                        // 26.45.1
    // 2026-12-09: 26.70.3's extractNameTags (0x5D2DD30) has the same compare and short jump, found by disassembly.
    {0x6AFF85C6u, 0x5D2E0A4u, {0x48,0x3B,0x9D,0xB8,0x00,0x00,0x00}, 7, {0x74,0xDA}},   // 26.70.3
};
bool SetOwnTagPatch(bool on)
{
    static int state = -1;   // -1 unknown/unavailable, 0 original, 1 patched
    static uint8_t* site = nullptr;
    static const OwnTagSkip* row = nullptr;
    static bool looked = false;
    if (!looked) {
        looked = true;
        const auto module = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(module + reinterpret_cast<const IMAGE_DOS_HEADER*>(module)->e_lfanew);
        for (auto const& candidate : kOwnTagSkip)
            if (candidate.timestamp == nt->FileHeader.TimeDateStamp) row = &candidate;
        if (row) {
            uint8_t* at = module + row->rva;
            if (std::memcmp(at - row->beforeLength, row->before, row->beforeLength) == 0 && std::memcmp(at, row->jump, 2) == 0) {
                site = at; state = 0;
            }
        }
        MyClientLog::Get().info("Name tags: own-tag skip in extractNameTags {}", site ? "found" : row ? "not found (bytes differ)" : "unknown on this build");
    }
    if (state < 0) return false;
    if (int(on) == state) return true;
    const uint8_t noop[2] = {0x66, 0x90};
    DWORD old = 0;
    if (!VirtualProtect(site, 2, PAGE_EXECUTE_READWRITE, &old)) return true;
    std::memcpy(site, on ? noop : row->jump, 2);
    VirtualProtect(site, 2, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 2);
    state = on ? 1 : 0;
    MyClientLog::Get().info("Name tags: your own tag is {} the game's list", on ? "added to" : "left out of");
    return true;
}
// The actors extractNameTags walks: LevelRendererPlayer keeps two arrays side by side, the actor
// pointers (begin/end at +0x1D8/+0x1E0) and a matching array (+0x1F0/+0x1F8); the loop ends when both are at
// their ends. Actors that left the world are removed from them only inside LevelRenderer::preRenderUpdate
// (26.51 0x46AB7C0, reached from preRenderUpdate 0x47F49A0), which the live texture apply holds. On a server
// (Hive) players leave during the hold, the list keeps a freed actor and extractNameTags reads it: the r57-test22
// crash dump (26.51, 0x46B3139 `mov rax,[rbx]`, rbx the last entry with a garbage vtable). The offsets are read
// in the loop setup of each build, checked byte for byte before use.
struct NameTagActorList { uint32_t timestamp, rva; uint8_t load[7]; };
constexpr NameTagActorList kNameTagActorList[] = {
    {0x6AA482FDu, 0x46B30BDu, {0x4C,0x8B,0xA8,0xD8,0x01,0x00,0x00}},   // mov r13,[rax+0x1D8]
    {0x6AD79EE4u, 0x5397A38u, {0x48,0x8B,0xB0,0xD8,0x01,0x00,0x00}},   // mov rsi,[rax+0x1D8]
    // 2026-12-04: 26.62.1 had no row, so the list was not emptied and a live apply with other players in the world
    // read a removed player (crash dump: 0x5397E28 `mov rax,[rax+0xF8]` on a null vtable, the same loop). The row is
    // taken from that dump's code bytes, which match 26.60.5's loop byte for byte. 26.45.1 had none either (its image).
    {0x6AEA437Eu, 0x5397DA8u, {0x48,0x8B,0xB0,0xD8,0x01,0x00,0x00}},   // 26.62.1: mov rsi,[rax+0x1D8]
    {0x6A8378BAu, 0x318F45Du, {0x4C,0x8B,0xA8,0xD8,0x01,0x00,0x00}},   // 26.45.1: mov r13,[rax+0x1D8]
    {0x6AFF85C6u, 0x5D2E021u, {0x4C,0x8B,0xA1,0xD8,0x01,0x00,0x00}},   // 26.70.3: mov r12,[rcx+0x1D8] (+0x1E0 next)
    // 26.71.1: the same 48 bytes as 26.70.3's loop setup, found once in its image (2026-12-19). Without the row a
    // switch in a world was held for the title screen.
    {0x6B1C57C1u, 0x5D534D1u, {0x4C,0x8B,0xA1,0xD8,0x01,0x00,0x00}},   // 26.71.1: mov r12,[rcx+0x1D8]
};
constexpr size_t kNameTagActorsBegin = 0x1D8;   // qwords: [0] +0x1D8 begin, [1] +0x1E0 end, [3] +0x1F0 second, [4] +0x1F8 its end
bool NameTagActorListKnown()
{
    static int known = -1;
    if (known < 0) {
        known = 0;
        const auto module = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(module + reinterpret_cast<const IMAGE_DOS_HEADER*>(module)->e_lfanew);
        for (auto const& row : kNameTagActorList)
            if (row.timestamp == nt->FileHeader.TimeDateStamp && std::memcmp(module + row.rva, row.load, sizeof row.load) == 0) known = 1;
        MyClientLog::Get().info("Name tags: actor list during a live texture apply {}", known ? "is emptied for the call" : "unknown on this build");
    }
    return known == 1;
}
std::atomic<uint64_t> nameTagsHeldCalls{0};
// r57-test27: the per-call emptying covered extractNameTags only; another frame-extraction loop over the same list
// (26.51 0x46AF575, a virtual call on each actor) read a freed actor in the same way. The list is now shown empty
// for the whole live apply, from the moment the pre-render update is held until it runs again.
std::atomic<void*> nameTagsPlayerSeen{nullptr};    // the LevelRendererPlayer extractNameTags was last called on
struct ActorListHold { uint64_t* fields = nullptr; uint64_t end = 0, end2 = 0; } actorListHold;
void HoldActorList()
{
    void* player = nameTagsPlayerSeen.load();
    if (actorListHold.fields || !player || !NameTagActorListKnown()) {
        MyClientLog::Get().info("Name tags: actor list for the live apply not emptied (player known={})", player != nullptr);
        return;
    }
    auto* fields = reinterpret_cast<uint64_t*>(static_cast<uint8_t*>(player) + kNameTagActorsBegin);
    actorListHold = {fields, fields[1], fields[4]};
    fields[1] = fields[0];
    fields[4] = fields[3];
    MyClientLog::Get().info("Name tags: actor list shown empty for the whole live apply");
}
void ReleaseActorList()
{
    if (!actorListHold.fields) return;
    actorListHold.fields[1] = actorListHold.end;
    actorListHold.fields[4] = actorListHold.end2;
    actorListHold = {};
    MyClientLog::Get().info("Name tags: actor list put back after the live apply");
}
std::atomic<ULONGLONG> nametagAppliedAt{0};        // last time the hook really answered for the local player

// Full Bright: the light-map builders read BaseLightData::mNightvisionActive/Scale (the game's
// own night-vision state). While the HUD lease is fresh we present night vision to the builder
// for that single call and restore the original values afterwards, so no game state, effect or
// options file is changed. Declarations verified against the pinned SDK headers
// (BaseLightTextureImageBuilder::$buildImage / $buildImageSplit). If a hook cannot be
// installed, only Full Bright is reported UNAVAILABLE; Zoom, FPS and armor keep working.
// Not hooked: TheEndLightTextureImageBuilder overrides buildImage (MCNAPI, no exported symbol),
// so Full Bright does not apply in The End.

// One bit per optional game hook (see FeatureData.h): bit 1 Full Bright, bit 2 Nametag.
uint32_t AvailabilityBits()
{
    return MyClientFeatures::WithFlag(
        MyClientFeatures::WithFlag(0u, MyClientFeatures::FlagFullbright, brightHooked),
        MyClientFeatures::FlagNametag, nametagHooked)
        | (outlineHooked ? MyClientFeatures::FlagOutline : 0u)
        | (textureReload ? MyClientFeatures::FlagTextures : 0u)
        | (liveTextureKnown && liveTextureLocalAllowed.load() ? MyClientFeatures::FlagLiveTextures : 0u)
        | (kGameOptionsUsable && fastScreensUsable.load() ? MyClientFeatures::FlagFastScreens : 0u)
        | (javaChatChecked ? MyClientFeatures::FlagJavaChatChecked : 0u)
        | (javaChatAvailable ? MyClientFeatures::FlagJavaChatAvailable : 0u)
        | (javaChatChecked ? MyClientFeatures::FlagJavaChatJson : 0u);
}

// Every Reset() wipes telemetry, so re-stamp what must survive it.
void ResetChannel()
{
    channel.Reset(GetCurrentProcessId());
    channel.Data()->telemetry.fullbrightAvailable = AvailabilityBits();
}
using DamageFn = short (*)(ItemStackBase const*);
DamageFn damageValue = nullptr;

void UpdateReplay(bool wanted, MyClientFeatures::Shared& shared, uint64_t now);   // defined below

void PublishFps()
{
    // Connected server (for the HUD's Ping): looked up at most every 2 s, outside the feature lock.
    static ULONGLONG lastServerLookup = 0;   // render thread only
    std::string serverHost;
    uint32_t serverPort = 0, serverTransport = 1;
    bool serverLookedUp = false;
    const auto lookupNow = GetTickCount64();
    if (active.load() && lookupNow - lastServerLookup >= 2000) {
        lastServerLookup = lookupNow;
        serverLookedUp = true;
        const bool found = MyClientGame::CurrentServer(serverHost, serverPort, serverTransport);
        // Ping diagnostics (2026-11-19: Hive from the featured list showed "Waiting (join a server)"): what the game
        // reported, once per change. The HUD pings transport 0 (RakNet) and 4 (NetherNet) with a host and a port.
        {
            static std::string lastLogged = "unset";
            const std::string seen = found ? fmt::format("host='{}' port={} transport={}", serverHost, serverPort, serverTransport)
                                           : std::string("no connection info");
            if (seen != lastLogged) {
                MyClientLog::Get().info("Ping target: {} (connection readable={})", seen, MyClientGame::CanReadConnection());
                lastLogged = seen;
            }
        }
        if (!found) {
            serverHost.clear(); serverPort = 0; serverTransport = 1;
        }
    }
    const auto now = GetTickCount64();
    frames.Frame(now);
    std::unique_lock guard(featureMutex, std::try_to_lock);
    if (!guard.owns_lock() || !active.load()) return;
    if (!channel.Data() || !channel.Lock()) return;
    if (!MyClientFeatures::Valid(*channel.Data(), GetCurrentProcessId())) ResetChannel();
    {
        const auto& command = channel.Data()->command;
        const auto key = command.key > 0 && command.key < 255 ? command.key : 0u;
        zoomCommandFields.store((command.reserved & 0xFFFFu) | (key << 16) |
                                (command.zoom == 1 ? 0x01000000u : 0u), std::memory_order_relaxed);
        zoomCommandAt.store(command.at, std::memory_order_release);
    }
    auto& data = channel.Data()->telemetry;
    data.fullbrightAvailable = AvailabilityBits();
    data.fpsAt = 0; data.fps = 0;
    frames.Read(now, data.fps, data.fpsAt);
    MyClientCompositor::FrameGenStatus(channel.Data()->presentedFps, channel.Data()->frameGen);
    if (MyClientCompositor::Gpu gpu{}; MyClientCompositor::GpuInfo(gpu)) {   // Debug Menu
        auto& shared = *channel.Data();
        std::memcpy(shared.gpuName, gpu.name, sizeof(shared.gpuName));
        shared.gpuName[sizeof(shared.gpuName) - 1] = 0;
        shared.gpuDirectX = gpu.directX; shared.gpuFeatureLevel = gpu.featureLevel; shared.gpuVideoMb = gpu.videoMb;
        shared.gpuVendor = gpu.vendor; shared.gpuDriver = gpu.driver;
    }
    // Name tag: the lease is read here (once per frame) so the per-actor hook stays lock-free.
    const bool wantNametag = MyClientFeatures::WantsNametag(channel.Data()->command, now);
    {
        const bool nick = MyClientFeatures::Fresh(channel.Data()->command.at, now, MyClientFeatures::CommandLeaseMs * 4) &&
                          ((channel.Data()->command.reserved >> 21) & 1u) != 0 && channel.Data()->nick[0] != 0;
        if (nick) { channel.Data()->nick[31] = 0; nickName = channel.Data()->nick; }
        nickWanted.store(nick);
    }
    nametagWanted.store(wantNametag || nickWanted.load());
    {
        const bool replay = MyClientFeatures::Fresh(channel.Data()->command.at, now, MyClientFeatures::CommandLeaseMs * 4) &&
                            ((channel.Data()->command.reserved >> 22) & 1u) != 0;
        if (replay) replayWantedUntil = now + 1500;
        {
            const bool fresh = MyClientFeatures::Fresh(channel.Data()->command.at, now, MyClientFeatures::CommandLeaseMs * 4);
            hitEffectCrit.store(fresh && ((channel.Data()->command.reserved >> 30) & 1u) != 0);
            hitEffectMagic.store(fresh && ((channel.Data()->command.reserved >> 31) & 1u) != 0);
            blockAnimationField.store(fresh ? channel.Data()->blockAnimation : 0u);
            motionBlurField.store(fresh ? channel.Data()->motionBlur : 0u);
            MyClientTools::Request(channel.Data()->tools, fresh);
            MyClientTools::Publish(channel.Data()->effects, now);
            MyClientSchematicView::Poll(now);
        }
        {
            auto& shared = *channel.Data();
            std::lock_guard languageGuard(gameLanguageMutex);
            std::string code;
            if (MyClientGameLanguage::TakeRequest(shared.langRequest, shared.langRequestSeq, shared.langDoneSeq, code)) {
                gameLanguagePending = code.empty() ? std::string("-") : code;   // "-": refused on the tick, like any unknown code
                gameLanguagePendingSeq = shared.langDoneSeq;   // a newer request taken before the tick replaces it: the last wins
            }
            gameLanguageWatch = MyClientFeatures::Fresh(shared.command.at, now, MyClientFeatures::CommandLeaseMs * 4) && shared.langWatch != 0;
            MyClientGameLanguage::CopyCode(shared.langCurrent, gameLanguageCurrent);
            shared.langAppliedSeq = gameLanguageAppliedSeq;
            {   // Toggle sound: played here so OBS records it with the game's audio (FeatureData.h toggleSound).
                static uint32_t lastSound = shared.toggleSound;   // what was there before this DLL started is not replayed
                const uint32_t sound = shared.toggleSound;
                if ((sound >> 4) != (lastSound >> 4)) {
                    lastSound = sound;
                    const uint32_t id = sound & 0xFu;
                    const unsigned char* wav = id == MyClientFeatures::ToggleSoundCustom ? kToggleWavCustom
                                             : id == MyClientFeatures::ToggleSoundOff ? kToggleWavOff
                                             : id == MyClientFeatures::ToggleSoundOn ? kToggleWavOn : nullptr;
                    if (wav) PlaySoundW(reinterpret_cast<LPCWSTR>(wav), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
                }
            }
            shared.langFlags = (kGameOptionsUsable ? MyClientFeatures::LangSwitchable : 0u) | (gameLanguageFailed ? MyClientFeatures::LangFailed : 0u);
        }
        // The HUD's "keep from join" bit. A HUD that misses a few writes (busy while a world loads) does not drop the
        // buffer: that lost the world's start, and a recording begun later had no StartGame (2026-12-01, test144: own
        // world, "This recording has no world data"). Only a HUD silent for 10 s counts as gone.
        {
            const auto& command = channel.Data()->command;
            if (MyClientFeatures::Fresh(command.at, now, MyClientFeatures::CommandLeaseMs * 4))
                replayBufferAllowed.store(((command.reserved >> 29) & 1u) != 0);
            else if (!MyClientFeatures::Fresh(command.at, now, 10000))
                replayBufferAllowed.store(false);
        }
        const bool keep = now < replayWantedUntil;
        replayWanted.store(keep);
        UpdateReplay(keep, *channel.Data(), now);
    }
    const auto appliedAt = nametagAppliedAt.load();
    const bool appliedNow = wantNametag && appliedAt != 0 && appliedAt <= now && now - appliedAt < 1000;
    data.fullbrightActive = MyClientFeatures::WithFlag(data.fullbrightActive, MyClientFeatures::FlagNametag, appliedNow);
    // Texture packs: one request per change of the HUD's counter (never on the first sight of it).
    liveTextureWanted.store(MyClientFeatures::WantsLiveTextures(channel.Data()->command, now) || liveTextureKnown, std::memory_order_relaxed);
    if (MyClientFeatures::TextureReloadRequested(channel.Data()->command, now, textureSeen, texturePrimed)) {
        textureReloadPending.store(true);
        // When Done was pressed, to line up with the FPS in the log (2026-11-03: the game ran at 10 FPS for minutes).
        MyClientLog::Get().info("Texture packs: the HUD asked for a reload (Done).");
    }
    {
        const bool fresh = MyClientFeatures::Fresh(channel.Data()->command.at, now, MyClientFeatures::CommandLeaseMs * 4);
        const uint32_t field = channel.Data()->command.autoRq;
        autoRqModeValue.store(fresh ? MyClientFeatures::AutoRqModeOf(field) : 0u);
        leftHandWanted.store(fresh && MyClientFeatures::LeftHandOf(field));
        shulkerHoverWanted.store(fresh && MyClientFeatures::ShulkerHoverOf(field));
        {
            // A longer lease of its own (kHudMenuLeaseMs); log when the HUD stops refreshing an open menu.
            const bool menuFlag = MyClientFeatures::HudMenuOf(field);
            const bool menuFresh = MyClientFeatures::Fresh(channel.Data()->command.at, now, kHudMenuLeaseMs);
            static bool staleLogged = false;
            const uint64_t age = now >= channel.Data()->command.at ? now - channel.Data()->command.at : 0;
            if (menuFlag && hudMenuWanted.load() && age > MyClientFeatures::CommandLeaseMs * 4 && !staleLogged) {
                staleLogged = true;
                MyClientLog::Get().warn("HUD menu: no command from the HUD for {} ms (still treated as open).", age);
            }
            if (age <= MyClientFeatures::CommandLeaseMs) staleLogged = false;
            hudMenuWanted.store(menuFresh && menuFlag);
        }
        frameGenField.store(fresh ? (field & 0xF8000000u) : 0u);
        // Render Distance: one request per change of the HUD's counter (never on the first sight of it).
        if (fresh) {
            const uint32_t counter = MyClientFeatures::RenderCounterOf(field);
            const uint32_t chunks = MyClientFeatures::RenderChunksOf(field);
            if (!renderDistancePrimed) { renderDistancePrimed = true; renderDistanceSeen = counter; }
            else if (counter != renderDistanceSeen) {
                renderDistanceSeen = counter;
                if (chunks) renderDistancePending.store(chunks);
            }
            // r57-test28/29 logs: Optimization was already ON when the game started, so the HUD's counter never
            // changed ("requested=4 counter=0") and the distance was never applied. Apply it once in every world
            // the local player enters, and give the player's own distance back when the request goes away (OFF).
            static void* worldPlayer = nullptr;
            static uint32_t lastChunks = 0;
            void* player = nullptr;
            try { if (const auto client = MyClientGame::Client()) player = Calls::LocalPlayerOf(*client); } catch (...) {}
            if (player && player != worldPlayer && chunks) renderDistancePending.store(chunks);
            worldPlayer = player;
            if (lastChunks && !chunks) renderDistanceRestoreWanted.store(true);
            lastChunks = chunks;
        }
    }
    hitboxFilterValue.store(MyClientFeatures::Fresh(channel.Data()->command.at, now, MyClientFeatures::CommandLeaseMs * 4) ? ((channel.Data()->command.reserved >> 17) & 0xFu) : 0u);
    hitboxRequestedValue.store(MyClientFeatures::Fresh(channel.Data()->command.at, now, MyClientFeatures::CommandLeaseMs * 4) && ((channel.Data()->command.reserved >> 16) & 1u) != 0);
    for (uint32_t k = 0; k < 4; k++)
        hitboxRgbValue[k].store(channel.Data()->hitboxRgb[k], std::memory_order_relaxed);
    hitboxEyeValue.store(channel.Data()->hitboxEye, std::memory_order_relaxed);
    hitboxLookValue.store(channel.Data()->hitboxLook, std::memory_order_relaxed);
    hitboxPeriodValue.store(channel.Data()->hitboxPeriodMs, std::memory_order_relaxed);
    {
        // Entity render distance: the local player's position is taken once here for every actor this frame.
        const bool fresh = MyClientFeatures::Fresh(channel.Data()->command.at, now, MyClientFeatures::CommandLeaseMs * 4);
        const uint32_t range = fresh ? MyClientFeatures::EntityDistanceBlocks(channel.Data()->command.reserved) : 0u;
        const uint32_t optimize = fresh ? channel.Data()->optimize : 0u;
        // The current HUD writes its Optimization master into the existing legacy bit; no new command/ABI.
        static int lastOptimizationFlag = -1;
        const int optimizationFlag = (optimize & MyClientFeatures::UncapFpsBit) ? 1 : 0;
        optimizationAuditMaster.store(fresh ? optimizationFlag : -1);
        if (lastOptimizationFlag != optimizationFlag) {
            lastOptimizationFlag = optimizationFlag;
            try { if (const auto client = kGameOptionsUsable ? MyClientGame::Client() : nullptr)
                MyClientLog::Get().info("Render Distance audit: HUD Optimization flag={} fresh={} setting={} chunks; requested={} chunks counter={}",
                    optimizationFlag, fresh, MyClientGame::GameOptions::ViewDistance(MyClientGame::getOptions(*client)),
                    MyClientFeatures::RenderChunksOf(channel.Data()->command.autoRq),
                    MyClientFeatures::RenderCounterOf(channel.Data()->command.autoRq));
            } catch (...) {}
        }
        // Per-item release audit; these are requests to stop overrides, not proof of a changed world radius.
        const auto releaseExtras = MyClientFeatures::DecodeOptimizeExtras(optimize);
        static uint32_t previous[11]{};
        const uint32_t current[11] = {range, MyClientFeatures::PlayerDistanceBlocks(optimize), releaseExtras.verticalRows,
            releaseExtras.blockEntityBlocks, uint32_t(releaseExtras.noSky), uint32_t(releaseExtras.cullBehind),
            uint32_t((optimize & MyClientFeatures::HideNameTagsBit) != 0),
            uint32_t((optimize & MyClientFeatures::UncapFpsBit) != 0), uint32_t(releaseExtras.noClouds),
            uint32_t(releaseExtras.cullWalls), uint32_t(releaseExtras.cullWallPlayers)};
        const char* labels[11] = {"entity distance", "player distance", "vertical rows", "block entity distance",
            "sky", "behind-camera culling", "name tags", "FPS limit", "clouds", "wall culling", "wall culling of players"};
        for (size_t i = 0; i < 11; ++i) {
            if (previous[i] && !current[i]) MyClientLog::Get().info("Optimization: {} override released; native behavior requested", labels[i]);
            previous[i] = current[i];
        }
        frameGenWide.store(fresh ? channel.Data()->frameGenMultiplier : 0u);
        const uint32_t playerRange = MyClientFeatures::PlayerDistanceBlocks(optimize);
        float range2 = 0.f, playerRange2 = 0.f;
        try {
            const auto client = MyClientGame::Client();
            const auto extras = MyClientFeatures::DecodeOptimizeExtras(optimize);
            auto* local = (range || playerRange || extras.blockEntityBlocks || extras.cullBehind) && client ? Calls::LocalPlayerOf(*client) : nullptr;
            if (local) {
                const Actor& actor = MyClientGame::World::AsActor(MyClientGame::World::AsPlayer(*local));
                MyClientGame::WorldMap::Position pos{};   // Actor::getPosition (zero when the actor has none)
                MyClientGame::WorldMap::ActorPosition(actor, pos);
                cullX.store(pos.x); cullY.store(pos.y); cullZ.store(pos.z);
                cullLocal.store(&actor);
                range2 = static_cast<float>(range) * static_cast<float>(range);
                playerRange2 = static_cast<float>(playerRange) * static_cast<float>(playerRange);
            }
        } catch (...) { range2 = 0.f; playerRange2 = 0.f; }
        cullPlayers.store(fresh && MyClientFeatures::EntityDistancePlayers(channel.Data()->command.reserved));
        cullKinds.store(optimize & (MyClientFeatures::CullMobsBit | MyClientFeatures::CullItemsBit | MyClientFeatures::CullMiscBit));
        cullPlayerRange2.store(playerRange2);
        hideNameTagsWanted.store((optimize & MyClientFeatures::HideNameTagsBit) != 0);
        uncapFpsWanted.store((optimize & MyClientFeatures::UncapFpsBit) != 0);
        {
            const uint32_t code = MyClientFeatures::FpsLimitCodeOf(optimize);
            const uint32_t limit = MyClientFeatures::FpsLimitOf(code, MyClientCompositor::DisplayHz());
            if (limit != fpsLimitWanted.exchange(limit)) MyClientLog::Get().info("FPS limit: {}", limit ? std::to_string(limit) + " FPS" : std::string("none"));
        }
        cullRange2.store(range2);
        {
            const auto extras = MyClientFeatures::DecodeOptimizeExtras(optimize);
            verticalRowsWanted.store(extras.verticalRows, std::memory_order_relaxed);
            const float blocks = static_cast<float>(extras.blockEntityBlocks);
            // Needs the player's position above; without it the distance stays off this frame.
            blockEntityRange2.store(cullLocal.load(std::memory_order_relaxed) ? blocks * blocks : 0.f, std::memory_order_relaxed);
            noSkyWanted.store(extras.noSky, std::memory_order_relaxed);
            noCloudsWanted.store(extras.noClouds, std::memory_order_relaxed);
            fastScreensWanted.store(extras.fastScreens, std::memory_order_relaxed);
            cullBehindWanted.store(extras.cullBehind, std::memory_order_relaxed);
            cullWallsWanted.store(extras.cullWalls, std::memory_order_relaxed);
            cullWallPlayersWanted.store(extras.cullWalls && extras.cullWallPlayers, std::memory_order_relaxed);
        }
    }
    // Block Outline colour: same once-per-frame lease read, plus two status bits for the HUD.
    const bool wantOutline = MyClientFeatures::WantsOutline(channel.Data()->command, now);
    outlineWanted.store(wantOutline);
    outlineRgbValue.store(channel.Data()->command.outlineRgb & 0xFFFFFFu);
    const auto ranAt = outlineRanAt.load();
    const auto coloredAt = outlineColoredAt.load();
    data.fullbrightActive = MyClientFeatures::WithFlag(data.fullbrightActive, MyClientFeatures::FlagOutline,
        wantOutline && ranAt != 0 && ranAt <= now && now - ranAt < 1000);
    data.fullbrightActive = MyClientFeatures::WithFlag(data.fullbrightActive, MyClientFeatures::FlagOutlineColored,
        wantOutline && coloredAt != 0 && coloredAt <= now && now - coloredAt < 1000);
    channel.Data()->stats = MyClientFeatures::Stats{
        now,
        statLightBuild.load(std::memory_order_relaxed), statLightSplit.load(std::memory_order_relaxed),
        statLightCreate.load(std::memory_order_relaxed), statNameTag.load(std::memory_order_relaxed),
        statNameTagLocal.load(std::memory_order_relaxed), statOutline.load(std::memory_order_relaxed),
        statTessColor.load(std::memory_order_relaxed),
        (wantOutline ? 0x01000000u : 0u) | (outlineRgbValue.load(std::memory_order_relaxed) & 0xFFFFFFu),
        statTextureReloads.load(std::memory_order_relaxed), gameScreenBits.load(std::memory_order_relaxed)};
    if (serverLookedUp)
        MyClientFeatures::SetServer(channel.Data()->server, serverHost.c_str(), serverPort, serverTransport, now);
    channel.Unlock();
}

// The game's settings screen (Global Resources) lists the packs from the resource content manager, which read
// global_resource_packs.json once and kept its own copy: after a switch from the HUD it still showed the old
// packs (and saved them back when it was left). Re-reading its sources makes it show the new list.
void RefreshPackScreens(IMinecraftGame& game)
{
    if constexpr (!kPackLayoutKnown) return;   // MinecraftGame's slots differ on 1.26.45 (unchecked there)
    IContentManager& content = Calls::ContentManager(game);
    if (!Calls::IsInitialized(content)) return;
    (void)Calls::ReloadSources(content, false);   // false: re-read only, never write the file the HUD just wrote
}

// In a world the game re-reads the list but keeps drawing with the packs it composed at the join (blocks
// included: nothing changed until a rejoin). Put the list into the global stack again and compose the full
// stack, as the game's own settings screen ends up doing.
// ResourcePackManager::setStack / _composeFullStack are not in the SDK's import library: found by name.
// ResourcePackManager::mFullStack exists only before 26.60 (-1 there: not known).
template <class Manager>
int FullStackSize(Manager const& manager)
{
    const auto* full = MyClientGame::PackRead::FullStack(manager);
    return full ? static_cast<int>(MyClientGame::PackRead::Entries(*full).size()) : -1;
}

void NoteSubpackIndices(const char* label, ResourcePackStack const* stack, MyClientLog::Logger& log)
{
    if (!stack) { log.info("Texture packs: {} stack is absent", label); return; }
    std::string indices;
    size_t count = 0;
    for (const auto& pack : MyClientGame::PackRead::Entries(*stack)) {
        if (count++ >= 128) { indices += ",..."; break; }
        if (!indices.empty()) indices += ',';
        indices += std::to_string(MyClientGame::PackRead::Subpack(pack));
    }
    log.info("Texture packs: {} stack subpack indices (priority order)=[{}]", label, indices);
}

// r57-test29 (B): after a live switch on Hive every server-pack picture went (custom blocks, item icons, the
// lobby's statues and sign) while vanilla stayed. Count each stack before and after the switch.
template <class Manager>
void NoteStackSizes(const char* when, Manager const& manager, MyClientLog::Logger& log)
{
    const auto size = [](ResourcePackStack const* stack) { return stack ? static_cast<int>(MyClientGame::PackRead::Entries(*stack).size()) : -1; };
    const int full = size(MyClientGame::PackRead::FullStack(manager));
    log.info("Texture diag: stacks {}: level={} global={} treatment={} baseGame={} full={} useGlobal={}", when,
             size(MyClientGame::PackRead::LevelStack(manager)), size(MyClientGame::PackRead::GlobalStack(manager)), size(MyClientGame::PackRead::TreatmentStack(manager)),
             size(MyClientGame::PackRead::BaseGameStack(manager)), full, MyClientGame::PackRead::UseGlobal(manager));
}
template <class Manager>
void NoteFullSubpacks(Manager const& manager, MyClientLog::Logger& log)
{
    if constexpr (MyClientGame::PackRead::FullStackOffset[MyClientGame::ClientLayout::VersionIndex] != MyClientGame::PackRead::Absent)
        NoteSubpackIndices("full", MyClientGame::PackRead::FullStack(manager), log);
}

std::atomic<bool> skinRefreshWanted{false};

// Chunks keep the block textures they were built with: build them again with the new ones.
// BlockGraphics::reloadBlockTextures(ResourcePackManager&, Experiments const&): the table of where each block's
// pictures sit in the terrain atlas. After a switch in a world the atlas is new but this table was not (r57-test8/9:
// chunks rebuilt with the old positions, blocks drawn from the wrong parts of the new atlas). Not exported and not in
// LeviLamina's headers by address: found in the stored game images (Release game-dumps) as the smaller of the two
// functions that read "blocks.json" (the other, much larger, is initBlocks), called by the game with
// (pack manager, &levelData + offset). Per exe build; the first 24 bytes are compared before it is called.
struct BlockTextureReload { uint32_t timestamp, imageSize, rva; size_t experimentsOffset; uint8_t head[24]; };
constexpr BlockTextureReload kBlockTextureReload[] = {
    {0x6AA482FDu, 0x12C01000u, 0x601CBA0u, 0x158,
     {0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0x28,0x01,0x00,0x00,0x48,0x8D,0xAC,0x24,0x80}},
    {0x6AD79EE4u, 0u, 0x68037D0u, 0x160,
     {0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0x48,0x01,0x00,0x00,0x48,0x8D,0xAC,0x24,0x80}},
    // 26.62.1: the same function as 26.60's, moved (its caller at 0x92AE94 passes [client+0x228] and &levelData + 0x160).
    // Without this row a switch reloaded the atlas but not the table (2026-12-08: blocks drawn in blue and purple).
    {0x6AEA437Eu, 0x1383D000u, 0x68043D0u, 0x160,
     {0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0x48,0x01,0x00,0x00,0x48,0x8D,0xAC,0x24,0x80}},
    // 26.45.1 has no separate function (only initBlocks reads "blocks.json"): no row, the switch logs "unknown game build".
};
// r57-test26 diagnostics (B: Hive blocks drawn from the wrong part of the atlas after a live switch): who in the
// game calls the block texture table reload and the terrain atlas update, so OriginX's steps can be compared with
// the game's own on a server. Game frames only, as RVAs; nothing else is recorded.
std::string GameBacktrace()
{
    void* frames[24] = {};
    const USHORT count = RtlCaptureStackBackTrace(1, 24, frames, nullptr);
    const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    std::string out;
    int shown = 0;
    for (USHORT i = 0; i < count && shown < 10; ++i) {
        if (!MyClientHook::InGameImage(frames[i])) continue;
        char buf[24];
        std::snprintf(buf, sizeof buf, "%s0x%llX", shown ? "," : "", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(frames[i]) - base));
        out += buf;
        ++shown;
    }
    return out;
}
using BlockTexReloadFn = void (*)(ResourcePackManager&, const void*);
BlockTexReloadFn blockTexReloadOriginal = nullptr;
std::atomic<bool> blockTexReloadOurs{false};
std::atomic<unsigned> blockTexReloadGameCalls{0};
void BlockTexReloadDetour(ResourcePackManager& manager, const void* experiments)
{
    const bool ours = blockTexReloadOurs.load();
    if (!ours && blockTexReloadGameCalls.fetch_add(1) < 12)
        MyClientLog::Get().info("Texture diag: the game reloads the block texture table (manager={} live={} thread={} callers={})",
                               static_cast<const void*>(&manager), liveTextureBusy.load(), GetCurrentThreadId(), GameBacktrace());
    blockTexReloadOriginal(manager, experiments);
    if (!ours) MyClientLog::Get().info("Texture diag: the game's block texture table reload returned");
}
bool InstallBlockTexReloadDiag()
{
    const auto module = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(module + reinterpret_cast<const IMAGE_DOS_HEADER*>(module)->e_lfanew);
    for (auto const& row : kBlockTextureReload)
        if (row.timestamp == nt->FileHeader.TimeDateStamp && std::memcmp(module + row.rva, row.head, sizeof row.head) == 0)
            return MyClientHook::Install(module + row.rva, reinterpret_cast<void*>(&BlockTexReloadDetour),
                                         reinterpret_cast<void**>(&blockTexReloadOriginal)) == 0;
    return false;
}
bool ReloadBlockTextures(IMinecraftGame& game, Level& level)
{
    const auto module = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(module + dos->e_lfanew);
    for (auto const& row : kBlockTextureReload)
    {
        if (row.timestamp != nt->FileHeader.TimeDateStamp) continue;
        const uint8_t* code = module + row.rva;
        // Once the diagnostic hook is in, the first bytes are its jump: it was checked before it was put in.
        if (!blockTexReloadOriginal && std::memcmp(code, row.head, sizeof(row.head)) != 0) {
            MyClientLog::Get().warn("Texture packs: block texture table reload: the function's bytes differ; not called");
            return false;
        }
        auto& data = Calls::DataOf(level);
        const auto* experiments = reinterpret_cast<const char*>(&data) + row.experimentsOffset;
        if (experiments != reinterpret_cast<const char*>(Calls::ExperimentsOf(data))) {
            MyClientLog::Get().warn("Texture packs: block texture table reload: LevelData layout differs ({} vs {}); not called",
                                    row.experimentsOffset, reinterpret_cast<const char*>(Calls::ExperimentsOf(data)) - reinterpret_cast<const char*>(&data));
            return false;
        }
        // The game's own caller (26.51 0x868410, a callback on the client) passes the ClientInstance's pack
        // manager ([client+0x218]), not MinecraftGame's. On a server (Hive, r57-test24: every block drawn from
        // the wrong part of the atlas, different on each switch) the two can differ; use the client's like the game.
        ResourcePackManager* manager = &Calls::PackManager(game);
        if (const auto client = MyClientGame::Client()) {
            ResourcePackManager* own = &MyClientGame::getResourcePackManager(*client);
            MyClientLog::Get().info("Texture packs: block texture table uses the client's pack manager (same as the game's={})", own == manager);
            manager = own;
        }
        MyClientLog::Get().info("Texture diag: OriginX reloads the block texture table (manager={} callers={})", static_cast<const void*>(manager), GameBacktrace());
        using ReloadFn = void (*)(ResourcePackManager&, const void*);
        blockTexReloadOurs.store(true);
        struct Clear { ~Clear() { blockTexReloadOurs.store(false); } } clear;
        reinterpret_cast<ReloadFn>(const_cast<uint8_t*>(code))(*manager, experiments);
        return true;
    }
    MyClientLog::Get().warn("Texture packs: block texture table reload: unknown game build");
    return false;
}

bool RebuildChunks(ClientInstance& client)
{
    if (!Calls::LocalPlayerOf(client)) return false;
    LevelRenderer* renderer = MyClientGame::getLevelRenderer(client);
    if (!renderer) return false;
    return MyClientGame::RebuildAllChunks(*renderer);
}

// The HUD menu is open right now: read straight from the channel, because the game reports the lost focus
// before the next frame has copied the HUD's flag into hudMenuWanted.
bool HudMenuOpenNow()
{
    std::lock_guard guard(featureMutex);
    if (!active.load() || !channel.Data() || !channel.Lock()) return hudMenuWanted.load();
    const auto command = channel.Data()->command;
    channel.Unlock();
    return MyClientFeatures::Fresh(command.at, GetTickCount64(), kHudMenuLeaseMs) &&
           MyClientFeatures::HudMenuOf(command.autoRq);
}

// While the HUD menu is open the game keeps the focus it was not told it lost (FocusLostHook), so it went on turning
// the camera with the mouse behind the menu. The game window is subclassed: while the menu is open, raw mouse input
// that only moves (no button or wheel) and WM_MOUSEMOVE are kept from the game. Buttons and keys still pass, so
// nothing stays held down.
WNDPROC gameWndOriginal = nullptr;
HWND gameWndHooked = nullptr;

LRESULT CALLBACK GameWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (hudMenuWanted.load(std::memory_order_relaxed)) {
        if (msg == WM_MOUSEMOVE) { statMouseHeld.fetch_add(1, std::memory_order_relaxed); return 0; }
        if (msg == WM_INPUT) {
            RAWINPUT input{};
            UINT size = sizeof(input);
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT, &input, &size, sizeof(RAWINPUTHEADER)) != (UINT)-1 &&
                input.header.dwType == RIM_TYPEMOUSE && input.data.mouse.usButtonFlags == 0) {
                statMouseHeld.fetch_add(1, std::memory_order_relaxed);
                return DefWindowProcW(hwnd, msg, wParam, lParam);   // lets Windows free the input
            }
        }
    }
    const WNDPROC original = gameWndOriginal;
    return original ? CallWindowProcW(original, hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
}

// The game reads the mouse through GameInput, which keeps reporting while the game is not in front, and feeds every
// mouse event into MouseDevice::feed. While the HUD menu or the world map is open, movement, the wheel and clicks are
// not passed on (MouseGate.h), so the camera stays still and nothing is hit behind them; a button pressed before
// opening still gets its release, so nothing stays held.
constexpr const char* MouseFeedSymbol = "?feed@MouseDevice@@QEAAXDCFFFF_N@Z";
bool mouseFeedHooked = false;

MYCLIENT_TYPE_INSTANCE_HOOK(MouseFeedHook, MyClientHook::Priority::Normal, MouseDeviceGate,
                      MyClientGame::Symbol{MouseFeedSymbol}, void,
                      char actionButtonId, signed char buttonData, short x, short y, short dx, short dy,
                      uintptr_t arg7, uintptr_t arg8)
{ MYCLIENT_HOOK_TIME;
    // 26.70 added a 4-byte value before the trailing bool (26.71: int at stack +0xC8, bool at +0xD0). The last two
    // stack slots are passed on untouched as whole 8-byte slots, so both the old 7-argument and the new 8-argument
    // form reach the game exactly as the caller made them.
    if (MyClientTools::KeepsClick(actionButtonId, buttonData)) return;
    static MyClientMouse::ButtonGate gate;
    if (!gate.Pass(actionButtonId, buttonData, hudMenuWanted.load(std::memory_order_relaxed))) {
        statRawHeld.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    if (!MyClientTools::PassClick(actionButtonId, buttonData)) return;
    origin(actionButtonId, buttonData, x, y, dx, dy, arg7, arg8);
}

// The game's main window: the biggest visible top-level window of this process.
BOOL CALLBACK FindGameWindow(HWND hwnd, LPARAM param)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER)) return TRUE;
    RECT r{};
    GetClientRect(hwnd, &r);
    auto* best = reinterpret_cast<std::pair<HWND, LONG>*>(param);
    const LONG area = (r.right - r.left) * (r.bottom - r.top);
    if (area > best->second) *best = {hwnd, area};
    return TRUE;
}

// Called every frame from the game thread; looks for the window at most once a second.
void EnsureGameWindowHook()
{
    if (gameWndHooked && IsWindow(gameWndHooked)) return;
    static uint64_t lastTry = 0;
    const uint64_t now = GetTickCount64();
    if (now - lastTry < 1000) return;
    lastTry = now;
    std::pair<HWND, LONG> best{nullptr, 0};
    EnumWindows(FindGameWindow, reinterpret_cast<LPARAM>(&best));
    if (!best.first) return;
    const auto previous = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(best.first, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&GameWndProc)));
    if (!previous) {
        MyClientLog::Get().warn("HUD menu: could not hook the game window's input (error {}).", GetLastError());
        gameWndHooked = best.first;   // do not retry every second
        return;
    }
    gameWndOriginal = previous;
    gameWndHooked = best.first;
    wchar_t cls[64]{};
    GetClassNameW(best.first, cls, 64);
    char name[64]{};
    WideCharToMultiByte(CP_UTF8, 0, cls, -1, name, sizeof name, nullptr, nullptr);
    MyClientLog::Get().info("HUD menu: game window input hooked ({}).", name);
}

// Opening the HUD menu takes the focus from the game, and the game answers a lost focus with its pause screen.
// While the HUD menu is open the lost focus is not passed on, so the menu opens straight over play.
// onAppFocusLost is an AppPlatformListener function of MinecraftGame; `this` is only passed through.
MYCLIENT_TYPE_INSTANCE_HOOK(FocusLostHook, MyClientHook::Priority::Normal, MinecraftGameGate,
                      MyClientGame::Symbol{"?onAppFocusLost@MinecraftGame@@UEAAXXZ"}, void)
{ MYCLIENT_HOOK_TIME;
    if (HudMenuOpenNow()) {
        heldFocusLost.store(this);
        return;
    }
    heldFocusLost.store(nullptr);
    origin();
}

// The HUD menu closed: when the focus went to another app instead of back to the game, the game gets the lost
// focus it was not told about (else it keeps the mouse for its camera behind that app).
void ReleaseHeldFocusLost()
{
    void* game = heldFocusLost.exchange(nullptr);
    if (!game) return;
    DWORD foregroundPid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foregroundPid);
    if (foregroundPid == GetCurrentProcessId()) return;
    reinterpret_cast<FocusLostHook*>(game)->origin();
    // Which window was in front, to find what made the HUD close its menu.
    wchar_t cls[64]{}, title[64]{};
    const HWND front = GetForegroundWindow();
    if (front) { GetClassNameW(front, cls, 64); GetWindowTextW(front, title, 64); }
    char clsUtf8[128]{}, titleUtf8[128]{};
    WideCharToMultiByte(CP_UTF8, 0, cls, -1, clsUtf8, sizeof clsUtf8, nullptr, nullptr);
    WideCharToMultiByte(CP_UTF8, 0, title, -1, titleUtf8, sizeof titleUtf8, nullptr, nullptr);
    MyClientLog::Get().info(
        "HUD menu closed with another app in front: told the game it lost the focus (front window: class '{}', title '{}', pid {}).",
        clsUtf8, titleUtf8, foregroundPid);
}

// The Ore UI router's current route ("/main-menu", "/play/...", "/settings/..."), or "" when it cannot be read.
// IClientInstance::getCurrentUIRouter (ClientSlots.h); the current location is the last entry of its history.
// Game thread only (the router is the game thread's).
std::string OreUiRoute(ClientInstance const& client)
{
    try {
        const OreUI::Router& router = MyClientGame::getCurrentUIRouter(client);
        const auto& entries = MyClientGame::RouterView::Entries(router);
        if (entries.empty() || entries.size() > 256) return {};
        const std::string& path = MyClientGame::RouterView::Path(entries.back());
        if (path.empty() || path.size() > 256 || path[0] != '/') return {};
        return path;
    } catch (...) {
        return {};
    }
}

// Reads the game's screens once per frame (game thread). Opening the HUD menu takes the focus from the game,
// and the game answers a lost focus with its pause screen: a pause screen that came up while the HUD menu was
// opening (or open) is closed again when the menu closes, so G goes back straight to playing. With FocusLostHook
// in place that pause screen does not come up at all; this stays for game builds where the hook is missing.
// Game Language: carries out a request taken by PublishFps and reads the game's language (at most once a second), on the
// game thread. IOptionRegistry::setLanguage stores the choice in the game's options and sends its language-changed
// notice, as the game's own settings do. Never on 1.26.45 (kGameOptionsUsable: its options virtuals are unverified).
void TickGameLanguage(ClientInstance& client)
{
    static bool unavailableLogged = false;
    static uint64_t readAt = 0;
    if constexpr (!kGameOptionsUsable) {
        if (!unavailableLogged) { unavailableLogged = true; MyClientLog::Get().info("Game language: not available on this build"); }
        return;
    }
    std::string request;
    uint32_t requestSeq = 0;
    bool watch = false;
    {
        std::lock_guard guard(gameLanguageMutex);
        request.swap(gameLanguagePending);
        requestSeq = gameLanguagePendingSeq;
        watch = gameLanguageWatch;
    }
    // The game's language is read only when the HUD shows it or a request runs (2026-11-28 review: the options virtual
    // ran for every user once a second). Its slot is at the same place in the 26.51, 26.60.5 and 26.62.1 SDK headers.
    const uint64_t now = GetTickCount64();
    if (request.empty() && (!watch || now - readAt < 1000)) return;
    readAt = now;
    std::string current;
    try { current = MyClientGame::GameOptions::Language(MyClientGame::getOptions(client)); } catch (...) {}
    bool failed = false;
    if (!request.empty()) {
        failed = true;
        const std::string before = current.empty() ? std::string("unknown") : current;
        if (!MyClientGameLanguage::ValidCode(request)) MyClientLog::Get().info("Game language: request refused (unknown code)");
        else {
            bool threw = true, readBack = false;
            try { MyClientGame::GameOptions::SetLanguage(MyClientGame::getOptions(client), request); threw = false; } catch (...) {}
            if (!threw) try { current = MyClientGame::GameOptions::Language(MyClientGame::getOptions(client)); readBack = true; } catch (...) {}
            // The game's own option decides: a code it does not support is kept out there (2026-11-28 review), so the
            // switch counts only when the option reads back the code asked for. A read-back that throws after a set
            // that did not counts as switched (the next read shows the truth).
            failed = MyClientGameLanguage::SwitchFailed(threw, readBack, request, current);
            if (!threw && !readBack) current = request;
            if (!failed) MyClientLog::Get().info("Game language: switched to {} (from {}){}", request, before, readBack ? "" : " (read-back failed)");
            else if (threw) MyClientLog::Get().info("Game language: request refused ({} threw)", request);
            else MyClientLog::Get().info("Game language: request refused (the game kept {}, asked for {})",
                                         current.empty() ? std::string("unknown") : current, request);
        }
    }
    std::lock_guard guard(gameLanguageMutex);
    if (!request.empty()) { gameLanguageFailed = failed; gameLanguageAppliedSeq = requestSeq; }
    gameLanguageCurrent = current.size() < 16 ? current : std::string();
}

void TrackGameScreens()
{
    EnsureGameWindowHook();
    static std::string lastName;
    static bool menuWas = false, pauseWas = false, pausedByHud = false;
    static uint64_t pauseSince = 0;
    try {
        const auto client = MyClientGame::Client();
        if (!client) { gameScreenBits.store(MyClientFeatures::GameChatKnown); return; }
        const bool inWorld = Calls::LocalPlayerOf(*client) != nullptr;
        const std::string name = MyClientGame::getTopScreenName(*client);
        // For the HUD's in-world display: also no loading / saving / disconnect / title screen on top
        // (the player and level can outlive the world for a moment while it is left or joined).
        const bool playing = inWorld && MyClientGame::WorldLevel() &&
                             name.find("progress") == std::string::npos && name.find("loading") == std::string::npos &&
                             name.find("start_screen") == std::string::npos && name.find("disconnect") == std::string::npos;
        // Playing = the HUD screen on top ("hud_screen"); anything else over it is a game menu.
        const bool menu = inWorld && name.find("hud_screen") == std::string::npos;
        const bool pause = menu && name.find("pause") != std::string::npos;
        // The title screen itself (for the HUD's Replays button), not the Play / Settings screens opened from it.
        // 26.x: the home screen is the Ore UI page "ui://./hbui/index.html"; "start_screen" is on top only for a moment
        // (r57-test54: the Replays button showed for <1 s and was gone). The Ore UI page also hosts Play, Settings...
        // (2026-11-28 author report: the button sat on their headers): there the Ore UI router's route tells them
        // apart. No route read = the old behaviour (shown on the page). test115 log (26.51.1): home is
        // "/__bedrock__/start_screen" (the old title screen hosted by the router), then "/play/all", "/play/servers",
        // "/oreui-settings/...", "/disconnected"; "/main-menu" was a guess from the SDK and is kept in case a build uses it.
        const bool oreUi = !inWorld && name.find("hbui/index.html") != std::string::npos;
        const std::string route = oreUi ? OreUiRoute(*client) : std::string();
        const bool homeRoute = route.empty() || route == "/__bedrock__/start_screen" || route == "/main-menu" ||
                               route.rfind("/main-menu/", 0) == 0;
        const bool title = !inWorld && (name.find("start_screen") != std::string::npos || (oreUi && homeRoute));
        static std::string lastRoute;
        if (oreUi && route != lastRoute) {
            MyClientLog::Get().info("Ore UI route: {} (home={})", route.empty() ? std::string("(not read)") : route.substr(0, 80), homeRoute);
            lastRoute = route;
        }
        gameScreenBits.store(MyClientFeatures::GameChatKnown |
                             (inWorld && name.find("chat_screen") != std::string::npos ? MyClientFeatures::GameChatOpen : 0u) |
                             MyClientFeatures::GameScreenKnown | (menu ? MyClientFeatures::GameMenuOpen : 0u) |
                             (pause ? MyClientFeatures::GamePaused : 0u) | MyClientFeatures::GameWorldKnown |
                             (playing ? MyClientFeatures::GameInWorld : 0u) | MyClientFeatures::GameTitleKnown |
                             (title ? MyClientFeatures::GameOnTitle : 0u));
        if (name != lastName) {
            MyClientLog::Get().info("Game screen: {} (menu={})", name, menu);
            lastName = name;
        }
        const uint64_t now = GetTickCount64();
        const bool hudMenu = hudMenuWanted.load();
        if (pause && !pauseWas) pauseSince = now;
        if (!pause) pausedByHud = false;
        // The HUD's flag arrives a little after its window took the focus: a pause from just before counts too.
        else if (hudMenu && (!pauseWas || (!menuWas && now - pauseSince < 1500))) pausedByHud = true;
        if (!hudMenu && menuWas && pausedByHud && pause) {
            Calls::PopScreenWithExpectedNames(*MyClientGame::getCurrentSceneStack(*client), {name});
            pausedByHud = false;
            MyClientLog::Get().info("Closed the pause screen the HUD menu caused ({}).", name);
        }
        // Menu closed: the HUD hands the focus back to the game a moment later, so whether the focus went to
        // another app is decided once the game is in front again or kFocusSettleMs have passed (deciding on the
        // first frame told the game it lost the focus while the HUD's window was still in front: pause screen).
        static uint64_t closedAt = 0;
        constexpr uint64_t kFocusSettleMs = 500;
        if (!hudMenu && menuWas) closedAt = now ? now : 1;
        if (hudMenu) closedAt = 0;
        if (closedAt && heldFocusLost.load()) {
            DWORD foregroundPid = 0;
            GetWindowThreadProcessId(GetForegroundWindow(), &foregroundPid);
            if (foregroundPid == GetCurrentProcessId()) {
                heldFocusLost.store(nullptr);   // the game has the focus back: nothing to tell it
                closedAt = 0;
            } else if (now - closedAt >= kFocusSettleMs) {
                ReleaseHeldFocusLost();
                closedAt = 0;
            }
        } else if (closedAt && now - closedAt >= kFocusSettleMs) closedAt = 0;
        // Diagnosis: a pause screen shortly after the menu closed (G should go straight back to playing).
        static uint64_t lastClose = 0;
        if (!hudMenu && menuWas) lastClose = now;
        if (pause && !pauseWas && !hudMenu && lastClose && now - lastClose < 2000)
            MyClientLog::Get().info("Pause screen {} ms after the HUD menu closed ({}).", now - lastClose, name);
        menuWas = hudMenu;
        pauseWas = pause;
    } catch (...) { gameScreenBits.store(MyClientFeatures::GameChatKnown); }
}

std::wstring Utf8Wide(const std::string& text)
{
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(n > 0 ? n : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), n);
    return wide;
}
std::string WideUtf8(const std::wstring& text)
{
    const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string utf8(n > 0 ? n : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), utf8.data(), n, nullptr, nullptr);
    return utf8;
}

// The HUD writes OriginX Lite into the data folders it finds (Users\<id>\games\com.mojang and Shared). When the game
// reads packs from another folder, the newest written copy is put there too. Returns the source folder, or empty
// when nothing was copied (none found, already the same, or the copy failed).
std::string CopyLitePackTo(std::filesystem::path gamePacks)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    gamePacks = gamePacks.lexically_normal();
    if (!gamePacks.has_filename()) gamePacks = gamePacks.parent_path();   // "...\resource_packs\"
    if (!fs::is_directory(gamePacks, ec)) return {};
    const fs::path target = gamePacks / "OriginX_Lite";
    auto manifestOf = [](const fs::path& folder) {
        std::ifstream in(folder / "manifest.json", std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    };
    // ...\Users\<id>\games\com.mojang\resource_packs: every user's (and Shared's) copy.
    const fs::path users = gamePacks.parent_path().parent_path().parent_path().parent_path();
    std::vector<fs::path> candidates;
    for (fs::directory_iterator it(users, ec), end; !ec && it != end; it.increment(ec))
        candidates.push_back(it->path() / "games" / "com.mojang" / "resource_packs" / "OriginX_Lite");
    fs::path best;
    fs::file_time_type bestTime{};
    for (const auto& folder : candidates) {
        std::error_code e;
        if (folder == target || !fs::is_regular_file(folder / "manifest.json", e)) continue;
        const auto t = fs::last_write_time(folder / "manifest.json", e);
        if (e) continue;
        if (best.empty() || t > bestTime) { best = folder; bestTime = t; }
    }
    if (best.empty()) return {};
    ec.clear();
    if (fs::is_regular_file(target / "manifest.json", ec) && manifestOf(target) == manifestOf(best)) return {};
    fs::remove_all(target, ec);
    ec.clear();
    fs::copy(best, target, fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
    if (ec) return {};
    return WideUtf8(best.wstring());
}

// The list of global packs this game reads is in the data folder of the account that is signed in, and only the game
// knows which one that is. The HUD, which writes the player's choice there, is told once per start and when the folder
// changes (GameDataFolder.h). A folder without an options.txt is not the game's yet (before the sign-in).
constexpr const char* GlobalPackListSymbol =
    "?getGlobalResourcePacksPath@ResourcePackPaths@@YA?AV?$PathBuffer@V?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@@Core@@XZ";
void NoteGameFolder(bool reloading)
{
    using List = Calls::GamePath (*)();
    static const auto listOf = MyClientGame::ResolveFunction<List>(GlobalPackListSymbol);
    static uint64_t checkedAt = 0;
    static std::string told;
    const auto now = GetTickCount64();
    if (!listOf || (!reloading && checkedAt && now - checkedAt < 1000)) return;
    checkedAt = now;
    namespace fs = std::filesystem;
    const std::string list = listOf().value;
    if (!reloading && list == told) return;
    const fs::path root = MyClientGameFolder::RootOf(list);
    std::error_code ec;
    if (root.empty() || !fs::is_regular_file(root / "minecraftpe" / "options.txt", ec)) return;
    if (!MyClientGameFolder::Write(MyClientGameFolder::NoteFile(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA")), list)) return;
    const bool changed = list != told;
    told = list;
    if (!changed && !reloading) return;
    const std::string user = WideUtf8(root.parent_path().parent_path().filename().wstring());
    const fs::path file = root / "minecraftpe" / "global_resource_packs.json";
    const auto written = fs::last_write_time(file, ec);
    const auto age = ec ? -1 : std::chrono::duration_cast<std::chrono::seconds>(fs::file_time_type::clock::now() - written).count();
    MyClientLog::Get().info("Texture packs: the game reads its pack list in user folder ...{} ({} entries, written {} s ago).",
        user.substr(user.size() - std::min<size_t>(4, user.size())), TexturePacks::ParseEntries(TexturePacks::ReadFile(file)).size(), age);
}

// Whether the game's pack repository knows OriginX Lite, and the folders it reads packs from (the HUD writes the
// pack into the folders it guesses; textures_scan.txt lists them). Once per reload while it is unknown, else once.
#ifdef MYCLIENT_GAME_VERSION
constexpr std::string_view kRepositoryGameVersion = MYCLIENT_GAME_VERSION;
#else
constexpr std::string_view kRepositoryGameVersion = "1.26.51";
#endif
constexpr bool kRepositoryVirtualsChecked = RepositoryVirtualPolicy::Checked(kRepositoryGameVersion);

void NoteLitePack(ClientInstance& client)
{
    static bool toldFound = false;
    auto& repository = MyClientGame::getResourcePackRepository(client);
    // mce::UUID::fromString is not in the SDK's import library: the 32 hex digits are read here, the first 16 as one
    // number and the last 16 as the other. Which half goes in `a` is not documented, so both orders are asked.
    uint64_t high = 0, low = 0;
    int digits = 0;
    for (const char* c = LitePack::kPackUuid; *c; ++c) {
        int v = -1;
        if (*c >= '0' && *c <= '9') v = *c - '0';
        else if (*c >= 'a' && *c <= 'f') v = *c - 'a' + 10;
        else if (*c >= 'A' && *c <= 'F') v = *c - 'A' + 10;
        if (v < 0) continue;
        uint64_t& half = digits < 16 ? high : low;
        half = (half << 4) | static_cast<uint64_t>(v);
        ++digits;
    }
    auto found = Calls::PacksByUuid(repository, {high, low});
    if (found.empty()) found = Calls::PacksByUuid(repository, {low, high});
    if (!found.empty() && toldFound) return;
    toldFound = !found.empty();
    std::string packs, development;
    try { packs = Calls::PacksPath(repository); } catch (...) {}
    try { development = Calls::DevelopmentPacksPath(repository); } catch (...) {}
    size_t invalid = 0;
    try { invalid = Calls::InvalidPackCount(repository); } catch (...) {}
    auto& log = MyClientLog::Get();
    log.info("Texture packs: OriginX Lite {} in the game's packs; the game reads resource packs from '{}' and '{}' ({} invalid packs).",
             found.empty() ? "is NOT" : "is", packs, development, invalid);
    if (found.empty() && !packs.empty()) {
        const std::string copied = CopyLitePackTo(std::filesystem::path(Utf8Wide(packs)));
        if (!copied.empty()) {
            log.info("Texture packs: OriginX Lite copied from '{}' into the game's pack folder; reloading again.", copied);
            textureReloadPending.store(true);
        }
    }
}

// Equivalent to the SDK's addCustomResourcePackPath: use the game's factory-owned source, then attach it to
// the repository. No LeviLamina helper/import is needed. The interface returned by ClientInstance is the
// ResourcePackRepository (its first base). Only our isolated generated-pack directory is rediscovered.
DirectoryPackSource* AttachGeneratedPackSource(RepositorySources& sources, PackSourceFactory& factory)
{
    wchar_t local[MAX_PATH]{};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    if (!length || length >= MAX_PATH) return nullptr;
    const auto root = LitePack::GeneratedPackRoot(std::filesystem::path(local));
    std::error_code ec;
    if (root.empty() || !std::filesystem::is_regular_file(root / L"OriginX_Lite" / L"manifest.json", ec)) return nullptr;
    std::vector<void*>* list = Calls::PackSourcesOf(sources);   // the composite source's list (PackSource*)
    if (!list) return nullptr;
    const Calls::GamePath path(root);
    DirectoryPackSource* source = Calls::GetDirectorySource(factory, path, Calls::kPackTypeResources);
    if (!source) source = &Calls::CreateDirectorySource(factory, path, Calls::kPackTypeResources, Calls::kPackOriginDev, false);
    if (!source) return nullptr;
    auto& entries = *list;
    const bool added = std::find(entries.begin(), entries.end(), static_cast<void*>(source)) == entries.end();
    if (added) entries.push_back(source);   // lifetime belongs to the factory, like the SDK helper
    Calls::Discovered(*source) = false;    // this generated directory can change after every HUD request
    MyClientLog::Get().info("Texture packs: generated pack source prepared '{}' (added={})", WideUtf8(root.wstring()), added);
    return source;
}

// User-pack discovery can reconstruct RepositorySources after a caller adds a custom source. Attach at the
// end of that native initialization as well, before the freshly built source list is consumed by load tasks.
constexpr const char* SourcesInitSymbol = "?initializePackSource@RepositorySources@@QEAAXAEAVPackSourceFactory@@@Z";
bool sourcesInitAttempted = false;
MYCLIENT_TYPE_INSTANCE_HOOK(SourcesInitHook, MyClientHook::Priority::Normal, RepositorySourcesGate,
                           MyClientGame::Target(SourcesInitSymbol), void, PackSourceFactory& factory)
{ MYCLIENT_HOOK_TIME;
    origin(factory);
    if (!MyClientHook::Present(this)) return;
    try { AttachGeneratedPackSource(*reinterpret_cast<RepositorySources*>(this), factory); }
    catch (...) { MyClientLog::Get().warn("Texture packs: generated source attachment after initialization failed"); }
}

DirectoryPackSource* PrepareGeneratedPackSource(IResourcePackRepository& repository)
{
    if constexpr (!kPackLayoutKnown) {
        static bool told = false;
        if (!told) { told = true; MyClientLog::Get().info("Texture packs: generated pack source not attached on 1.26.45 (factory unchecked)"); }
        return nullptr;
    }
    RepositorySources* sources = Calls::SourcesOf(repository);   // ResourcePackRepository::mSources
    if (!sources) return nullptr;
    return AttachGeneratedPackSource(*sources, Calls::FactoryOf(repository));
}

bool GeneratedSourceAttached(IResourcePackRepository& repository, DirectoryPackSource* source)
{
    if (!source) return false;
    RepositorySources* sources = Calls::SourcesOf(repository);   // ResourcePackRepository::mSources
    const std::vector<void*>* entries = sources ? Calls::PackSourcesOf(*sources) : nullptr;
    if (!entries) return false;
    return std::find(entries->begin(), entries->end(), static_cast<void*>(source)) != entries->end();
}

struct PackRefreshWait {
    enum class Phase { Idle, Users, Generated } phase = Phase::Idle;
    IResourcePackRepository* repository = nullptr;
    std::shared_ptr<void> result;   // the refresh's Bedrock::Threading::IAsyncResult<void> (GameCalls.h Async)
    DirectoryPackSource* generated = nullptr;   // factory-owned; compare only until completion
    uint64_t started = 0;
};

// A world switch is a transaction. The old full stack is never edited in place. World rendering and
// visibility submission stop first; the game's invalidation listener cancels its own work, then its
// composer and resource loader rebuild the stack/atlases. UI and resource-load updates keep running.
struct LiveTextureReload {
    IMinecraftGame* game = nullptr;
    ResourcePackListener* listener = nullptr;   // native secondary base, validated against both callbacks
    Level* level = nullptr;                     // identity only, never dereferenced after a frame boundary
    LevelRenderer* renderer = nullptr;          // identity checked against the current client each frame
    uint64_t started = 0;
    uint32_t terrainBefore = 0;
    bool applied = false, warned = false;
    uint64_t appliedAt = 0;                     // when the game's reload call returned
    ClientInstance* client = nullptr;             // identity only
} liveTexture;
thread_local IMinecraftGame* liveInvalidationGame = nullptr;
thread_local IMinecraftGame* liveComposeGame = nullptr;
void HoldLevelPacks(ResourcePackManager& manager);
void ReturnLevelPacks(const char* where, bool compose = false, ResourcePackManager* current = nullptr);
extern ResourcePackManager* heldLevelManager;
void DiscardLevelPackHold();
// How long the world may stay hidden (r44 kept it hidden for ever when a completion signal never came):
// the resources get LiveApplyWaitMs after the game's reload call; then the world is shown again whatever arrived,
// and the log says which signal was missing.
constexpr uint64_t LiveApplyWaitMs = 12000, LiveBeforeApplyMs = 40000;

constexpr const char* LiveInvalidSymbol = "?onFullPackStackInvalid@MinecraftGame@@UEAA_NXZ";
constexpr const char* LiveInGameSymbol = "?isInGame@MinecraftGame@@UEBA_NXZ";
constexpr const char* LiveRenderSymbol = "?renderLevel@LevelRenderer@@QEAAXAEAVScreenContext@@AEBUFrameRenderObject@@@Z";
constexpr const char* LivePrepSymbol = "?preRenderUpdate@LevelRenderer@@QEAAXAEAVScreenContext@@AEAULevelRenderPreRenderUpdateParameters@@@Z";
constexpr const char* LiveVisibilitySymbol = "?_handleVisibilityUpdates@RenderChunkCoordinator@@QEAAXXZ";
constexpr const char* LiveSceneRenderSymbol = "?_renderLevel@InGamePlayScreen@@UEAAXAEAVScreenContext@@AEBUFrameRenderObject@@@Z";
constexpr const char* LiveScenePrepSymbol = "?_renderLevelPrep@InGamePlayScreen@@UEAAXAEAVScreenContext@@AEAVLevelRenderer@@AEAVActor@@@Z";
constexpr const char* LoadsCompleteSymbol = "?isComplete@ResourceLoadManager@@QEBA_NXZ";
using LoadsCompleteFn = bool (*)(ResourceLoadManager const*);
LoadsCompleteFn liveLoadsComplete = nullptr;

MYCLIENT_TYPE_INSTANCE_HOOK(LiveInGameHook, MyClientHook::Priority::Normal, MinecraftGameGate,
                          MyClientGame::Target(LiveInGameSymbol), bool)
{ MYCLIENT_HOOK_TIME;
    // During the whole of the game's reload call that the live apply makes (and inside its invalidation
    // callback), on this thread and this game object only. r44 answered only inside the callback, and the block
    // textures never came: the reload path asks "in a world?" in more than one place (the older Flarial pack
    // changer answered for the whole call too). No process-wide flag is changed; other threads, normal play and
    // the load callbacks that follow see the real state.
    auto* const game = reinterpret_cast<IMinecraftGame*>(this);
    if (MyClientHook::Present(this) && (game == liveInvalidationGame || game == liveComposeGame)) return false;
    return origin();
}
// The other "in a world?" question of the same path: ClientInstance::isPreGame (no local player yet). Answered
// "yes" only on this thread during that same reload call. Optional: without it the apply is still tried.
constexpr const char* LivePreGameSymbol = "?isPreGame@ClientInstance@@UEBA_NXZ";
bool livePreGameHooked = false;
MYCLIENT_INSTANCE_HOOK(LivePreGameHook, MyClientHook::Priority::Normal,
                      MyClientGame::Target(LivePreGameSymbol), bool)
{ MYCLIENT_HOOK_TIME;
    if (liveComposeGame) return true;
    return origin();
}
MYCLIENT_TYPE_INSTANCE_HOOK(LiveInvalidHook, MyClientHook::Priority::Normal, PackListenerGate,
                          MyClientGame::Target(LiveInvalidSymbol), bool)
{ MYCLIENT_HOOK_TIME;
    if (!MyClientHook::Present(this)) return false;
    if (!liveTextureBusy.load() || !liveTexture.game || liveComposeGame != liveTexture.game ||
        reinterpret_cast<ResourcePackListener*>(this) != liveTexture.listener) return origin();
    struct Scope {
        IMinecraftGame* saved = liveInvalidationGame;
        explicit Scope(IMinecraftGame* game) { liveInvalidationGame = game; }
        ~Scope() { liveInvalidationGame = saved; }
    } scope(liveTexture.game);
    return origin();   // retain device-readiness checks and the game's work cancellation, including rejection
}
MYCLIENT_TYPE_INSTANCE_HOOK(LiveWorldRenderHook, MyClientHook::Priority::Normal, LevelRendererGate,
                          MyClientGame::Target(LiveRenderSymbol), void, ScreenContext& screen, FrameRenderObject const& frame)
{ MYCLIENT_HOOK_TIME;
    if (liveTextureBusy.load() && reinterpret_cast<LevelRenderer*>(this) == liveRendererHeld.load()) return;
    origin(screen, frame);
    if (MyClientGame::HitboxRequested()) MyClientHitboxWorld::Draw(screen);
}
MYCLIENT_TYPE_INSTANCE_HOOK(LiveWorldPrepHook, MyClientHook::Priority::Normal, LevelRendererGate,
                          MyClientGame::Target(LivePrepSymbol), void, ScreenContext& screen, LevelRenderPreRenderUpdateParameters& parameters)
{ MYCLIENT_HOOK_TIME;
    if (liveTextureBusy.load() && reinterpret_cast<LevelRenderer*>(this) == liveRendererHeld.load()) return;
    origin(screen, parameters);
}
MYCLIENT_TYPE_INSTANCE_HOOK(LiveVisibilityHook, MyClientHook::Priority::Normal, ChunkCoordinatorGate,
                          MyClientGame::Target(LiveVisibilitySymbol), void)
{ MYCLIENT_HOOK_TIME;
    if (liveTextureBusy.load()) return;
    origin();
}
MYCLIENT_INSTANCE_HOOK(LiveSceneRenderHook, MyClientHook::Priority::Normal,
                      MyClientGame::Target(LiveSceneRenderSymbol), void, ScreenContext& screen, FrameRenderObject const& frame)
{ MYCLIENT_HOOK_TIME;
    if (liveTextureBusy.load()) return;
    MyClientSchematicView::Frame(screen);
    origin(screen, frame);
}
// One install of the scene hook for both users of it (the live texture apply and Schematic).
bool EnsureSceneRenderHook()
{
    static int state = -1;   // -1 = not tried, 0 = failed, 1 = installed
    if (state < 0) state = MyClientGame::RvaFallback(LiveSceneRenderSymbol) && LiveSceneRenderHook::hook() == 0 ? 1 : 0;
    return state == 1;
}
MYCLIENT_INSTANCE_HOOK(LiveScenePrepHook, MyClientHook::Priority::Normal,
                      MyClientGame::Target(LiveScenePrepSymbol), void, ScreenContext& screen, LevelRenderer& renderer, Actor& camera)
{ MYCLIENT_HOOK_TIME;
    if (liveTextureBusy.load()) return;
    origin(screen, renderer, camera);
}
bool LiveLoadsIdle(IMinecraftGame& game)
{
    if (!liveLoadsComplete) return false;
    if (liveTextureBusy.load()) MyClientCrash::Stage("get resource load manager");
    const auto loads = Calls::LoadManager(game);   // a borrowed handle: null once the manager is gone
    const auto* pointer = loads.get();
    if (liveTextureBusy.load()) MyClientCrash::Stage("resource loadsComplete");
    const bool complete = pointer && liveLoadsComplete(pointer);
    if (liveTextureBusy.load()) MyClientCrash::Stage("resource loadsComplete returned");
    return complete;
}
void EndLiveTextureReload(const char* reason)
{
    MyClientLog::Get().info("Texture packs: live transaction {} (elapsed={} ms)", reason,
                           liveTexture.started ? GetTickCount64() - liveTexture.started : 0);
    ResourcePackManager* currentManager = nullptr;
    bool sameWorld = false;
    try {
        const auto client = MyClientGame::Client();
        const auto world = MyClientGame::WorldLevel();
        if (client && &*client == liveTexture.client && world && &*world == liveTexture.level &&
            Calls::LocalPlayerOf(*client) && MyClientGame::getLevelRenderer(*client) == liveTexture.renderer) {
            auto& game = Calls::GameOf(*client);
            sameWorld = &game == liveTexture.game;
            if (sameWorld && heldLevelManager) currentManager = &Calls::PackManager(game);
        }
    } catch (...) {}
    if (sameWorld) ReleaseActorList();
    else {
        actorListHold = {};
        nameTagsPlayerSeen.store(nullptr);
    }
    if (currentManager && currentManager == heldLevelManager)
        ReturnLevelPacks("at the end of the live apply", false, currentManager);
    else
        DiscardLevelPackHold();
    liveTextureBusy.store(false);
    MyClientCrash::reloadActive.store(false);
    liveRendererHeld.store(nullptr);
    liveTexture = {};
    MyClientCrash::Stage("live reload ended");
}
bool BeginLiveTextureReload(ClientInstance& client, bool& waitForLoads)
{
    waitForLoads = false;
    if (!liveTextureReady || liveTextureBusy.load()) return false;
    auto& game = Calls::GameOf(client);
    // The 26.51 SDK casts this base to +B8, but the shipped game's constructor installs it at +C0.
    // Use only verified native layouts, and require the actual vtable's two callbacks to match the
    // fingerprint-checked RVA table before accepting the address. Never call through the SDK cast.
    // Per build in tools/sigs.json "offsets" (0 = unknown on this build: the live apply is not used).
    const size_t listenerOffset = MyClientSigs::OffsetOr("MinecraftGame.ResourcePackListener", 0u);
    auto readable = [](const void* pointer, size_t bytes) {
        if (!pointer || !bytes) return false;
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(pointer, &info, sizeof(info)) || info.State != MEM_COMMIT ||
            (info.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
        const auto start = reinterpret_cast<uintptr_t>(pointer);
        const auto base = reinterpret_cast<uintptr_t>(info.BaseAddress);
        return start >= base && start - base < info.RegionSize && bytes <= info.RegionSize - (start - base);
    };
    auto* listener = listenerOffset ? reinterpret_cast<ResourcePackListener*>(reinterpret_cast<char*>(&game) + listenerOffset) : nullptr;
    uintptr_t table = 0;
    if (readable(listener, sizeof(table))) std::memcpy(&table, static_cast<const void*>(listener), sizeof(table));   // its vtable pointer
    uintptr_t callbacks[3]{};
    if (table && MyClientHook::InGameImage(reinterpret_cast<void*>(table)) &&
        MyClientHook::InGameImage(reinterpret_cast<void*>(table + sizeof(callbacks) - 1)) &&
        readable(reinterpret_cast<void*>(table), sizeof(callbacks)))
        std::memcpy(callbacks, reinterpret_cast<void*>(table), sizeof(callbacks));
    const auto changed = MyClientGame::RvaFallback("?onActiveResourcePacksChanged@MinecraftGame@@UEAAXAEAVResourcePackManager@@@Z");
    const auto invalid = MyClientGame::RvaFallback(LiveInvalidSymbol);
    if (!listener || !changed || !invalid || callbacks[1] != changed || callbacks[2] != invalid) {
        MyClientLog::Get().warn("Texture packs: native listener validation failed (offset={}); live apply declined", listenerOffset);
        return false;
    }
    auto* renderer = MyClientGame::getLevelRenderer(client);
    const auto world = MyClientGame::WorldLevel();
    auto* level = world ? &*world : nullptr;
    if (!renderer || !level || !Calls::LocalPlayerOf(client) || Calls::ClientInstanceCount(game) != 1) return false;
    if (!LiveLoadsIdle(game)) { waitForLoads = true; return false; }
    if (!MyClientCompositor::DrainGameGpu()) return false;
    liveTexture = {&game, listener, level, renderer, GetTickCount64(), terrainAtlasUpdates.load()};
    liveTexture.client = &client;
    liveRendererHeld.store(renderer);
    liveTextureBusy.store(true);
    MyClientCrash::reloadActive.store(true);
    MyClientLog::Get().info("Texture packs: live transaction began; GPU drained, world drawing/visibility held");
    try { NoteStackSizes("before the live switch", Calls::PackManager(game), MyClientLog::Get()); } catch (...) {}
    // test33 log: the level stack was already empty when the composition began; OriginX's own user-pack
    // rediscovery / generated-pack refresh (right after this) empties it. Hold the server's packs from here.
    try { HoldLevelPacks(Calls::PackManager(game)); } catch (...) {}
    HoldActorList();
    return true;
}
void ObserveLiveChatProfile(ClientInstance& client);

bool PollLiveTextureReload(ClientInstance& client)
{
    if (!liveTextureBusy.load()) return false;
    auto& state = liveTexture;
    MyClientCrash::Stage("poll world/client validation");
    const auto world = MyClientGame::WorldLevel();
    if (!Calls::LocalPlayerOf(client) || !world || &*world != state.level ||
        MyClientGame::getLevelRenderer(client) != state.renderer || &Calls::GameOf(client) != state.game) {
        EndLiveTextureReload("ended after world/client changed");
        return false;
    }
    const uint64_t now = GetTickCount64();
    if (!state.applied) {
        // the pack discovery before the apply never finished: show the world again, the title screen applies it
        if (now - state.started > LiveBeforeApplyMs) { EndLiveTextureReload("gave up before the apply (pack discovery did not finish); left for the title screen"); return false; }
        return false;
    }
    if (!state.appliedAt) state.appliedAt = now;
    MyClientCrash::Stage("poll pending resource restack");
    const bool pending = MyClientGame::PackRead::PendingRestack(Calls::PackManager(*state.game));
    const bool loadsIdle = LiveLoadsIdle(*state.game);
    const bool terrain = terrainAtlasUpdates.load() != state.terrainBefore;
    MyClientCrash::Stage("poll resource/model wait");
    // Bound disk logging to four snapshots/second; every native probe still updates the crash stage.
    static uint64_t lastTrace = 0;
    if (!lastTrace || now - lastTrace >= 250) {
        lastTrace = now;
        MyClientLog::Get().info("Texture trace: waiting (thread={} elapsed={} pendingRestack={} loadsIdle={} terrain={} packsChanged={} inner={} atlas={})",
                               GetCurrentThreadId(), now - state.appliedAt, pending, loadsIdle, terrain,
                               statPacksChanged.load(), statPacksChangedInner.load(), terrainAtlasUpdates.load());
    }
    if (pending || !loadsIdle || !terrain) {
        if (now - state.appliedAt <= LiveApplyWaitMs) return true;
        // Never hide the world for ever. Without the new block textures nothing is rebuilt (the old meshes
        // still match the old atlas); the saved list is applied at the title screen as before.
        MyClientLog::Get().warn("Texture packs: live apply timed out after {} ms (pendingRestack={} loadsIdle={} terrainAtlasUpdated={} packsChanged={} inner={})",
                               now - state.appliedAt, pending, loadsIdle, terrain, statPacksChanged.load(), statPacksChangedInner.load());
        if (!terrain) {
            EndLiveTextureReload("timed out without new block textures; world shown again, left for the title screen");
            return false;
        }
    }
    // The new atlas is in: build the chunks again with it, and show the world. 2026-11-11 (r57, 4 switches out of 4):
    // the world renderer's onDeviceLost, called here before, made the game reload the world's GPU resources, which
    // never finished while the world was held (loadsIdle went false right after it, 5 s timeout every time): the
    // world stayed hidden 7-9 s and came back half reloaded (wrong-looking blocks, heavy afterwards). Chunks that
    // still have the old atlas's meshes are rebuilt by the game's own "all dirty" (as an options change does).
    bool tableReloaded = false;
    // the current world (checked equal to state.level above)
    MyClientCrash::Stage("reload block texture table");
    MyClientLog::Get().info("Texture trace: block texture table reload enter (thread={})", GetCurrentThreadId());
    try { tableReloaded = ReloadBlockTextures(*state.game, *world); } catch (...) { tableReloaded = false; }
    MyClientCrash::Stage("reload block texture table returned");
    MyClientLog::Get().info("Texture packs: block texture table reloaded={}", tableReloaded);
    bool rebuilt = false;
    MyClientCrash::Stage("chunk rebuild");
    MyClientLog::Get().info("Texture trace: chunk rebuild enter (thread={})", GetCurrentThreadId());
    try { rebuilt = RebuildChunks(client); } catch (...) {}
    MyClientSchematicView::TexturesChanged();
    MyClientLog::Get().info("Texture trace: chunk rebuild returned={}", rebuilt);
    skinRefreshWanted.store(true);
    MyClientCrash::Stage("refresh pack screens");
    MyClientLog::Get().info("Texture trace: refresh pack screens enter");
    try { RefreshPackScreens(*state.game); } catch (...) {}
    MyClientLog::Get().info("Texture trace: refresh pack screens returned");
    EndLiveTextureReload(rebuilt ? "completed: new block textures in, chunk rebuild requested (visual result unverified)"
                                 : "ended: new block textures in, but the chunk rebuild could not be requested (visual result unverified)");
    ObserveLiveChatProfile(client);
    return true;
}

// One install each of the world-render hooks of the live apply.
// -1 = not tried, 0 = failed, 1 = installed.
bool EnsureDrawHook()
{
    static int state = -1;
    if (state < 0) state = MyClientGame::Target(LiveRenderSymbol) && LiveWorldRenderHook::hook() == 0 ? 1 : 0;
    return state == 1;
}
bool EnsurePrepHook()
{
    static int state = -1;
    if (state < 0) state = MyClientGame::Target(LivePrepSymbol) && LiveWorldPrepHook::hook() == 0 ? 1 : 0;
    return state == 1;
}
bool EnsureVisibilityHook()
{
    static int state = -1;
    if (state < 0) state = MyClientGame::Target(LiveVisibilitySymbol) && LiveVisibilityHook::hook() == 0 ? 1 : 0;
    return state == 1;
}

// Installs the live apply's hooks the first time the user's switch asks for it (never for anyone else: they sit
// on the world's render path, 10452eb). Game thread, after a frame; OwnHook pauses the other threads while it
// patches. One attempt per game run.
bool EnsureLiveTextureHooks()
{
    static bool attempted = false;
    if (attempted) return liveTextureReady;
    attempted = true;
    auto& log = MyClientLog::Get();
    if (!liveTextureKnown) { log.warn("Texture packs: live apply asked for, but this game build is not identified for it"); return false; }
    const bool invalid = LiveInvalidHook::hook() == 0;
    const bool inGame = LiveInGameHook::hook() == 0;
    const bool draw = EnsureDrawHook();
    const bool prep = EnsurePrepHook();
    const bool visibility = EnsureVisibilityHook();
    // optional: the scene-level callers of the two above, and the second "in a world?" question
    const bool sceneDraw = EnsureSceneRenderHook();
    const bool scenePrep = MyClientGame::RvaFallback(LiveScenePrepSymbol) && LiveScenePrepHook::hook() == 0;
    livePreGameHooked = MyClientGame::Target(LivePreGameSymbol) && LivePreGameHook::hook() == 0;
    liveLoadsComplete = MyClientGame::ResolveFunction<LoadsCompleteFn>(LoadsCompleteSymbol);
    liveTextureReady = liveDrawingComposited && invalid && inGame && draw && prep && visibility &&
                       liveLoadsComplete && packsChangedHooked && atlasHooked;
    log.info("Texture packs: live apply ready={} composited={} invalid={} inGame={} preGame={} draw={} prep={} visibility={} sceneDraw={} scenePrep={} loads={} packsChanged={} atlas={}",
             liveTextureReady, liveDrawingComposited, invalid, inGame, livePreGameHooked, draw, prep, visibility, sceneDraw, scenePrep,
             liveLoadsComplete != nullptr, packsChangedHooked, atlasHooked);
    return liveTextureReady;
}

// Reuse the already-supported connection and realm queries. Unknown is deferred, never guessed local.
bool LocalWorldTextureReload(ClientInstance& client)
{
    // r57-test23 (user decision): live apply on servers too. The Hive crash (dangling actor in extractNameTags
    // while preRenderUpdate is held) is handled in NameTagsHook; set to false to defer servers to the title again.
    constexpr bool kLiveOnServers = true;
    if (kLiveOnServers) return true;
    try {
        return MyClientTexturePolicy::AllowInWorld(MyClientGame::MapConnectionLocality(), MyClientGame::isInRealm(client),
                                                   Calls::InServer(Calls::GameOf(client)));
    } catch (...) { return false; }
}

MyClientResources::Completion titleReloadCompletion;
std::atomic<bool> titleResourcesHeld{false}, titleAvatarRefreshWanted{false}, titleReloadRetry{false};
std::atomic<bool> titleDollReady{false};
IMinecraftGame* titleCompletionGame = nullptr; // identity only, never dereferenced after a client change
std::optional<bool> NativeJsonChatOnStack(ClientInstance& client)
{
    if constexpr (!kRepositoryVirtualsChecked || !kPackLayoutKnown) return std::nullopt;
    uint64_t high = 0, low = 0; int digits = 0;
    for (const char* p = JavaChatPack::Uuid; *p; ++p) {
        int value = *p >= '0' && *p <= '9' ? *p - '0' : *p >= 'a' && *p <= 'f' ? *p - 'a' + 10 : -1;
        if (value < 0) continue;
        auto& half = digits++ < 16 ? high : low; half = (half << 4) | uint64_t(value);
    }
    auto& repository = MyClientGame::getResourcePackRepository(client);
    auto found = Calls::PacksByUuid(repository, {high, low});
    if (found.empty()) found = Calls::PacksByUuid(repository, {low, high});
    const auto& manager = Calls::PackManager(Calls::GameOf(client));
    const auto contains = [&](const ResourcePackStack* stack) {
        if (!stack) return false;
        for (const auto& entry : MyClientGame::PackRead::Entries(*stack)) {
            const auto* pack = MyClientGame::PackRead::PackOf(entry); // not_null<shared_ptr<ResourcePack>>, no new native call
            if (pack && std::find(found.begin(), found.end(), pack) != found.end()) return true;
        }
        return false;
    };
    // mFullStack exists only before 26.60; there the global stack alone is checked.
    if constexpr (!MyClientGame::PackRead::kHasFullStack) return contains(MyClientGame::PackRead::GlobalStack(manager));
    return contains(MyClientGame::PackRead::GlobalStack(manager)) && contains(MyClientGame::PackRead::FullStack(manager));
}
void ObserveLiveChatProfile(ClientInstance& client)
{
    const bool applied = RepositoryVirtualPolicy::ProfileApplied(NativeJsonChatOnStack(client),
        JavaChatPack::ProfileExists(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA")));
    if (titleReloadCompletion.appliedChat == applied) return;
    titleReloadCompletion.appliedChat = applied;
    MyClientJavaChat::JsonProfileApplied(applied);
    MyClientLog::Get().info("JAVA Chat: applied in the world (hidden={})", applied);
}
void AbortTitleResources(const char* why)
{
    if (!titleResourcesHeld.load() && !titleReloadCompletion.pending) return;
    titleResourcesHeld.store(false); titleReloadCompletion.pending = false; titleReloadRetry.store(true);
    MyClientLog::Get().warn("Resources: title reload aborted ({}); released avatar override hold, title retry pending", why);
}
bool initialChatProfileObserved = false;
void ObserveInitialChatProfile(ClientInstance& client)
{
    if (initialChatProfileObserved || titleResourcesHeld.load() || liveTextureBusy.load() || titleReloadCompletion.pending) return;
    if (!liveLoadsComplete) liveLoadsComplete = MyClientGame::ResolveFunction<LoadsCompleteFn>(LoadsCompleteSymbol);
    auto& game = Calls::GameOf(client);
    if (!LiveLoadsIdle(game) || MyClientGame::PackRead::PendingRestack(Calls::PackManager(game))) return;
    const auto selected = NativeJsonChatOnStack(client);
    const bool applied = RepositoryVirtualPolicy::ProfileApplied(
        selected, JavaChatPack::ProfileExists(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA")));
    titleReloadCompletion.appliedChat = applied;
    initialChatProfileObserved = true;
    MyClientJavaChat::JsonProfileApplied(applied);
    MyClientLog::Get().info("JAVA Chat: initial existing stack profile observed (hidden={}) nativeStack={}; no reload requested", applied, RepositoryVirtualPolicy::StackLabel(selected));
}
void PollTitleResourceCompletion(ClientInstance& client)
{
    if (!titleReloadCompletion.pending) return;
    if (GetTickCount64() - titleReloadCompletion.began > 30000) {
        titleReloadCompletion.pending = false; titleResourcesHeld.store(false); titleReloadRetry.store(true);
        MyClientLog::Get().warn("Resources: title completion timed out; title retry queued, avatar override hold released");
        return;
    }
    auto& game = Calls::GameOf(client);
    if (titleCompletionGame != &game) { AbortTitleResources("game identity changed"); return; }
    if (!liveLoadsComplete) liveLoadsComplete = MyClientGame::ResolveFunction<LoadsCompleteFn>(LoadsCompleteSymbol);
    if (!LiveLoadsIdle(game) || MyClientGame::PackRead::PendingRestack(Calls::PackManager(game))) return;
    const auto selected = NativeJsonChatOnStack(client);
    const bool diskProfile = JavaChatPack::ProfileExists(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA"));
    if (titleReloadCompletion.Finish(true, false)) {
        const bool applied = RepositoryVirtualPolicy::ProfileApplied(selected, diskProfile); // actual adopted profile, not a mutable ON/OFF request file
        titleReloadCompletion.appliedChat = applied;
        titleAvatarRefreshWanted.store(true); // publish the once-only request before letting model overrides resume
        titleResourcesHeld.store(false);
        initialChatProfileObserved = true;
        MyClientJavaChat::JsonProfileApplied(applied);
        MyClientLog::Get().info("JAVA Chat: applied profile check wanted={} nativeStack={} disk={}", titleReloadCompletion.wantedChat, RepositoryVirtualPolicy::StackLabel(selected), diskProfile);
        MyClientLog::Get().info("Resources: title reload completion #{}; avatar refresh queued once", titleReloadCompletion.sequence);
    }
}

// Runs after a frame has been rendered, on the game's render/main thread. IMinecraftGame is the first
// base of MinecraftGame, so the interface reference is also the MinecraftGame address.
void RunPendingTextureReload()
{
    static bool reloadAfterWorld = false;
    static uint64_t waitingForIdle = 0;
    static PackRefreshWait refresh;
    if (titleReloadRetry.exchange(false)) reloadAfterWorld = true;
    // Leave newer Done requests queued until the preceding title apply has a stable native stack.
    // Otherwise a second repository refresh can race the completion/UUID observation below.
    if (titleReloadCompletion.pending) return;
    // Update HUD availability even when there is no pending Done request.
    static uint64_t eligibilityAt = 0;
    const auto eligibilityNow = GetTickCount64();
    if (!eligibilityAt || eligibilityNow - eligibilityAt >= 250) {
        eligibilityAt = eligibilityNow;
        const auto client = MyClientGame::Client();
        liveTextureLocalAllowed.store(client && (!Calls::LocalPlayerOf(*client) || LocalWorldTextureReload(*client)));
    }
    if (liveTextureBusy.load()) {
        const auto client = MyClientGame::Client();
        if (!client) { EndLiveTextureReload("ended after client disappeared"); refresh = {}; return; }
        if (!LocalWorldTextureReload(*client)) {
            liveTextureLocalAllowed.store(false);
            EndLiveTextureReload("external/unknown connection during reload; deferred to title");
            refresh = {}; waitingForIdle = 0; reloadAfterWorld = true; return;
        }
        if (PollLiveTextureReload(*client)) return;
        if (!liveTextureBusy.load()) { refresh = {}; reloadAfterWorld = true; return; }
    }
    const auto deferUnlessTitle = [&](ClientInstance& client) {
        const bool hasPlayer = Calls::LocalPlayerOf(client) != nullptr;
        const bool hasLevel = bool(MyClientGame::WorldLevel());
        const bool inWorld = hasPlayer || hasLevel;
        const auto screen = MyClientGame::getTopScreenName(client);
        const bool title = MyClientTexturePolicy::IsTitleForReload(hasPlayer, hasLevel, screen);
        const bool loading = screen.find("progress") != std::string::npos || screen.find("loading") != std::string::npos ||
                             screen.find("disconnect") != std::string::npos;
        if (title) return false; // ordinary title reload does not require live hooks
        // Before discovery AND again before native composition: do not enter the known unsafe server path.
        if (inWorld && !LocalWorldTextureReload(client)) {
            AbortTitleResources("external/unknown world entered during title refresh");
            liveTextureLocalAllowed.store(false);
            waitingForIdle = 0;
            reloadAfterWorld = true;
            refresh = {};
            if (liveTextureBusy.load()) EndLiveTextureReload("connection changed; deferred to title");
            MyClientLog::Get().warn("Texture packs: external/unknown world; changes saved for title-screen apply");
            return true;
        }
        if (inWorld && liveTextureBusy.load()) return false;
        if (inWorld && !loading && liveTextureWanted.load(std::memory_order_relaxed) && EnsureLiveTextureHooks() &&
            refresh.phase == PackRefreshWait::Phase::Idle) {
            bool waitForLoads = false;
            if (BeginLiveTextureReload(client, waitForLoads)) { waitingForIdle = 0; return false; }
            if (waitForLoads && !waitingForIdle) {
                waitingForIdle = GetTickCount64();
                MyClientLog::Get().info("Texture packs: waiting for existing game resource loads/GPU before live apply");
            }
            if (waitForLoads && GetTickCount64() - waitingForIdle < 30000) {
                textureReloadPending.store(true);   // coalesce repeated Done requests, keep reading the latest saved list
                return true;
            }
        }
        AbortTitleResources("not on title screen");
        waitingForIdle = 0;
        reloadAfterWorld = true;
        refresh = {};
        MyClientLog::Get().warn("Texture packs: changes saved for title-screen apply (inWorld={} liveWanted={} liveReady={} screen={} hasPlayer={} hasLevel={}; not an eligible title screen)", inWorld,
                               liveTextureWanted.load(std::memory_order_relaxed), liveTextureReady, screen, hasPlayer, hasLevel);
        return true;
    };
    if (reloadAfterWorld && textureReload) {
        const auto client = MyClientGame::Client();
        if (client && MyClientTexturePolicy::IsTitleForReload(Calls::LocalPlayerOf(*client) != nullptr,
                bool(MyClientGame::WorldLevel()), MyClientGame::getTopScreenName(*client))) {
            reloadAfterWorld = false;
            textureReloadPending.store(true);
        }
    }
    // Once per game start, on the title screen a few seconds after the mods are enabled: re-read the
    // global pack list, as opening the game's resource pack screen and going back does. Global packs
    // were otherwise often missing after a start until that screen had been visited.
    // Diagnostic (2026-11-26): where the resource pack repository's vtable is, as an rva of the game, with the
    // entries of the 26.51 slots 36 (refreshPacksAsync) and 37 (requestReloadUserPacks). Read only; used to find
    // 26.45.1's slots by comparing the two games' tables.
    static bool repositoryTableLogged = false;
    if (!repositoryTableLogged) {
        try {
            if (const auto client = MyClientGame::Client()) {
                auto& repository = MyClientGame::getResourcePackRepository(*client);
                const auto image = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
                const auto* table = *reinterpret_cast<std::uintptr_t* const*>(&repository);
                repositoryTableLogged = true;
                MyClientLog::Get().info("Texture packs diag: repository vtable rva=0x{:X} slot0=0x{:X} slot36=0x{:X} slot37=0x{:X}",
                    reinterpret_cast<std::uintptr_t>(table) - image, table[0] - image, table[36] - image, table[37] - image);
            }
        } catch (...) { repositoryTableLogged = true; }
    }
    static MyClientTexturePolicy::StartupTitleReload startup;
    static bool startupDone = false;
    if (!startupDone && textureReload) {
        try {
            const auto client = MyClientGame::Client();
            const bool onTitle = client && MyClientTexturePolicy::IsTitleForReload(Calls::LocalPlayerOf(*client) != nullptr,
                bool(MyClientGame::WorldLevel()), MyClientGame::getTopScreenName(*client));
            const bool queued = reloadAfterWorld || refresh.phase != PackRefreshWait::Phase::Idle || textureReloadPending.load();
            if (startup.Due(GetTickCount64(), onTitle, queued)) {
                textureReloadPending.store(true);
                MyClientLog::Get().info("Reloading the global resource packs once after start (confirmed title; normal reload).");
            }
        } catch (...) { /* No screen observation: wait, do not mark startup applied. */ }
    }
    static MyClientTexturePolicy::FirstTitleReload firstReload;
    if (!firstReload.done && refresh.phase == PackRefreshWait::Phase::Idle && textureReloadPending.load() && textureReload) {
        try {
            const auto client = MyClientGame::Client();
            const bool onTitle = client && MyClientTexturePolicy::IsTitleForReload(Calls::LocalPlayerOf(*client) != nullptr,
                bool(MyClientGame::WorldLevel()), MyClientGame::getTopScreenName(*client));
            const uint64_t now = GetTickCount64();
            const bool ready = titleDollReady.load(std::memory_order_relaxed);
            if (firstReload.Wait(now, onTitle, ready)) return;   // the request stays queued
            if (onTitle) {
                MyClientLog::Get().info("Resources: first title reload waited {} ms for the title doll (ready={})", now - firstReload.since, ready);
                firstReload.Began();
            }
        } catch (...) { firstReload.Began(); }
    }
    // The refresh queue is asynchronous. First await user-pack rediscovery, which can rebuild the sources;
    // only then attach our source and await its refresh. A fixed delay is not evidence either task completed.
    if (refresh.phase == PackRefreshWait::Phase::Idle && textureReloadPending.exchange(false) && textureReload) {
        try {
            const auto client = MyClientGame::Client();
            if (client) {
                if (deferUnlessTitle(*client)) return;
                auto& repository = MyClientGame::getResourcePackRepository(*client);
                if (!RepositoryUsable(repository)) { startupDone = true; return; }
                if (!liveTextureBusy.load()) {
                    titleResourcesHeld.store(true);
                    MyClientLog::Get().info("Resources: title reload began; own-avatar overrides held before discovery");
                }
                Calls::RequestReloadUserPacks(repository);
                refresh.repository = &repository;
                refresh.started = GetTickCount64();
                refresh.result = Calls::RefreshPacksAsync(repository).result;
                refresh.phase = PackRefreshWait::Phase::Users;
                MyClientLog::Get().info("Texture packs: waiting for user-pack rediscovery completion");
            }
        } catch (...) {
            refresh = {};
            if (liveTextureBusy.load() && !liveTexture.applied) EndLiveTextureReload("aborted before resource apply");
            AbortTitleResources("starting repository refresh failed");
            MyClientLog::Get().warn("Texture packs: starting repository refresh failed");
        }
        return;
    }
    if (refresh.phase == PackRefreshWait::Phase::Idle || !textureReload) return;
    try {
        const auto client = MyClientGame::Client();
        if (!client) { refresh = {}; AbortTitleResources("client disappeared during refresh"); return; }
        // A world may have opened while awaiting the task. Do not apply resources to it part way through loading.
        if (deferUnlessTitle(*client)) return;
        auto& repository = MyClientGame::getResourcePackRepository(*client);
        if (refresh.repository != &repository || !refresh.result) {
            refresh = {};
            if (liveTextureBusy.load()) EndLiveTextureReload("aborted before apply: repository changed");
            AbortTitleResources("repository changed or refresh handle unavailable");
            MyClientLog::Get().warn("Texture packs: repository changed or refresh handle unavailable; reload not applied");
            return;
        }
        const int status = Calls::StatusOf(refresh.result);   // Bedrock::Threading::AsyncStatus
        if (status == Calls::kAsyncStarted && GetTickCount64() - refresh.started <= 30000) return;
        if (status != Calls::kAsyncCompleted) {
            MyClientLog::Get().warn("Texture packs: repository refresh did not complete (status={}); reload not applied", static_cast<int>(status));
            AbortTitleResources("discovery did not complete");
            refresh = {};   // release our handle; do not cancel work also owned by the game's refresh queue
            if (liveTextureBusy.load()) EndLiveTextureReload("aborted before apply: discovery did not complete");
            return;
        }
        if (refresh.phase == PackRefreshWait::Phase::Users) {
            MyClientLog::Get().info("Texture packs: user-pack rediscovery completed");
            refresh.generated = PrepareGeneratedPackSource(repository);
            refresh.phase = PackRefreshWait::Phase::Generated;
            if (refresh.generated) {
                refresh.started = GetTickCount64();
                refresh.result = Calls::RefreshPacksAsync(repository).result;
                MyClientLog::Get().info("Texture packs: waiting for generated-pack refresh completion");
                return;
            }
        }
        if (refresh.generated && !GeneratedSourceAttached(repository, refresh.generated)) {
            AbortTitleResources("generated source replaced");
            MyClientLog::Get().warn("Texture packs: generated source was replaced during refresh; reload not applied");
            refresh = {};
            if (liveTextureBusy.load()) EndLiveTextureReload("aborted before apply: generated source replaced");
            return;
        }
        MyClientLog::Get().info("Texture packs: repository refresh completed (generated source retained={})", refresh.generated != nullptr);
        refresh = {};
        IMinecraftGame& game = Calls::GameOf(*client);
        const bool requestedJsonChat = JavaChatPack::Requested(TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA"));
        auto& log = MyClientLog::Get();
        const bool live = liveTextureBusy.load();
        const uint32_t changes = statPacksChangedInner.load();
        const uint32_t notifications = statPacksChanged.load();
        if (live) liveTexture.applied = true;
        {
            struct ComposeScope {
                IMinecraftGame* saved = liveComposeGame;
                explicit ComposeScope(IMinecraftGame* game) { liveComposeGame = game; }
                ~ComposeScope() { liveComposeGame = saved; }
            } scope(live ? &game : nullptr);
            MyClientCrash::Stage("native resource composition");
            try { NoteGameFolder(true); } catch (...) {}
            log.info("Texture trace: native composition enter (live={} thread={})", live, GetCurrentThreadId());
            if (live && !heldLevelManager) HoldLevelPacks(Calls::PackManager(game));
            // Put the server's packs back after OriginX's own repository refresh (which emptied the level stack)
            // and before the game composes and reloads, so that one reload sees them.
            ReturnLevelPacks("before the composition");
            textureReload(&game, false);
            ReturnLevelPacks("after the composition");
            MyClientCrash::Stage("native resource composition returned");
            log.info("Texture trace: native composition returned (live={} thread={})", live, GetCurrentThreadId());
        }
        startupDone = true; // native apply submitted; completion below owns readiness and the avatar refresh
        if (!live) {
            titleCompletionGame = &game;
            titleReloadCompletion.Begin(requestedJsonChat, GetTickCount64());
            titleResourcesHeld.store(true);
            MyClientLog::Get().info("Resources: title reload submitted; awaiting resource/model completion (chat={})", requestedJsonChat);
        }
        const auto count = statTextureReloads.fetch_add(1) + 1;
        if (live) {
            auto& manager = Calls::PackManager(game);
            NoteStackSizes("after the live composition", manager, log);
            NoteSubpackIndices("native live level", MyClientGame::PackRead::LevelStack(manager), log);
            NoteSubpackIndices("native live global", MyClientGame::PackRead::GlobalStack(manager), log);
            NoteFullSubpacks(manager, log);
            const bool noCallbacks = statPacksChangedInner.load() == changes && statPacksChanged.load() == notifications;
            if (MyClientGame::PackRead::PendingRestack(manager) && noCallbacks) {
                reloadAfterWorld = true;
                EndLiveTextureReload("native composer declined; deferred to title");
            } else if (noCallbacks) {
                ObserveLiveChatProfile(*client);
                EndLiveTextureReload("native composer reported no resource change");
            } else log.info("Texture packs: native composition accepted; waiting for resource/model completion (request #{})", count);
        } else log.info("Texture packs were reloaded on the title screen (request #{}).", count);
        if (!live) {
            if constexpr (!kRepositoryVirtualsChecked || !kPackLayoutKnown)
                log.info("Texture packs: Lite pack check skipped on this build ({})", kRepositoryGameVersion);
            else try { NoteLitePack(*client); } catch (...) {}
            log.info("Texture packs: pack screens refresh begins");
            try { RefreshPackScreens(game); } catch (...) {}
            log.info("Texture packs: pack screens refresh returned");
        }
    } catch (...) {
        refresh = {};
        if (liveTextureBusy.load() && !liveTexture.applied) EndLiveTextureReload("aborted before resource apply");
        AbortTitleResources("resource apply exception");
        MyClientLog::Get().warn("Texture packs: repository/resource application raised an exception");
    }
}

// r57-test31 log (B): the setStack keeper never fired, yet the level stack still went 23 -> 0: the global reload
// empties it some other way. The server's packs are now moved out of the level stack before OriginX's live
// composition (a vector swap: the PackInstances are not copied) and moved back right before the game reacts to
// the new stacks (the inner packs-changed call), with the full stack composed again, so the reload sees them.
// The vector is moved as its three pointers (MSVC std::vector layout), so no PackInstance is copied or destroyed
// by OriginX (their constructors/destructors are not in the import library).
struct RawVector { void* begin; void* end; void* capacity; };
static_assert(sizeof(RawVector) == sizeof(std::vector<MyClientGame::PackRead::PackEntry>));
RawVector heldLevelPacks{};
ResourcePackManager* heldLevelManager = nullptr;
void DiscardLevelPackHold()
{
    if (!heldLevelManager) return;
    heldLevelManager = nullptr;
    // There is no native destructor available for the displaced PackInstances.
    heldLevelPacks = {};
    MyClientLog::Get().warn("Texture packs: abandoned held packs without accessing the old manager");
}
size_t RawCount(RawVector const& v) { return (static_cast<char*>(v.end) - static_cast<char*>(v.begin)) / sizeof(MyClientGame::PackRead::PackEntry); }
void HoldLevelPacks(ResourcePackManager& manager)
{
    auto* level = MyClientGame::PackRead::LevelStack(manager);
    // test32: no "held" line though the level stack had 23 packs; say where this stops.
    if (!level) { MyClientLog::Get().info("Texture diag: hold: no level stack"); return; }
    auto* raw = reinterpret_cast<RawVector*>(&MyClientGame::PackRead::Entries(*level));
    if (raw->begin == raw->end) return;
    heldLevelPacks = *raw;
    *raw = {};
    heldLevelManager = &manager;
    MyClientLog::Get().info("Texture packs: {} server packs held during the live composition", RawCount(heldLevelPacks));
}
void ReturnLevelPacks(const char* where, bool composeAgain, ResourcePackManager* current)
{
    if (!heldLevelManager) return;
    ResourcePackManager& manager = current ? *current : *heldLevelManager;
    heldLevelManager = nullptr;
    auto* level = MyClientGame::PackRead::LevelStack(manager);
    if (!level) { MyClientLog::Get().warn("Texture packs: level stack gone; {} server packs could not be put back", RawCount(heldLevelPacks)); return; }
    auto* raw = reinterpret_cast<RawVector*>(&MyClientGame::PackRead::Entries(*level));
    const size_t had = RawCount(*raw);
    if (had) {   // the game put packs there meanwhile: leave them (ours are leaked rather than mixed in)
        MyClientLog::Get().warn("Texture packs: level stack refilled by the game ({} packs); held {} not put back", had, RawCount(heldLevelPacks));
        heldLevelPacks = {};
        return;
    }
    // An empty vector may still own a buffer: it is swapped into our slot and kept (a small, one-off leak).
    std::swap(*raw, heldLevelPacks);
    heldLevelPacks = {};
    using ComposeFn = void (*)(ResourcePackManager*);
    static const auto compose = MyClientGame::ResolveFunction<ComposeFn>("?_composeFullStack@ResourcePackManager@@QEAAXXZ");
    // test34: recomposing here started a second, nested reload (packs changed inside packs changed) and the game
    // crashed in its resource loading (a freed object read as a pointer). Recompose only when asked.
    if (composeAgain && compose) compose(&manager);
    MyClientLog::Get().info("Texture packs: server packs put back {} (level {} packs, full stack recomposed={} full={})",
                            where, RawCount(*raw), composeAgain && compose != nullptr, FullStackSize(manager));
}

// r57-test30 log (B): on Hive the level stack (the server's 23 packs) went to 0 during OriginX's live
// composition (_loadLastGlobalResourcePacksFromFile), so every server-pack picture went: custom blocks, item
// icons, statues, the first-person arm. During that call only, a request to replace a non-empty level stack is
// declined (the game's new one is dropped and the server's stays); every other stack change passes.
constexpr const char* SetStackSymbol =
    "?setStack@ResourcePackManager@@QEAA_NV?$unique_ptr@VResourcePackStack@@U?$default_delete@VResourcePackStack@@@std@@@std@@W4ResourcePackStackType@@@Z";
std::atomic<unsigned> levelStackKept{0};
MYCLIENT_TYPE_INSTANCE_HOOK(SetStackHook, MyClientHook::Priority::Normal, PackManagerGate,
                      MyClientGame::Target(SetStackSymbol), bool, GameUnique<ResourcePackStack> stack, ResourcePackStackType type)
{ MYCLIENT_HOOK_TIME;
    if (liveComposeGame && type == ResourcePackStackType{0}) {   // ResourcePackStackType::Level
        const auto* current = MyClientGame::PackRead::LevelStack(*reinterpret_cast<ResourcePackManager*>(this));
        const size_t have = current ? MyClientGame::PackRead::Entries(*current).size() : 0;
        const size_t incoming = stack ? MyClientGame::PackRead::Entries(*stack).size() : 0;
        MyClientLog::Get().info("Texture diag: live composition asked to replace the level stack ({} -> {} packs){}", have, incoming,
                               have && incoming < have ? "; kept the server's packs" : "");
        if (have && incoming < have) { levelStackKept.fetch_add(1); return true; }
    }
    return origin(std::move(stack), type);
}

// The game's own reload steps, only counted (see RunTextureFollowUp). onActiveResourcePacksChanged is a
// ResourcePackListener function, so `this` is that base of MinecraftGame.
MYCLIENT_TYPE_INSTANCE_HOOK(PacksChangedHook, MyClientHook::Priority::Normal, PackListenerGate,
                      MyClientGame::Target("?onActiveResourcePacksChanged@MinecraftGame@@UEAAXAEAVResourcePackManager@@@Z"),
                      void, ResourcePackManager& manager)
{ MYCLIENT_HOOK_TIME;
    const bool tracing = liveTextureBusy.load();
    if (tracing) { MyClientCrash::Stage("onActiveResourcePacksChanged"); MyClientLog::Get().info("Texture trace: packs changed enter (thread={})", GetCurrentThreadId()); }
    statPacksChanged.fetch_add(1);
    origin(manager);
    if (tracing) { MyClientCrash::Stage("onActiveResourcePacksChanged returned"); MyClientLog::Get().info("Texture trace: packs changed returned"); }
}

// The step behind it (the game may also call this one directly). Either counts as "the game reloaded".
inline uintptr_t PacksChangedInnerSymbol()
{
    return MyClientGame::ResolveFirst({"?_onActiveResourcePacksChanged@MinecraftGame@@AEAAXAEAVResourcePackManager@@_N@Z",
                                       "?_onActiveResourcePacksChanged@MinecraftGame@@IEAAXAEAVResourcePackManager@@_N@Z",
                                       "?_onActiveResourcePacksChanged@MinecraftGame@@QEAAXAEAVResourcePackManager@@_N@Z"});
}

MYCLIENT_TYPE_INSTANCE_HOOK(PacksChangedInnerHook, MyClientHook::Priority::Normal, MinecraftGameGate, PacksChangedInnerSymbol(),
                      void, ResourcePackManager& manager, bool fullVanillaPackOnStack)
{ MYCLIENT_HOOK_TIME;
    const bool tracing = liveTextureBusy.load();
    if (tracing) { MyClientCrash::Stage("inner packs changed"); MyClientLog::Get().info("Texture trace: inner packs changed enter (fullVanilla={} thread={})", fullVanillaPackOnStack, GetCurrentThreadId()); }
    statPacksChanged.fetch_add(1);
    statPacksChangedInner.fetch_add(1);
    if (liveComposeGame) ReturnLevelPacks("before the game's reload");
    origin(manager, fullVanillaPackOnStack);
    if (tracing) { MyClientCrash::Stage("inner packs changed returned"); MyClientLog::Get().info("Texture trace: inner packs changed returned"); }
}

inline uintptr_t AtlasReloadedSymbol()
{
    return MyClientGame::ResolveFirst({"?_onTerrainAtlasReloaded@MinecraftGame@@AEAAXXZ",
                                       "?_onTerrainAtlasReloaded@MinecraftGame@@IEAAXXZ",
                                       "?_onTerrainAtlasReloaded@MinecraftGame@@QEAAXXZ"});
}

MYCLIENT_TYPE_INSTANCE_HOOK(AtlasReloadedHook, MyClientHook::Priority::Normal, MinecraftGameGate, AtlasReloadedSymbol(), void)
{ MYCLIENT_HOOK_TIME;
    const bool tracing = liveTextureBusy.load();
    if (tracing) { MyClientCrash::Stage("terrain atlas reloaded"); MyClientLog::Get().info("Texture trace: terrain atlas reloaded enter (thread={})", GetCurrentThreadId()); }
    origin();
    if (tracing) { MyClientCrash::Stage("terrain atlas reloaded returned"); MyClientLog::Get().info("Texture trace: terrain atlas reloaded returned"); }
    legacyAtlasSignals.fetch_add(1);
    atlasReloaded.store(true);
}

// 26.51: the TerrainAtlas load task's completion lambda (0x89FEE0) inlines the body of
// _onTerrainAtlasReloaded instead of calling it. Both paths end in this common function
// (0x7F0130), with terrain=true. Watching only the named wrapper misses normal pack reloads
// and prevents RunTextureFollowUp from invalidating chunks even after the atlas is ready.
inline uintptr_t AtlasUpdatedSymbol()
{
    return MyClientGame::ResolveFirst({
        "?_updateTextureAtlasPBRData@MinecraftGame@@AEAAXAEBVTextureAtlas@@_N@Z",
        "?_updateTextureAtlasPBRData@MinecraftGame@@IEAAXAEBVTextureAtlas@@_N@Z",
        "?_updateTextureAtlasPBRData@MinecraftGame@@QEAAXAEBVTextureAtlas@@_N@Z"});
}
MYCLIENT_TYPE_INSTANCE_HOOK(AtlasUpdatedHook, MyClientHook::Priority::Normal, MinecraftGameGate, AtlasUpdatedSymbol(),
                          void, TextureAtlas const* atlas, bool terrain)
{ MYCLIENT_HOOK_TIME;
    if (!MyClientHook::Present(this) || !atlas) return;
    const bool tracing = liveTextureBusy.load();
    if (tracing) { MyClientCrash::Stage("update texture atlas PBR"); MyClientLog::Get().info("Texture trace: atlas update enter (terrain={} thread={})", terrain, GetCurrentThreadId()); }
    static std::atomic<unsigned> atlasDiag{0};
    if (terrain && (tracing || atlasDiag.fetch_add(1) < 6))
        MyClientLog::Get().info("Texture diag: terrain atlas update (live={} callers={})", tracing, GameBacktrace());
    origin(atlas, terrain); // a const-reference parameter has the same x64 ABI as this checked pointer
    if (tracing) { MyClientCrash::Stage("update texture atlas PBR returned"); MyClientLog::Get().info("Texture trace: atlas update returned (terrain={})", terrain); }
    if (terrain) {
        terrainAtlasUpdates.fetch_add(1);
        atlasReloaded.store(true);
    }
}

// Name tags: in this game the tags drawn above actors are built by LevelRendererPlayer::extractNameTags
// (the old per-actor hooks are hardly called). Nick replaces your real name in that list.

MYCLIENT_TYPE_INSTANCE_HOOK(NameTagsHook, MyClientHook::Priority::Normal, LevelRendererPlayerGate,
                      MyClientGame::Target("?extractNameTags@LevelRendererPlayer@@UEBA?AUNameTagRenderObjectCollection@@AEAVScreenContext@@@Z"),
                      NameTagRenderObjectCollection*, NameTagRenderObjectCollection* out, ScreenContext& screenContext)
{ MYCLIENT_HOOK_TIME;
    // Returned by value: under the MSVC ABI that is a hidden pointer to the caller's buffer (after `this`),
    // which is also returned. Taking it as such means this code never owns or destroys a collection
    // (NameTagRenderObject's destructor is not exported).
    // While the live texture apply holds the world's pre-render update, the game walks an empty actor list
    // (see NameTagActorList) and so builds an empty collection itself; the list is put back right after.
    // Same thread as the pruning it stands in for, so nothing else changes it meanwhile.
    const uint64_t frame = renderedFrames.load(std::memory_order_relaxed);
    nameTagsPlayerSeen.store(this);
    if (liveTextureBusy.load() && !actorListHold.fields && NameTagActorListKnown()) {
        auto* fields = reinterpret_cast<uint64_t*>(reinterpret_cast<uint8_t*>(this) + kNameTagActorsBegin);
        const uint64_t savedEnd = fields[1], savedEnd2 = fields[4];
        fields[1] = fields[0];
        fields[4] = fields[3];
        NameTagRenderObjectCollection* filled = nullptr;
        struct Restore { uint64_t* f; uint64_t a, b; ~Restore() { f[1] = a; f[4] = b; } } restore{fields, savedEnd, savedEnd2};
        filled = origin(out, screenContext);
        if (nameTagsHeldCalls.fetch_add(1, std::memory_order_relaxed) == 0)
            MyClientLog::Get().info("Name tags: actor list emptied during the live texture apply (game call kept)");
        MyClientCompositor::SetNameMarks(nullptr, 0, frame);
        return filled;
    }
    NameTagRenderObjectCollection* filled = origin(out, screenContext);
    if (!filled) {
        MyClientCompositor::SetNameMarks(nullptr, 0, frame);
        return filled;
    }
    NameTagRenderObjectCollection& result = *filled;
    statNameTagLists.fetch_add(1, std::memory_order_relaxed);
    try {
        namespace NameTags = MyClientGame::NameTags;
        auto& tags = NameTags::TagsOf(result);
        // Your own name: the local player's name (Actor::getNameTag is inlined here, so the Nick hook that
        // used to record it is hardly ever reached); the name it recorded is only a fallback.
        std::string real;
        if (const auto client = MyClientGame::Client())
            if (auto* local = MyClientGame::PartyNetwork::GetLocalPlayer(&*client))
                real = MyClientGame::PartyNetwork::NameOf(MyClientGame::World::AsPlayer(*local));
        if (real.empty()) { std::lock_guard g(realNameMutex); real = localRealName; }
        const bool nick = nickWanted.load(std::memory_order_relaxed) && active.load(std::memory_order_relaxed) && !nickName.empty();
        bool ownTag = false;
        const bool hideOthers = hideNameTagsWanted.load(std::memory_order_relaxed) && active.load(std::memory_order_relaxed);
        OriginMarks::Read markReader;
        const auto& marks = markReader.Get();
        // OriginX users' tags for the logo beside the name (Compositor; fixed array: no allocation here).
        MyClientCompositor::NameMark logoTags[MyClientCompositor::kMaxNameMarks];
        uint32_t logoCount = 0;
        for (auto& tag : tags) {
            std::string& text = NameTags::Text(tag);
            const size_t at = MyClientWholeName::Find(text, real);   // whole name only: not inside "Anna" (report #6)
            // No name tags (Optimization): every tag but your own is drawn at size 0 and fully transparent (the
            // list itself is left alone: removing entries would need NameTagRenderObject's destructor).
            if (hideOthers && at == std::string::npos) {
                NameTags::Scale(tag) = 0.f;
                NameTags::TagColor(tag).a = 0.f;
                NameTags::TextColor(tag).a = 0.f;
                continue;
            }
            const auto* mark = OriginMarks::MatchMarkName(text, marks);
            if (at != std::string::npos) {
                ownTag = true;
                if (nick) {
                    localTagColor.store(MyClientAutoRq::NameColor(text));
                    text.replace(at, real.size(), nickName);
                    // The game measured the real name: fit the background to the nick (test227: the nick was
                    // narrower, so the background stuck out on the right).
                    if (int* half = std::get_if<int>(&NameTags::MeshOrBackgroundSize(tag)))
                        *half = (std::max)(0, *half + MyClientCompositor::NickHalfWidthDelta(real, nickName));
                }
            }
            char prefix[6];
            if (!mark || !OriginMarks::Prefix(text, mark->tier, prefix)) continue;
            const float lineHeight = NameTags::LineHeight(tag);
            int* width = nullptr;
            if (logoCount < MyClientCompositor::kMaxNameMarks && NameTags::Scale(tag) > 0.f) {
                width = std::get_if<int>(&NameTags::MeshOrBackgroundSize(tag));
            }
            const int before = width ? *width : 0;
            const auto capacity = text.capacity();
            // The tier uses only the colour bytes. The logo is still drawn as an image.
            const int spaces = MyClientCompositor::StyleNameMark(text, std::string_view(prefix + 3, 3), lineHeight, width);
            if (text.capacity() != capacity) OriginMarks::statMarkAlloc.fetch_add(1, std::memory_order_relaxed);
            if (!width || spaces < 0) continue;
            if (spaces && !nameLogoWidenedLogged.exchange(true, std::memory_order_relaxed))
                MyClientLog::Get().info("Name tag logo: widened by {} spaces, width {} -> {}", spaces, before, *width);
            auto& logo = logoTags[logoCount++];
            const auto& pos = NameTags::PositionOf(tag);
            logo.pos[0] = pos.x; logo.pos[1] = pos.y; logo.pos[2] = pos.z;
            logo.scale = NameTags::Scale(tag);
            logo.lineHeight = lineHeight;
            logo.width = static_cast<float>(*width);
            static std::atomic<bool> logoFieldsLogged{false};
            if (!logoFieldsLogged.exchange(true, std::memory_order_relaxed))
                MyClientLog::Get().info("Name tag logo fields: pos=({:.2f}, {:.2f}, {:.2f}) scale={:.4f} lineHeight={:.2f} width={}",
                                        pos.x, pos.y, pos.z, logo.scale, lineHeight, *width);
        }
        // Not over the game's menus (the settings screen showed them: author 2026-12-10); kept in chat.
        const uint32_t screens = gameScreenBits.load(std::memory_order_relaxed);
        const bool logosShown = MyClientCompositor::NameLogosShown((screens & MyClientFeatures::GameMenuOpen) != 0,
                                                                   (screens & MyClientFeatures::GameChatOpen) != 0);
        MyClientCompositor::SetNameMarks(logoTags, logosShown ? logoCount : 0, frame);
        // Nametag status: your own tag really is in the list the game draws.
        if (ownTag && nametagWanted.load(std::memory_order_relaxed)) nametagAppliedAt.store(GetTickCount64());
    } catch (...) {}
    return filled;
}
bool nameTagsHooked = false;

// Nametag (your own tag in third person): the game leaves the local player out of extractNameTags with one
// conditional jump right before a virtual bool call on the actor. Turning that jump into NOPs makes the game
// build your own tag like anyone else's; Nick then renames it in the hook above. The bytes are the pattern
// other Bedrock clients use for this check; the patch is only made when exactly one match is found, and the
// original bytes are put back whenever Nametag/Nick is off or the view is first person.
constexpr int OwnTagPattern[] = {0x0F, 0x84, -1, -1, -1, -1, 0x49, 0x8B, 0x45, -1, 0x49, 0x8B, 0xCD, 0x48, 0x8B, 0x80,
                                 -1, -1, -1, -1, 0xFF, 0x15, -1, -1, -1, -1, 0x84, 0xC0, 0x0F, 0x85};
constexpr size_t OwnTagJumpSize = 6;   // 0F 84 rel32
uint8_t* ownTagJump = nullptr;         // render thread
uint8_t ownTagOriginal[OwnTagJumpSize] = {};
bool ownTagSearched = false, ownTagPatched = false;

// Matches of the pattern in [begin, end) (readable memory only); stops counting at 2.
int FindOwnTagJump(uint8_t* begin, uint8_t* end, uint8_t*& found)
{
    int matches = 0;
    constexpr size_t n = sizeof(OwnTagPattern) / sizeof(OwnTagPattern[0]);
    for (uint8_t* p = begin; p + n <= end && matches < 2; p++) {
        size_t i = 0;
        while (i < n && (OwnTagPattern[i] < 0 || p[i] == static_cast<uint8_t>(OwnTagPattern[i]))) i++;
        if (i != n) continue;
        // A forward jump within the same function (the loop's "next actor").
        int32_t rel = 0;
        std::memcpy(&rel, p + 2, sizeof rel);
        if (rel <= 0 || rel > 0x4000) continue;
        found = p;
        matches++;
    }
    return matches;
}

// The readable, executable range of the region that holds `address`, clamped to [address, address + limit).
bool CodeRange(const void* address, size_t limit, uint8_t*& begin, uint8_t*& end)
{
    MEMORY_BASIC_INFORMATION info{};
    if (!address || !VirtualQuery(address, &info, sizeof info) || info.State != MEM_COMMIT) return false;
    const DWORD exec = PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    if (!(info.Protect & exec)) return false;
    begin = static_cast<uint8_t*>(const_cast<void*>(address));
    uint8_t* regionEnd = static_cast<uint8_t*>(info.BaseAddress) + info.RegionSize;
    end = (regionEnd - begin > static_cast<ptrdiff_t>(limit)) ? begin + limit : regionEnd;
    return end > begin;
}

// 2026-11-03 log: the fixed pattern found nothing in this game version ("0 matches in game code"). The same check
// with other registers / another call form: a forward jz rel32, then within 40 bytes a virtual call
// (mov rax,[rax+disp32] then call) whose bool result is tested (test al,al) and jumped on. Only inside
// extractNameTags. Up to 8 candidates are kept for the log.
int FindOwnTagJumpLoose(uint8_t* begin, uint8_t* end, uint8_t*& found, std::vector<uint8_t*>& candidates)
{
    int matches = 0;
    for (uint8_t* p = begin; p + 46 <= end; p++) {
        if (p[0] != 0x0F || p[1] != 0x84) continue;
        int32_t rel = 0;
        std::memcpy(&rel, p + 2, sizeof rel);
        if (rel <= 0 || rel > 0x4000) continue;
        uint8_t* q = p + 6;
        bool vtableLoad = false, call = false, tested = false;
        for (int i = 0; i < 40 && !tested; i++) {
            const uint8_t* c = q + i;
            if (c[0] == 0x48 && c[1] == 0x8B && c[2] == 0x80) vtableLoad = true;                       // mov rax,[rax+disp32]
            if (vtableLoad && ((c[0] == 0xFF && (c[1] == 0x15 || c[1] == 0xD0 || c[1] == 0x50 || c[1] == 0x90)) ||
                               c[0] == 0xE8))
                call = true;
            if (call && c[0] == 0x84 && c[1] == 0xC0 && (c[2] == 0x0F || c[2] == 0x74 || c[2] == 0x75)) tested = true;
        }
        if (!tested) continue;
        if (candidates.size() < 8) candidates.push_back(p);
        found = p;
        matches++;
    }
    return matches;
}

void LocateOwnTagJump()
{
    if (ownTagSearched) return;
    ownTagSearched = true;
    auto& log = MyClientLog::Get();
    try {
        void* fn = reinterpret_cast<void*>(MyClientGame::Target("?extractNameTags@LevelRendererPlayer@@UEBA?AUNameTagRenderObjectCollection@@AEAVScreenContext@@@Z"));
        uint8_t *begin = nullptr, *end = nullptr, *found = nullptr;
        int matches = 0;
        const char* where = "extractNameTags";
        if (fn && CodeRange(fn, 0x6000, begin, end)) matches = FindOwnTagJump(begin, end, found);
        if (matches == 0) {
            // Not inside the function itself: the whole code section of the game, still exactly one match.
            where = "game code";
            found = nullptr;
            const auto module = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
            const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
            const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(module + dos->e_lfanew);
            const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
            for (WORD i = 0; i < nt->FileHeader.NumberOfSections && matches < 2; i++, section++) {
                if (!(section->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
                uint8_t* sBegin = module + section->VirtualAddress;
                uint8_t* sEnd = sBegin + section->Misc.VirtualSize;
                uint8_t* hit = nullptr;
                const int m = FindOwnTagJump(sBegin, sEnd, hit);
                if (m > 0) { matches += m; found = hit; }
            }
        }
        std::vector<uint8_t*> loose;
        if (matches == 0 && fn && CodeRange(fn, 0x6000, begin, end)) {
            uint8_t* hit = nullptr;
            const int m = FindOwnTagJumpLoose(begin, end, hit, loose);
            const auto base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
            for (uint8_t* c : loose) {
                std::string bytes;
                char b[4];
                for (int i = 0; i < 40; i++) { std::snprintf(b, sizeof b, "%02X ", c[i]); bytes += b; }
                log.info("Nametag: candidate at extractNameTags+0x{:X} (+0x{:X}): {}", static_cast<uint64_t>(c - begin),
                         static_cast<uint64_t>(c - base), bytes);
            }
            // Only logged, not patched: a wrong jump turned into NOPs could make the game read past a check it needs
            // (a crash). The right candidate is picked from the log and its bytes become the new pattern.
            log.info("Nametag: {} loose candidates in extractNameTags (not patched; for the next version's pattern).", m);
            (void)hit;
        }
        if (matches == 1 && found) {
            ownTagJump = found;
            std::memcpy(ownTagOriginal, found, OwnTagJumpSize);
            log.info("Nametag: own-tag check found in {} (+0x{:X}).", where,
                     static_cast<uint64_t>(found - reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr))));
        } else {
            log.warn("Nametag: own-tag check not found ({} matches in {}); your own name tag and Nick cannot be shown.",
                     matches, where);
        }
    } catch (...) {
        log.warn("Nametag: searching the own-tag check failed.");
    }
}

bool WriteCode(uint8_t* at, const uint8_t* bytes, size_t size)
{
    DWORD old = 0;
    if (!VirtualProtect(at, size, PAGE_EXECUTE_READWRITE, &old)) return false;
    std::memcpy(at, bytes, size);
    VirtualProtect(at, size, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, size);
    return true;
}

// Once per frame, before the game draws it (never while extractNameTags runs).
void UpdateOwnTag()
{
    bool want = active.load(std::memory_order_relaxed) && nametagWanted.load(std::memory_order_relaxed);
    if (want) {
        try {
            const auto client = MyClientGame::Client();
            // 0 = first person: your own tag would sit in front of the camera.
            want = kGameOptionsUsable && client && Calls::LocalPlayerOf(*client) && MyClientGame::GameOptions::Perspective(MyClientGame::getOptions(*client)) != 0;
        } catch (...) { want = false; }
    }
    // The per-build site found in the stored game images first; the old pattern search only where it is unknown.
    if (SetOwnTagPatch(want)) return;
    if (want) LocateOwnTagJump();
    if (!ownTagJump || want == ownTagPatched) return;
    static const uint8_t nops[OwnTagJumpSize] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    if (WriteCode(ownTagJump, want ? nops : ownTagOriginal, OwnTagJumpSize)) ownTagPatched = want;
}

// Clouds are an engine option, not a resource-pack reload. Remember the user's setting for this options
// object and restore it when the request/lease ends. Never dereference an options object from an old client.
void UpdateCloudOption()
{
    static IOptionRegistry* held = nullptr;
    static bool original = true;
    const auto client = kGameOptionsUsable ? MyClientGame::Client() : nullptr;
    if (!client) { held = nullptr; return; }
    auto& options = MyClientGame::getOptions(*client);
    if (held && held != &options) held = nullptr;
    const bool wanted = active.load(std::memory_order_relaxed) && noCloudsWanted.load(std::memory_order_relaxed);
    if (wanted) {
        if (!held) { original = MyClientGame::GameOptions::RenderClouds(options); held = &options; }
        if (MyClientGame::GameOptions::RenderClouds(options)) {
            MyClientGame::GameOptions::SetRenderClouds(options, false);
            MyClientLog::Get().info("Optimization: clouds hidden through the game's render-clouds option");
        }
    } else if (held) {
        if (MyClientGame::GameOptions::RenderClouds(options) != original) MyClientGame::GameOptions::SetRenderClouds(options, original);
        held = nullptr;
        MyClientLog::Get().info("Optimization: the original render-clouds option was restored");
    }
}

// Fast Inventory (test334): the game's own Screen Animations setting off while the module is on (ScreenAnimations.h),
// through the setting's own load(), which tells the game at once and does not save options.txt. The player's value is
// noted in %LOCALAPPDATA%\MyClient\screen-animations.txt until a start shows that options.txt has it.
std::filesystem::path ScreenAnimationsNote()
{
    const auto local = TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA");
    return local.empty() ? local : local / L"MyClient" / L"screen-animations.txt";
}
Option* ScreenAnimationsOption(ClientInstance& client)
{
    namespace Options = MyClientGame::GameOptions;
    auto& options = MyClientGame::getOptions(client);
    for (int id = 0; id < 1024; ++id) {
        const auto option = Options::Find(options, id);
        if (option && *option && Options::ImplOf(**option) && Options::SaveTag(Options::ImplOf(**option)) == "screen_animations") return *option;
    }
    return nullptr;
}
void UpdateScreenAnimations()
{
    static MyClientScreens::Keeper keeper = [] {
        std::error_code ec;
        const auto note = ScreenAnimationsNote();
        return MyClientScreens::Keeper(!note.empty() && std::filesystem::exists(note, ec) ? std::optional<bool>(true) : std::nullopt);
    }();
    static IOptionRegistry* held = nullptr;
    static Option* option = nullptr;
    const auto client = kGameOptionsUsable ? MyClientGame::Client() : nullptr;
    if (!client) { held = nullptr; option = nullptr; return; }
    auto& options = MyClientGame::getOptions(*client);
    const bool wanted = active.load(std::memory_order_relaxed) && fastScreensWanted.load(std::memory_order_relaxed);
    if (held != &options) {   // a new set of settings: looked at from the start, with what is noted
        held = &options;
        option = nullptr;
        keeper = MyClientScreens::Keeper(keeper.Note());
    }
    if (keeper.Idle(wanted) || !fastScreensUsable.load(std::memory_order_relaxed)) return;
    if (!option) {
        option = ScreenAnimationsOption(*client);
        if (!option) {
            fastScreensUsable.store(false);
            MyClientLog::Get().warn("Fast Inventory: the game's screen_animations setting was not found; the pack is used instead");
            return;
        }
    }
    const auto step = keeper.Next(wanted, MyClientGame::GameOptions::BoolValueOf(*option));
    if (step.noteChanged) {
        std::error_code ec;
        const auto note = ScreenAnimationsNote();
        if (!note.empty()) {
            if (keeper.Note()) {
                std::filesystem::create_directories(note.parent_path(), ec);
                std::ofstream(note, std::ios::binary | std::ios::trunc) << "1";
            } else std::filesystem::remove(note, ec);
        }
    }
    if (step.set) {
        MyClientGame::GameOptions::Load(*option, *step.set ? "1" : "0");
        const bool now = MyClientGame::GameOptions::BoolValueOf(*option);
        MyClientLog::Get().info("Fast Inventory: the game's screen animations {} (now {})", *step.set ? "put back" : "off", now);
        if (now != *step.set) fastScreensUsable.store(false);   // refused: not asked again every frame, the pack is used
    }
}

// Left Hand: your player and the camera view for this frame (see leftHandOwnPlayer).
void UpdateLeftHandView()
{
    const void* own = nullptr;
    bool firstPersonView = false;
    if (leftHandWanted.load(std::memory_order_relaxed) && active.load(std::memory_order_relaxed)) {
        try {
            const auto client = MyClientGame::Client();
            if (client) {
                own = Calls::LocalPlayerOf(*client);
                firstPersonView = own && (!kGameOptionsUsable || MyClientGame::GameOptions::Perspective(MyClientGame::getOptions(*client)) == 0);
            }
        } catch (...) { own = nullptr; firstPersonView = false; }
    }
    leftHandOwnPlayer.store(own, std::memory_order_relaxed);
    leftHandFirstPersonView.store(firstPersonView, std::memory_order_relaxed);
}

// Hitbox: the boxes are taken at the game tick, but the game draws an actor between its last two tick
// positions (getInterpolatedPosition with this frame's alpha). Each box is moved by the same amount, so it
// stays on the moving actor instead of jumping 20 times a second. An actor no longer in the level keeps
// its box where it was.
// ---- Replay camera path (HUD -> DLL, ReplayCameraChannel.h; docs/superpowers/specs/2026-11-12-replay-camera-editor-design.md) ----
// While the HUD says the camera follows the path, the free-camera viewer (the local player, a spectator of the
// replay server) is put at the path's pose before every frame is drawn. The position goes in as the eye position:
// the player's own eye offset (getEyePos - position) is taken off, and the collision box moves by the same step
// so the game's next movement tick does not pull the player back. Nothing is touched when the HUD is not playing a
// path (eyes view, paused HUD, no HUD, fewer than two points).
MyClientReplayCameraChannel::Channel replayCameraChannel;
uint64_t replayCameraOpenAt = 0;
bool replayCameraLogged = false;

// The game's eye position is one tick behind the body (MyClientHitboxLook::EyesNow).
GameWorld::Vec3 EyesNow(const GameWorld::Vec3& eyes, const GameWorld::Motion& motion)
{
    const auto now = MyClientHitboxLook::EyesNow({eyes.x, eyes.y, eyes.z}, {motion.previous->x, motion.previous->y, motion.previous->z},
                                                 {motion.position->x, motion.position->y, motion.position->z});
    return {now.x, now.y, now.z};
}

void ApplyReplayCamera()
{
    const uint64_t tick = GetTickCount64();
    const DWORD pid = GetCurrentProcessId();
    if (!replayCameraChannel.Data())
    {
        if (tick - replayCameraOpenAt < 500) return;
        replayCameraOpenAt = tick;
        if (!replayCameraChannel.Open(pid, false)) return;
    }
    MyClientReplayCameraChannel::Shared shared{};
    if (!replayCameraChannel.Snapshot(pid, shared)) return;
    const uint64_t now = MyClientReplayCameraChannel::NowMicros();
    if (!shared.active || shared.count < 2 || !MyClientReplayCameraChannel::Fresh(shared.at, now)) return;
    static std::vector<MyClientReplayCamera::Keyframe> path;
    static MyClientReplayCameraChannel::Steady steady;
    MyClientReplayCameraChannel::Read(shared, path);
    MyClientReplayCamera::Pose pose{};
    const double t = steady.Next(MyClientReplayCameraChannel::TimeAt(shared, now), shared.paused != 0);
    if (!MyClientReplayCamera::Evaluate(path, t, pose)) return;
    try {
        const auto client = MyClientGame::Client();
        auto* player = client ? Calls::LocalPlayerOf(*client) : nullptr;
        // Actor::getEyePos as a plain function (`this` first; the returned Vec3 goes through a buffer).
        using EyeFn = GameWorld::Vec3* (*)(const Actor*, GameWorld::Vec3*);
        static const auto getEye = MyClientGame::ResolveFunction<EyeFn>(MyClientGame::Symbols::EyePos);
        if (!player || !getEye) return;
        Actor& actor = GameWorld::AsActor(GameWorld::AsPlayer(*player));
        GameWorld::Motion motion;
        if (!GameWorld::MotionOf(actor, motion)) return;
        GameWorld::Vec3& position = *motion.position;
        const GameWorld::Vec3 eye = EyesNow(GameWorld::CallReturning(getEye, &actor), motion);
        const GameWorld::Vec3 target{pose.x - (eye.x - position.x), pose.y - (eye.y - position.y), pose.z - (eye.z - position.z)};
        const GameWorld::Vec3 step{target.x - position.x, target.y - position.y, target.z - position.z};
        GameWorld::Box& box = *motion.box;
        box.min.x += step.x; box.min.y += step.y; box.min.z += step.z;
        box.max.x += step.x; box.max.y += step.y; box.max.z += step.z;
        position = target;
        *motion.previous = target;   // no blend from the old place within the frame
        *motion.delta = GameWorld::Vec3{0.f, 0.f, 0.f};
        *motion.rotation = GameWorld::Vec2{pose.pitch, pose.yaw};
        *motion.previousRotation = GameWorld::Vec2{pose.pitch, pose.yaw};
        MyClientTools::HoldCameraLevel();
        if (!replayCameraLogged)
        {
            replayCameraLogged = true;
            MyClientLog::Get().info("Replay camera: following a path of {} points (eye offset {:.2f},{:.2f},{:.2f})", shared.count,
                                    eye.x - position.x + step.x, eye.y - position.y + step.y, eye.z - position.z + step.z);
        }
    } catch (...) {}
}

// ---- Replay editor preview and video export (ReplayVideoChannel.h; spec parts 3 and 5) ----
// Every frame: the editor's preview box goes to the in-game drawing; an export runs one frame at a time: the HUD asks
// for frame N (after moving the replay on), the frame `waitFrames` presents later is read back, shrunk and encoded,
// and frame N is reported done. Any failure stops it, deletes the file and says why.
// The editor clip's Look for the game (version-2 video channel): its FOV for FovHook, hide-the-HUD for the options.
std::atomic<float> replayLookFov{0.f};
std::atomic<bool> replayLookHideGui{false};

MyClientReplayVideo::Channel videoChannel;
uint64_t videoOpenAt = 0;
struct VideoExportState {
    uint32_t id = 0;                    // the export running (0 = none)
    uint32_t requested = MyClientReplayVideo::NoFrame;
    uint32_t done = MyClientReplayVideo::NoFrame;
    uint32_t state = MyClientReplayVideo::Idle;
    uint32_t width = 0, height = 0;     // the game picture of the first frame
    uint64_t requestedAt = 0;           // when the HUD's request for `pending` came in
    uint32_t pending = MyClientReplayVideo::NoFrame;   // asked by the HUD, not yet handed to the in-game drawing
    std::string error;
} video;
// Before a frame is captured the game gets at least this long (its own tick is 50 ms) to take in the records the
// step sent, on top of a few presents (review 2026-11-12: three presents at 144 fps are only 21 ms).
constexpr uint64_t VideoSettleMs = 70;

void TickReplayVideo()
{
    const uint64_t tick = GetTickCount64();
    const DWORD pid = GetCurrentProcessId();
    if (!videoChannel.IsOpen())
    {
        replayLookFov.store(0.f, std::memory_order_relaxed);
        replayLookHideGui.store(false, std::memory_order_relaxed);
        if (tick - videoOpenAt < 500) { if (video.id) { MyClientVideo::Cancel(); video = {}; } return; }
        videoOpenAt = tick;
        if (!videoChannel.Open(pid, false)) { MyClientCompositor::SetPreview(false, 0, 0, 0, 0); return; }
    }
    MyClientReplayVideo::Shared s{};
    if (!videoChannel.With([&](MyClientReplayVideo::Shared& live) { s = live; })) return;
    if (!MyClientReplayVideo::Valid(s, pid)) { replayLookFov.store(0.f); replayLookHideGui.store(false); return; }
    const bool hudFresh = MyClientReplayVideo::Fresh(s.hudAt, tick, 3000);
    replayLookFov.store(hudFresh ? MyClientReplayVideo::LookFov(s.lookFov) : 0.f, std::memory_order_relaxed);
    replayLookHideGui.store(hudFresh && s.lookHideGui == 1, std::memory_order_relaxed);
    const MyClientReplayFx::Params fx = hudFresh ? MyClientReplayFx::Sane(MyClientReplayFx::Params{s.fxColor, s.fxBrightness, s.fxSaturation, s.fxVignette})
                                                 : MyClientReplayFx::Params{};
    MyClientCompositor::SetPreviewFx(fx.color, fx.brightness, fx.saturation, fx.vignette);
    MyClientCompositor::SetPreview(hudFresh && MyClientReplayVideo::PreviewWanted(s.previewX, s.previewY, s.previewW, s.previewH),
                                   s.previewX, s.previewY, s.previewW, s.previewH);

    const auto fail = [&](const std::string& why) {
        MyClientVideo::Cancel();
        MyClientCompositor::ResetCapture();
        video.state = MyClientReplayVideo::Failed;
        video.error = why;
        MyClientLog::Get().warn("Replay export stopped: {}", why);
    };
    // A new export.
    if (hudFresh && s.exportId && s.exportId != video.id)
    {
        if (MyClientVideo::Running()) MyClientVideo::Cancel();
        MyClientCompositor::ResetCapture();   // nothing of an earlier export may come in as this one's frame
        video = {};
        video.id = s.exportId;
        std::string error;
        const auto pathEnd = std::find(std::begin(s.path), std::end(s.path), L'\0');
        std::wstring path(std::begin(s.path), pathEnd);
        if (MyClientVideo::Begin(path, static_cast<int>(s.exportWidth), static_cast<int>(s.exportHeight), static_cast<int>(s.exportFps),
                                 s.exportBitrate, error))
        {
            video.state = MyClientReplayVideo::Running;
            MyClientLog::Get().info("Replay export started: {}x{} at {} fps, {} bit/s", s.exportWidth, s.exportHeight, s.exportFps, s.exportBitrate);
        }
        else fail(error);
    }
    if (video.id && video.id == s.exportId && video.state == MyClientReplayVideo::Running)
    {
        if (s.finish == MyClientReplayVideo::Cancel)
        {
            MyClientVideo::Cancel();
            MyClientCompositor::ResetCapture();
            video.state = MyClientReplayVideo::Idle;
            video.error = "cancelled";
        }
        else if (!hudFresh) fail("the HUD stopped answering");
        else
        {
            std::vector<uint32_t> pixels;
            uint32_t w = 0, h = 0;
            std::string error;
            switch (MyClientCompositor::TakeCapture(pixels, w, h, error))
            {
            case MyClientCompositor::CaptureResult::Ready:
                if (video.requested == MyClientReplayVideo::NoFrame) break;   // not asked for in this export
                if (video.width && (w != video.width || h != video.height)) { fail("the game window changed size during the export"); break; }
                video.width = w; video.height = h;
                MyClientReplayFx::Apply(pixels.data(), static_cast<int>(w), static_cast<int>(h), static_cast<int>(w), fx);   // the Effect item
                if (!MyClientVideo::Write(pixels.data(), static_cast<int>(w), static_cast<int>(h), static_cast<int>(w * 4), video.requested, error)) fail(error);
                else video.done = video.requested;
                break;
            case MyClientCompositor::CaptureResult::Failed:
                fail(error);
                break;
            default:
                break;
            }
            if (video.state == MyClientReplayVideo::Running && s.requestFrame != MyClientReplayVideo::NoFrame &&
                s.requestFrame != video.requested && s.requestFrame != video.pending && video.done == video.requested)
            {
                video.pending = s.requestFrame;
                video.requestedAt = tick;
            }
            if (video.state == MyClientReplayVideo::Running && video.pending != MyClientReplayVideo::NoFrame && tick - video.requestedAt >= VideoSettleMs)
            {
                video.requested = video.pending;
                video.pending = MyClientReplayVideo::NoFrame;
                MyClientCompositor::RequestCapture(s.waitFrames);
            }
            if (video.state == MyClientReplayVideo::Running && s.finish == MyClientReplayVideo::Close && video.done == video.requested)
            {
                if (MyClientVideo::Finish(error)) { video.state = MyClientReplayVideo::Done; MyClientLog::Get().info("Replay export finished: {} frames", video.done + 1); }
                else fail(error);
            }
        }
    }
    videoChannel.With([&](MyClientReplayVideo::Shared& live) {
        if (!MyClientReplayVideo::Valid(live, pid)) return;
        live.dllAt = tick;
        live.dllExportId = video.id;
        live.state = video.state;
        live.doneFrame = video.done;
        live.backWidth = video.width; live.backHeight = video.height;
        MyClientReplayVideo::SetError(live, video.error);
    });
}

// Game thread: hides the game's HUD while the editor clip asks for it and shows it again after (the game's own option;
// MyClient never reads it, so a HUD the player hid with F1 comes back too). Not on 1.26.45 (kGameOptionsUsable).
void TickReplayHideGui(ClientInstance& client)
{
    if constexpr (!kGameOptionsUsable) return;
    static bool applied = false;
    const bool want = replayLookHideGui.load(std::memory_order_relaxed);
    if (want == applied) return;
    try {
        MyClientGame::GameOptions::SetHideGui(MyClientGame::getOptions(client), want);
        applied = want;
        MyClientLog::Get().info("Replay look: game HUD {}", want ? "hidden" : "shown again");
    } catch (...) {
        applied = want;   // not again every frame
        MyClientLog::Get().warn("Replay look: the game's HUD option could not be set");
    }
}

void UpdateHitboxShifts(float alpha)
{
    MyClientHitboxWorld::Look looks{};
    MyClientGame::HitboxColors(looks.colors);
    looks.eye = hitboxEyeValue.load(std::memory_order_relaxed);
    looks.look = hitboxLookValue.load(std::memory_order_relaxed);
    MyClientHitboxWorld::BeginFrame(looks);
    if (!MyClientGame::HitboxRequested()) return;
    EnsureDrawHook();
    std::lock_guard g(hitboxActorsMutex);
    if (hitboxActors.empty() || hitboxActors.size() != hitboxActorPositions.size()) return;
    // Actor::getInterpolatedPosition(float) as a plain function (the returned Vec3 goes through a buffer).
    using LerpFn = GameWorld::Vec3* (*)(const Actor*, GameWorld::Vec3*, float);
    static const auto getLerp = MyClientGame::ResolveFunction<LerpFn>(MyClientGame::Symbols::InterpolatedPosition);
    if (!getLerp) return;
    try {
        auto level = MyClientGame::WorldLevel();
        if (!level) return;
        std::vector<float> shifts(hitboxActors.size() * 3, 0.0f);
        std::vector<Actor*> living = MyClientGame::LevelRead::RuntimeActors(*level);
        // The own player, should the game's list be without it.
        if (const auto client = MyClientGame::Client())
            if (LocalPlayer* self = Calls::LocalPlayerOf(*client); self && std::find(living.begin(), living.end(), &GameWorld::AsActor(GameWorld::AsPlayer(*self))) == living.end())
                living.push_back(&GameWorld::AsActor(GameWorld::AsPlayer(*self)));
        for (Actor* actor : living) {
            if (!actor) continue;
            for (size_t i = 0; i < hitboxActors.size(); i++) {
                if (hitboxActors[i] != actor) continue;
                const GameWorld::Vec3 smooth = GameWorld::CallReturning(getLerp, actor, alpha);
                const GameWorld::Vec3& then = hitboxActorPositions[i];
                const float dx = smooth.x - then.x, dy = smooth.y - then.y, dz = smooth.z - then.z;
                // More than a few blocks means a teleport (or a bad read): leave that box where it is.
                if (std::isfinite(dx) && std::isfinite(dy) && std::isfinite(dz) && dx * dx + dy * dy + dz * dz < 16.0f) {
                    shifts[i * 3] = dx; shifts[i * 3 + 1] = dy; shifts[i * 3 + 2] = dz;
                }
                MyClientHitboxWorld::Place(*actor, &shifts[i * 3], alpha);
                break;
            }
        }
        MyClientCompositor::SetBoxShifts(shifts.data(), hitboxBoxCount);
    } catch (...) {}
}

std::string RenderSkipSummary();   // below, with the Optimization render hooks
void TickReplayJoin(void* gameArgs);   // below, with the replay recorder
MYCLIENT_TYPE_INSTANCE_HOOK(FrameHook, MyClientHook::Priority::Normal, GameRendererGate,
                      MyClientGame::Symbol{"?renderCurrentFrame@GameRenderer@@QEAAXM@Z"}, void, float alpha)
{ MYCLIENT_HOOK_TIME;
    // The game's client for MyClientGame::Client() (GameState.h), instead of LeviLamina's getClientInstance().
    // mPrimaryClient is a NotNullNonOwnerPtr<IClientInstance> (gsl::not_null around a NonOwnerPointer).
    MyClientGame::NoteClient(Draw::PrimaryClient(*reinterpret_cast<const GameRenderer*>(this)));
    // Before the frame: the Compositor may present it while the game is still inside renderCurrentFrame.
    UpdateOwnTag();   // also runs when inactive, so the original bytes come back
    UpdateLeftHandView();
    try { UpdateCloudOption(); }
    catch (...) { /* A failed option update must not interrupt the game's frame. */ }
    try { UpdateScreenAnimations(); }
    catch (...) { fastScreensUsable.store(false); }
    try { MyClientTools::BeforeFrame(active.load(), hudMenuWanted.load(std::memory_order_relaxed)); }
    catch (...) { /* as above */ }
    if (active.load()) UpdateHitboxShifts(alpha);
    if (active.load()) ApplyReplayCamera();   // before the frame is drawn: this frame already shows the path
    MyClientCompositor::PollPresentationHooks();
    { MyClientProfile::GameScope prof(MyClientProfile::GameFrame); origin(alpha); }
    if (MyClientFpsBenchmark::Stage1::capture.load(std::memory_order_relaxed) ==
        MyClientFpsBenchmark::Stage1::Capture::Ready)
        MyClientFpsBenchmark::Stage1::Frame(gameScreenBits.load(), {
            MyClientGame::FrameGenMultiplier(frameGenField.load()) >= 2 ? MyClientFpsBenchmark::State::No : MyClientFpsBenchmark::State::Yes,
            fpsLimitWanted.load() ? MyClientFpsBenchmark::State::No : MyClientFpsBenchmark::State::Unknown,
            MyClientFpsBenchmark::State::Unknown});
    if (!active.load()) return;
    {
        MyClientProfile::Scope prof(MyClientProfile::Frame);
        PublishFps();
        static int observedDistance = -1;
        static uint64_t distanceChecked = 0, distanceSampleAt = 0;
        const auto distanceNow = GetTickCount64();
        if (distanceNow - distanceChecked >= 500) {
            distanceChecked = distanceNow;
            try { if (const auto client = kGameOptionsUsable ? MyClientGame::Client() : nullptr) {
                const int distance = MyClientGame::GameOptions::ViewDistance(MyClientGame::getOptions(*client));
                if (distance != observedDistance || distanceNow - distanceSampleAt >= 5000) {
                    float fps = 0; uint64_t at = 0; frames.Read(distanceNow, fps, at);
                    MyClientLog::Get().info("Render Distance audit: option {} -> {} chunks; HUD Optimization flag={} FPS={} fpsAt={} (input source not inferred)",
                        observedDistance, distance, optimizationAuditMaster.load(), fps, at);
                    observedDistance = distance; distanceSampleAt = distanceNow;
                }
            }} catch (...) {}
        }
        TrackGameScreens();
        try { NoteGameFolder(false); } catch (...) {}
        RunPendingTextureReload();
        if (const auto client = MyClientGame::Client()) {
            try { PollTitleResourceCompletion(*client); ObserveInitialChatProfile(*client); MyClientJavaChat::Tick(*client); }
            catch (...) { MyClientLog::Get().warn("Resources: completion/chat publication could not be observed this frame"); }
            TickGameLanguage(*client);
            TickReplayHideGui(*client);
        }
        TickReplayJoin(nullptr);
        try { TickReplayVideo(); } catch (...) {}
    }
    renderedFrames.fetch_add(1, std::memory_order_relaxed);
    // Perf: once a minute (general cost, not tied to a check in progress).
    const std::string perf = MyClientProfile::Summary(GetTickCount64(), 60000);
    if (!perf.empty()) {
        auto& log = MyClientLog::Get();
        log.info("{}", perf);
        const std::string skips = RenderSkipSummary();
        if (!skips.empty()) log.info("{}", skips);
        // Left Hand is still being checked in the game (VERIFY.md 5): its counters, only while it is on.
        const uint32_t calls = statLeftHandCalls.exchange(0), passes = statFirstPersonPasses.exchange(0),
                       first = statLeftHandFirst.exchange(0), restored = statLeftHandRestored.exchange(0);
        if (leftHandWanted.load())
            log.info("Left Hand check: wanted={} hooked={} itemDraws={} ownDraws={} firstPersonView={} firstPersonPasses={} "
                     "firstPersonMeshes={} firstPerson={} mirroredMeshes={} restored={} itemInHandPasses={} mirroredPasses={}",
                     true, leftHandHooked, calls, statLeftHandOwn.exchange(0), leftHandFirstPersonView.load(), passes,
                     statFirstPersonMeshes.exchange(0), first, statLeftHand.exchange(0), restored,
                     statItemInHandPasses.exchange(0), statItemInHandMirrored.exchange(0));
    }
}

// ---- HUD cost (measurement only: each hook calls the game's function unchanged and times it) ----
// For the Perf line: how much of a frame the game's own HUD takes, split into its per-frame update
// (UIScene::frameUpdate, with HudScreenController::tick and the item slots' update inside it) and its
// drawing (UIScene::render, with the item icons' InventoryItemRenderer::render inside it).
// Mangled from the SDK declarations (virtual public members, MSVC x64); a name this game build lacks is skipped.
inline uintptr_t UiUpdateSymbol()
{
    return MyClientGame::ResolveFirst({"?frameUpdate@UIScene@@UEAAXAEAVMinecraftUIFrameUpdateContext@@@Z"});
}
inline uintptr_t UiRenderSymbol()
{
    return MyClientGame::ResolveFirst({"?render@UIScene@@UEAAXAEAVScreenContext@@AEBUFrameRenderObject@@@Z"});
}
inline uintptr_t HudTickSymbol()
{
    return MyClientGame::ResolveFirst({"?tick@HudScreenController@@UEAA?AW4DirtyFlag@ui@@XZ",
                                       "?tick@HudScreenController@@MEAA?AW4DirtyFlag@ui@@XZ"});
}
inline uintptr_t ItemUpdateSymbol()
{
    return MyClientGame::ResolveFirst({"?update@InventoryItemRenderer@@UEAA_NAEAVIClientInstance@@AEAVUIControl@@AEBVUIScene@@@Z"});
}
inline uintptr_t ItemRenderSymbol()
{
    return MyClientGame::ResolveFirst(
        {"?render@InventoryItemRenderer@@UEAAXAEAVMinecraftUIRenderContext@@AEAVIClientInstance@@AEAVUIControl@@H@Z"});
}

MYCLIENT_INSTANCE_HOOK(UiUpdateHook, MyClientHook::Priority::Normal, UiUpdateSymbol(), void, MinecraftUIFrameUpdateContext& context)
{ MYCLIENT_HOOK_TIME;
    MyClientProfile::GameScope prof(MyClientProfile::UiUpdate);
    origin(context);
}

MYCLIENT_INSTANCE_HOOK(UiRenderHook, MyClientHook::Priority::Normal, UiRenderSymbol(), void,
                 ScreenContext& screenContext, FrameRenderObject const& renderObj)
{ MYCLIENT_HOOK_TIME;
    MyClientProfile::GameScope prof(MyClientProfile::UiRender);
    origin(screenContext, renderObj);
}

MYCLIENT_INSTANCE_HOOK(HudTickHook, MyClientHook::Priority::Normal, HudTickSymbol(), ui::DirtyFlag)
{ MYCLIENT_HOOK_TIME;
    MyClientProfile::GameScope prof(MyClientProfile::HudTick);
    return origin();
}

MYCLIENT_INSTANCE_HOOK(ItemUpdateHook, MyClientHook::Priority::Normal, ItemUpdateSymbol(), bool,
                 IClientInstance& client, UIControl& owner, UIScene const& scene)
{ MYCLIENT_HOOK_TIME;
    MyClientProfile::GameScope prof(MyClientProfile::ItemUpdate);
    return origin(client, owner, scene);
}

MYCLIENT_INSTANCE_HOOK(ItemRenderHook, MyClientHook::Priority::Normal, ItemRenderSymbol(), void,
                 MinecraftUIRenderContext& renderContext, IClientInstance& client, UIControl& owner, int pass)
{ MYCLIENT_HOOK_TIME;
    MyClientProfile::GameScope prof(MyClientProfile::ItemRender);
    origin(renderContext, client, owner, pass);
}
bool hudCostHooked = false;

MYCLIENT_TYPE_INSTANCE_HOOK(FovHook, MyClientHook::Priority::Normal, LevelRendererPlayerGate,
                      MyClientGame::Symbol{"?getFov@LevelRendererPlayer@@QEBAMM_N@Z"}, float, float alpha, bool variable)
{ MYCLIENT_HOOK_TIME;
    float original = origin(alpha, variable);
    if (!active.load()) return original;
    MyClientProfile::Scope prof(MyClientProfile::Fov);
    // The replay editor clip's FOV replaces the game's (zoom still works on top of it).
    if (const float look = replayLookFov.load(std::memory_order_relaxed); look > 0.f) {
        static bool logged = false;
        if (!logged) { logged = true; MyClientLog::Get().info("Replay look: FOV {} (the game's was {})", look, original); }
        original = look;
    }
    bool own = false, playable = false;
    try {
        const auto client = MyClientGame::Client();
        // Never affect a secondary/split-screen camera or an inventory/chat menu.
        own = client && Draw::ClientOf(*reinterpret_cast<const LevelRendererPlayer*>(this)) == &*client && Calls::LocalPlayerOf(*client);
        playable = own && MyClientGame::isInWorldAndNotShowingAnyMenuScreens(*client);
    } catch (...) { playable = false; }
    if (variable && own && replayLookFov.load(std::memory_order_relaxed) <= 0.f) original = MyClientTools::Fov(original);   // the hand keeps its own
    MyClientFeatures::Command command{};
    command.at = zoomCommandAt.load(std::memory_order_acquire);
    const auto packed = zoomCommandFields.load(std::memory_order_relaxed);
    command.key = (packed >> 16) & 0xFFu;
    command.zoom = (packed >> 24) & 1u;
    command.reserved = packed & 0xFFFFu;
    const auto now = GetTickCount64();
    DWORD foregroundPid = 0;
    bool keyDown = false;
    if (command.zoom && playable && MyClientFeatures::Fresh(command.at, now, MyClientFeatures::CommandLeaseMs)) {
        GetWindowThreadProcessId(GetForegroundWindow(), &foregroundPid);
        keyDown = command.key > 0 && command.key < 255 && (GetAsyncKeyState(static_cast<int>(command.key)) & 0x8000);
    }
    const bool zoom = MyClientFeatures::WantsZoom(command, now, foregroundPid == GetCurrentProcessId(), playable, keyDown);
    const float result = MyClientFeatures::ZoomFov(original, zoom, MyClientFeatures::ZoomFactor(command.reserved & 0xFFFFu));
    MyClientFeatures::Telemetry camera{};
    if (variable && playable)
    {
        try {
            const auto client2 = MyClientGame::Client();
            // Actor::getEyePos / getInterpolatedPosition as plain functions (a returned Vec3 goes through a buffer).
            using EyeFn = GameWorld::Vec3* (*)(const Actor*, GameWorld::Vec3*);
            using LerpFn = GameWorld::Vec3* (*)(const Actor*, GameWorld::Vec3*, float);
            static const auto getEye = MyClientGame::ResolveFunction<EyeFn>(MyClientGame::Symbols::EyePos);
            static const auto getLerp = MyClientGame::ResolveFunction<LerpFn>(MyClientGame::Symbols::InterpolatedPosition);
            auto* local = client2 && getEye && getLerp ? Calls::LocalPlayerOf(*client2) : nullptr;
            const Actor* player = local ? &GameWorld::AsActor(GameWorld::AsPlayer(*local)) : nullptr;
            GameWorld::Vec3 pos{};
            GameWorld::Vec2 rot{};
            GameWorld::Motion motion;
            if (player && GameWorld::PositionOf(*player, pos) && GameWorld::RotationOf(*player, rot) &&
                GameWorld::MotionOf(const_cast<Actor&>(*player), motion))
            {
                // Interpolated eye position (smooth between ticks) + the game's own rotation.
                const auto eye = EyesNow(GameWorld::CallReturning(getEye, player), motion);
                const auto smooth = GameWorld::CallReturning(getLerp, player, alpha);
                auto& t = camera;
                t.camX = smooth.x + (eye.x - pos.x);
                t.camY = smooth.y + (eye.y - pos.y);
                t.camZ = smooth.z + (eye.z - pos.z);
                t.camPitch = rot.x;
                t.camYaw = rot.y;
                t.camFov = result;
                t.camAt = now;
                MyClientCompositor::SetCamera(t.camX, t.camY, t.camZ, t.camYaw, t.camPitch, t.camFov);
            }
        } catch (...) {}
    }
    // Optional telemetry must not stall rendering when the tick sampler/HUD owns the channel.
    std::unique_lock guard(featureMutex, std::try_to_lock);
    if (guard.owns_lock() && active.load() && channel.Data() && channel.Lock()) {
        auto& telemetry = channel.Data()->telemetry;
        if (camera.camAt) {
            telemetry.camAt = camera.camAt;
            telemetry.camX = camera.camX; telemetry.camY = camera.camY; telemetry.camZ = camera.camZ;
            telemetry.camPitch = camera.camPitch; telemetry.camYaw = camera.camYaw; telemetry.camFov = camera.camFov;
        }
        telemetry.zoomAt = now;
        telemetry.zoomActive = result != original ? 1u : 0u;   // `original`: FOV Changer's already
        channel.Unlock();
    }
    return result;
}

// ---- Block Outline colour -------------------------------------------------------------------
// The game draws the black block selection outline in LevelRendererPlayer::_renderOutlineSelection.
// While the HUD lease is fresh we (1) mark "inside the outline code" for this thread, (2) set the
// game's global ShaderColor to the chosen colour, and (3) replace the RGB of Tessellator::color()
// calls made meanwhile. Alpha is left as the game chose it. Everything is restored afterwards.
// None of this is confirmed against the game binary: the access level of the member changes its
// mangled name (three variants are tried), and the game may colour the outline some other way.
bool OverrideOutlineColor(float& r, float& g, float& b)
{
    if (!insideOutline) return false;
    statTessColor.fetch_add(1, std::memory_order_relaxed);
    const uint32_t rgb = outlineRgbValue.load(std::memory_order_relaxed);
    r = static_cast<float>((rgb >> 16) & 0xFFu) / 255.f;
    g = static_cast<float>((rgb >> 8) & 0xFFu) / 255.f;
    b = static_cast<float>(rgb & 0xFFu) / 255.f;
    outlineColoredAt.store(GetTickCount64(), std::memory_order_relaxed);
    return true;
}

// One colour object the outline may be drawn with: overridden for the call, put back afterwards.
struct ShaderColorOverride {
    ShaderColor* shader = nullptr;
    MyClientGame::RenderFields::Rgba saved{};
    void Set(ShaderColor* target, float r, float g, float b) {
        shader = target;
        saved = MyClientGame::RenderFields::Color(*shader);
        auto& c = MyClientGame::RenderFields::Color(*shader);
        c.r = r; c.g = g; c.b = b;          // alpha stays as it was
        MyClientGame::RenderFields::MarkDirty(*shader);
    }
    void Restore() {
        if (!shader) return;
        MyClientGame::RenderFields::Color(*shader) = saved;
        MyClientGame::RenderFields::MarkDirty(*shader);               // make the engine re-upload the original colour
    }
};

// 2026-11-20 author report (r58-test65): the outline kept its colour. Only the client's global ShaderColor was set;
// the selection is drawn through the frame's ScreenContext, whose MeshContext has its own currentShaderColor.
// Both are set now (the same object twice is harmless).
struct OutlineScope {
    ShaderColorOverride global, screen;
    bool wasInside = false;
    explicit OutlineScope(BaseActorRenderContext* context) {
        outlineRanAt.store(GetTickCount64(), std::memory_order_relaxed);
        wasInside = insideOutline;
        insideOutline = true;
        float r = 0, g = 0, b = 0;
        OverrideOutlineColor(r, g, b);
        try {
            if (const auto client = MyClientGame::Client()) global.Set(&MyClientGame::getShaderColor(*client), r, g, b);
        } catch (...) { global.shader = nullptr; }
        try {
            if (context) {
                mce::MeshContext& mesh = Draw::MeshOf(Draw::ScreenOf(*context));
                ShaderColor* own = &Draw::ShaderColorOf(mesh);
                if (own != global.shader) screen.Set(own, r, g, b);
                static std::atomic<bool> told{false};
                if (!told.exchange(true))
                    MyClientLog::Get().info("{}", std::string("Block Outline: screen colour ") +
                                                     (own != global.shader ? "differs from the client's (both set)" : "is the client's"));
            }
        } catch (...) { screen.shader = nullptr; }
    }
    ~OutlineScope() {
        insideOutline = wasInside;
        try { screen.Restore(); } catch (...) {}
        try { global.Restore(); } catch (...) {}
    }
};

template <class Call>
void RunOutline(BaseActorRenderContext& context, Call&& call)
{
    { MyClientProfile::Scope prof(MyClientProfile::Outline); }
    statOutline.fetch_add(1, std::memory_order_relaxed);
    if (!outlineWanted.load(std::memory_order_relaxed)) { call(); return; }
    OutlineScope scope(&context);
    call();
}

#define MYCLIENT_OUTLINE_SYMBOL(ACCESS) \
    "?_renderOutlineSelection@LevelRendererPlayer@@" ACCESS "EBAXAEAVBaseActorRenderContext@@AEBVBlock@@AEAVBlockSource@@AEBVBlockPos@@@Z"

constexpr const char* OutlineSymbolPublic    = MYCLIENT_OUTLINE_SYMBOL("Q");
constexpr const char* OutlineSymbolPrivate   = MYCLIENT_OUTLINE_SYMBOL("A");
constexpr const char* OutlineSymbolProtected = MYCLIENT_OUTLINE_SYMBOL("I");

MYCLIENT_TYPE_INSTANCE_HOOK(OutlineHookPublic, MyClientHook::Priority::Normal, LevelRendererPlayerGate,
                      MyClientGame::Symbol{OutlineSymbolPublic}, void,
                      BaseActorRenderContext& renderContext, Block const& block, BlockSource& region, BlockPos const& pos)
{ MYCLIENT_HOOK_TIME;
    RunOutline(renderContext, [&] { origin(renderContext, block, region, pos); });
}
MYCLIENT_TYPE_INSTANCE_HOOK(OutlineHookPrivate, MyClientHook::Priority::Normal, LevelRendererPlayerGate,
                      MyClientGame::Symbol{OutlineSymbolPrivate}, void,
                      BaseActorRenderContext& renderContext, Block const& block, BlockSource& region, BlockPos const& pos)
{ MYCLIENT_HOOK_TIME;
    RunOutline(renderContext, [&] { origin(renderContext, block, region, pos); });
}
MYCLIENT_TYPE_INSTANCE_HOOK(OutlineHookProtected, MyClientHook::Priority::Normal, LevelRendererPlayerGate,
                      MyClientGame::Symbol{OutlineSymbolProtected}, void,
                      BaseActorRenderContext& renderContext, Block const& block, BlockSource& region, BlockPos const& pos)
{ MYCLIENT_HOOK_TIME;
    RunOutline(renderContext, [&] { origin(renderContext, block, region, pos); });
}

// 26.51 never calls _renderOutlineSelection on its own (the HUD showed 0 calls per second): the selection
// is drawn from renderHitSelect, with _renderHighlightSelection for the "highlight" style. Wrapping both
// covers whichever path the game takes; nested scopes are harmless.
constexpr const char* HitSelectSymbol =
    "?renderHitSelect@LevelRendererPlayer@@QEBAXAEAVBaseActorRenderContext@@AEAVBlockSource@@AEBVBlockPos@@_N@Z";
constexpr const char* HighlightSymbol =
    "?_renderHighlightSelection@LevelRendererPlayer@@QEBAXAEAVBaseActorRenderContext@@AEAVBlockSource@@AEBVBlock@@AEBVBlockPos@@_N4@Z";
bool hitSelectHooked = false, highlightHooked = false;

// 2026-11-21 (renderHitSelect read from the 26.51.1 image, docs: TODO Block Outline): the outline function sets the
// ScreenContext's shader colour to black (0,0,0,1) itself, right before it draws the lines with
// MeshHelpers::renderMeshImmediately (no symbol: rva in sigs.json "OutlineDrawHook"). The colour set before the
// outline code was therefore overwritten. Inside the outline code only, the chosen colour is put back here, just
// before the draw; OutlineScope restores the original afterwards as before.
constexpr const char* OutlineDrawSymbol = "MyClient::OutlineDraw(MeshHelpers::renderMeshImmediately)";
bool outlineDrawHooked = false;
std::atomic<uint32_t> statOutlineDraw{0};
MYCLIENT_STATIC_HOOK(OutlineDrawHook, MyClientHook::Priority::Normal, MyClientGame::Target(OutlineDrawSymbol), void,
                     ScreenContext& screen, void* tessellator, void const* material, void* params)
{ MYCLIENT_HOOK_TIME;
    if (insideOutline && outlineWanted.load(std::memory_order_relaxed)) {
        try {
            float r = 0, g = 0, b = 0;
            OverrideOutlineColor(r, g, b);
            ShaderColor& color = Draw::ShaderColorOf(Draw::MeshOf(screen));
            auto& c = MyClientGame::RenderFields::Color(color);
            c.r = r; c.g = g; c.b = b;   // alpha stays as the game set it
            MyClientGame::RenderFields::MarkDirty(color);
            if (statOutlineDraw.fetch_add(1, std::memory_order_relaxed) == 0)
                MyClientLog::Get().info("Block Outline: colour set at the outline draw");
        } catch (...) {}
    }
    origin(screen, tessellator, material, params);
}

void CaptureWorldCamera(BaseActorRenderContext& context);   // below, with the camera hooks

MYCLIENT_TYPE_INSTANCE_HOOK(HitSelectHook, MyClientHook::Priority::Normal, LevelRendererPlayerGate,
                      MyClientGame::Symbol{HitSelectSymbol}, void,
                      BaseActorRenderContext& renderContext, BlockSource& region, BlockPos const& pos, bool fancyGraphics)
{ MYCLIENT_HOOK_TIME;
    CaptureWorldCamera(renderContext);
    // Keep Minecraft's own geometry, occlusion and line width. Only change its colour.
    RunOutline(renderContext, [&] { origin(renderContext, region, pos, fancyGraphics); });
}

// The world camera at the moment the game draws world objects: the ScreenContext's camera (not the one
// for the hand or the UI) and the camera position of this frame (third person included). Taken once
// per frame from the first world draw call that has it; the Compositor projects its lines with it.
uint64_t cameraCapturedFrame = 0;   // render thread
void CaptureWorldCamera(BaseActorRenderContext& context)
{
    const uint64_t frame = renderedFrames.load(std::memory_order_relaxed);
    if (frame == cameraCapturedFrame) return;
    try {
        mce::MeshContext& mesh = Draw::MeshOf(Draw::ScreenOf(context));
        if (Draw::DrawingUI(mesh) || Draw::DrawingFirstPerson(mesh)) return;
        // The render context's Impl (a unique_ptr): its camera position is the frame's (third person included).
        const void* impl = Draw::ImplOf(context);
        if (!impl) return;
        mce::Camera& camera = Draw::CameraOf(mesh);
        const float* view = Draw::Top(Draw::ViewStack(camera)).m;
        const float* proj = Draw::Top(Draw::ProjectionStack(camera)).m;
        const GameWorld::Vec3& at = Draw::CameraPositionIn(impl);
        const float pos[3] = {at.x, at.y, at.z};
        MyClientCompositor::SetMatrices(view, proj, pos[0], pos[1], pos[2], frame);
        lastCameraPos[0] = pos[0]; lastCameraPos[1] = pos[1]; lastCameraPos[2] = pos[2];
        {
            // The view matrix's third row is the camera's backward axis in world space (right-handed view); the
            // matrix is column-major, so row 2 of column c is view[c * 4 + 2].
            const float f[3] = {-view[2], -view[6], -view[10]};
            const float length = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
            cameraForwardKnown = length > 0.5f && (pos[0] != 0.f || pos[1] != 0.f || pos[2] != 0.f);
            if (cameraForwardKnown)
                for (int i = 0; i < 3; i++) cameraForward[i] = f[i] / length;
        }
        cameraCapturedFrame = frame;
        statCameraCaptures.fetch_add(1, std::memory_order_relaxed);
    } catch (...) {}
}

// Camera Tilt turns the finished view here, on the camera and in the renderer's own copy: the game takes what is in sight and
// the frame's matrices from these two (preRenderUpdate and the drawing), as with its own bobbing and hurt shake.
MYCLIENT_TYPE_INSTANCE_HOOK(CameraHook, MyClientHook::Priority::Normal, LevelRendererPlayerGate,
                      MyClientGame::Symbol{"?setupCamera@LevelRendererPlayer@@QEAAXAEAVCamera@mce@@M@Z"}, void,
                      mce::Camera& camera, float a)
{ MYCLIENT_HOOK_TIME;
    origin(camera, a);
    MyClientHitboxWorld::Camera(*reinterpret_cast<const LevelRendererPlayer*>(this));
    try {
        MyClientProfile::Scope prof(MyClientProfile::Fov);
        statSetupCamera.fetch_add(1, std::memory_order_relaxed);
        const float lean = MyClientTools::CameraLean();
        if (lean == 0.f) return;
        MatrixStack& stack = Draw::ViewStack(camera);
        Draw::Matrix& view = Draw::Top(stack);
        Draw::Matrix& copy = Draw::ViewCopy(*reinterpret_cast<LevelRendererPlayer*>(this));
        if (std::memcmp(&view, &copy, sizeof(view)) != 0) {   // not the camera this was written for: left as the game made it
            static bool said = false;
            if (!said) MyClientLog::Get().warn("Camera Tilt: the renderer's copy of the view is not where it was expected; the view stays level.");
            said = true;
            return;
        }
        MyClientTools::LeanView(view.m, lean);
        copy = view;
        Draw::MarkDirty(stack);
    } catch (...) {}
}
bool cameraHooked = false;
MYCLIENT_TYPE_INSTANCE_HOOK(HighlightHook, MyClientHook::Priority::Normal, LevelRendererPlayerGate,
                      MyClientGame::Symbol{HighlightSymbol}, void,
                      BaseActorRenderContext& renderContext, BlockSource& region, Block const& block, BlockPos const& pos,
                      bool renderSecondPart, bool fancyGraphics)
{ MYCLIENT_HOOK_TIME;
    RunOutline(renderContext, [&] { origin(renderContext, region, block, pos, renderSecondPart, fancyGraphics); });
}

constexpr const char* TessColorFloatSymbol = "?color@Tessellator@@QEAAXMMMM@Z";
constexpr const char* TessColorObjectSymbol = "?color@Tessellator@@QEAAXAEBVColor@mce@@@Z";

MYCLIENT_TYPE_INSTANCE_HOOK(TessColorFloatHook, MyClientHook::Priority::Normal, TessellatorGate,
                      MyClientGame::Symbol{TessColorFloatSymbol}, void, float r, float g, float b, float a)
{ MYCLIENT_HOOK_TIME;
    { MyClientProfile::Scope prof(MyClientProfile::TessColor); OverrideOutlineColor(r, g, b); }
    origin(r, g, b, a);
}
MYCLIENT_TYPE_INSTANCE_HOOK(TessColorObjectHook, MyClientHook::Priority::Normal, TessellatorGate,
                      MyClientGame::Symbol{TessColorObjectSymbol}, void, MyClientGame::RenderFields::Rgba const& color)
{ MYCLIENT_HOOK_TIME;
    float r = color.r, g = color.g, b = color.b;
    bool changed;
    { MyClientProfile::Scope prof(MyClientProfile::TessColor); changed = OverrideOutlineColor(r, g, b); }
    if (changed) {
        const MyClientGame::RenderFields::Rgba replaced{r, g, b, color.a};
        origin(replaced);
    } else {
        origin(color);
    }
}

// Nametag: Actor::canShowNameTag() (virtual, declared in the SDK; Player does not override it) is
// the game's own "may this actor show a name tag" question. The local player normally gets "no"
// in third-person view. While the HUD lease is fresh we answer "yes" for the local player ONLY,
// leaving every other actor and the original answer untouched. NOT confirmed against the game
// binary: if the symbol is missing the feature is reported UNAVAILABLE, and if the game also
// skips the local player elsewhere, the HUD stays at "WAITING" because the hook is never reached.
constexpr const char* NameTagSymbol = "?canShowNameTag@Actor@@UEBA_NXZ";

MYCLIENT_TYPE_INSTANCE_HOOK(NameTagHook, MyClientHook::Priority::Normal, ActorGate,
                      MyClientGame::Symbol{NameTagSymbol}, bool)
{ MYCLIENT_HOOK_TIME;
    const bool original = origin();
    MyClientProfile::Scope prof(MyClientProfile::NameTag);
    statNameTag.fetch_add(1, std::memory_order_relaxed);
    if (!active.load(std::memory_order_relaxed)) return original;
    try {
        const auto client = MyClientGame::Client();
        // LocalPlayer -> Player -> Actor: each the first base, at the same address (WorldTypes.h).
        const void* local = client ? static_cast<const void*>(Calls::LocalPlayerOf(*client)) : nullptr;
        if (local && local == static_cast<const void*>(this)) {
            // Diagnostics: does the game ever ask about the local player at all?
            statNameTagLocal.fetch_add(1, std::memory_order_relaxed);
            if (!original && nametagWanted.load(std::memory_order_relaxed)) {
                nametagAppliedAt.store(GetTickCount64());
                return true;
            }
        }
    } catch (...) {}
    return original;
}

// Nick: Actor::getNameTag() (non-virtual, MSVC x64 mangling of the SDK declaration) is the text the game
// shows above an actor. For the LOCAL player only, and only while Nick is on, we return the chosen
// name; everyone else (and the game's own data) is untouched. Client side only: other players still see
// your real tag. If the game inlines the call somewhere, that spot keeps the real name (nothing breaks).
constexpr const char* NickSymbol =
    "?getNameTag@Actor@@QEBAAEBV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@XZ";

// Entity render distance: ActorRenderDispatcher::render draws one actor. Actors farther from the local
// player than the chosen distance are simply not drawn this frame (they still exist, move and collide).
// The local player is always drawn. Other players have their own range (Shared.optimize; the older "players too"
// bit reuses the entity range); everything else is hidden only for the kinds that are switched on: mobs, dropped
// items, and projectiles / everything else (arrows, boats, minecarts, XP orbs...).
// Skip entities behind walls (2026-12-20): hidden when the rays from the camera to the actor's bottom, middle and top
// all pass through a full, non-see-through block (WallCulling.h). Players only with "Players too". The answer is
// kept for a few frames per actor; anything uncertain (no block source, no box, an exception) draws the actor.
WallCulling::Cache wallCache;   // render thread
bool WallHidden(Actor& actor)
{
    if (!cameraForwardKnown) return false;   // no camera position this session yet
    if (MyClientGame::IsPlayer(actor) && !cullWallPlayersWanted.load(std::memory_order_relaxed)) return false;
    const void* local = cullLocal.load(std::memory_order_relaxed);
    if (!local) return false;
    const auto frame = static_cast<uint32_t>(renderedFrames.load(std::memory_order_relaxed));
    bool hidden = false;
    if (wallCache.Lookup(&actor, frame, hidden)) return hidden;
    hidden = false;
    try {
        static uint32_t regionFrame = ~0u;
        static BlockSource* region = nullptr;
        if (regionFrame != frame) {   // the local player's block source, once per frame
            regionFrame = frame;
            using RegionFn = BlockSource* (*)(const Actor*);   // returns a reference: the same as a pointer here
            static const auto getRegion = MyClientGame::ResolveFunction<RegionFn>(MyClientGame::Symbols::DimensionBlockSource);
            region = getRegion ? getRegion(static_cast<const Actor*>(local)) : nullptr;
        }
        const auto* aabb = MyClientGame::AabbOf(actor);
        if (region && aabb) {
            const GameWorld::Box& box = GameWorld::BoxOf(*aabb);
            const float lo[3] = {box.min.x, box.min.y, box.min.z}, hi[3] = {box.max.x, box.max.y, box.max.z};
            const float d[3] = {(lo[0] + hi[0]) * 0.5f - lastCameraPos[0], (lo[1] + hi[1]) * 0.5f - lastCameraPos[1],
                                (lo[2] + hi[2]) * 0.5f - lastCameraPos[2]};
            // Close to the camera (the player's own mount, anything touching it): always drawn.
            if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > 4.f) {
                BlockSource& blocks = *region;
                hidden = WallCulling::Hidden(lastCameraPos, lo, hi, [&blocks](int x, int y, int z) {
                    const BlockType* type = MyClientGame::WorldMap::BlockTypeOf(
                        MyClientGame::WorldMap::BlockAt(blocks, GameWorld::GamePos(GameWorld::BlockPos{x, y, z})));
                    return type && MyClientGame::BlockInfo::IsOpaqueFullBlock(*type);
                });
            }
        }
    } catch (...) { hidden = false; }
    wallCache.Store(&actor, frame, hidden);
    return hidden;
}

bool CullActor(Actor& actor)
{
    float range2 = cullRange2.load(std::memory_order_relaxed);
    const float playerRange2 = cullPlayerRange2.load(std::memory_order_relaxed);
    const bool behind = cullBehindWanted.load(std::memory_order_relaxed) && cameraForwardKnown;
    const bool walls = cullWallsWanted.load(std::memory_order_relaxed);
    if (range2 <= 0.f && playerRange2 <= 0.f && !behind && !walls) return false;
    if (static_cast<const void*>(&actor) == cullLocal.load(std::memory_order_relaxed)) return false;
    if (behind) {
        GameWorld::Vec3 at{};
        if (!GameWorld::PositionOf(actor, at)) return false;
        const float where[3] = {at.x, at.y, at.z};
        if (MyClientFeatures::BehindCamera(lastCameraPos, cameraForward, where)) {
            statBehindSkipped.fetch_add(1, std::memory_order_relaxed);
            return true;
        }
    }
    if (walls && WallHidden(actor)) {
        statWallSkipped.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
    if (range2 <= 0.f && playerRange2 <= 0.f) return false;
    if (MyClientGame::IsPlayer(actor)) {
        if (playerRange2 > 0.f) range2 = playerRange2;
        else if (!cullPlayers.load(std::memory_order_relaxed)) return false;
    } else {
        const uint32_t kinds = cullKinds.load(std::memory_order_relaxed);
        // Actor::hasCategory: (categories & category) == category
        const uint32_t categories = MyClientGame::WorldMap::Categories(actor);
        const uint32_t kind = (categories & MyClientGame::WorldMap::ItemCategory) == MyClientGame::WorldMap::ItemCategory ? MyClientFeatures::CullItemsBit
                            : (categories & MyClientGame::WorldMap::MobCategory) == MyClientGame::WorldMap::MobCategory ? MyClientFeatures::CullMobsBit
                                                                                                                        : MyClientFeatures::CullMiscBit;
        if ((kinds & kind) == 0) return false;
    }
    if (range2 <= 0.f) return false;
    GameWorld::Vec3 pos{};
    if (!GameWorld::PositionOf(actor, pos)) return false;
    const float dx = pos.x - cullX.load(std::memory_order_relaxed), dy = pos.y - cullY.load(std::memory_order_relaxed),
                dz = pos.z - cullZ.load(std::memory_order_relaxed);
    if (dx * dx + dy * dy + dz * dz <= range2) return false;
    statCulled.fetch_add(1, std::memory_order_relaxed);
    return true;
}

constexpr const char* ActorRenderSymbol = "?render@ActorRenderDispatcher@@QEAAXAEAVBaseActorRenderContext@@AEAVActor@@_N@Z";
constexpr const char* ActorRenderAtSymbol =
    "?render@ActorRenderDispatcher@@QEAAXAEAVBaseActorRenderContext@@AEAVActor@@AEBVVec3@@2AEBVVec2@@_N@Z";

MYCLIENT_TYPE_INSTANCE_HOOK(ActorRenderHook, MyClientHook::Priority::Normal, ActorRenderDispatcherGate,
                      MyClientGame::Target(ActorRenderSymbol), void,
                      BaseActorRenderContext& renderContext, Actor& entity, bool ignoreLighting)
{ MYCLIENT_HOOK_TIME;
    bool skip = false;
    { MyClientProfile::Scope prof(MyClientProfile::ActorRender); CaptureWorldCamera(renderContext); try { skip = CullActor(entity); } catch (...) {} }
    if (!skip) { const MyClientTools::KeepFace face(&entity); origin(renderContext, entity, ignoreLighting); }
}

MYCLIENT_TYPE_INSTANCE_HOOK(ActorRenderAtHook, MyClientHook::Priority::Normal, ActorRenderDispatcherGate,
                      MyClientGame::Symbol{ActorRenderAtSymbol}, void,
                      BaseActorRenderContext& renderContext, Actor& entity, GameWorld::Vec3 const& cameraTargetPos,
                      GameWorld::Vec3 const& pos, GameWorld::Vec2 const& rot, bool ignoreLighting)
{ MYCLIENT_HOOK_TIME;
    bool skip = false;
    { MyClientProfile::Scope prof(MyClientProfile::ActorRender); CaptureWorldCamera(renderContext); try { skip = CullActor(entity); } catch (...) {} }
    if (!skip) origin(renderContext, entity, cameraTargetPos, pos, rot, ignoreLighting);
}

// ---- Optimization rows that need render hooks (2026-11-04) ----
// Vertical render distance: each sub-chunk (16x16x16) the game decided to draw goes through
// LevelRendererCamera::queueChunk, after its own cave culling and the view frustum. Rows more than N sub-chunks
// above or below the camera are not queued (the measurement hook of 4b66d03 showed the name and arguments).
constexpr const char* QueueChunkSymbol =
    "?queueChunk@LevelRendererCamera@@QEAAXAEAUChunkRenderObjectCollection@@AEBVRenderChunkInstanced@@MMAEBV"
    "TerrainMaterialVariationManager@@V?$optional_ref@$$CBVTerrainMaterialVariationManager@@@@@Z";
MYCLIENT_TYPE_INSTANCE_HOOK(QueueChunkHook, MyClientHook::Priority::Normal, LevelRendererCameraGate,
                      MyClientGame::Target(QueueChunkSymbol), void,
                      ChunkRenderObjectCollection& collection, RenderChunkInstanced const& renderChunkInstanced,
                      float farDistance2, float currentTime, TerrainMaterialVariationManager const& terrainVariationMgr,
                      Draw::OptionalRef fadeVariationMgr)
{ MYCLIENT_HOOK_TIME;
    const uint32_t rows = verticalRowsWanted.load(std::memory_order_relaxed);
    if (rows) {
        bool skip = false;
        try {
            const RenderChunkShared* shared = Draw::SharedOf(renderChunkInstanced);   // the shared_ptr's pointer
            if (shared) {
                const GameWorld::Vec3& camera = Draw::CameraPosition(*reinterpret_cast<const LevelRendererCamera*>(this));
                const GameWorld::BlockPos& pos = GameWorld::PosOf(MyClientGame::RenderFields::ChunkPosition(*shared));
                skip = MyClientFeatures::OutsideVerticalRows(static_cast<int>(std::floor(pos.y / 16.0f)),
                                                             static_cast<int>(std::floor(camera.y / 16.0f)), rows);
            }
        } catch (...) { skip = false; }
        if (skip) {
            statChunksSkipped.fetch_add(1, std::memory_order_relaxed);
            return;
        }
    }
    origin(collection, renderChunkInstanced, farDistance2, currentTime, terrainVariationMgr, fadeVariationMgr);
}

// Block entity distance: BlockActorRenderDispatcher::render (the overload with the block's world position) draws one
// chest / sign / banner / bed / skull... Farther than the chosen distance from the player: not drawn this frame.
// Hand-made MSVC name (no game build has confirmed it yet): when it does not resolve, the log says so.
// The last argument, std::optional<dragon::RenderMetadata> by value, is passed (x64 ABI) as a pointer to the
// caller's copy, which the called function destroys: the hook takes that pointer and hands it on untouched (the
// game does not export RenderMetadata's copy / destructor, so it cannot be a real by-value parameter here).
constexpr const char* BlockActorRenderAtSymbol =
    "?render@BlockActorRenderDispatcher@@QEAAXAEAVBaseActorRenderContext@@AEAVBlockSource@@"
    "AEAVIVanillaRenderBlockActorComponent@@AEBVBlock@@AEBVVec3@@AEBVBlockPos@@_NAEBVMaterialPtr@mce@@"
    "PEBUClientTexture@9@HV?$optional@URenderMetadata@dragon@@@std@@@Z";
MYCLIENT_TYPE_INSTANCE_HOOK(BlockActorRenderHook, MyClientHook::Priority::Normal, BlockActorRenderDispatcherGate,
                      MyClientGame::Symbol{BlockActorRenderAtSymbol}, void,
                      BaseActorRenderContext& entityRenderContext, BlockSource& renderSource,
                      IVanillaRenderBlockActorComponent& renderComponent, Block const& block, GameWorld::Vec3 const& renderPos,
                      BlockPos const& worldPos, bool renderAlphaLayer, mce::MaterialPtr const& forcedMat,
                      mce::ClientTexture const* forceTex, int breakingAmount, void* renderMetadata)
{ MYCLIENT_HOOK_TIME;
    const float range2 = blockEntityRange2.load(std::memory_order_relaxed);
    if (range2 > 0.f) {
        const GameWorld::BlockPos& at = GameWorld::PosOf(worldPos);
        const float dx = at.x + 0.5f - cullX.load(std::memory_order_relaxed);
        const float dy = at.y + 0.5f - cullY.load(std::memory_order_relaxed);
        const float dz = at.z + 0.5f - cullZ.load(std::memory_order_relaxed);
        if (dx * dx + dy * dy + dz * dz > range2) {
            statBlockEntitiesSkipped.fetch_add(1, std::memory_order_relaxed);
            return;
        }
    }
    origin(entityRenderContext, renderSource, renderComponent, block, renderPos, worldPos, renderAlphaLayer, forcedMat,
           forceTex, breakingAmount, renderMetadata);
}

// No sky (full): LevelRendererCamera::renderSky draws the sky's colour and gradient (the sun and moon are hidden by
// the OriginX Lite pack already). Skipped while the row is on: the clear colour stays behind the world.
constexpr const char* RenderSkySymbol =
    "?renderSky@LevelRendererCamera@@QEBAXAEAVScreenContext@@AEBUViewRenderObject@@AEBUBaseSceneDirectionalLightRenderData@@@Z";
MYCLIENT_TYPE_INSTANCE_HOOK(RenderSkyHook, MyClientHook::Priority::Normal, LevelRendererCameraGate,
                      MyClientGame::Symbol{RenderSkySymbol}, void,
                      ScreenContext& screenContext, ViewRenderObject const& renderObj,
                      BaseSceneDirectionalLightRenderData const& sceneDirectionalLightRenderData)
{ MYCLIENT_HOOK_TIME;
    if (noSkyWanted.load(std::memory_order_relaxed)) {
        statSkySkipped.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    origin(screenContext, renderObj, sceneDirectionalLightRenderData);
}

// One log line a minute while any of these rows is on: how much each one left out.
std::string RenderSkipSummary()
{
    const uint32_t chunks = statChunksSkipped.exchange(0), blocks = statBlockEntitiesSkipped.exchange(0);
    const uint32_t sky = statSkySkipped.exchange(0), behind = statBehindSkipped.exchange(0), wall = statWallSkipped.exchange(0);
    if (!verticalRowsWanted.load() && blockEntityRange2.load() <= 0.f && !noSkyWanted.load() && !cullBehindWanted.load() &&
        !cullWallsWanted.load())
        return {};
    char line[300];
    std::snprintf(line, sizeof line,
                  "Optimization render skips (60 s): sub-chunks=%u (rows %u, hook=%d) block entities=%u (hook=%d) sky=%u (hook=%d) "
                  "behind camera=%u (camera=%d) behind walls=%u (players=%d)",
                  chunks, verticalRowsWanted.load(), queueChunkHooked, blocks, blockActorHooked, sky, skyHooked, behind,
                  cameraForwardKnown, wall, cullWallPlayersWanted.load());
    return line;
}

// ---- Replay files (all called with replayMutex held) ----
std::wstring ReplayFolder()
{
    wchar_t base[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    std::wstring dir = n > 0 && n < MAX_PATH ? std::wstring(base) + L"\\MyClient" : L"";
    if (dir.empty()) { wchar_t tmp[MAX_PATH]{}; GetTempPathW(MAX_PATH, tmp); dir = std::wstring(tmp) + L"MyClient"; }
    CreateDirectoryW(dir.c_str(), nullptr);
    dir += L"\\Replays";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}
std::wstring LocalStamp()
{
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t text[32];
    swprintf(text, 32, L"%04d%02d%02d-%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return text;
}
std::string ToUtf8(const std::wstring& text)
{
    const int len = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(len > 1 ? len - 1 : 0, '\0');
    if (len > 1) WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, &out[0], len, nullptr, nullptr);
    return out;
}
// The copy of a stopped recording out of its session file (SaveReplayKeepSession, below) runs on a thread of its own,
// detached (a joinable std::thread left at process exit would end the game with std::terminate); its outcome comes
// through replayCopyResult. Nothing waits for it: FinishReplayCopy takes the outcome on a later frame.
bool replayCopying = false;              // a copy was started and FinishReplayCopy has not taken its outcome yet
bool replayCopySessionOpen = false;      // ...and its session file is still the one being written
std::atomic<int> replayCopyResult{0};   // 0 = running, 1 = saved, 2 = failed
std::wstring replayCopyPartW, replayCopyPathW;
std::string replayCopyName;              // for the log
uint32_t replayCopyPackets = 0, replayCopyChunks = 0, replayCopySkipped = 0;
bool replayCopySawStart = false;
bool ReplayCopyBusy() { return replayCopying && replayCopySessionOpen; }
// "Recording starts here": the session file becomes a recording named after this moment.
void MarkReplay(uint64_t now)
{
    // One real mark at a time in a session file: while the last recording is still being copied out of this session,
    // the next one waits (UpdateReplay tries again every frame; the copy takes a moment). Nothing ever waits here.
    if (ReplayCopyBusy()) return;
    if (!replayWriter.Mark(now)) { replayOpen.store(false); return; }
    replayMarked = true;
    replayMarkedAt = now;
    const std::wstring base = ReplayFolder() + L"\\replay-" + LocalStamp();
    replayPathW = base + L".mcrec";
    for (int n = 2; n < 100 && GetFileAttributesW(replayPathW.c_str()) != INVALID_FILE_ATTRIBUTES; n++)
        replayPathW = base + L"-" + std::to_wstring(n) + L".mcrec";   // two recordings in the same second
    replayPathUtf8 = ToUtf8(replayPathW);
}
// A new session file (at StartGame, or when recording starts with no buffer). `mark` = record from now on.
void OpenReplaySession(uint64_t now, bool mark)
{
    replayStartedAt = now;
    replayPartW = ReplayFolder() + L"\\session-" + LocalStamp() + L"-" + std::to_wstring(now % 100000) + L".part";
    FILETIME ft; GetSystemTimeAsFileTime(&ft);
    const uint64_t unixMs = ((((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime) - 116444736000000000ull) / 10000ull;
    if (!replayWriter.Open(replayPartW.c_str(), unixMs, now, "")) return;
    replayOpen.store(true);
    replayMarked = false;
    replaySawStartGame = false;
    replayChunkPackets = 0;
    if (mark) MarkReplay(now);
}
// Closes the session file: kept as a recording when it was marked (and `keep`), otherwise deleted.
void EndReplaySession(bool keep)
{
    if (ReplayCopyBusy()) {
        // The session ends while its last recording is still being copied out (a new world, the buffer cap, the HUD
        // gone, the game closing): close it without waiting; FinishReplayCopy deletes its file after a copy that
        // worked, or keeps it as the recording after one that failed. It holds no newer mark (MarkReplay waits).
        replayCopySessionOpen = false;
        replayWriter.Close();
        replayOpen.store(false);
        replayMarked = false;
        return;
    }
    if (!replayWriter.IsOpen()) return;
    replayWriter.Close();
    replayOpen.store(false);
    if (replayMarked && keep && MoveFileExW(replayPartW.c_str(), replayPathW.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED))
        MyClientLog::Get().info("Replay saved: {} ({} packets, StartGame={}, chunk packets={}; {} packets of another "
                                "connection left out, e.g. the server side of your own world)",
                                replayPathUtf8, replayWriter.Packets(), replaySawStartGame, replayChunkPackets,
                                replayConnection.Skipped());
    else if (!(replayMarked && keep))
        DeleteFileW(replayPartW.c_str());
    replayMarked = false;
}
// Recording stopped while the world goes on (the buffer option on): the session file keeps going, so a second
// recording in the same world also starts with the world data since joining (2026-11-28 author report: the second one
// had no StartGame and could not be played). The recording (the session up to now, joining included: up to hundreds
// of MB) is copied out on a thread of its own, so neither the frame nor the game's network thread (RecordPacket)
// waits, to a .tmp renamed when complete. Its mark stays a real mark in the session until then (a crash keeps it as
// a recording); FinishReplayCopy turns it into a FormerMark. A new mark in this session waits for that; nothing blocks.

void SaveReplayKeepSession()
{
    MyClientReplay::Writer::Cut cut;
    FILE* in = nullptr;
    // The source is opened here, before the frame returns: the session file cannot be deleted under the copy.
    if (replayCopying || !replayWriter.CutPoint(cut) || !(in = _wfopen(replayPartW.c_str(), L"rb"))) { EndReplaySession(true); return; }
    replayCopyName = replayPathUtf8; replayCopyPartW = replayPartW; replayCopyPathW = replayPathW;
    replayCopyPackets = replayWriter.Packets(); replayCopyChunks = replayChunkPackets;
    replayCopySkipped = replayConnection.Skipped(); replayCopySawStart = replaySawStartGame;
    replayCopyResult.store(0);
    try {
        std::thread([in, cut, path = replayPathW] {
            FILE* out = nullptr;
            bool ok = false;
            try {   // an exception leaving a std::thread would end the game (std::terminate)
                const std::wstring temp = path + L".tmp";
                out = _wfopen(temp.c_str(), L"wb");
                ok = out && MyClientReplay::CopyRecording(in, out, cut);
                if (out) { std::fclose(out); out = nullptr; }
                ok = ok && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
                if (!ok) DeleteFileW(temp.c_str());
            } catch (...) { ok = false; }
            if (out) std::fclose(out);
            std::fclose(in);
            replayCopyResult.store(ok ? 1 : 2);
        }).detach();
    } catch (...) {
        std::fclose(in);
        EndReplaySession(true);
        return;
    }
    replayCopying = true;
    replayCopySessionOpen = true;
    replayMarked = false;   // recording stopped; the session (and the HUD's buffer) goes on
}

// Takes a finished copy's outcome (under replayMutex, never waits). Saved: the session's mark becomes a FormerMark
// (or the session file, closed meanwhile, is deleted). Failed: the old way, the whole session file is the recording
// (it then also holds what came after the stop, up to where the session ended).
void FinishReplayCopy()
{
    if (!replayCopying || replayCopyResult.load() == 0) return;
    replayCopying = false;
    const bool open = replayCopySessionOpen;
    replayCopySessionOpen = false;
    if (replayCopyResult.load() != 1) {
        MyClientLog::Get().warn("Replay: could not copy {} out of the session file; the whole session is saved instead "
                                "(it runs past the stop)", replayCopyName);
        if (open) { replayMarked = true; EndReplaySession(true); }
        else MoveFileExW(replayCopyPartW.c_str(), replayCopyPathW.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED);
        return;
    }
    MyClientLog::Get().info("Replay saved: {} ({} packets in the session so far, StartGame={}, chunk packets={}; {} packets of "
                            "another connection left out, e.g. the server side of your own world; the session goes on)",
                            replayCopyName, replayCopyPackets, replayCopySawStart, replayCopyChunks, replayCopySkipped);
    if (!open) DeleteFileW(replayCopyPartW.c_str());               // that session ended while the copy ran
    else if (!replayWriter.Unmark()) {                             // the session file is unusable now; the recording is safe
        replayWriter.Close();
        replayOpen.store(false);
        DeleteFileW(replayPartW.c_str());
    }
}
// Session files left by a crash: kept as recordings when they contain a mark, deleted otherwise.
void RecoverReplayParts()
{
    std::lock_guard guard(replayMutex);
    const std::wstring dir = ReplayFolder();
    WIN32_FIND_DATAW fd;
    if (HANDLE tmp = FindFirstFileW((dir + L"\\replay-*.mcrec.tmp").c_str(), &fd); tmp != INVALID_HANDLE_VALUE) {
        do DeleteFileW((dir + L"\\" + fd.cFileName).c_str());   // a copy cut short (SaveReplayKeepSession); its session follows
        while (FindNextFileW(tmp, &fd));
        FindClose(tmp);
    }
    HANDLE find = FindFirstFileW((dir + L"\\session-*.part").c_str(), &fd);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        const std::wstring path = dir + L"\\" + fd.cFileName;
        bool marked = false;
        if (FILE* f = _wfopen(path.c_str(), L"rb")) {
            uint32_t head[2];
            if (std::fseek(f, static_cast<long>(sizeof(MyClientReplay::Header)), SEEK_SET) == 0)
                while (std::fread(head, 4, 2, f) == 2) {
                    if (head[0] == 0) { marked = true; break; }
                    if (_fseeki64(f, head[0] & ~MyClientReplay::SentFlag, SEEK_CUR) != 0) break;
                }
            std::fclose(f);
        }
        if (marked) {
            std::wstring name = fd.cFileName;   // session-YYYYMMDD-HHMMSS-n.part -> replay-YYYYMMDD-HHMMSS-n.mcrec
            name = L"replay-" + name.substr(8, name.size() - 8 - 5) + L".mcrec";
            MoveFileExW(path.c_str(), (dir + L"\\" + name).c_str(), MOVEFILE_COPY_ALLOWED);
        } else
            DeleteFileW(path.c_str());
    } while (FindNextFileW(find, &fd));
    FindClose(find);
}

// ---- Hit Effect ----
// Crit particles around the target's body (the built-in Crit type, flying outward like Java's), and the
// pack's "myclient:enchanted_hit" sparks when the held item is enchanted. Only this client sees them.
void SpawnHitEffect(Player& player, Actor& target)
{
    const auto* targetBox = MyClientGame::AabbOf(target);
    if (!targetBox) return;
    const GameWorld::Box& box = GameWorld::BoxOf(*targetBox);
    const float cx = (box.min.x + box.max.x) * 0.5f, cy = (box.min.y + box.max.y) * 0.5f, cz = (box.min.z + box.max.z) * 0.5f;
    const float hx = (box.max.x - box.min.x) * 0.5f, hy = (box.max.y - box.min.y) * 0.5f, hz = (box.max.z - box.min.z) * 0.5f;
    static std::mt19937 random{std::random_device{}()};
    std::uniform_real_distribution<float> unit(-1.f, 1.f);
    Level& level = *GameWorld::LevelOf(target);
    for (int i = 0; hitEffectCrit.load() && i < 12; i++) {
        const float rx = unit(random), ry = unit(random), rz = unit(random);
        const GameWorld::Vec3 pos{cx + rx * hx, cy + ry * hy, cz + rz * hz};
        const GameWorld::Vec3 dir{rx * 0.5f, ry * 0.4f + 0.2f, rz * 0.5f};
        GameWorld::AddParticle(level, GameWorld::kParticleCrit, pos, dir, 0);
    }
    if (!hitEffectMagic.load()) return;
    const ItemStack* held = MyClientGame::SelectedItemOf(player);
    if (!held || !MyClientGame::IsEnchanted(*held)) return;
    using DimensionFn = Dimension* (*)(const Actor*);   // returns a reference: the same as a pointer here
    static const auto getDimension = MyClientGame::ResolveFunction<DimensionFn>("?getDimension@Actor@@QEBAAEAVDimension@@XZ");
    if (!getDimension) return;
    GameWorld::SpawnParticleEffect(level, LitePack::kEnchantedHitId, GameWorld::Vec3{cx, cy, cz}, getDimension(&target));
}

// GameMode::attack is only `mov r9, r8 / mov r8b, 1 / jmp` into this function, and SurvivalMode::attack (survival,
// adventure: Hive) jumps here itself, past GameMode::attack (read from the 26.45.1 / 26.51.1 / 26.60.5 images,
// 2026-11-22): a hook on GameMode::attack saw creative only. No symbol: rva in sigs.json "HitEffectHook".
// One more caller passes false as the third argument (not an attack by the player): only `true` counts.
constexpr const char* AttackInnerSymbol = "MyClient::AttackInner(GameMode::attack)";
std::atomic<uint32_t> statHitEffect{0};
MYCLIENT_STATIC_HOOK(HitEffectHook, MyClientHook::Priority::Normal, MyClientGame::Target(AttackInnerSymbol), bool,
                     GameMode* gameMode, Actor& entity, bool byPlayer, GameWorld::Vec3 const& hitPosition)
{ MYCLIENT_HOOK_TIME;
    const bool result = origin(gameMode, entity, byPlayer, hitPosition);
    if (!byPlayer || !gameMode) return result;
    MyClientProfile::Scope prof(MyClientProfile::Hit);
    if (comboAttackCalls.fetch_add(1, std::memory_order_relaxed) + 1 == 20) {
        uint32_t read;
        { std::lock_guard g(comboMutex); read = comboAttackPackets; }
        if (read == 0) MyClientLog::Get().warn("Combo Counter: 20 attacks but no attack packet was read; hits will not be counted");
    }
    if ((hitEffectCrit.load(std::memory_order_relaxed) || hitEffectMagic.load(std::memory_order_relaxed)) && active.load(std::memory_order_relaxed)) {
        try {
            auto* player = MyClientGame::GameModeView::PlayerOf(*gameMode);
            if (!player) return result;
            const auto client = MyClientGame::Client();
            // LocalPlayer -> Player -> Actor: each the first base, at the same address (WorldTypes.h).
            if (client && static_cast<const void*>(MyClientGame::PartyNetwork::GetLocalPlayer(&*client)) == static_cast<const void*>(player)) {
                SpawnHitEffect(*player, entity);
                if (statHitEffect.fetch_add(1, std::memory_order_relaxed) == 0) MyClientLog::Get().info("Hit Effect: first hit shown");
            }
        } catch (...) {}
    }
    return result;
}

// ---- Block Animation ----
// Your own placements show the break particles too (docs/superpowers/specs/2026-11-22-block-animation-design.md).
// The client's GameMode belongs to the local player, and SurvivalMode::buildBlock jumps into this function, so
// creative and survival / adventure both pass here. buildBlock is also true for an interaction (a door, a chest),
// so a placement is a block that changed during the call to something that is not air: at the neighbour the face
// points at (most blocks), or at `pos` itself (a replaceable block such as grass or snow is replaced in place).
// The game draws the pieces (Level::addTerrainParticleEffect, as when breaking), only on this screen.
MYCLIENT_TYPE_INSTANCE_HOOK(BlockAnimationHook, MyClientHook::Priority::Normal, GameModeGate,
                      MyClientGame::Symbol{"?buildBlock@GameMode@@UEAA_NAEBVBlockPos@@EW4HandSlot@@_N@Z"}, bool,
                      BlockPos const& pos, unsigned char face, std::uint8_t handSlot, bool const isSimTick)   // HandSlot: a uchar enum
{ MYCLIENT_HOOK_TIME;
    const uint32_t field = blockAnimationField.load(std::memory_order_relaxed);
    if (!MyClientFeatures::BlockAnimationWanted(field) || !active.load(std::memory_order_relaxed))
        return origin(pos, face, handSlot, isSimTick);
    GameMode& gameMode = *reinterpret_cast<GameMode*>(this);
    BlockSource* region = nullptr;
    GameWorld::BlockPos at[2] = {GameWorld::PosOf(pos), GameWorld::PosOf(pos)};
    MyClientFeatures::FaceNeighbour(face, at[1].x, at[1].y, at[1].z);
    Block const* before[2] = {};
    try {
        auto* player = MyClientGame::GameModeView::PlayerOf(gameMode);
        const auto client = MyClientGame::Client();
        // LocalPlayer -> Player -> Actor: each the first base, at the same address (WorldTypes.h).
        if (player && client && static_cast<const void*>(MyClientGame::PartyNetwork::GetLocalPlayer(&*client)) == static_cast<const void*>(player)) {
            using RegionFn = BlockSource* (*)(const Actor*);   // returns a reference: the same as a pointer here
            static const auto getRegion = MyClientGame::ResolveFunction<RegionFn>(MyClientGame::Symbols::DimensionBlockSource);
            region = getRegion ? getRegion(&GameWorld::AsActor(*player)) : MyClientGame::WorldMap::ClientRegion(*client);
            if (region)
                for (int i = 0; i < 2; i++) before[i] = MyClientGame::WorldMap::BlockAt(*region, GameWorld::GamePos(at[i]));
        }
    } catch (...) { region = nullptr; }
    const bool result = origin(pos, face, handSlot, isSimTick);
    if (!result || !region) return result;
    try {
        for (int i = 1; i >= 0; i--) {   // the neighbour first: that is where most blocks go
            const auto* now = MyClientGame::WorldMap::BlockAt(*region, GameWorld::GamePos(at[i]));
            if (!now || now == before[i]) continue;
            const std::string& name = MyClientGame::TypeNameOf(*now);
            if (name == "minecraft:air") continue;
            const int amount = MyClientFeatures::BlockAnimationAmountOf(field);
            const GameWorld::Vec3 centre{static_cast<float>(at[i].x) + 0.5f, static_cast<float>(at[i].y) + 0.5f, static_cast<float>(at[i].z) + 0.5f};
            auto* player = MyClientGame::GameModeView::PlayerOf(gameMode);
            if (!player) break;
            const int bursts = MyClientFeatures::BlockAnimationBursts(amount);
            auto& level = *GameWorld::LevelOf(GameWorld::AsActor(*player));
            for (int burst = 0; burst < bursts; ++burst)
                GameWorld::AddTerrainParticleEffect(level, at[i], *now, centre, MyClientFeatures::BlockAnimationIntensityValue, 1.0f, 0.5f);
            static std::atomic<bool> told{false};
            if (!told.exchange(true))
                MyClientLog::Get().info("Block Animation: first placement shown ({}, {} the clicked block, amount {}, bursts {})", name,
                                        i ? "next to" : "in place of", amount, bursts);
            break;
        }
    } catch (...) {}
    return result;
}

// Left Hand: the game places the item in your first-person hand in ItemInHandRenderer (fixed in its code),
// so the pack's mirrored animations moved only the bare arm and held items stayed on the right. While the
// game draws that item, the top of the world matrix stack is mirrored across the middle of the screen
// (LeftHand.h) and put back afterwards. Only the first-person pass is touched; the world and third person
// are not. renderItem may call renderItemNew: only the outermost call mirrors.
// The flags and MeshContext::isDrawingFirstPersonObjects never mark that pass in this game (build-dll #76 log:
// itemDraws in the thousands, firstPerson=0), so ItemInHandRenderer::renderFirstPerson is hooked too: what is
// drawn while it runs is the first-person hand. renderObject is hooked as well, in case that pass draws its
// items without going through renderItem / renderItemNew.
//
// Mirroring the matrix at the start of renderItem did nothing visible (2026-10-28: "not a pixel"): the item's own
// placement (the hand offset, its JSON transforms) is multiplied in below inside that call, and V^-1 S V W S L
// pictures the same as V W L when W is camera-aligned, the reflection and the screen mirror cancel. So the
// mirror is made at the very last step, on the full world matrix of each mesh the first-person item draws
// (LeftHandMeshHook), where nothing is multiplied in after it.
thread_local int leftHandDepth = 0;
thread_local int firstPersonDepth = 0;
thread_local int leftHandItemDepth = 0;   // inside a first-person held-item draw: its meshes are mirrored
template <class Fn>
void RunLeftHand(BaseActorRenderContext& renderContext, const Actor* entity, std::uint8_t itemFlags, Fn&& draw)
{
    if (leftHandDepth > 0 || !leftHandWanted.load(std::memory_order_relaxed) || !active.load(std::memory_order_relaxed)) {
        draw();
        return;
    }
    statLeftHandCalls.fetch_add(1, std::memory_order_relaxed);
    const bool own = entity && entity == leftHandOwnPlayer.load(std::memory_order_relaxed);
    if (own) statLeftHandOwn.fetch_add(1, std::memory_order_relaxed);
    bool firstPerson = false;
    try {
        mce::MeshContext& mesh = Draw::MeshOf(Draw::ScreenOf(renderContext));
        firstPerson = !Draw::DrawingUI(mesh) && (firstPersonDepth > 0 || Draw::DrawingFirstPerson(mesh) ||
            (own && leftHandFirstPersonView.load(std::memory_order_relaxed)) ||
            (itemFlags & Draw::kFirstPersonPass) != 0);
    } catch (...) { firstPerson = false; }
    if (firstPerson) statLeftHandFirst.fetch_add(1, std::memory_order_relaxed);
    ++leftHandDepth;
    if (firstPerson) ++leftHandItemDepth;
    draw();
    if (firstPerson) --leftHandItemDepth;
    --leftHandDepth;
}

// One mesh of the first-person held item: its full world matrix mirrored across the middle of the screen
// (LeftHand.h) for this draw only.
// renderFirstPerson draws its item without going through renderItem / renderItemNew / renderObject (2026-10-28 log:
// firstPersonPasses=14306, firstPerson=0, mirroredMeshes=0), so every mesh drawn inside it is mirrored too. The
// arm is a skinned mesh whose placement is in its bone matrices: the mirror leaves it where it is (the pack's
// animations move it).
thread_local bool projectionMirrored = false;   // inside a pass mirrored as a whole (ItemInHandPassHook)
template <class Fn>
void MirrorMesh(mce::MeshContext& mesh, Fn&& draw)
{
    if (projectionMirrored) { draw(); return; }   // already on the other side: a second mirror would undo it
    const bool inPass = firstPersonDepth > 0 && leftHandWanted.load(std::memory_order_relaxed) &&
                        active.load(std::memory_order_relaxed);
    if (inPass) statFirstPersonMeshes.fetch_add(1, std::memory_order_relaxed);
    if ((leftHandItemDepth <= 0 && !inPass) || Draw::DrawingUI(mesh)) { draw(); return; }
    MatrixStack* worldStack = nullptr;
    size_t depth = 0;
    Draw::Matrix saved{};
    try {
        mce::Camera& camera = Draw::CameraOf(mesh);
        if (!Draw::MatricesOf(Draw::ViewStack(camera)).empty() && !Draw::MatricesOf(Draw::WorldStack(camera)).empty()) {
            const Draw::Matrix& view = Draw::Top(Draw::ViewStack(camera));
            Draw::Matrix& world = Draw::Top(Draw::WorldStack(camera));
            const Draw::Matrix before = world;
            if (MyClientLeftHand::MirrorInView(view.m, world.m)) {
                worldStack = &Draw::WorldStack(camera);
                depth = Draw::MatricesOf(*worldStack).size();
                saved = before;
                Draw::MarkDirty(*worldStack);
                statLeftHand.fetch_add(1, std::memory_order_relaxed);
            }
        }
    } catch (...) { worldStack = nullptr; }
    draw();
    if (worldStack && Draw::MatricesOf(*worldStack).size() == depth) {
        Draw::Top(*worldStack) = saved;
        Draw::MarkDirty(*worldStack);
        statLeftHandRestored.fetch_add(1, std::memory_order_relaxed);
    }
}

// mce::Mesh::_renderMesh. Its by-value textures (static_vector) and render metadata (optional) go as pointers to
// copies the callee destroys (x64 ABI), so they are passed through untouched as pointers.
// Not in the SDK's import library either: found by name.
#define MYCLIENT_RENDERMESH(access)                                                                                     \
    "?_renderMesh@Mesh@mce@@" access "XAEAVMeshContext@2@AEBVMaterialPtr@2@V?$static_vector@V?$variant@Umonostate@std@@" \
    "VTexturePtr@mce@@UClientTexture@4@UServerTexture@4@@std@@$07@brstd@@IIAEBUOffscreenCaptureDescription@@"            \
    "PEBVIndexBufferContainer@2@V?$optional@URenderMetadata@dragon@@@std@@@Z"
inline uintptr_t RenderMeshTarget()
{
    return MyClientGame::ResolveFirst({MYCLIENT_RENDERMESH("QEBA"), MYCLIENT_RENDERMESH("AEBA"), MYCLIENT_RENDERMESH("IEBA")});
}
#undef MYCLIENT_RENDERMESH
MYCLIENT_TYPE_INSTANCE_HOOK(LeftHandMeshHook, MyClientHook::Priority::Normal, MeshGate, RenderMeshTarget(), void,
                      mce::MeshContext& meshContext, void const* materialPtr, void* textures, unsigned startOffset, unsigned count,
                      void const* offscreenCaptureDescription, void const* overrideIndexBuffer, void* renderMetadata)
{ MYCLIENT_HOOK_TIME;
    MirrorMesh(meshContext, [&] {
        origin(meshContext, materialPtr, textures, startOffset, count, offscreenCaptureDescription, overrideIndexBuffer,
               renderMetadata);
    });
}

constexpr const char* RenderItemSymbol =
    "?renderItem@ItemInHandRenderer@@QEAAXAEAVBaseActorRenderContext@@AEAVActor@@AEBVItemStack@@_NW4ItemContextFlags@@33@Z";
constexpr const char* RenderItemNewSymbol =
    "?renderItemNew@ItemInHandRenderer@@QEAAXAEAVBaseActorRenderContext@@AEAVActor@@AEBVItemStack@@W4ItemContextFlags@@UBrightness@@@Z";
constexpr const char* RenderFirstPersonSymbol =
    "?renderFirstPerson@ItemInHandRenderer@@QEAAXAEAVBaseActorRenderContext@@AEBVMatrix@@W4ItemContextFlags@@@Z";
constexpr const char* RenderObjectSymbol =
    "?renderObject@ItemInHandRenderer@@QEAAXAEAVBaseActorRenderContext@@AEBVItemRenderCall@@AEBURenderMetadata@dragon@@W4ItemContextFlags@@@Z";

MYCLIENT_TYPE_INSTANCE_HOOK(LeftHandItemHook, MyClientHook::Priority::Normal, ItemInHandRendererGate,
                      MyClientGame::Symbol{RenderItemSymbol}, void,
                      BaseActorRenderContext& renderContext, Actor& entity, ItemStack const& item, bool posAndRotSetByJSON,
                      std::uint8_t itemFlags, bool useMatrixAsIs, bool renderingMainHand)   // ItemContextFlags: a uchar enum
{ MYCLIENT_HOOK_TIME;
    RunLeftHand(renderContext, &entity, itemFlags, [&] {
        origin(renderContext, entity, item, posAndRotSetByJSON, itemFlags, useMatrixAsIs, renderingMainHand);
    });
}

MYCLIENT_TYPE_INSTANCE_HOOK(LeftHandItemNewHook, MyClientHook::Priority::Normal, ItemInHandRendererGate,
                      MyClientGame::Target(RenderItemNewSymbol), void,
                      BaseActorRenderContext& renderContext, Actor& entity, ItemStack const& item, std::uint8_t itemFlags,
                      Draw::Brightness lightEmission)
{ MYCLIENT_HOOK_TIME;
    RunLeftHand(renderContext, &entity, itemFlags, [&] { origin(renderContext, entity, item, itemFlags, lightEmission); });
}

MYCLIENT_TYPE_INSTANCE_HOOK(LeftHandFirstPersonHook, MyClientHook::Priority::Normal, ItemInHandRendererGate,
                      MyClientGame::Symbol{RenderFirstPersonSymbol}, void,
                      BaseActorRenderContext& renderContext, Matrix const& prevProj, std::uint8_t itemFlags)
{ MYCLIENT_HOOK_TIME;
    statFirstPersonPasses.fetch_add(1, std::memory_order_relaxed);
    ++firstPersonDepth;
    origin(renderContext, prevProj, itemFlags);
    --firstPersonDepth;
}

// InGamePlayScreen::_renderItemInHand: the game's first-person pass (your arm and held item). renderFirstPerson ran
// every frame but no item or mesh draw was seen inside it (2026-10-28 log: firstPersonPasses=14731, ownDraws=0,
// firstPersonMeshes=0): the arm and item are drawn by a path the per-mesh mirror never reaches. So this whole pass
// is mirrored across the middle of the screen: arm and item both come out on the left, as left-handed. Put back
// afterwards; the world and the HUD are not touched.
inline uintptr_t ItemInHandPassSymbol()
{
    return MyClientGame::ResolveFirst({"?_renderItemInHand@InGamePlayScreen@@UEAAXAEAVScreenContext@@AEAVPlayer@@@Z",
                                       "?_renderItemInHand@InGamePlayScreen@@MEAAXAEAVScreenContext@@AEAVPlayer@@@Z",
                                       "?_renderItemInHand@InGamePlayScreen@@EEAAXAEAVScreenContext@@AEAVPlayer@@@Z"});
}
struct ItemInHandPass {};
MYCLIENT_TYPE_INSTANCE_HOOK(ItemInHandPassHook, MyClientHook::Priority::Normal, ItemInHandPass, ItemInHandPassSymbol(), void,
                      ScreenContext& screenContext, Player& player)
{ MYCLIENT_HOOK_TIME;
    if (!leftHandWanted.load(std::memory_order_relaxed) || !active.load(std::memory_order_relaxed) || projectionMirrored) {
        origin(screenContext, player);
        return;
    }
    statItemInHandPasses.fetch_add(1, std::memory_order_relaxed);
    // 2026-10-28 log: the projection was mirrored in every pass (mirroredPasses = itemInHandPasses) and nothing
    // moved: the pass makes its own projection. The world matrix is multiplied into instead (MirrorWorldInView).
    MatrixStack* stack = nullptr;
    size_t depth = 0;
    Draw::Matrix saved{};
    try {
        mce::Camera& camera = Draw::CameraOf(Draw::MeshOf(screenContext));
        if (!Draw::MatricesOf(Draw::ViewStack(camera)).empty() && !Draw::MatricesOf(Draw::WorldStack(camera)).empty()) {
            const Draw::Matrix& view = Draw::Top(Draw::ViewStack(camera));
            Draw::Matrix& world = Draw::Top(Draw::WorldStack(camera));
            const Draw::Matrix before = world;
            if (MyClientLeftHand::MirrorWorldInView(view.m, world.m)) {
                saved = before;
                stack = &Draw::WorldStack(camera);
                depth = Draw::MatricesOf(*stack).size();
                Draw::MarkDirty(*stack);
                statItemInHandMirrored.fetch_add(1, std::memory_order_relaxed);
            }
        }
    } catch (...) { stack = nullptr; }
    projectionMirrored = stack != nullptr;
    origin(screenContext, player);
    projectionMirrored = false;
    if (stack && Draw::MatricesOf(*stack).size() == depth) {
        Draw::Top(*stack) = saved;
        Draw::MarkDirty(*stack);
    }
}

MYCLIENT_TYPE_INSTANCE_HOOK(LeftHandObjectHook, MyClientHook::Priority::Normal, ItemInHandRendererGate,
                      MyClientGame::Symbol{RenderObjectSymbol}, void,
                      BaseActorRenderContext& renderContext, ItemRenderCall const& renderObject,
                      dragon::RenderMetadata const& renderMetadata, std::uint8_t itemFlags)
{ MYCLIENT_HOOK_TIME;
    RunLeftHand(renderContext, nullptr, itemFlags, [&] { origin(renderContext, renderObject, renderMetadata, itemFlags); });
}

// Schematic (Schematic.cpp) draws its blocks as held items: the game's renderObject itself, past the hook above.
void DrawHeldObject(ItemInHandRenderer& items, BaseActorRenderContext& context, const ItemRenderCall& call,
                    const dragon::RenderMetadata& metadata)
{
    reinterpret_cast<LeftHandObjectHook&>(items).origin(context, call, metadata, 0);
}

// ---- Replay packets and Combo Counter ----
// One packet into the session file (network threads; takes replayMutex). A session starts at the server's
// first packet of a connection (NetworkSettings), or at StartGame when that was not seen (local worlds).
// While recording, it runs on through server transfers.
// Combo Counter: one finished packet from the Replay hooks. Never changes or delays the packet.
void ComboPacket(const std::string& data, bool sent)
{
    if (data.empty() || !active.load(std::memory_order_relaxed)) return;
    const auto p = sent ? MyClientCombo::ParseSent(data.data(), data.size()) : MyClientCombo::ParseReceived(data.data(), data.size());
    using Kind = MyClientCombo::Packet::Kind;
    if (p.kind == Kind::Other) return;
    const uint64_t now = GetTickCount64();
    bool logHurt = false, logHit = false;
    uint32_t combo = 0;
    {
        std::lock_guard g(comboMutex);
        switch (p.kind) {
        case Kind::Start: comboLocalId = p.runtimeId; comboCounter.Reset(); break;
        case Kind::Attack: ++comboAttackPackets; comboCounter.Attack(p.runtimeId, now); break;
        case Kind::Motion: if (comboLocalId && p.runtimeId == comboLocalId) comboCounter.Motion(now); break;
        case Kind::Hurt:
            if (comboLocalId && p.runtimeId == comboLocalId) {
                comboCounter.Hurt(p.runtimeId, now, true);
                logHurt = comboHurtLogs < 12 && ++comboHurtLogs;
            } else {
                const size_t before = comboCounter.Pending();
                comboCounter.Hurt(p.runtimeId, now, false);
                logHit = comboCounter.Pending() < before && comboHitLogs < 5 && ++comboHitLogs;
                combo = comboCounter.Value(now);
            }
            break;
        default: break;
        }
    }
    // Design §3a / §7: the data value of your own Hurt events tells whether the server marks the cause.
    if (logHurt) MyClientLog::Get().info("Combo Counter: you were hurt, ActorEvent data={}", p.data);
    if (logHit) MyClientLog::Get().info("Combo Counter: hit confirmed by the server's Hurt event (combo {})", combo);
}

void RecordPacket(const void* connection, const std::string& data, bool sent)
{
    if (data.empty() || !active.load(std::memory_order_relaxed)) return;
    const uint32_t id = MyClientReplay::PacketId(data.data(), data.size());
    bool newClient = false;
    if (!replayConnection.Keep(connection, id, sent, &newClient)) return;
    // A new connection starts the buffer: its NetworkSettings (a server), or the first packet of a client side not
    // seen before (your own world has no NetworkSettings: its packs come before StartGame and playback needs them),
    // or a LoginSuccess after a world (the game may give the next world's connection the same address).
    const bool newConnection = !sent && (id == MyClientReplay::Ids::NetworkSettings || newClient);
    const bool loginSuccess = !sent && MyClientReplay::IsLoginSuccess(data.data(), data.size());
    const bool startGame = !sent && id == MyClientReplay::Ids::StartGame;
    if (!newConnection && !loginSuccess && !startGame && !replayOpen.load(std::memory_order_relaxed)) return;
    try {
        std::lock_guard guard(replayMutex);
        const uint64_t now = GetTickCount64();
        const bool connectionStart = newConnection || (loginSuccess && replaySawStartGame);
        if (!replayMarked && (connectionStart || (startGame && (!replayWriter.IsOpen() || replaySawStartGame)))) {
            // A new connection / world: the buffer starts over.
            EndReplaySession(false);
            if (replayBufferAllowed.load() || replayWanted.load()) OpenReplaySession(now, replayWanted.load());
        }
        if (startGame) replaySawStartGame = true;
        if (replayWriter.IsOpen()) {
            if (!sent && (id == MyClientReplay::Ids::LevelChunk || id == MyClientReplay::Ids::SubChunk)) ++replayChunkPackets;
            if (!replayWriter.Append(data.data(), data.size(), now, sent))
                replayOpen.store(false);   // full or write error: the frame hook closes the file
            else if (!replayMarked && replayWriter.Bytes() > kReplayBufferMax) {
                MyClientLog::Get().info("Replay: the buffer since joining passed {} MB and was dropped", kReplayBufferMax >> 20);
                EndReplaySession(false);   // a very long session nobody recorded: drop the buffer
            }
        }
    } catch (...) {}
}

// Replay: BatchedNetworkPeer::_receivePacket hands the game ONE finished (decrypted, decompressed, unbatched)
// packet per call, and sendPacket takes one the client sends. Both are copied into the session file;
// what the game sends and receives is never changed.
MYCLIENT_TYPE_INSTANCE_HOOK(ReplayReceiveHook, MyClientHook::Priority::Normal, BatchedPeerGate,
                      MyClientGame::Symbol{MyClientGame::Symbols::ReceivePacket}, MyClientGame::Peer::DataStatus,
                      std::string& outData,
                      std::shared_ptr<std::chrono::steady_clock::time_point> const& timepointPtr)
{ MYCLIENT_HOOK_TIME;
    const auto status = origin(outData, timepointPtr);
    if (status == MyClientGame::Peer::DataStatus::HasData) {
        MyClientProfile::Scope prof(MyClientProfile::Replay);
        try { ComboPacket(outData, false); } catch (...) {}
        RecordPacket(this, outData, false);
    }
    return status;
}

MYCLIENT_TYPE_INSTANCE_HOOK(ReplaySendHook, MyClientHook::Priority::Normal, BatchedPeerGate,
                      MyClientGame::Symbol{MyClientGame::Symbols::SendPacket}, void,
                      std::string const& data, MyClientGame::Peer::Reliability reliability, MyClientGame::Peer::Compressibility compressible)
{ MYCLIENT_HOOK_TIME;
    { MyClientProfile::Scope prof(MyClientProfile::Replay); try { ComboPacket(data, true); } catch (...) {} RecordPacket(this, data, true); }
    origin(data, reliability, compressible);
}

// Your own world: the game talks to the world it runs itself through LocalNetworkPeer (one packet per call, never
// batched, compressed or encrypted), not BatchedNetworkPeer (2026-11-28: test114 recorded 0 packets there). Both
// ends pass these hooks; RecordPacket keeps the client's (ConnectionFilter). Combo Counter stays on the server hooks:
// here it would see every hit twice. Found by the LocalNetworkPeer vtable (slot 1 / 8), tools/sigs.json.
MYCLIENT_TYPE_INSTANCE_HOOK(ReplayLocalReceiveHook, MyClientHook::Priority::Normal, LocalPeerGate,
                      MyClientGame::Symbol{MyClientGame::Symbols::LocalReceivePacket}, MyClientGame::Peer::DataStatus,
                      std::string& outData,
                      std::shared_ptr<std::chrono::steady_clock::time_point> const& timepointPtr)
{ MYCLIENT_HOOK_TIME;
    const auto status = origin(outData, timepointPtr);
    if (status == MyClientGame::Peer::DataStatus::HasData) {
        MyClientProfile::Scope prof(MyClientProfile::Replay);
        RecordPacket(this, outData, false);
    }
    return status;
}

MYCLIENT_TYPE_INSTANCE_HOOK(ReplayLocalSendHook, MyClientHook::Priority::Normal, LocalPeerGate,
                      MyClientGame::Symbol{MyClientGame::Symbols::LocalSendPacket}, void,
                      std::string const& data, MyClientGame::Peer::Reliability reliability, MyClientGame::Peer::Compressibility compressible)
{ MYCLIENT_HOOK_TIME;
    { MyClientProfile::Scope prof(MyClientProfile::Replay); RecordPacket(this, data, true); }
    origin(data, reliability, compressible);
}

// ---- Replay playback: joining the HUD's local replay server ----
// The HUD used to open minecraft://connect/?serverUrl=127.0.0.1&serverPort=N, which did not take the game to the
// replay (2026-11-04 user report). Now it asks this DLL (ChatChannel.h, MyClient.ReplayJoin.v1.<pid>) and the game
// joins from inside: GameArguments::_deeplinkToServer is what that link runs, called here without its confirmation.
// From a world the game leaves it first (ClientInstance::requestLeaveGame) and joins once it is on the menus.
// Everything runs in GameArguments::tick (the game's main thread); the frame hook only times out a request.
class ReplayGameArguments {};   // GameArguments: `this` is only passed through
MyClientChat::Channel replayJoinChannel;
std::mutex replayJoinMutex;
struct PendingReplayJoin {
    uint32_t serial = 0;
    std::string host;
    uint16_t port = 0;
    uint64_t since = 0, leftAt = 0;
    bool leaving = false;
};
PendingReplayJoin replayJoin;
bool gameArgsTickHooked = false;
std::atomic<uint64_t> gameArgsTickAt{0};   // when GameArguments::tick last ran

using DeeplinkFn = void (*)(void*, std::string const&, int, bool);
DeeplinkFn DeeplinkFunction()
{
    static const auto fn = reinterpret_cast<DeeplinkFn>(MyClientGame::ResolveFirst({
        "?_deeplinkToServer@GameArguments@@AEAAXAEBV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@H_N@Z",
        "?_deeplinkToServer@GameArguments@@IEAAXAEBV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@H_N@Z",
        "?_deeplinkToServer@GameArguments@@QEAAXAEBV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@H_N@Z"}));
    return fn;
}

void FinishReplayJoin(MyClientChat::Result result, const char* why)
{
    replayJoinChannel.Finish(GetCurrentProcessId(), replayJoin.serial, result);
    MyClientLog::Get().info("Replay: joining {}:{} - {}", replayJoin.host, replayJoin.port, why);
    replayJoin = {};
}

// `gameArgs` = GameArguments (from its tick), or nullptr from the frame hook (timeouts only).
void TickReplayJoin(void* gameArgs)
{
    std::lock_guard guard(replayJoinMutex);
    const DWORD pid = GetCurrentProcessId();
    const uint64_t now = GetTickCount64();
    if (!replayJoinChannel.IsOpen()) {
        static uint64_t lastTry = 0;
        if (now - lastTry < 2000) return;
        lastTry = now;
        if (!replayJoinChannel.Open(pid, true, MyClientChat::ReplayJoinName)) return;
    }
    if (!replayJoin.serial) {
        std::string line;
        uint32_t serial = 0;
        if (!replayJoinChannel.TakePending(pid, line, serial)) return;
        replayJoin.serial = serial;
        replayJoin.since = now;
        if (!MyClientChat::ParseHostPort(line, replayJoin.host, replayJoin.port)) {
            replayJoin.host = line;
            FinishReplayJoin(MyClientChat::Result::Failed, "not an address");
            return;
        }
        MyClientLog::Get().info("Replay: the HUD asked to join its replay server at {}:{} (GameArguments tick hook={}, _deeplinkToServer={})",
                                                        replayJoin.host, replayJoin.port, gameArgsTickHooked, DeeplinkFunction() != nullptr);
    }
    if (!DeeplinkFunction() || !gameArgsTickHooked) { FinishReplayJoin(MyClientChat::Result::Failed, "this game build cannot be asked (the HUD opens the link instead)"); return; }
    if (now - replayJoin.since > 25000) { FinishReplayJoin(MyClientChat::Result::Failed, replayJoin.leaving ? "the world was not left within 25 s" : "GameArguments::tick did not run"); return; }
    if (!gameArgs) {
        // The tick is expected every frame; if it does not run, the HUD should not wait the whole 25 s.
        if (now - replayJoin.since > 3000 && now - gameArgsTickAt.load() > 3000)
            FinishReplayJoin(MyClientChat::Result::Failed, "GameArguments::tick does not run (the HUD opens the link instead)");
        return;
    }
    try {
        const auto client = MyClientGame::Client();
        if (!client) return;
        if (Calls::LocalPlayerOf(*client)) {
            if (!replayJoin.leaving) {
                replayJoin.leaving = true;
                MyClientLog::Get().info("Replay: leaving the world first");
                MyClientGame::requestLeaveGame(*client, true, false);
            }
            replayJoin.leftAt = 0;
            return;
        }
        // Left (or never in one): a moment on the menus so the old connection is fully gone.
        if (replayJoin.leaving) {
            if (!replayJoin.leftAt) replayJoin.leftAt = now;
            if (now - replayJoin.leftAt < 1500) return;
        }
        DeeplinkFunction()(gameArgs, replayJoin.host, replayJoin.port, false);
        FinishReplayJoin(MyClientChat::Result::Sent, replayJoin.leaving ? "asked the game to connect (after leaving the world)" : "asked the game to connect");
    } catch (...) {
        FinishReplayJoin(MyClientChat::Result::Failed, "the game threw");
    }
}

#define MYCLIENT_GAMEARGS_TICK_HOOK(NAME, SYMBOL)                                                               \
    MYCLIENT_TYPE_INSTANCE_HOOK(NAME, MyClientHook::Priority::Normal, ReplayGameArguments,                          \
                          MyClientGame::Symbol{SYMBOL}, void)                                                  \
    {                                                                                                            \
        origin();                                                                                                \
        gameArgsTickAt.store(GetTickCount64(), std::memory_order_relaxed);                                       \
        if (active.load(std::memory_order_relaxed)) TickReplayJoin(this);                                        \
    }
MYCLIENT_GAMEARGS_TICK_HOOK(GameArgsTickPublicHook, "?tick@GameArguments@@UEAAXXZ")
MYCLIENT_GAMEARGS_TICK_HOOK(GameArgsTickProtectedHook, "?tick@GameArguments@@MEAAXXZ")
MYCLIENT_GAMEARGS_TICK_HOOK(GameArgsTickPrivateHook, "?tick@GameArguments@@EEAAXXZ")

// Starts / stops the recording from the per-frame hook (the channel is locked by the caller).
void UpdateReplay(bool wanted, MyClientFeatures::Shared& shared, uint64_t now)
{
    std::lock_guard guard(replayMutex);
    FinishReplayCopy();
    if (wanted && !replayMarked) {
        if (replayWriter.IsOpen() && replayOpen.load())
            MarkReplay(now);                 // switched on mid-game: everything since joining is kept
        else if (!replayWriter.IsOpen() && replayHooked && now - replayStartedAt > 2000)
        {
            OpenReplaySession(now, true);    // no buffer (option off, or joined before this DLL): from now on
            MyClientLog::Get().warn("Replay: recording started without the buffer since joining: it has no StartGame and "
                                    "cannot be played; join the world again to record it");
        }
    }
    if (replayMarked && !wanted && replayOpen.load() && replayBufferAllowed.load())
        SaveReplayKeepSession();
    else if (replayMarked && (!wanted || !replayOpen.load()))
        EndReplaySession(true);
    else if (replayWriter.IsOpen() && !replayMarked && (!replayBufferAllowed.load() || !replayOpen.load())) {
        MyClientLog::Get().info("Replay: the buffer since joining was dropped ({}; {} packets, StartGame={})",
                                replayBufferAllowed.load() ? "full or a write error" : "the HUD turned it off or is gone",
                                replayWriter.Packets(), replaySawStartGame);
        EndReplaySession(false);
    }
    auto& t = shared.telemetry;
    if (replayWriter.IsOpen() && replayMarked) {
        // To disk about once a second (every frame was needless disk work); the 1 MiB buffer holds the rest.
        static uint64_t lastFlush = 0;
        if (now - lastFlush >= 1000) { lastFlush = now; replayWriter.Flush(); }
        t.recAt = now; t.recBytes = replayWriter.Bytes(); t.recPackets = replayWriter.Packets();
        t.recSeconds = static_cast<uint32_t>((now - replayMarkedAt) / 1000);
        std::strncpy(shared.recPath, replayPathUtf8.c_str(), sizeof(shared.recPath) - 1);
        shared.recPath[sizeof(shared.recPath) - 1] = 0;
    } else {
        t.recAt = 0;
        shared.recPath[0] = 0;
    }
}

MYCLIENT_TYPE_INSTANCE_HOOK(NickHook, MyClientHook::Priority::Normal, ActorGate,
                      MyClientGame::Symbol{NickSymbol}, std::string const&)
{ MYCLIENT_HOOK_TIME;
    std::string const& original = origin();
    MyClientProfile::Scope prof(MyClientProfile::Nick);
    if (!nickWanted.load(std::memory_order_relaxed) || !active.load(std::memory_order_relaxed)) return original;
    try {
        const auto client = MyClientGame::Client();
        const void* local = client ? static_cast<const void*>(Calls::LocalPlayerOf(*client)) : nullptr;
        if (local && local == static_cast<const void*>(this) && !nickName.empty()) {
            localTagColor.store(MyClientAutoRq::NameColor(original));   // Auto RQ still needs the team colour
            { std::lock_guard g(realNameMutex); localRealName = original; }
            return nickName;
        }
    } catch (...) {}
    return original;
}

// Mangled from the SDK declarations (virtual public member, MSVC x64). NOT yet confirmed
// against the game binary: if either name is absent in a game build, that hook fails to
// install and Full Bright is reported UNAVAILABLE for it (nothing else is affected).
constexpr const char* BuildImageSymbol =
    "?buildImage@BaseLightTextureImageBuilder@@UEAA_NAEBVBaseLightData@@PEAUImage@mce@@IMM_N@Z";
constexpr const char* BuildImageSplitSymbol =
    "?buildImageSplit@BaseLightTextureImageBuilder@@UEAA_NAEBVBaseLightData@@PEAUImage@mce@@IM_N@Z";

// Returns true (and fills the saved values) when this call should see night vision.
// Whether Full Bright is on now (and records that in the telemetry, which the HUD shows).
bool FullbrightWantedNow()
{
    if (!active.load()) return false;
    std::lock_guard guard(featureMutex);
    if (!active.load() || !channel.Data() || !channel.Lock()) return false;
    if (!MyClientFeatures::Valid(*channel.Data(), GetCurrentProcessId())) ResetChannel();
    const auto now = GetTickCount64();
    const bool wanted = MyClientFeatures::WantsFullbright(channel.Data()->command, now);
    channel.Data()->telemetry.fullbrightAt = now;
    channel.Data()->telemetry.fullbrightActive = MyClientFeatures::WithFlag(
        channel.Data()->telemetry.fullbrightActive, MyClientFeatures::FlagFullbright, wanted);
    channel.Unlock();
    return wanted;
}

bool BeginFullbright(BaseLightData& light, bool& savedActive, float& savedScale)
{
    MyClientProfile::Scope prof(MyClientProfile::Light);
    if (!FullbrightWantedNow()) return false;
    savedActive = MyClientGame::RenderFields::NightvisionActive(light);
    savedScale = MyClientGame::RenderFields::NightvisionScale(light);
    MyClientGame::RenderFields::NightvisionScale(light) = MyClientFeatures::FullbrightScale(savedScale, true);
    MyClientGame::RenderFields::NightvisionActive(light) = true;
    return true;
}

MYCLIENT_TYPE_INSTANCE_HOOK(LightHook, MyClientHook::Priority::Normal, LightBuilderGate,
                      MyClientGame::Symbol{BuildImageSymbol}, bool,
                      BaseLightData const& lightData, mce::Image* image, unsigned length, float a,
                      float ambientBoost, bool clampToMinimum)
{ MYCLIENT_HOOK_TIME;
    statLightBuild.fetch_add(1, std::memory_order_relaxed);
    auto& light = const_cast<BaseLightData&>(lightData);
    bool savedActive = false; float savedScale = 0.f;
    const bool applied = BeginFullbright(light, savedActive, savedScale);
    const bool result = origin(lightData, image, length, a, ambientBoost, clampToMinimum);
    if (applied) { MyClientGame::RenderFields::NightvisionActive(light) = savedActive; MyClientGame::RenderFields::NightvisionScale(light) = savedScale; }
    return result;
}

MYCLIENT_TYPE_INSTANCE_HOOK(LightSplitHook, MyClientHook::Priority::Normal, LightBuilderGate,
                      MyClientGame::Symbol{BuildImageSplitSymbol}, bool,
                      BaseLightData const& lightData, mce::Image* image, unsigned length, float a,
                      bool clampToMinimum)
{ MYCLIENT_HOOK_TIME;
    statLightSplit.fetch_add(1, std::memory_order_relaxed);
    auto& light = const_cast<BaseLightData&>(lightData);
    bool savedActive = false; float savedScale = 0.f;
    const bool applied = BeginFullbright(light, savedActive, savedScale);
    const bool result = origin(lightData, image, length, a, clampToMinimum);
    if (applied) { MyClientGame::RenderFields::NightvisionActive(light) = savedActive; MyClientGame::RenderFields::NightvisionScale(light) = savedScale; }
    return result;
}

// The game builds a fresh BaseLightData for the light map and only rebuilds the map when that data
// changed. Boosting the data HERE (and leaving it boosted) makes the game see "night vision" as
// part of the light state, so it rebuilds the light map by itself when the switch is toggled.
// The two buildImage hooks above only change values while a map is being built, which can be rare.
// std::unique_ptr<BaseLightData> is returned by value (hidden return pointer), hence "?AV?$unique_ptr...".
constexpr const char* LightCreateSymbol =
    "?createBaseLightTextureData@BaseLightTextureImageBuilder@@UEAA?AV?$unique_ptr@VBaseLightData@@U?$default_delete@VBaseLightData@@@std@@@std@@PEAVIClientInstance@@AEBVBaseLightData@@@Z";

std::atomic<bool> lightCreateSeen{false}, lightCreateOverrideSeen{false};
MYCLIENT_TYPE_INSTANCE_HOOK(LightCreateHook, MyClientHook::Priority::Normal, LightBuilderGate,
                      MyClientGame::Symbol{LightCreateSymbol}, MyClientGame::RenderFields::LightDataPtr,
                      IClientInstance* client, BaseLightData const& currentData)
{ MYCLIENT_HOOK_TIME;
    statLightCreate.fetch_add(1, std::memory_order_relaxed);
    if (!lightCreateSeen.exchange(true)) MyClientLog::Get().info("Full Bright: light data from the base builder");
    auto created = origin(client, currentData);
    if (created) {
        bool savedActive = false; float savedScale = 0.f;
        BeginFullbright(*created, savedActive, savedScale);   // intentionally NOT restored
    }
    return created;
}

// 2026-12-07 (Full Bright did not work with Vibrant Visuals): a second light builder overrides
// createBaseLightTextureData and sets night vision itself (26.51.1 0x692CD30), so the hook above never saw it. Found
// at run time from the base function's vtable (VtableSibling.h); same signature, same boost.
uintptr_t LightCreateOverrideAddress()
{
    const uintptr_t create = MyClientGame::Target(LightCreateSymbol);
    const auto base = reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
    if (!create || !base) return 0;
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
    const IMAGE_SECTION_HEADER *text = nullptr, *rdata = nullptr;
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        if (std::memcmp(section->Name, ".text", 6) == 0) text = section;
        if (std::memcmp(section->Name, ".rdata", 7) == 0) rdata = section;
    }
    if (!text || !rdata) return 0;
    const uintptr_t found = MyClientGame::SiblingOverride(base + rdata->VirtualAddress, rdata->Misc.VirtualSize,
        reinterpret_cast<uintptr_t>(base) + text->VirtualAddress,
        reinterpret_cast<uintptr_t>(base) + text->VirtualAddress + text->Misc.VirtualSize, create);
    MyClientLog::Get().info("Full Bright: second light builder {}", found
        ? fmt::format("at +0x{:X}", found - reinterpret_cast<uintptr_t>(base)) : std::string("not found"));
    return found;
}

MYCLIENT_TYPE_INSTANCE_HOOK(LightCreateOverrideHook, MyClientHook::Priority::Normal, LightBuilderGate,
                      LightCreateOverrideAddress(), MyClientGame::RenderFields::LightDataPtr,
                      IClientInstance* client, BaseLightData const& currentData)
{ MYCLIENT_HOOK_TIME;
    statLightCreate.fetch_add(1, std::memory_order_relaxed);
    if (!lightCreateOverrideSeen.exchange(true)) MyClientLog::Get().info("Full Bright: light data from the second builder");
    auto created = origin(client, currentData);
    if (created) {
        bool savedActive = false; float savedScale = 0.f;
        BeginFullbright(*created, savedActive, savedScale);   // intentionally NOT restored, as above
    }
    return created;
}

// test194 (2026-12-07): Vibrant Visuals ignores the light map above (test191: boosted, still dark). Its deferred
// renderer takes night vision from a per-frame function that asks the effect lookup for effect 16; while Full Bright is
// on, that function (and only it, on its own thread) is shown an endless night vision effect. client/FullbrightEffect.h.
constexpr const char* FrameLightingSymbol = "MyClient::FrameLighting(deferred night vision)";
constexpr const char* MobEffectLookupSymbol = "MyClient::GetMobEffect(actor, effect id)";
thread_local bool insideFrameLighting = false, frameLightingWanted = false;
std::atomic<bool> vibrantLightingSeen{false}, vibrantBoostSeen{false};

MYCLIENT_STATIC_HOOK(FrameLightingHook, MyClientHook::Priority::Normal, MyClientGame::Target(FrameLightingSymbol), void,
                     void* self)
{ MYCLIENT_HOOK_TIME;
    if (!vibrantLightingSeen.exchange(true)) MyClientLog::Get().info("Full Bright: frame lighting for Vibrant Visuals runs");
    frameLightingWanted = FullbrightWantedNow();
    insideFrameLighting = true;
    origin(self);
    insideFrameLighting = false;
}

MYCLIENT_STATIC_HOOK(MobEffectHook, MyClientHook::Priority::Normal, MyClientGame::Target(MobEffectLookupSymbol),
                     const void*, const void* actor, uint32_t id)
{ MYCLIENT_HOOK_TIME;
    if (!MyClientGame::Fullbright::ShouldReplace(insideFrameLighting, frameLightingWanted, id)) return origin(actor, id);
    if (!vibrantBoostSeen.exchange(true)) MyClientLog::Get().info("Full Bright: night vision given to Vibrant Visuals");
    return MyClientGame::Fullbright::EndlessNightVision();
}
}

namespace MyClientGame {
bool StartDrawing(bool probe)
{
    MyClientCompositor::Host host{};
    host.info = [](const std::string& text) { MyClientLog::Get().info("{}", text); };
    host.warn = [](const std::string& text) { MyClientLog::Get().warn("{}", text); };
    host.hook = [](void* target, void* detour, void** original) {
        return MyClientHook::Install(target, detour, original);
    };
    return MyClientCompositor::Start(host, probe);   // hooks once; later calls return the state
}
// Replay playback on 26.60+ (2026-12-09, test215): the game joins over NetherWebSockets and never reaches the HUD's
// RakNet replay server. Before the game runs (the launcher starts it suspended), its "mc-raknet-allowed" toggle is
// registered as allowed instead of not (RakNetAllow.h). A test: if the game then joins the replay over RakNet.
void AllowRakNet()
{
    static bool done = false;
    if (done) return;
    done = true;
    auto& log = MyClientLog::Get();
    if (std::string_view(MYCLIENT_GAME_VERSION) < "1.26.60") return;   // older builds join over RakNet already
    try {
        const auto module = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
        const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(module + dos->e_lfanew);
        static const char kName[] = "mc-raknet-allowed";
        const uint8_t* name = nullptr;
        uint8_t *code = nullptr, *codeEnd = nullptr;
        const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
        for (WORD i = 0; i < nt->FileHeader.NumberOfSections; i++, section++) {
            uint8_t* begin = module + section->VirtualAddress;
            uint8_t* end = begin + section->Misc.VirtualSize;
            if (section->Characteristics & IMAGE_SCN_MEM_EXECUTE) { if (!code) { code = begin; codeEnd = end; } continue; }
            if (name || std::memcmp(section->Name, ".rdata", 6) != 0) continue;
            const uint8_t* hit = std::search(begin, end, kName, kName + sizeof kName);   // with its terminating zero
            if (hit != end) name = hit;
        }
        if (!code || !name) { log.warn("Replay: RakNet toggle not found (name={}); replays cannot be joined on this build", name != nullptr); return; }
        const MyClientRakNetAllow::Found f = MyClientRakNetAllow::Find(code, codeEnd, name);
        bool patched = false;
        if (f.state == MyClientRakNetAllow::State::Default) {
            DWORD old = 0;
            if (VirtualProtect(f.at, 3, PAGE_EXECUTE_READWRITE, &old)) {
                patched = MyClientRakNetAllow::Patch(f);
                VirtualProtect(f.at, 3, old, &old);
                FlushInstructionCache(GetCurrentProcess(), f.at, 3);
            }
        }
        log.info("Replay: RakNet toggle {} at +0x{:X}{}", MyClientRakNetAllow::Describe(f.state),
                 f.at ? static_cast<uint64_t>(f.at - module) : 0, patched ? ", now allowed" : "");
    } catch (...) {
        log.warn("Replay: looking for the RakNet toggle failed");
    }
}

bool EnableFeatures()
{
    AllowRakNet();
    // Hooks remain installed until process exit. Disabled detours call origin;
    // the DLL cannot be dynamically unloaded, avoiding in-flight trampolines.
    auto& log = MyClientLog::Get();
    if (!sourcesInitAttempted) {
        sourcesInitAttempted = true;
        const bool hooked = MyClientGame::Target(SourcesInitSymbol) && SourcesInitHook::hook() == 0;
        log.info("Texture packs: repository source initialization hook={}", hooked);
    }
    // Every game hook is installed on its own and its result is written to the game log, so one
    // missing symbol no longer switches every other feature off (and the log says which one failed).
    if (!damageValue) damageValue = MyClientGame::ResolveFunction<DamageFn>("?getDamageValue@ItemStackBase@@QEBAFXZ");
    if (!damageValue) log.warn("Armor durability unavailable: symbol ?getDamageValue@ItemStackBase@@QEBAFXZ was not found.");
    // Manual registration checks errors; the macro's automatic-use counter is unused here.
    (void)FrameHook::_AutoHookCount; (void)FovHook::_AutoHookCount; (void)LightHook::_AutoHookCount; (void)LightSplitHook::_AutoHookCount; (void)LightCreateHook::_AutoHookCount; (void)LightCreateOverrideHook::_AutoHookCount; (void)FrameLightingHook::_AutoHookCount; (void)MobEffectHook::_AutoHookCount;
    (void)NameTagHook::_AutoHookCount;
    (void)NickHook::_AutoHookCount;
    (void)ReplayReceiveHook::_AutoHookCount; (void)ReplaySendHook::_AutoHookCount; (void)HitEffectHook::_AutoHookCount;
    (void)ReplayLocalReceiveHook::_AutoHookCount; (void)ReplayLocalSendHook::_AutoHookCount;
    (void)BlockAnimationHook::_AutoHookCount;
    (void)GameArgsTickPublicHook::_AutoHookCount; (void)GameArgsTickProtectedHook::_AutoHookCount; (void)GameArgsTickPrivateHook::_AutoHookCount;
    (void)LeftHandItemHook::_AutoHookCount; (void)LeftHandItemNewHook::_AutoHookCount;
    (void)LeftHandFirstPersonHook::_AutoHookCount; (void)LeftHandObjectHook::_AutoHookCount;
    (void)LeftHandMeshHook::_AutoHookCount;
    (void)PacksChangedHook::_AutoHookCount; (void)PacksChangedInnerHook::_AutoHookCount; (void)AtlasReloadedHook::_AutoHookCount;
    (void)AtlasUpdatedHook::_AutoHookCount;
    (void)ActorRenderHook::_AutoHookCount; (void)ActorRenderAtHook::_AutoHookCount;
    (void)HitSelectHook::_AutoHookCount; (void)HighlightHook::_AutoHookCount; (void)CameraHook::_AutoHookCount;
    (void)NameTagsHook::_AutoHookCount;
    (void)MouseFeedHook::_AutoHookCount;
    (void)OutlineHookPublic::_AutoHookCount; (void)OutlineHookPrivate::_AutoHookCount; (void)OutlineHookProtected::_AutoHookCount;
    (void)TessColorFloatHook::_AutoHookCount; (void)TessColorObjectHook::_AutoHookCount;
    (void)UiUpdateHook::_AutoHookCount; (void)UiRenderHook::_AutoHookCount; (void)HudTickHook::_AutoHookCount;
    (void)ItemUpdateHook::_AutoHookCount; (void)ItemRenderHook::_AutoHookCount;
    if (!renderHooked) {
        renderHooked = FrameHook::hook() == 0;
        if (!renderHooked) log.error("Per-frame hook failed. FPS, the Zoom lease and Nametag need it.");
    }
    MyClientTools::Install();
    if (!fovHooked) {
        fovHooked = FovHook::hook() == 0;
        if (!fovHooked) log.error("Zoom hook failed (LevelRendererPlayer::getFov).");
    }
    // Optional hooks: failure only makes that feature report UNAVAILABLE.
    if (!brightHooked) {
        // Either light-map path is enough to report Full Bright as available.
        const bool a = MyClientGame::Target(BuildImageSymbol) && LightHook::hook() == 0;
        const bool b = MyClientGame::Target(BuildImageSplitSymbol) && LightSplitHook::hook() == 0;
        const bool c = MyClientGame::Target(LightCreateSymbol) && LightCreateHook::hook() == 0;
        if (!c) log.warn("Full Bright: createBaseLightTextureData hook not found; only the buildImage hooks are used.");
        // Vibrant Visuals' light builder (see LightCreateOverrideAddress); without it Full Bright works everywhere else.
        const bool d = c && LightCreateOverrideHook::hook() == 0;
        if (c && !d) log.warn("Full Bright: the second light builder could not be hooked (Vibrant Visuals stays dark).");
        // Vibrant Visuals' night vision (test194). The frame hook alone only sets a flag, so it goes first; the lookup
        // hook is installed only when the frame hook is in.
        const bool e = MyClientGame::Target(FrameLightingSymbol) && MyClientGame::Target(MobEffectLookupSymbol)
            && FrameLightingHook::hook() == 0 && MobEffectHook::hook() == 0;
        log.info("Full Bright: Vibrant Visuals frame lighting hook={}", e);
        brightHooked = a || b || c || e;
        if (!brightHooked) log.error("Full Bright hook failed (BaseLightTextureImageBuilder::buildImage / buildImageSplit / createBaseLightTextureData).");
    }
    if (!cullHooked) {
        // Entity render distance: either overload is enough; the game may route through one or both.
        const bool a = MyClientGame::Target(ActorRenderSymbol) && ActorRenderHook::hook() == 0;
        const bool b = MyClientGame::Target(ActorRenderAtSymbol) && ActorRenderAtHook::hook() == 0;
        cullHooked = a || b;
        if (!cullHooked) log.warn("Entity render distance unavailable: ActorRenderDispatcher::render not found.");
    }
    if (!queueChunkHooked && !blockActorHooked && !skyHooked) {
        // Optimization rows on render hooks (once): each can be missing on its own.
        queueChunkHooked = MyClientGame::Target(QueueChunkSymbol) && QueueChunkHook::hook() == 0;
        blockActorHooked = MyClientGame::Target(BlockActorRenderAtSymbol) && BlockActorRenderHook::hook() == 0;
        skyHooked = MyClientGame::Target(RenderSkySymbol) && RenderSkyHook::hook() == 0;
        log.info("Optimization render hooks: vertical distance (queueChunk)={} block entity distance={} no sky={} "
                 "(behind-camera culling uses the entity hook={})", queueChunkHooked, blockActorHooked, skyHooked, cullHooked);
    }
    if (!replayHooked) {
        replayHooked = ReplayReceiveHook::hook() == 0;
        if (!replayHooked) log.warn("Replay hook failed (BatchedNetworkPeer::_receivePacket); recording unavailable.");
        else RecoverReplayParts();
    }
    if (!hitHooked) {
        hitHooked = MyClientGame::Target(AttackInnerSymbol) && HitEffectHook::hook() == 0;
        if (!hitHooked) log.warn("Hit Effect hook failed (the inside of GameMode::attack was not found); Hit Effect will not show particles.");
    }
    if (!blockAnimationHooked) {
        blockAnimationHooked = BlockAnimationHook::hook() == 0;
        if (!blockAnimationHooked) log.warn("Block Animation: GameMode::buildBlock was not found; placing a block shows no pieces.");
    }
    if (!leftHandHooked) {
        // Either path is enough; the game may draw the held item through one or both.
        const bool a = MyClientGame::Target(RenderItemSymbol) && LeftHandItemHook::hook() == 0;
        const bool b = MyClientGame::Target(RenderItemNewSymbol) && LeftHandItemNewHook::hook() == 0;
        const bool object = objectHooked = MyClientGame::Target(RenderObjectSymbol) && LeftHandObjectHook::hook() == 0;
        // Without renderFirstPerson the first-person pass cannot be told apart (the flags never mark it).
        const bool pass = MyClientGame::Target(RenderFirstPersonSymbol) && LeftHandFirstPersonHook::hook() == 0;
        const bool mesh = RenderMeshTarget() && LeftHandMeshHook::hook() == 0;   // where the mirror is made (MirrorMesh)
        const bool inHand = ItemInHandPassSymbol() && ItemInHandPassHook::hook() == 0;   // the whole pass (projection)
        if (!inHand) log.warn("Left Hand: InGamePlayScreen::_renderItemInHand could not be hooked.");
        if (!mesh) log.warn("Left Hand: mce::Mesh::_renderMesh could not be hooked; held items stay on the right.");
        leftHandHooked = ((a || b || object) && mesh) || inHand;
        if (!leftHandHooked) log.warn("Left Hand: ItemInHandRenderer::renderItem / renderItemNew / renderObject not found; held items stay on the right.");
        if (!pass) log.warn("Left Hand: ItemInHandRenderer::renderFirstPerson not found; the first-person item may not be found.");
        log.info("Left Hand hooks: renderItem={} renderItemNew={} renderObject={} renderFirstPerson={} renderMesh={} renderItemInHand={}",
                 a, b, object, pass, mesh, inHand);
    }
    MyClientSchematicView::Install(objectHooked ? &DrawHeldObject : nullptr, &EnsureSceneRenderHook);
    if (!hudCostHooked) {
        // Measurement only (Perf line); each part is optional and the log says which ones are measured.
        const bool update = UiUpdateSymbol() && UiUpdateHook::hook() == 0;
        const bool render = UiRenderSymbol() && UiRenderHook::hook() == 0;
        const bool tick = HudTickSymbol() && HudTickHook::hook() == 0;
        const bool itemUpdate = ItemUpdateSymbol() && ItemUpdateHook::hook() == 0;
        const bool itemRender = ItemRenderSymbol() && ItemRenderHook::hook() == 0;
        hudCostHooked = true;   // install once: a part that is missing now is missing for this game build
        log.info("HUD cost measurement: uiUpdate={} uiRender={} hudTick={} itemUpdate={} itemRender={}", update, render, tick,
                 itemUpdate, itemRender);
    }
    if (replayHooked && !replaySendHooked) {
        replaySendHooked = ReplaySendHook::hook() == 0;
        if (!replaySendHooked) log.warn("Replay send hook failed (BatchedNetworkPeer::sendPacket); recordings will not include your own movement.");
    }
    static bool replayLocalTried = false;
    if (!replayLocalTried) {
        replayLocalTried = true;
        const bool receive = MyClientGame::Target(MyClientGame::Symbols::LocalReceivePacket) && ReplayLocalReceiveHook::hook() == 0;
        const bool send = receive && MyClientGame::Target(MyClientGame::Symbols::LocalSendPacket) && ReplayLocalSendHook::hook() == 0;
        log.info("Replay: your own world's connection (LocalNetworkPeer) receive={} send={}{}", receive, send,
                 receive ? "" : " - recordings of your own world stay empty on this game build");
    }
    if (!nickHooked) {
        nickHooked = MyClientGame::Target(NickSymbol) && NickHook::hook() == 0;
        if (!nickHooked) log.warn("Nick hook failed (Actor::getNameTag); Nick will not change the name.");
    }
    if (!nameTagsHooked) {
        nameTagsHooked = MyClientGame::Target("?extractNameTags@LevelRendererPlayer@@UEBA?AUNameTagRenderObjectCollection@@AEAVScreenContext@@@Z") && NameTagsHook::hook() == 0;
        if (!nameTagsHooked) log.warn("Nick: LevelRendererPlayer::extractNameTags not found; Nick can only change the old name path.");
    }
    if (!nametagHooked) {
        nametagHooked = MyClientGame::Target(NameTagSymbol) && NameTagHook::hook() == 0;
        if (!nametagHooked) log.error("Nametag hook failed (Actor::canShowNameTag).");
    }
    if (!outlineHooked) {
        // The member's access level (public/private/protected) changes its mangled name: try each.
        if (MyClientGame::Target(OutlineSymbolPublic) && OutlineHookPublic::hook() == 0) outlineHooked = true;
        else if (MyClientGame::Target(OutlineSymbolPrivate) && OutlineHookPrivate::hook() == 0) outlineHooked = true;
        else if (MyClientGame::Target(OutlineSymbolProtected) && OutlineHookProtected::hook() == 0) outlineHooked = true;
        hitSelectHooked = MyClientGame::Target(HitSelectSymbol) && HitSelectHook::hook() == 0;
        highlightHooked = MyClientGame::Target(HighlightSymbol) && HighlightHook::hook() == 0;
        outlineDrawHooked = MyClientGame::Target(OutlineDrawSymbol) && OutlineDrawHook::hook() == 0;
        log.info("Block Outline: draw hook {}", outlineDrawHooked ? "installed" : "not on this game build (the colour may not change)");
        if (!hitSelectHooked) log.warn("Block Outline: LevelRendererPlayer::renderHitSelect was not found.");
        if (!highlightHooked) log.warn("Block Outline: LevelRendererPlayer::_renderHighlightSelection was not found.");
        outlineHooked = outlineHooked || hitSelectHooked || highlightHooked;
        if (!outlineHooked) log.error("Block Outline hook failed: no selection-drawing function was found.");
    }
    if (!tessColorHooked) {
        const bool a = MyClientGame::Target(TessColorFloatSymbol) && TessColorFloatHook::hook() == 0;
        const bool b = MyClientGame::Target(TessColorObjectSymbol) && TessColorObjectHook::hook() == 0;
        tessColorHooked = a || b;
        if (!tessColorHooked) log.warn("Tessellator::color hooks were not found; Block Outline relies on the shader colour only.");
    }
    if (!textureReload) {
        // The access level (public / protected / private) is part of the mangled name and differs between
        // game builds; the first one this build has wins (resolve(true): a miss is not logged as fatal).
        textureReload = reinterpret_cast<TextureReloadFn>(MyClientGame::ResolveFirst({
            "?_loadLastGlobalResourcePacksFromFile@MinecraftGame@@AEAAX_N@Z",
            "?_loadLastGlobalResourcePacksFromFile@MinecraftGame@@IEAAX_N@Z",
            "?_loadLastGlobalResourcePacksFromFile@MinecraftGame@@QEAAX_N@Z"}));
        if (!textureReload) log.warn("Texture pack reload function (MinecraftGame::_loadLastGlobalResourcePacksFromFile) was not found.");
    }
    if (!focusLostHooked) {
        focusLostHooked = MyClientGame::Target("?onAppFocusLost@MinecraftGame@@UEAAXXZ") && FocusLostHook::hook() == 0;
        if (!focusLostHooked) log.warn("MinecraftGame::onAppFocusLost not found; opening the HUD menu shows the pause screen for a moment.");
    }
    if (!gameArgsTickHooked) {
        // Replay playback joins through GameArguments (TickReplayJoin); the virtual's access level is not known.
        if (MyClientGame::Target("?tick@GameArguments@@UEAAXXZ") && GameArgsTickPublicHook::hook() == 0) gameArgsTickHooked = true;
        else if (MyClientGame::Target("?tick@GameArguments@@MEAAXXZ") && GameArgsTickProtectedHook::hook() == 0) gameArgsTickHooked = true;
        else if (MyClientGame::Target("?tick@GameArguments@@EEAAXXZ") && GameArgsTickPrivateHook::hook() == 0) gameArgsTickHooked = true;
        log.info("Replay playback: GameArguments::tick hook={} _deeplinkToServer={} (without them the HUD opens the minecraft:// link)",
                 gameArgsTickHooked, DeeplinkFunction() != nullptr);
    }
    if (!mouseFeedHooked) {
        mouseFeedHooked = MyClientGame::Target(MouseFeedSymbol) && MouseFeedHook::hook() == 0;
        log.info("HUD menu: MouseDevice::feed hook {} (camera kept still behind the menu).", mouseFeedHooked ? "installed" : "NOT found");
    }
    if (textureReload && !packsChangedHooked) {
        static bool outer = false, inner = false;
        if (!outer) outer = MyClientGame::Target("?onActiveResourcePacksChanged@MinecraftGame@@UEAAXAEAVResourcePackManager@@@Z") &&
                            PacksChangedHook::hook() == 0;
        if (!inner) inner = PacksChangedInnerSymbol() && PacksChangedInnerHook::hook() == 0;
        static bool setStackHooked = false;
        if (!setStackHooked) {
            setStackHooked = MyClientGame::Target(SetStackSymbol) && SetStackHook::hook() == 0;
            log.info("Texture packs: server pack keeper (setStack) hooked={}", setStackHooked);
        }
        // Both are needed to tell "the game did not reload" apart from "it reloaded another way".
        packsChangedHooked = outer && inner;
        if (!packsChangedHooked) log.warn("Textures: MinecraftGame::onActiveResourcePacksChanged not found; a switch in a world may need a rejoin.");
    }
    if (textureReload && !atlasHooked) {
        const bool common = AtlasUpdatedSymbol() && AtlasUpdatedHook::hook() == 0;
        commonTerrainHooked = common;
        const bool legacy = AtlasReloadedSymbol() && AtlasReloadedHook::hook() == 0;
        atlasHooked = common || legacy;
        log.info("Texture packs: completion hooks commonTerrain={} legacyWrapper={}", common, legacy);
        log.info("Texture diag: block texture table reload watched={}", InstallBlockTexReloadDiag());
        if (!atlasHooked) log.warn("Textures: terrain completion hooks not found; chunks are rebuilt after a fixed wait.");
    }
    // In-game drawing of the HUD picture and the 3D lines (replaces the overlay window when it works).
    const bool composited = StartDrawing(true);
    static bool notedLive = false;
    if (!notedLive) {
        notedLive = true;
        // Nothing is hooked here (r42 did not patch the world render/prep/visibility callbacks: they go in when a
        // switch is first applied in a world): only say whether this game build is identified. See EnsureLiveTextureHooks.
        liveDrawingComposited = composited;
        liveTextureKnown = composited && textureReload && packsChangedHooked && atlasHooked &&
                           MyClientGame::RvaFallback(LiveInvalidSymbol) && MyClientGame::RvaFallback(LiveInGameSymbol) &&
                           MyClientGame::RvaFallback(LiveRenderSymbol) && MyClientGame::RvaFallback(LivePrepSymbol) &&
                           MyClientGame::RvaFallback(LiveVisibilitySymbol) && MyClientGame::RvaFallback(LoadsCompleteSymbol) &&
                           // Without the actor list shown empty, other players removed during the apply are read
                           // after they are gone (26.62.1 crash, 2026-12-04): such builds apply at the title screen.
                           NameTagActorListKnown();
        log.info("Texture packs: in-world apply possible={} (a switch made in a world is applied there; otherwise at the title screen)", liveTextureKnown);
    }
    if (composited && !cameraHooked) {
        cameraHooked = MyClientGame::Target("?setupCamera@LevelRendererPlayer@@QEAAXAEAVCamera@mce@@M@Z") &&
                       CameraHook::hook() == 0;
        if (!cameraHooked) log.warn("In-game drawing: LevelRendererPlayer::setupCamera not found; lines use the estimated camera.");
        MyClientTools::CameraReady(cameraHooked);
    }
    log.info("In-game drawing: {} (game camera={})", composited ? "hooked" : "unavailable (the HUD keeps its window)", cameraHooked);
    log.info("Game hooks: frame={} fov={} fullbright={} nametag={} armor={} outline={} (hitSelect={} highlight={}) tessColor={} textures={} (packsChanged={} atlas={}) hit={} blockAnimation={} leftHand={} gameLanguage={}",
             renderHooked, fovHooked, brightHooked, nametagHooked, damageValue != nullptr, outlineHooked, hitSelectHooked,
             highlightHooked, tessColorHooked, textureReload != nullptr, packsChangedHooked, atlasHooked, hitHooked, blockAnimationHooked, leftHandHooked,
             kGameOptionsUsable);
    if (!(renderHooked || fovHooked || brightHooked || nametagHooked || outlineHooked)) return false;
    std::lock_guard guard(featureMutex);
    if (!channel.Open(GetCurrentProcessId(), true)) return false;
    javaChatAvailable = MyClientJavaChat::Enable();
    javaChatChecked = true;
    channel.Data()->telemetry.fullbrightAvailable = AvailabilityBits();
    frames.Reset(); active.store(true); return true;
}
void DisableFeatures()
{
    MyClientJavaChat::Disable();
    active.store(false);
    {
        std::lock_guard guard(replayMutex);
        // A recording still being copied: a few seconds for it to finish (else the next start recovers the session).
        for (int i = 0; i < 600 && replayCopying && replayCopyResult.load() == 0; i++) Sleep(5);
        FinishReplayCopy();
        EndReplaySession(true);
    }
    nametagWanted.store(false);
    outlineWanted.store(false);
    std::lock_guard guard(featureMutex);
    if (channel.Data() && channel.Lock()) { ResetChannel(); channel.Unlock(); }
    channel.Close(); frames.Reset();
}
void ClearArmor()
{
    std::lock_guard guard(featureMutex);
    if (!active.load() || !channel.Data() || !channel.Lock()) return;
    if (!MyClientFeatures::Valid(*channel.Data(), GetCurrentProcessId())) ResetChannel();
    auto& data = channel.Data()->telemetry;
    data.armorAt = data.zoomAt = data.fullbrightAt = 0; data.zoomActive = data.fullbrightActive = 0;
    nametagWanted.store(false);
    outlineWanted.store(false);
    for (auto& slot : data.armor) slot = {};
    channel.Data()->command = {};
    channel.Data()->server = {};
    channel.Data()->clockAt = 0;   // Day Timer: no world, no clock
    channel.Data()->combo = 0; channel.Data()->comboFlags = 0; channel.Data()->comboAt = 0;
    channel.Data()->blockAnimation = 0; channel.Data()->blockAnimationFlags = 0;
    channel.Data()->debug = {};
    channel.Data()->look = {};
    channel.Unlock();
}
uint32_t AutoRqMode() { return autoRqModeValue.load(); }

// Render Distance: sets the game's own view-distance option through the option registry, the same way
// a line of options.txt is read. The game's value before and after is logged so the result can be checked.
// r57-test31: loading "gfx_viewdistance:N" never changed the setting (4, 14, 44, 46 all stayed 7). The setting
// itself is used now: resolve it from the current registry and log its range and lock.
IntOption* ViewDistanceOption(ClientInstance& client)
{
    namespace Options = MyClientGame::GameOptions;
    IntOption* found = nullptr;
    auto& options = MyClientGame::getOptions(client);
    for (int id = 0; id < 1024 && !found; ++id) {
        auto option = Options::Find(options, id);
        if (!option || !*option || !Options::ImplOf(**option)) continue;
        if (Options::SaveTag(Options::ImplOf(**option)) == "gfx_viewdistance") found = reinterpret_cast<IntOption*>(*option);
    }
    if (found)
        MyClientLog::Get().info("Render Distance: setting found (value={} min={} max={} clamp={} choices={} lock={})",
                                Options::Value(*found), Options::Min(*found), Options::Max(*found), Options::ClampToRange(*found),
                                Options::Choices(*found).size(), Options::HasLock(Options::ImplOf(Options::AsOption(*found))) ? "locked-capable" : "no lock");
    else MyClientLog::Get().warn("Render Distance: the gfx_viewdistance setting was not found");
    return found;
}
void ApplyRenderDistance()
{
    if constexpr (!kGameOptionsUsable) {
        static std::atomic<bool> warned{false};
        const auto pending = renderDistancePending.exchange(0);
        const bool restore = renderDistanceRestoreWanted.exchange(false);
        if ((pending || restore) && !warned.exchange(true, std::memory_order_relaxed)) {
            MyClientLog::Get().warn("Render Distance: skipped on 1.26.45 (option registry slots unverified)");
        }
        return;
    }
    auto& log = MyClientLog::Get();
    if (renderDistanceRestoreWanted.exchange(false) && renderDistanceOriginal > 0) {
        try { if (const auto client = MyClientGame::Client()) {
            auto& options = MyClientGame::getOptions(*client);
            MyClientGame::GameOptions::LoadFromString(options, MyClientFeatures::RenderDistanceOption(static_cast<uint32_t>(renderDistanceOriginal)));
            if (renderDistanceOriginalValue >= 0)
                if (IntOption* option = ViewDistanceOption(*client))
                    MyClientGame::GameOptions::Load(MyClientGame::GameOptions::AsOption(*option), std::to_string(renderDistanceOriginalValue));
            renderDistanceOriginalValue = -1;
            MyClientGame::updateChunkRadius(*client);
            log.info("Render Distance: Optimization OFF; your own {} chunks put back (now {})", renderDistanceOriginal, MyClientGame::GameOptions::ViewDistance(options));
        } } catch (...) {}
        renderDistanceOriginal = -1;
    }
    const uint32_t chunks = renderDistancePending.exchange(0);
    if (!chunks) return;
    try {
        const auto client = MyClientGame::Client();
        if (!client) return;
        auto& options = MyClientGame::getOptions(*client);
        const int before = MyClientGame::GameOptions::ViewDistance(options);
        if (renderDistanceOriginal < 0) renderDistanceOriginal = before;
        log.info("Render Distance audit: command request={} chunks; optionBefore={} chunks (setting value, not measured radius)", chunks, before);
        MyClientGame::GameOptions::LoadFromString(options, MyClientFeatures::RenderDistanceOption(chunks));
        int after = MyClientGame::GameOptions::ViewDistance(options);
        // r57-test30: 4 chunks was refused every time ("7 to 7"; earlier "5 to 5"): below the game's minimum, the
        // option keeps its old value. Step up to the smallest distance the game takes that is still nearer.
        if (after == before && static_cast<int>(chunks) != before) {
            if (IntOption* option = ViewDistanceOption(*client)) {
                // test32 log: the setting counts chunks (value=7 min=5 max=76); 4*16=64 made it 64 chunks.
                const int wanted = std::max(static_cast<int>(chunks), MyClientGame::GameOptions::Min(*option));
                // The setting may only take listed values: use the nearest listed one at or above the request.
                int value = wanted;
                const auto& choices = MyClientGame::GameOptions::Choices(*option);
                if (!choices.empty()) {
                    int best = -1;
                    for (int c : choices) if (c >= wanted && (best < 0 || c < best)) best = c;
                    if (best < 0) best = choices.back();
                    value = best;
                }
                if (renderDistanceOriginalValue < 0) renderDistanceOriginalValue = MyClientGame::GameOptions::Value(*option);
                MyClientGame::GameOptions::Load(MyClientGame::GameOptions::AsOption(*option), std::to_string(value));   // virtual
                after = MyClientGame::GameOptions::ViewDistance(options);
                log.info("Render Distance: setting set to {} chunks (wanted {}); the game now says {} chunks (value={})",
                         value, wanted, after, MyClientGame::GameOptions::Value(*option));
            }
        }
        for (int tryChunks = static_cast<int>(chunks) + 1; after == before && tryChunks < before; ++tryChunks) {
            MyClientGame::GameOptions::LoadFromString(options, MyClientFeatures::RenderDistanceOption(static_cast<uint32_t>(tryChunks)));
            after = MyClientGame::GameOptions::ViewDistance(options);
            if (after != before) log.info("Render Distance: {} chunks refused; the game took {} chunks", chunks, after);
        }
        log.info("Render Distance: requested {} chunks; the game went from {} to {} chunks.", chunks, before, after);
        // 26.51 (r57-test8..11): the game's own setting did not move ("80 to 80") while the world was drawn much
        // farther than the setting said (5 chunks), and the frame rate fell until the player set the distance in the
        // game's settings again. When the setting does not take the new value, write the old one back so the game
        // is left as the player set it.
        if (after == before && static_cast<uint32_t>(before) != chunks) {
            MyClientGame::GameOptions::LoadFromString(options, MyClientFeatures::RenderDistanceOption(static_cast<uint32_t>(before)));
            log.warn("Render Distance: the game's setting did not change; requested restoration of {} chunks ({} blocks); observed {} chunks. World radius unverified.",
                     before, static_cast<int64_t>(before) * 16, MyClientGame::GameOptions::ViewDistance(options));
        }
        // r57-test27 (D): the frame rate only rose after the player picked a distance in the game's settings again,
        // even the same one ("5 to 5"). Picking it makes the game recompute the client's chunk radius; loading the
        // option string does not. Ask for that recompute the same way and log it, so the next log shows whether
        // this is the missing step (and FPS before/after comes from the audit lines).
        try {
            MyClientGame::updateChunkRadius(*client);
            log.info("Render Distance: asked the game to recompute the chunk radius (ClientInstance::updateChunkRadius); option now {} chunks",
                     MyClientGame::GameOptions::ViewDistance(options));
        } catch (...) { log.warn("Render Distance: chunk radius recompute failed"); }
    } catch (...) {
        log.warn("Render Distance: the game rejected the change ({} chunks).", chunks);
    }
}

// Hive draws your name tag in your team's colour. The name tag is read through Actor::getNameTag; while
// Nick replaces it, the Nick hook has already recorded the real tag's colour.
char LocalTeamColor()
{
    using NameTagFn = std::string const& (*)(const void*);   // reference return: same ABI as `this` first
    static const auto getNameTag = MyClientGame::ResolveFunction<NameTagFn>(NickSymbol);
    try {
        const auto client = MyClientGame::Client();
        const void* local = client ? static_cast<const void*>(Calls::LocalPlayerOf(*client)) : nullptr;
        if (!local || !getNameTag) return 0;
        std::string const& tag = getNameTag(local);
        if (nickWanted.load() && active.load()) return localTagColor.load();
        return MyClientAutoRq::NameColor(tag);
    } catch (...) { return 0; }
}
bool ShulkerHoverWanted() { return shulkerHoverWanted.load(); }
bool UncapFpsWanted() { return uncapFpsWanted.load(); }
uint32_t MotionBlurWanted() { return motionBlurField.load(std::memory_order_relaxed); }
uint32_t FpsLimitWanted() { return fpsLimitWanted.load(); }
bool TakeSkinRefresh()
{
    return skinRefreshWanted.exchange(false);
}
uint32_t FrameGenMultiplier(uint32_t field) { return MyClientFeatures::FrameGenMultiplierOf(field, frameGenWide.load()); }
bool TextureReloadHeld() { return liveTextureBusy.load() || titleResourcesHeld.load(); }
bool TitleAvatarRefreshPending() { return titleAvatarRefreshWanted.load(); }
void SetTitleDollReady(bool ready) { titleDollReady.store(ready, std::memory_order_relaxed); }
bool TakeTitleAvatarRefresh() { return titleAvatarRefreshWanted.exchange(false); }
uint64_t AvatarResourceEpoch() {
    return (uint64_t(statPacksChanged.load()) << 32) | terrainAtlasUpdates.load();
}
uint32_t FrameGenField(bool& paused)
{
    const uint32_t screens = gameScreenBits.load();
    // Only while playing: menus, loading and the title screen change the whole picture at once.
    // The HUD menu too: FocusLostHook keeps the game's pause screen away, so it no longer shows up as GameMenuOpen.
    const bool inWorld = (screens & MyClientFeatures::GameInWorld) != 0;
    const bool gameMenu = (screens & MyClientFeatures::GameMenuOpen) != 0;
    const bool clientMenu = hudMenuWanted.load();
    const bool reload = liveTextureBusy.load();
    paused = !inWorld || gameMenu || clientMenu || reload;
    return active.load() ? frameGenField.load() : 0u;
}
bool HitboxRequested() {
    const auto screens = gameScreenBits.load();
    return hitboxRequestedValue.load() && hitboxFilterValue.load() != 0 && !hudMenuWanted.load() &&
           !liveTextureBusy.load() && (screens & MyClientFeatures::GameInWorld) && !(screens & MyClientFeatures::GameMenuOpen);
}
void NoteHitboxActors(void* const* actors, const float* positions, uint32_t count, uint32_t boxes)
{
    std::lock_guard g(hitboxActorsMutex);
    hitboxActors.clear();
    hitboxActorPositions.clear();
    hitboxBoxCount = actors && positions ? std::min(boxes, count) : 0;
    if (!actors || !positions) return;
    for (uint32_t i = 0; i < count; i++) {
        hitboxActors.push_back(static_cast<Actor*>(actors[i]));
        hitboxActorPositions.push_back(GameWorld::Vec3{positions[i * 3], positions[i * 3 + 1], positions[i * 3 + 2]});
    }
}
bool OutlineWanted() {
    const auto screens = gameScreenBits.load();
    return outlineWanted.load() && !hudMenuWanted.load() && !liveTextureBusy.load() &&
           (screens & MyClientFeatures::GameInWorld) && !(screens & MyClientFeatures::GameMenuOpen);
}
uint32_t OutlineRgb() { return outlineRgbValue.load() & 0xFFFFFFu; }
uint32_t HitboxFilter() { return hitboxFilterValue.load(); }
void HitboxColors(uint32_t out[4])
{
    if (!out) return;
    const uint64_t now = GetTickCount64();
    const uint32_t period = hitboxPeriodValue.load(std::memory_order_relaxed);
    for (int k = 0; k < 4; k++) out[k] = MyClientHitboxLook::ColorOf(hitboxRgbValue[k].load(std::memory_order_relaxed), now, period);
}
// Day Timer: the world's time of day, every game tick (the HUD counts down to night / morning from it).
// health: Shared.clockReserved (EncodeHealth, or 0 when unknown).
void SampleClock(int time, const MyClientFeatures::Debug& debug, const MyClientFeatures::Look& look, uint32_t health)
{
    if (!active.load()) return;
    std::lock_guard guard(featureMutex);
    if (!active.load() || !channel.Data() || !channel.Lock()) return;
    if (!MyClientFeatures::Valid(*channel.Data(), GetCurrentProcessId())) ResetChannel();
    channel.Data()->clockTime = time;
    channel.Data()->debug = debug;
    channel.Data()->look = look;
    channel.Data()->clockReserved = health;
    const uint64_t now = GetTickCount64();
    channel.Data()->clockAt = now;
    {
        std::lock_guard g(comboMutex);
        channel.Data()->combo = comboCounter.Value(now);
    }
    channel.Data()->comboFlags = (replayHooked && replaySendHooked) ? 1u : 0u;   // bit0: both packet hooks are in
    channel.Data()->blockAnimationFlags = blockAnimationHooked ? MyClientFeatures::BlockAnimationHooked : 0u;
    channel.Data()->comboAt = now;
    channel.Unlock();
}
int DamageOf(const ItemStack& stack) { return damageValue ? damageValue(reinterpret_cast<const ItemStackBase*>(&stack)) : 0; }
void SampleArmor()
{
    if (!active.load()) return;
    MyClientFeatures::Armor armor[4]{};
    char items[4][32]{};
    const auto client = MyClientGame::Client();
    const auto* player = client ? Calls::LocalPlayerOf(*client) : nullptr;
    if (!player) { ClearArmor(); return; }
    for (int i = 0; i < 4; ++i) {
        const ItemStack* armorStack = MyClientGame::ArmorOf(GameWorld::AsActor(GameWorld::AsPlayer(*player)), i);
        if (!armorStack) { armor[i] = MyClientFeatures::MakeArmor(false, 0, 0); continue; }
        const auto& stack = *armorStack;
        const auto count = MyClientGame::InventoryLayout::Count(stack);
        const Item* item = MyClientGame::InventoryLayout::ItemOf(stack);
        if (!count) armor[i] = MyClientFeatures::MakeArmor(false, 0, 0);
        else if (item && damageValue)
            armor[i] = MyClientFeatures::MakeArmor(true, MyClientGame::InventoryLayout::MaxDamage(*item),
                                                   damageValue(reinterpret_cast<const ItemStackBase*>(&stack)));
        else armor[i] = MyClientFeatures::MakeArmor(false, 0, 0);
        if (count) {
            // Item id for the HUD's icon; "minecraft:" dropped, cut to fit (armor ids are short).
            std::string id = MyClientGame::TypeNameOf(stack);
            if (const auto colon = id.find(':'); colon != std::string::npos) id.erase(0, colon + 1);
            std::memcpy(items[i], id.data(), std::min<size_t>(id.size(), sizeof(items[i]) - 1));
        }
    }
    // Once: where the item names were found (26.70.3 moved them; ItemName.h), or that they were not.
    static std::atomic<bool> nameLogged{false};
    if (const int at = MyClientGame::Own::itemNameOffset.load(); at >= 0 || MyClientGame::Own::itemNameTries.load() > 64)
        if (!nameLogged.exchange(true))
        {
            if (at >= 0) MyClientLog::Get().info("Item names: Item::mFullName at {:#x} (table {:#x}).", at,
                                                 MyClientGame::ActorLayout::ItemFullName[MyClientGame::ClientLayout::VersionIndex]);
            else MyClientLog::Get().warn("Item names: Item::mFullName not found; item ids stay empty.");
        }
    std::lock_guard guard(featureMutex);
    if (!active.load() || !channel.Data() || !channel.Lock()) return;
    if (!MyClientFeatures::Valid(*channel.Data(), GetCurrentProcessId())) ResetChannel();
    for (int i = 0; i < 4; ++i) channel.Data()->telemetry.armor[i] = armor[i];
    std::memcpy(channel.Data()->armorItems, items, sizeof(items));
    channel.Data()->telemetry.armorAt = GetTickCount64();
    channel.Unlock();
}
}

// Title screen version text (2026-11-04 user request: OriginX instead of LeviLamina's "v26.51/LeviLamina-26.51.6").
// LeviLamina rewrites the "#version" binding in its own ScreenController::bindString hook (Normal priority). This
// hook replaces the binding after the supported-build/self-check gate accepts the game.
// It is installed explicitly by Load, never from a static initializer.
MYCLIENT_TYPE_INSTANCE_HOOK(
    TitleVersionHook,
    MyClientHook::Priority::Low,
    ScreenControllerGate,
    // By name: the import library has no ScreenController::bindString (only LeviLamina's own exports).
    MyClientGame::Symbol{"?bindString@ScreenController@@QEAAXAEBVStringHash@@V?$move_only_function@$$A8@@EBA?AV?$basic_string@"
                           "DU?$char_traits@D@std@@V?$allocator@D@2@@std@@XZ@brstd@@V?$move_only_function@$$A8@@EBA_NXZ@4@@Z"},
    void,
    MyClientGame::Ui::StringHash const&                     bindingName,
    MyClientGame::Ui::MoveOnlyFunction<std::string() const> callback,
    MyClientGame::Ui::MoveOnlyFunction<bool() const>        condition
) { MYCLIENT_HOOK_TIME;
    static constexpr MyClientGame::Ui::StringHash versionHash("#version");
    if (bindingName == versionHash) {
        origin(
            bindingName,
            []() -> std::string {
                try {
                    const auto game = MyClientSigs::RunningVersion();
                    // "OriginX 26.51" (user request 2026-11-18). The standalone DLL finds bindString through
                    // sigs.json (it is not exported); the old OriginX_HomeBrand pack is no longer written.
                    return "OriginX " + std::to_string(game.minor) + "." + std::to_string(game.patch);
                } catch (...) {
                    return "OriginX";
                }
            },
            []() -> bool { return true; }
        );
        return;
    }
    origin(bindingName, std::move(callback), std::move(condition));
}

// Load calls this only after the supported-build and fatal-signature checks accept the game.
void MyClientGame::InstallTitleVersionHook()
{
    if (const int result = TitleVersionHook::hook(); result != 0)
        MyClientLog::Get().warn("Title version text unavailable: hook failed ({}).", result);
}
