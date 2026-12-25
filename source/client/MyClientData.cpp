#include "game/SkinView.h"
#include "game/ScoreboardView.h"
#include "game/LevelRead.h"
#include "game/WorldMap.h"
#include "game/MapColorFinder.h"
#include "game/HitResultView.h"
#include "game/BlockInfo.h"
#include "game/PartyNetwork.h"
#include "GameRva.h"
#include "HitboxLook.h"
#include "HitboxOcclusion.h"
#include "HitboxWorld.h"
#include <unordered_map>
#include "OriginMarks.h"
#include "GameData.h"
#include "MapChannel.h"
#include "BiomeTable.h"
#include "BlockTable.h"
#include "MapFaces.h"
#include "CapeChannel.h"
#include "CapeApply.h"
#include "CapeSizeGate.h"
#include "MapData.h"
#include "OwnHook.h"
#include "GameState.h"
#include "GameAccess.h"
#include "Log.h"
#include "FpsBenchmarkStage1.h"
#include "ClassicSkinGeometry.h"
#include "FeatureAdapter.h"
#include "PlayerTools.h"
#include "Schematic.h"
#include "TextureReloadPolicy.h"
#include "PartyAdapter.h"
#include "../HiveStats.h"
#include "../PartyData.h"
#include "ResourceChannel.h"
#include "SelfCheck.h"
#include "ShulkerChannel.h"
#include "CursorSpriteChannel.h"
#include "ItemCountChannel.h"
#include "InventoryHud.h"
#include "SchemMaterials.h"
#include "Schematic.h"
#include "TabListChannel.h"
#include "SkinChannel.h"
#include "GameSymbols.h"
#include "Profile.h"
namespace MyClientProfile {
// At most one stutter line every 2 s, and 200 per run, so a slow machine does not fill the log.
void LogSpike(const std::string& line)
{
    static std::atomic<uint64_t> lastAt{0};
    static std::atomic<unsigned> count{0};
    const uint64_t now = GetTickCount64();
    const uint64_t last = lastAt.load(std::memory_order_relaxed);
    if ((last && now - last < 2000) || count.load(std::memory_order_relaxed) >= 200) return;
    lastAt.store(now, std::memory_order_relaxed);
    count.fetch_add(1, std::memory_order_relaxed);
    MyClientLog::Get().info("{}", line);
}
}  // namespace MyClientProfile
#include "GameDataMirror.h"
#include "game/VtableProbe.h"
#include "Compositor.h"
#include "SignatureDump.h"
#include "GameImageDump.h"
#include "HangWatch.h"
#include "CrashDiagnostics.h"
#include <intrin.h>
#include "game/Inventory.h"
#include "game/JavaChatGui.h"
#include "game/PaperDoll.h"

#include "ClientSlots.h"
#include "game/SkinObjects.h"
#include "game/WorldTypes.h"
#include "game/NbtRead.h"

#include <algorithm>
#include <atomic>
#include <memory>
#include <cmath>
#include <functional>
#include <utility>
#include <cstdio>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <filesystem>
#include <chrono>
#include <cstring>
#include <thread>
#include <cctype>
#include <fstream>
#include <set>
#include <optional>
#include <cstddef>
#include <string_view>

std::atomic<int64_t> closetChangeNs{0}; // when your player last changed (HandlerPlayerSkinHook's log)

namespace {
namespace World = MyClientGame::World;
using World::Vec3;
using World::AsActor;

// ClientInstance::getLocalPlayer, as the Player it is (WorldTypes.h AsPlayer).
Player* LocalPlayerOf(ClientInstance& client)
{
    auto* local = MyClientGame::ClientLayout::Call<LocalPlayer*>(client, MyClientGame::ClientLayout::LocalPlayer);
    return local ? &World::AsPlayer(*local) : nullptr;
}

// Actor::getPosition (the state vector's position; a player's is at the eyes). Zero when the actor has none.
Vec3 PositionOf(Actor const& actor)
{
    MyClientGame::WorldMap::Position at{};
    MyClientGame::WorldMap::ActorPosition(actor, at);
    return Vec3{at.x, at.y, at.z};
}

std::atomic<bool> enabled{false};
std::atomic<bool> enableFinished{false};   // the enable step ran to its end, worked or not (HangWatch)
std::mutex callbackMutex;
std::atomic<const char*> callbackHolder{nullptr};   // test327: the last one to take callbackMutex (a string literal)
bool worldHooked = false;               // LevelTickHook and LevelExitHook are in (they are never taken out)
std::atomic<bool> loaded{false};   // the load step ran (LeviLamina's ll_mod_load, or the standalone start)
bool warned = false;
MyClientResources::Channel resourceChannel;
MyClientShulker::Channel shulkerChannel;
MyClientTabList::Channel tabListChannel;
MyClientSkin::Channel skinChannel;
MyClientSkin::RequestChannel skinRequests;

namespace SkinView = MyClientGame::SkinView;
namespace Skin = MyClientGame::Skin;
// GameAccess.h gives the UUID as two numbers.
inline Skin::Uuid PlayerUuid(Player const& player)
{
    const MyClientGame::Uuid id = MyClientGame::UuidOf(player);
    return Skin::Uuid{id.a, id.b};
}
// The world's player list (LevelRead.h) is keyed by its own copy of the UUID.
using ListKeyType = MyClientGame::LevelRead::ListUuid;
using PlayerListEntry = MyClientGame::LevelRead::ListEntry;
inline ListKeyType ListKey(const Skin::Uuid& id) { return ListKeyType{id.a, id.b}; }
inline Skin::Uuid FromListKey(const ListKeyType& id) { return Skin::Uuid{id.a, id.b}; }

// The local player's skin picture for the HUD (menu home head, Closet). Checked every 2 s; the channel
// only bumps its serial when the pixels really changed. A persona skin without a classic picture
// publishes "none" and the HUD keeps its default head.
void PublishSkin(Player& player)
{
    static ULONGLONG last = 0;
    const ULONGLONG now = GetTickCount64();
    if (last && now - last < 2000) return;
    last = now;
    try
    {
        std::vector<uint8_t> rgba;
        uint32_t w = 0, h = 0;
        bool classic = true;
        auto const& ref = Skin::Of(player);
        auto const* owner = ref ? reinterpret_cast<std::shared_ptr<Skin::Wrapper> const&>(ref->mSkinImpl).get() : nullptr;
        if (owner)
        {
            const auto& skin = owner->mObject;
            const auto& image = Skin::SkinImage(skin);
            auto const& bytes = image.mImageBytes;
            std::string const& geometry = SkinView::Read<std::string>(skin, SkinView::GeometryName);
            std::string const& patch = SkinView::Read<std::string>(skin, SkinView::ResourcePatch);
            const bool persona = SkinView::Read<bool>(skin, SkinView::Persona);
            classic = MyClientSkin::ClassicLayout(persona, geometry, patch);
            if (classic && MyClientSkin::ToRgba(static_cast<uint32_t>(image.imageFormat), bytes.data(), bytes.size(), image.mWidth, image.mHeight, rgba))
            {
                w = image.mWidth;
                h = image.mHeight;
            }
            // Once per different skin: which kind it is, for a head that looks wrong.
            static std::string loggedFor;
            const std::string key = std::to_string(image.mWidth) + "x" + std::to_string(image.mHeight) + geometry +
                                    (persona ? " persona" : "");
            if (key != loggedFor)
            {
                loggedFor = key;
                if (loaded.load())
                    MyClientLog::Get().info("Skin: {}x{} format {} ({} bytes) geometry='{}' persona={} -> {}", image.mWidth, image.mHeight,
                                          static_cast<uint32_t>(image.imageFormat), bytes.size(), geometry,
                                          persona,
                                          w ? "shared" : classic ? "not usable" : "not a classic layout, default head");
            }
        }
        skinChannel.Publish(GetCurrentProcessId(), rgba, w, h, now, classic ? 0 : MyClientSkin::NoClassicPicture);
    }
    catch (...) {}
}

// The Closet: wears the skin the HUD asked for, then tells the server like a Dressing Room change
// The game's client packet handler (LegacyClientNetworkHandler, as the NetEventCallback its handle overrides are
// called on), seen in its handlers of packets every world gets. The skin is also handed to its PlayerSkinPacket
// handler, the way another player's new skin arrives: Player::updateSkin alone changed the data but not the
// model the game draws (2026-10-28: in a world nothing changed, for you or others).
class StartGamePacket;
class SetActorDataPacket;
class MoveActorDeltaPacket;
class SetTimePacket;
struct ClientPacketHandler {};
std::atomic<void*> clientPacketHandler{nullptr};
#define MYCLIENT_HANDLER_HOOK(Name, PacketType)                                                                         \
    MYCLIENT_TYPE_INSTANCE_HOOK(Name, MyClientHook::Priority::Normal, ClientPacketHandler,                                  \
                          MyClientGame::Target("?handle@LegacyClientNetworkHandler@@UEAAXAEBVNetworkIdentifier@@AEBV" \
                                                 #PacketType "@@@Z"),                                                   \
                          void, Skin::NetworkId const& source, PacketType const& packet)                              \
    {                                                                                                                   \
        clientPacketHandler.store(this, std::memory_order_relaxed);                                                     \
        origin(source, packet);                                                                                         \
    }
MYCLIENT_HANDLER_HOOK(HandlerStartGameHook, StartGamePacket)
MYCLIENT_HANDLER_HOOK(HandlerActorDataHook, SetActorDataPacket)
MYCLIENT_HANDLER_HOOK(HandlerMoveDeltaHook, MoveActorDeltaPacket)
MYCLIENT_HANDLER_HOOK(HandlerSetTimeHook, SetTimePacket)
#undef MYCLIENT_HANDLER_HOOK

// The client's PlayerSkinPacket handler checks the skin before taking it (2026-10-28 log: "the skin handler left it",
// Player::updateSkin then changed the arms but not the picture: the handler's path is the one that makes the new
// texture). While the Closet hands it a skin, its two checks are let through; what they said is logged.
struct SkinCheckGate {};
thread_local bool closetHandingSkin = false;
thread_local uint32_t closetApplyDepth = 0;
struct ClosetThreadSample {
    static inline std::atomic<unsigned> activeThreads{0};
    static inline std::atomic<unsigned> overlaps{0};
    static inline thread_local unsigned depth = 0;

    explicit ClosetThreadSample(const char* operation) {
        if (depth++ != 0) return;
        const unsigned active = activeThreads.fetch_add(1) + 1;
        if (active > 1 && overlaps.load() < 3 && overlaps.fetch_add(1) < 3)
            MyClientLog::Get().warn("Audit: Closet thread overlap operation={} tid={} activeThreads={}",
                                    operation, GetCurrentThreadId(), active);
    }
    ~ClosetThreadSample() {
        if (--depth == 0) activeThreads.fetch_sub(1);
    }
};

struct ClosetApplyScope {
    ClosetApplyScope() { ++closetApplyDepth; }
    ~ClosetApplyScope() { --closetApplyDepth; }
};
std::atomic<int> closetCanUse{-1}, closetKeep{-1};   // -1 = not asked, else the game's own answer
constexpr const char* CanUseSkinSymbol =
    "?canUseSkin@ClientLevel@@UEBA_NAEBVSerializedSkinRef@@AEBVNetworkIdentifier@@AEBUActorUniqueID@@@Z";
constexpr const char* KeepSkinSymbol =
    "?_shouldKeepSkinBasedOnMemory@LegacyClientNetworkHandler@@AEBA_NAEBVUUID@mce@@AEBVSerializedSkinRef@@@Z";
MYCLIENT_TYPE_INSTANCE_HOOK(CanUseSkinHook, MyClientHook::Priority::Normal, SkinCheckGate, MyClientGame::Symbol{CanUseSkinSymbol},
                      bool, Skin::Ref const& skin, Skin::NetworkId const& source, Skin::ActorId const& player)
{ MYCLIENT_HOOK_TIME;
    const bool ok = origin(skin, source, player);
    if (!closetHandingSkin) return ok;
    closetCanUse.store(ok ? 1 : 0);
    return true;
}
MYCLIENT_TYPE_INSTANCE_HOOK(KeepSkinHook, MyClientHook::Priority::Normal, SkinCheckGate, MyClientGame::Symbol{KeepSkinSymbol},
                      bool, Skin::Uuid const& playerId, Skin::Ref const& skin)
{ MYCLIENT_HOOK_TIME;
    const bool ok = origin(playerId, skin);
    if (!closetHandingSkin) return ok;
    closetKeep.store(ok ? 1 : 0);
    return true;
}
const char* SkinCheckText(int verdict) { return verdict < 0 ? "not asked" : verdict ? "yes" : "no (let through)"; }

// --- What the Closet keeps on ------------------------------------------------------------------------------------
// The game sends your account's skin again whenever you join a world (2026-11-03: the Closet's skin was gone after a
// rejoin), so the last skin worn from the Closet is kept (also in a file, for the next game start) and put on again a
// few seconds into every world, until "My own skin" takes it off.
std::shared_ptr<Skin::Packet> lastSentClosetPacket; // world tick and OnExit under callbackMutex
using SkinObject = std::shared_ptr<Skin::Wrapper>;
std::atomic<SkinObject> firstNativeClosetSkin;

std::mutex closetWornMutex;
SkinObject closetWornObject;   // the skin object your player wears from the Closet (given to the pause screen's doll)
std::shared_ptr<const MyClientSkin::Request> closetPreviewRequest; // immutable snapshot; closetWornMutex
Skin::Uuid closetWornUuid;
MyClientSkin::Request closetKept;   // the skin to keep on (~256 KB: not on the stack)
bool closetHaveKept = false;
std::string closetKeptId;
SkinObject closetOriginal;          // your own skin in this world, before the Closet's was put on
std::atomic<bool> closetNewWorld{true};
ULONGLONG closetWorldSince = 0;
MyClientSkin::ReapplyBudget closetReapply;
bool closetMismatchLogged = false, closetLimitLogged = false;
unsigned closetCapeResultsLogged = 0;
std::atomic<unsigned> closetMismatchKind{0}; // generated ID / cape present; never record account IDs

void ResetClosetReapply()
{
    closetReapply.Reset();
    closetMismatchLogged = closetLimitLogged = false;
    closetCapeResultsLogged = 0;
}

void LogOwnCapeResult(MyClientSkin::Request const& request, bool ok)
{
    if (!request.capeId || !loaded.load()) return;
    const unsigned bit = ok ? 1 : 2;
    if (closetCapeResultsLogged & bit) return;
    closetCapeResultsLogged |= bit;
    MyClientLog::Get().info("Capes: own cape {} request {} (local application and server skin send; visual result unconfirmed)",
                            request.capeId, ok ? "completed" : "failed");
}
std::atomic<uint32_t> closetDollAsked{0}, closetDollGiven{0}, closetDollEmpty{0};
std::atomic<uint64_t> skinInstanceSerial{1};
std::atomic<bool> closetWaitingForList{false};

bool LocalSkinListReady(Level& level, Player& player)
{
    const auto& list = MyClientGame::LevelRead::PlayerList(level);
    const auto entry = list.find(ListKey(PlayerUuid(player)));
    return entry != list.end() && Skin::InListEntry(&entry->second).mSkinImpl.get();
}

// The pause screen's doll does not draw your player: it asks for your skin by UUID (paper_doll_renderer,
// use_selected_skin false), which still answered the account's skin (2026-11-03: in the world the new skin, on the
// pause screen the old one). While the Closet's skin is on, that answer is given the Closet's skin object.
// A member function returning an object: on x64 MSVC `this`, then the hidden result pointer, which it returns.
// After a texture reload in a world the inventory's and pause screen's doll of you vanished too (2026-11-03): the
// dolls keep the model made from your skin and the reload dropped its picture. The next doll that asks is told your
// player changed (markLocalPlayerAsDirty), so the dolls build it again.
// 2026-11-03 log (#109): after a Closet skin went on, the pause screen's doll never asked for your skin again (no
// "asked" line at all) and kept the old one; after a texture reload it stayed empty. The doll asks only when it is
// told your player changed, and that was told from inside the asking itself. So every frame a doll updates
// (PaperDollRenderer::_update), a doll that has not seen the latest change is told (markLocalPlayerAsDirty).
std::atomic<uint32_t> dollGeneration{1};   // +1 whenever your skin changed (Closet, texture reload)
std::atomic<uint32_t> dollDirtied{0}, dollUpdates{0}, dollOtherContexts{0};
std::atomic<uint32_t> closetDollBuilt{0}, closetDollPictured{0};
bool dollUpdateHooked = false;
std::atomic<bool> dollReadyHooked{false};
void SkinChangedForDolls() { dollGeneration.fetch_add(1, std::memory_order_relaxed); }

using DirtyFn = void (*)(void*);
DirtyFn DollDirtyFunction()
{
    static const auto dirty = MyClientGame::ResolveFunction<DirtyFn>("?markLocalPlayerAsDirty@PaperDollClientInstanceUpdateContext@@UEAAXXZ");
    return dirty;
}
void* DollContextTable()
{
    static void* const table = reinterpret_cast<void*>(MyClientGame::Target("??_7PaperDollClientInstanceUpdateContext@@6B@"));
    return table;
}

// The doll's context: 2026-11-03 logs showed neither its vftable symbol nor markLocalPlayerAsDirty in its table
// (adjusting thunks, then PreLoader stubs). RTTI names the type (2026-11-04).
std::mutex dollTableMutex;
struct DollTable
{
    DirtyFn fn = nullptr;
    ptrdiff_t toObject = 0;   // RTTI: subtract from the pointer seen to get the whole PaperDollClientInstanceUpdateContext
};
std::unordered_map<void*, DollTable> dollTables;   // context table -> how to tell it (fn null = not the client's type)

bool ReadableBytes(const void* at, size_t size)
{
    if (!at) return false;
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(at, &info, sizeof info) || info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
        return false;
    const auto end = static_cast<const char*>(info.BaseAddress) + info.RegionSize;
    return static_cast<const char*>(at) + size <= end;
}

// The class name MSVC's RTTI gives a vftable (".?AVName@@"), empty when it has none or it cannot be read.
// 2026-11-04 (v5 signature dump): PreLoader hands out stubs for every symbol and the reverse lookup is empty, so
// neither the vftable symbol nor markLocalPlayerAsDirty's address can tell the doll's context apart. RTTI can.
std::string RttiName(void** table, ptrdiff_t* offset)
{
    if (!ReadableBytes(table - 1, sizeof(void*))) return {};
    const auto col = static_cast<const uint32_t*>(table[-1]);
    // x64 CompleteObjectLocator: signature 1, offset, cdOffset, pTypeDescriptor, pClassDescriptor, pSelf (RVAs).
    if (!ReadableBytes(col, 24) || col[0] != 1) return {};
    const auto base = reinterpret_cast<uintptr_t>(col) - col[5];
    const auto type = reinterpret_cast<const char*>(base + col[3]);
    if (!ReadableBytes(type, 16 + 96)) return {};
    std::string name;
    for (int i = 0; i < 96 && type[16 + i]; i++) name += type[16 + i];
    if (offset) *offset = static_cast<ptrdiff_t>(col[1]);
    return name;
}

// How to tell this doll context your player changed (fn null when it is not the client's own type).
DollTable DollDirtyFor(void* context)
{
    if (!context) return {};
    void** table = *static_cast<void***>(context);
    if (!table) return {};
    {
        std::lock_guard lock(dollTableMutex);
        if (auto it = dollTables.find(table); it != dollTables.end()) return it->second;
    }
    DollTable found;
    const auto dirty = DollDirtyFunction();
    std::string how;
    if (void* symbol = DollContextTable(); dirty && symbol && table == symbol) { found.fn = dirty; how = "vftable symbol"; }
    ptrdiff_t offset = 0;
    const std::string rtti = RttiName(table, &offset);
    if (!found.fn && dirty && rtti == ".?AVPaperDollClientInstanceUpdateContext@@")
    {
        found.fn = dirty;            // PreLoader's stub for markLocalPlayerAsDirty, called on the whole object
        found.toObject = offset;
        how = "RTTI (offset " + std::to_string(offset) + ")";
    }
    if (!found.fn && dirty && ReadableBytes(table, 48 * sizeof(void*)))
        for (int i = 0; i < 48 && !found.fn; i++)
            if (table[i] == reinterpret_cast<void*>(dirty)) { found.fn = dirty; how = "its table"; }
    std::lock_guard lock(dollTableMutex);
    if (dollTables.size() > 32) dollTables.clear();
    dollTables[table] = found;
    if (loaded.load() && (found.fn || dollTables.size() <= 4))
        MyClientLog::Get().info("Closet: a doll context's type is '{}': {}.", rtti.empty() ? "?" : rtti,
                              found.fn ? "told through markLocalPlayerAsDirty, found by " + how : "not the client's own (not told)");
    return found;
}

// Fallback when PaperDollRenderer::_update could not be hooked: the next doll that asks is told once.
uint32_t dollAskSeen = 1;
void MarkDollsDirty(void* context)
{
    if (dollUpdateHooked || !context) return;
    const uint32_t gen = dollGeneration.load(std::memory_order_relaxed);
    if (gen == dollAskSeen) return;
    dollAskSeen = gen;
    const auto dirty = DollDirtyFunction();
    if (!dirty) return;
    try { dirty(context); dollDirtied.fetch_add(1, std::memory_order_relaxed); } catch (...) {}
}

struct DollRendererGate {};
std::mutex dollSeenMutex;
std::unordered_map<const void*, uint32_t> dollSeen;   // doll context -> the change it was last told about
std::unordered_map<const void*, uint64_t> dollRouteSeen;   // renderer -> generation and selected route
std::unordered_map<const void*, uint32_t> pauseDollSeen;
struct DollMenuState : MyClientSkin::AvatarLifecycle {
    MyClientSkin::AvatarResources resources;
    MyClientSkin::AvatarLoadRetry loadRetry;
    bool retryBuild = false;
    uint64_t reloadRefreshAt = 0;
    bool reloadBuildObserved = false;
    const void* context = nullptr;
    std::shared_ptr<Skin::Packet> packet; // keep the exact native ref/images alive across menu updates
    SkinObject accountSkin; // owned original ref; never mutate the account's object
    const AnimationComponent* initializedAnimation = nullptr; // identity only; use the live renderer's owner
    std::string fullId;
};
std::unordered_map<const void*, std::shared_ptr<DollMenuState>> menuDollStates; // dollSeenMutex
std::unordered_set<std::string> accountAvatarKeys; // closetWornMutex; observed from own selected title avatar only
std::atomic<uint32_t> dollRouteNotes{0};
thread_local void* pauseDollContext = nullptr;
thread_local const Skin::Ref* pauseDollSkin = nullptr;
thread_local uint64_t pauseDollBuildSerial = 0;
thread_local std::string dollBuiltFullId;
thread_local const MyClientSkin::Request* dollPreviewRequest = nullptr;
thread_local bool dollTitleScope = false;
thread_local bool dollProfileScope = false;
thread_local std::shared_ptr<DollMenuState> dollMenuState;
void TakeTitleSkinRequest();
inline uintptr_t DollReadyTarget();
bool RebuildRetainedMenuSkin(void*, PaperDollRenderer*, const std::shared_ptr<DollMenuState>&);
bool DollNativeReady(void* context, const std::string& key) {
    if (!context || key.empty()) return false;
    using Ready = bool (*)(void*, std::string_view);
    const auto ready = reinterpret_cast<Ready>(DollReadyTarget());
    return ready && ready(context, std::string_view(key)) &&
           MyClientGame::Doll::AnimationsReady(*static_cast<const IPaperDollUpdateContext*>(context));
}
void ApplyDollReadiness(void* context, PaperDollRenderer* renderer, bool ready) {
    if (!context || !renderer) return;
    const auto animation = MyClientGame::Doll::Animation(*renderer);
    ready = ready && animation != nullptr;
    if (ready && MyClientGame::Doll::WaitingForSkin(*renderer)) {
        // Native _update's ready transition calls AnimationComponent::setDirty (26.51
        // 0x8DE6A73-88). Polling a skipped native branch must perform that step too.
        MyClientGame::Doll::MarkAnimationDirty(*animation);
        if (MyClientGame::Doll::NeedsLocalPlayerDirty(*renderer)) {
            MyClientGame::Doll::MarkLocalPlayerDirty(*static_cast<IPaperDollUpdateContext*>(context));
            MyClientGame::Doll::ClearLocalPlayerDirty(*renderer);
        }
    }
    MyClientGame::Doll::SetWaitingForSkin(*renderer, !ready);
}
void FillClosetSkin(Skin::Impl&, Skin::Impl&, bool, MyClientSkin::Request const&, char (&)[48], bool includeOriginXCape = true);
struct PauseDollScope {
    void* previousContext = pauseDollContext;
    const Skin::Ref* previousSkin = pauseDollSkin;
    std::string previousFullId = std::move(dollBuiltFullId);
    const MyClientSkin::Request* previousRequest = dollPreviewRequest;
    bool previousTitle = dollTitleScope;
    bool previousProfile = dollProfileScope;
    std::shared_ptr<DollMenuState> previousMenu = dollMenuState;
    PauseDollScope(void* context, const Skin::Ref* skin, const MyClientSkin::Request* preview = nullptr,
                   bool title = false, std::shared_ptr<DollMenuState> menu = {}, bool profile = false) {
        pauseDollContext = context;
        pauseDollSkin = skin;
        dollBuiltFullId = skin && skin->mSkinImpl ? Skin::FullId(skin->mSkinImpl->mObject) : menu ? menu->fullId : std::string{};
        dollPreviewRequest = preview;
        dollTitleScope = title;
        dollProfileScope = profile;
        dollMenuState = std::move(menu);
    }
    ~PauseDollScope() {
        pauseDollContext = previousContext;
        pauseDollSkin = previousSkin;
        dollBuiltFullId = std::move(previousFullId);
        dollPreviewRequest = previousRequest;
        dollTitleScope = previousTitle;
        dollProfileScope = previousProfile;
        dollMenuState = std::move(previousMenu);
    }
};
constexpr const char* DollUpdateSymbol =
    "?_update@PaperDollRenderer@@QEAAXAEAVIPaperDollUpdateContext@@AEBUPaperDollUpdateOwnerData@@@Z";
MYCLIENT_TYPE_INSTANCE_HOOK(DollUpdateHook, MyClientHook::Priority::Normal, DollRendererGate, MyClientGame::Target(DollUpdateSymbol),
                      void, void* context, void const* data)
{ MYCLIENT_HOOK_TIME;
    if (!MyClientHook::Present(this) || !context || !data) return;
    namespace Doll = MyClientGame::Doll;
    const ClosetThreadSample sample("doll-update");
    dollUpdates.fetch_add(1, std::memory_order_relaxed);
    bool titleRefreshThisUpdate = false;
    if (!MyClientGame::TextureReloadHeld() && MyClientGame::TitleAvatarRefreshPending()) {
        const auto client = MyClientGame::Client();
        const bool ownTitle = client && MyClientTexturePolicy::IsTitleForReload(LocalPlayerOf(*client) != nullptr,
            bool(MyClientGame::WorldLevel()), MyClientGame::getTopScreenName(*client)) &&
            Doll::UsesSelectedSkin(*reinterpret_cast<const PaperDollRenderer*>(this));
        if (ownTitle && dollReadyHooked.load() && DollDirtyFor(context).fn && MyClientGame::TakeTitleAvatarRefresh()) {
            titleRefreshThisUpdate = true;
            SkinChangedForDolls();
            MyClientLog::Get().info("Closet: own title avatar rebuild requested once after resource completion");
        }
    }
    if (context && !MyClientGame::TextureReloadHeld())
    {
        const uint32_t gen = dollGeneration.load(std::memory_order_relaxed);
        bool tell = false;
        {
            std::lock_guard lock(dollSeenMutex);
            // Keyed by the context, not the renderer (2026-11-03 log, r15: "told your skin changed 0 times (0 other
            // contexts)"). The pause screen makes a new doll renderer each time it opens, which was taken as "builds
            // from the current skin anyway" and never told; but the old skin stays in the long-lived context. A
            // context first seen after a change is told too (it starts at the first generation).
            auto it = dollSeen.find(context);
            if (it == dollSeen.end())
            {
                if (dollSeen.size() > 64) dollSeen.clear();
                it = dollSeen.emplace(context, 1u).first;
            }
            if (it->second != gen)
            {
                it->second = gen;
                tell = true;
            }
        }
        if (tell)
        {
            // Only the client's own context type: its markLocalPlayerAsDirty is the function resolved here.
            const auto dirty = DollDirtyFor(context);
            if (dirty.fn)
            {
                void* self = static_cast<char*>(context) - dirty.toObject;
                try { dirty.fn(self); dollDirtied.fetch_add(1, std::memory_order_relaxed); } catch (...) {}
            }
            else
                dollOtherContexts.fetch_add(1, std::memory_order_relaxed);
        }
    }
    // The pause doll in r40 has selected=false/byName=false/uuid=false: it builds from an account skin pack,
    // bypassing getSkinFromPlayer. Supply the local player's already-applied skin only during this doll update.
    // Title's own avatar has a separate saved-request path below; shop/other-player previews are excluded.
    const Skin::Ref* localSkin = nullptr;
    SkinObject keepSkinAlive;
    std::shared_ptr<const MyClientSkin::Request> titlePreview;
    std::shared_ptr<DollMenuState> menuState;
    std::shared_ptr<Skin::Packet> retiredMenuPacket; // release only after native removal/rebuild this update
    bool rebuildMenu = false;
    bool titleOwnDoll = false;
    bool profileOwnDoll = false;
    if (MyClientHook::Present(this) && context) {
        const auto client = MyClientGame::Client();
        auto* player = client ? LocalPlayerOf(*client) : nullptr;
        const std::string screen = client ? MyClientGame::getTopScreenName(*client) : std::string{};
        profileOwnDoll = screen.find("DressingRoom_PersonaProfile") != std::string::npos ||
                         screen.find("MultiItemPage_PersonaCharacterCreator") != std::string::npos ||
                         screen.find("MultiItemPage_PersonaSkinSelector") != std::string::npos;
        // Profile dolls additionally require the title's observed account identity in DollBuildHook.
        // Skin shop, arbitrary previews and inventory are not selected by this screen gate.
        const bool title = MyClientTexturePolicy::IsTitleForReload(player != nullptr, bool(MyClientGame::WorldLevel()), screen) &&
                           Doll::UsesSelectedSkin(*reinterpret_cast<const PaperDollRenderer*>(this));
        if (dollReadyHooked.load() && client && (title || profileOwnDoll) && !MyClientGame::TextureReloadHeld() && DollDirtyFor(context).fn) {
            titleOwnDoll = true;
            if (!player && !MyClientGame::WorldLevel()) TakeTitleSkinRequest();
            std::lock_guard lock(closetWornMutex);
            titlePreview = closetPreviewRequest;
        }
        if (dollReadyHooked.load() && player && !MyClientGame::TextureReloadHeld() &&
            MyClientGame::getTopScreenName(*client).find("pause") != std::string::npos && DollDirtyFor(context).fn) {
            Skin::Uuid who;
            {
                std::lock_guard lock(closetWornMutex);
                keepSkinAlive = closetWornObject;
                who = closetWornUuid;
            }
            const bool samePlayer = keepSkinAlive && PlayerUuid(*player) == who;
            const bool sameObject = keepSkinAlive && Skin::Of(*player) && Skin::Of(*player)->mSkinImpl.get() == keepSkinAlive.get();
            // Use the game-normalized skin that already works in inventory. updateSkin may copy its
            // wrapper, so validate the skin ID and player UUID rather than the shared_ptr address.
            const auto playerObject = Skin::Of(*player) ? Skin::Of(*player)->mSkinImpl : SkinObject{};
            const bool sameSkin = samePlayer && playerObject &&
                Skin::Id(playerObject->mObject) == Skin::Id(keepSkinAlive->mObject);
            if (sameSkin) {
                keepSkinAlive = playerObject;
                localSkin = &*Skin::Of(*player);
            }
            const uint32_t gen = dollGeneration.load(std::memory_order_relaxed);
            bool changed = false;
            {
                std::lock_guard lock(dollSeenMutex);
                if (pauseDollSeen.size() > 64) pauseDollSeen.clear();
                auto [it, inserted] = pauseDollSeen.emplace(this, gen);
                changed = inserted || it->second != gen;
                it->second = gen;
            }
            if (changed) {
                MyClientLog::Get().info("Closet: pause doll input savedSkin={} playerSkin={} sameObject={} samePlayer={} overrideReady={}",
                                      keepSkinAlive != nullptr, Skin::Of(*player) && Skin::Of(*player)->mSkinImpl.get(),
                                      sameObject, samePlayer, localSkin != nullptr);
                auto* renderer = reinterpret_cast<PaperDollRenderer*>(this);
                // _update skips an unchanged pack/index and timestamp before createOrUpdateSkin. Invalidate
                // these cached keys once per skin generation, also when "My own skin" removes the override.
                MyClientGame::Doll::ForgetBuiltSkin(*renderer);
            }
        }
    }
    if (titleOwnDoll) {
        const uint32_t gen = dollGeneration.load(std::memory_order_relaxed);
        std::lock_guard lock(dollSeenMutex);
        if (menuDollStates.size() > 64) menuDollStates.clear();
        auto& state = menuDollStates[this];
        if (!state) state = std::make_shared<DollMenuState>();
        const auto* renderer = reinterpret_cast<const PaperDollRenderer*>(this);
        const auto& key = Doll::RenderKey(*renderer);
        if (state->context != context || (state->nativeReady && key.empty()) ||
            (!state->fullId.empty() && key != state->fullId))
            *state = DollMenuState{}; // allocator reused a renderer address, or native state was reset
        state->context = context;
        menuState = state;
        const bool resourceChanged = state->resources.Changed(MyClientGame::AvatarResourceEpoch());
        if (resourceChanged) {
            // Invalidate current texture readiness, but retain the owned source and the
            // identity of the animation that actually initialized before this reload.
            state->nativeReady = false;
            state->overriding = false;
            state->loadRetry = {};
            state->retryBuild = true;
            MyClientLog::Get().info("Closet: menu avatar resources changed; rebuilding model (profile={} initialized={})",
                                  profileOwnDoll, state->initialized);
        }
        const auto& animation = Doll::Animation(*renderer);
        const bool retainedNative = !profileOwnDoll && state->accountSkin && animation &&
                                    state->initializedAnimation == animation.get();
        const auto change = state->Select(gen, titlePreview != nullptr, retainedNative, titleRefreshThisUpdate);
        if (titleRefreshThisUpdate) {
            state->reloadRefreshAt = GetTickCount64();
            state->reloadBuildObserved = false;
            MyClientLog::Get().info("Closet: title post-reload rebuild started (chosen={} initialized={}); invalidating native pack/index cache", titlePreview != nullptr, state->initialized);
        }
        if (change.changed) state->loadRetry = {};
        const bool retry = state->retryBuild;
        state->retryBuild = false;
        if (change.changed || retry) {
            retiredMenuPacket = std::move(state->packet);
            state->fullId.clear();
            if (change.rebuild || retry) {
                rebuildMenu = true;
                auto* renderer = reinterpret_cast<PaperDollRenderer*>(this);
                MyClientGame::Doll::ForgetBuiltSkin(*renderer);
            }
        }
    }
    PauseDollScope pauseScope(localSkin || titleOwnDoll ? context : nullptr, localSkin,
                             menuState && menuState->overriding ? titlePreview.get() : nullptr,
                             titleOwnDoll, menuState, profileOwnDoll);
    const uint64_t buildsBefore = pauseDollBuildSerial;
    origin(context, data);
    // Native selected-pack lookup can return null / index -1 after a reload. In that
    // case invalidating its timestamp cannot reach createOrUpdateSkin. Only a title
    // animation which previously initialized may rebuild from the retained account ref.
    if (rebuildMenu && menuState && menuState->overriding && !profileOwnDoll &&
        pauseDollBuildSerial == buildsBefore)
        RebuildRetainedMenuSkin(context, reinterpret_cast<PaperDollRenderer*>(this), menuState);
    if (menuState && menuState->overriding && !profileOwnDoll && dollBuiltFullId.empty() &&
        menuState->loadRetry.Retry(GetTickCount64(), false)) {
        menuState->retryBuild = true;
        MyClientLog::Get().warn("Closet: title avatar build still pending without a key; retrying (attempt={})",
                               menuState->loadRetry.attempts);
    }
    if (menuState && !menuState->overriding) {
        auto* renderer = reinterpret_cast<PaperDollRenderer*>(this);
        // Initialize the account avatar/animations normally first. Do not replace its first pending build.
        const bool wasReady = menuState->nativeReady;
        const auto& nativeKey = Doll::RenderKey(*renderer);
        if (!nativeKey.empty()) ApplyDollReadiness(context, renderer, DollNativeReady(context, nativeKey));
        menuState->ObserveNative(!Doll::WaitingForSkin(*renderer) && !nativeKey.empty());
        if (menuState->nativeReady) menuState->initializedAnimation = Doll::Animation(*renderer).get();
        // Startup/return can stall BEFORE the Closet override is built. Recover that native phase too.
        // Profile screens share these native resources, so they must not keep a permanently pending model.
        if (menuState->loadRetry.Retry(GetTickCount64(), menuState->nativeReady)) {
            menuState->retryBuild = true;
            MyClientLog::Get().warn("Closet: native menu avatar initialization stalled; rebuilding (profile={} attempt={} keyEmpty={})",
                                    profileOwnDoll, menuState->loadRetry.attempts, nativeKey.empty());
        }
        if (!wasReady && menuState->nativeReady)
            MyClientLog::Get().info("Closet: menu avatar native initialization completed (profile={})", profileOwnDoll);
    }
    if (MyClientHook::Present(this) && !dollBuiltFullId.empty()) {
        auto* renderer = reinterpret_cast<PaperDollRenderer*>(this);
        const auto& fullId = dollBuiltFullId;
        // Native _update assigns the account pack's FullId AFTER createOrUpdateSkin. Our build hook
        // changed the model/texture key to the player's FullId, so retaining the account key makes
        // _render look up a different texture. Keep the renderer's lookup/removal key with its build.
        if (!fullId.empty()) {
            const bool matched = Doll::RenderKey(*renderer) == fullId;
            MyClientGame::Doll::SetRenderKey(*renderer, fullId);
            // Native _update may skip its readiness query when its pack/index cache is unchanged.
            // Poll the actual native texture state even on those frames; never pretend it is ready.
            if (menuState && menuState->overriding && !profileOwnDoll) {
                const bool ready = DollNativeReady(context, fullId);
                ApplyDollReadiness(context, renderer, ready);
                if (menuState->loadRetry.Retry(GetTickCount64(), ready)) {
                    menuState->retryBuild = true;
                    MyClientLog::Get().warn("Closet: title avatar texture load stalled; rebuilding private skin (attempt={})",
                                            menuState->loadRetry.attempts);
                }
            }
            if (!matched || pauseDollBuildSerial != buildsBefore)
                MyClientLog::Get().info("Closet: own doll render key synchronized (menu={} profile={} alreadyMatched={} waiting={})",
                                      titleOwnDoll, profileOwnDoll, matched, Doll::WaitingForSkin(*renderer));
        }
    }
    if (menuState && titleOwnDoll && !profileOwnDoll) {
        // Ready = the skin the player will see: the Closet's when one is chosen, else the account's.
        const auto* renderer = reinterpret_cast<const PaperDollRenderer*>(this);
        MyClientGame::SetTitleDollReady(menuState->overriding == (titlePreview != nullptr) &&
            !Doll::RenderKey(*renderer).empty() && !Doll::WaitingForSkin(*renderer));
    }
    if (menuState && menuState->reloadRefreshAt) {
        const auto* renderer = reinterpret_cast<const PaperDollRenderer*>(this);
        const auto& key = Doll::RenderKey(*renderer);
        const bool ready = !key.empty() && !Doll::WaitingForSkin(*renderer) && DollNativeReady(context, key);
        const auto elapsed = GetTickCount64() - menuState->reloadRefreshAt;
        if (ready || elapsed >= 10000) {
            MyClientLog::Get().info("Closet: title post-reload rebuild observation (nativeBuildCalled={} nativeReady={} keyPresent={} elapsedMs={}; visual result unconfirmed)",
                menuState->reloadBuildObserved, ready, !key.empty(), elapsed);
            menuState->reloadRefreshAt = 0; // bounded diagnostic, never force native readiness
        }
    }
    // A dirty notification is not evidence that the doll asked for (or built) the Closet skin. The selected
    // account skin bypasses getSkinFromPlayer entirely. Capture the route after the actual update, including
    // pause-screen updates immediately before exit (the 30-second world-tick summary can miss those).
    if (MyClientHook::Present(this) && context && dollRouteNotes.load(std::memory_order_relaxed) < 32) {
        const auto* renderer = reinterpret_cast<const PaperDollRenderer*>(this);
        const bool selected = Doll::UsesSelectedSkin(*renderer);
        const bool byName = Doll::UsesSkinByName(*renderer);
        const int uuid = Doll::UuidMode(*renderer);
        const uint64_t route = (uint64_t(dollGeneration.load()) << 4) | (selected ? 1u : 0u) |
                               (byName ? 2u : 0u) | (uuid > 0 ? 4u : 0u) | (uuid < 0 ? 8u : 0u);
        bool note = false;
        {
            std::lock_guard lock(dollSeenMutex);
            auto [it, inserted] = dollRouteSeen.emplace(this, route);
            note = inserted || it->second != route;
            it->second = route;
        }
        if (note && dollRouteNotes.fetch_add(1, std::memory_order_relaxed) < 32)
            MyClientLog::Get().info("Closet: doll route selected={} byName={} uuid={} asked={} given={} empty={} pictured={}",
                                  selected, byName, uuid, closetDollAsked.load(), closetDollGiven.load(),
                                  closetDollEmpty.load(), closetDollPictured.load());
    }
}

constexpr const char* DollSkinSymbol =
    "?getSkinFromPlayer@PaperDollClientInstanceUpdateContext@@UEAA?AV?$optional@UPaperDollPlayerSkinInfo@@@std@@AEBVUUID@mce@@@Z";
MYCLIENT_STATIC_HOOK(DollSkinHook, MyClientHook::Priority::Normal, MyClientGame::Symbol{DollSkinSymbol}, void*,
               void* self, void* out, Skin::Uuid const& id)
{ MYCLIENT_HOOK_TIME;
    void* result = origin(self, out, id);
    MarkDollsDirty(self);
    try
    {
        SkinObject worn;
        Skin::Uuid who;
        {
            std::lock_guard lock(closetWornMutex);
            worn = closetWornObject;
            who = closetWornUuid;
        }
        auto* info = static_cast<std::optional<Skin::DollSkinInfo>*>(result);
        if (worn && info && id == who)
        {
            closetDollAsked.fetch_add(1, std::memory_order_relaxed);
            if (info->has_value() && (*info)->mSkin.mSkinImpl.get())
            {
                closetDollGiven.fetch_add(1, std::memory_order_relaxed);
            }
            else
                closetDollEmpty.fetch_add(1, std::memory_order_relaxed);
        }
    }
    catch (...) {}
    return result;
}


// A player skin and its images must come from the same applied object. Native ClientInstance's
// model builder falls back to a default skin when classic skins have no valid image override;
// passing null image pointers is not a fix for the r44 transparent pause doll.
constexpr const char* DollBuildSymbol =
    "?createOrUpdateSkin@PaperDollClientInstanceUpdateContext@@UEAAXAEAVAnimationComponent@@AEBVSerializedSkinRef@@AEBUSkinImages@@@Z";
MYCLIENT_STATIC_HOOK(DollBuildHook, MyClientHook::Priority::Normal, MyClientGame::Target(DollBuildSymbol), void,
               void* self, AnimationComponent& animation, Skin::Ref const& skin, Skin::Images const& images)
{ MYCLIENT_HOOK_TIME;
    if (!self) return;
    const ClosetThreadSample sample("doll-build");
    MarkDollsDirty(self);
    const auto* sourceOwner = skin.mSkinImpl.get();
    if (self == pauseDollContext && dollTitleScope && sourceOwner) {
        const std::string sourceKey = Skin::FullId(sourceOwner->mObject);
        bool ours = true;
        {
            std::lock_guard lock(closetWornMutex);
            if (!dollProfileScope && !sourceKey.empty()) {
                if (accountAvatarKeys.size() > 32) accountAvatarKeys.clear();
                accountAvatarKeys.insert(sourceKey);
            } else if (dollProfileScope) ours = accountAvatarKeys.contains(sourceKey);
        }
        if (!ours) {
            // A profile screen also renders other profiles/catalog tiles. Only the selected account identity
            // observed on the title is ours; a matching screen/context alone is not sufficient.
            dollBuiltFullId.clear();
            if (dollMenuState) dollMenuState->fullId.clear();
            return origin(self, animation, skin, images);
        }
        if (dollMenuState) {
            dollMenuState->accountSkin = skin.mSkinImpl;
            if (dollMenuState->reloadRefreshAt) dollMenuState->reloadBuildObserved = true;
        }
    }
    const auto* applied = self && self == pauseDollContext ? pauseDollSkin : nullptr;
    std::shared_ptr<Skin::Packet> titlePacket; // native constructor + shared ownership; never sent
    try {
        if (self == pauseDollContext && !applied && dollPreviewRequest && skin.mSkinImpl) {
            using PacketFactory = std::shared_ptr<Packet> (*)(int);
            static const auto createPacket = MyClientGame::ResolveFunction<PacketFactory>(
                "?createPacket@MinecraftPackets@@SA?AV?$shared_ptr@VPacket@@@std@@W4MinecraftPacketIds@@@Z");
            if (dollMenuState) titlePacket = dollMenuState->packet;
            if (createPacket && MyClientSkin::UsableRequest(*dollPreviewRequest)) {
                if (!titlePacket) {
                    if (auto packet = createPacket(Skin::PlayerSkinPacketId))
                        titlePacket = std::reinterpret_pointer_cast<Skin::Packet>(packet);
                    if (titlePacket && Skin::PacketSkin(*titlePacket).mSkinImpl &&
                        Skin::PacketSkin(*titlePacket).mSkinImpl.get() != skin.mSkinImpl.get()) {
                        char id[48];
                        FillClosetSkin(Skin::PacketSkin(*titlePacket).mSkinImpl->mObject, skin.mSkinImpl->mObject, true, *dollPreviewRequest, id);
                        if (dollMenuState) dollMenuState->packet = titlePacket;
                    }
                }
                if (titlePacket && Skin::PacketSkin(*titlePacket).mSkinImpl &&
                    Skin::PacketSkin(*titlePacket).mSkinImpl.get() != skin.mSkinImpl.get()) {
                    applied = &Skin::PacketSkin(*titlePacket);
                }
            }
        }
    } catch (...) {
        applied = nullptr;
        titlePacket.reset();
        MyClientLog::Get().warn("Closet: title skin could not be prepared; keeping the account avatar.");
    }
    const auto* owner = applied ? applied->mSkinImpl.get() : nullptr;
    if (self && self == pauseDollContext && dollTitleScope) {
        // The world-tick publisher cannot update the OriginX home/Closet while no player exists.
        const auto* shown = owner ? owner : skin.mSkinImpl.get();
        if (shown) {
            const auto& impl = shown->mObject;
            const auto& image = Skin::SkinImage(impl);
            const auto& bytes = image.mImageBytes;
            std::vector<uint8_t> rgba;
            const bool classic = MyClientSkin::ClassicLayout(Skin::IsPersona(impl), Skin::GeometryName(impl), Skin::ResourcePatch(impl));
            if (classic && MyClientSkin::ToRgba(static_cast<uint32_t>(image.imageFormat), bytes.data(), bytes.size(),
                                               image.mWidth, image.mHeight, rgba))
                skinChannel.Publish(GetCurrentProcessId(), rgba, image.mWidth, image.mHeight, GetTickCount64());
            else
                skinChannel.Publish(GetCurrentProcessId(), {}, 0, 0, GetTickCount64(), MyClientSkin::NoClassicPicture);
        }
    }
    if (!owner) return origin(self, animation, skin, images);
    Skin::Images mine = images;
    mine.mSkinImage = static_cast<Skin::Image const*>(&Skin::SkinImage(owner->mObject));
    mine.mCapeImage = static_cast<Skin::Image const*>(&Skin::CapeImage(owner->mObject));
    closetDollBuilt.fetch_add(1, std::memory_order_relaxed);
    closetDollPictured.fetch_add(1, std::memory_order_relaxed);
    MyClientLog::Get().info("Closet: own doll native build uses chosen skin and matching images (title={} resourceReloadHeld={} geometry='{}' slim={})",
                          dollTitleScope, MyClientGame::TextureReloadHeld(), Skin::GeometryName(owner->mObject),
                          Skin::ArmSizeType(owner->mObject) == Skin::ArmSize::Slim);
    origin(self, animation, *applied, mine);
    // Native _update subsequently writes the account FullId before checking readiness. Retain the built
    // key for that check as well as the final renderer key; changing it after _update was too late.
    dollBuiltFullId = Skin::FullId(owner->mObject);
    if (dollMenuState) dollMenuState->fullId = dollBuiltFullId;
    ++pauseDollBuildSerial;
}

bool RebuildRetainedMenuSkin(void* context, PaperDollRenderer* renderer,
                             const std::shared_ptr<DollMenuState>& state)
{
    if (!context || !renderer || !state || !state->initialized || !state->overriding ||
        !state->accountSkin || !dollPreviewRequest || dollProfileScope || context != pauseDollContext) return false;
    const auto animation = MyClientGame::Doll::Animation(*renderer); // hold the actual current animation alive
    if (!animation || state->initializedAnimation != animation.get()) return false;
    using PacketFactory = std::shared_ptr<Packet> (*)(int);
    static const auto createPacket = MyClientGame::ResolveFunction<PacketFactory>(
        "?createPacket@MinecraftPackets@@SA?AV?$shared_ptr@VPacket@@@std@@W4MinecraftPacketIds@@@Z");
    if (!createPacket) return false;
    try {
        const auto packet = createPacket(Skin::PlayerSkinPacketId);
        if (!packet) return false;
        const auto seed = std::reinterpret_pointer_cast<Skin::Packet>(packet);
        if (!seed) return false;
        // Use a native-constructed ref instead of SerializedSkinRef's unavailable copy constructor.
        Skin::PacketSkin(*seed).mSkinImpl = state->accountSkin;
        const auto owner = state->accountSkin;
        if (!owner) return false;
        Skin::Images images{};
        images.mSkinImage = static_cast<Skin::Image const*>(&Skin::SkinImage(owner->mObject));
        images.mCapeImage = static_cast<Skin::Image const*>(&Skin::CapeImage(owner->mObject));
        const std::string oldKey = MyClientGame::Doll::RenderKey(*renderer);
        DollBuildHook::detour(context, *animation, Skin::PacketSkin(*seed), images);
        if (state->fullId.empty()) return false;
        // Native _update did not reach its removal/build branch. Retire the old exact
        // key after a fresh independently owned model was submitted, never the new key.
        if (!oldKey.empty() && oldKey != state->fullId) MyClientGame::Doll::RemoveSkin(*renderer, oldKey);
        MyClientGame::Doll::SetRenderKey(*renderer, state->fullId);
        MyClientGame::Doll::SetWaitingForSkin(*renderer, true); // actual native readiness is still polled below / next update
        MyClientLog::Get().info("Closet: title avatar rebuild submitted from retained skin after native update skipped build");
        return true;
    } catch (...) {
        MyClientLog::Get().warn("Closet: retained title skin rebuild failed; keeping native readiness pending");
        return false;
    }
}

[[maybe_unused]] constexpr const char* DollReadySymbol51 = "?isAnySkinOfNameInitialized@PaperDollClientInstanceUpdateContext@@UEBA_NV?$basic_string_view@DU?$char_traits@D@std@@@std@@@Z";
[[maybe_unused]] constexpr const char* DollReadySymbol60 = "?isSkinReadyToRender@PaperDollClientInstanceUpdateContext@@UEBA_NV?$basic_string_view@DU?$char_traits@D@std@@@std@@@Z";
inline uintptr_t DollReadyTarget()
{
    return MyClientGame::Target(Skin::DollSkinFromPlayer ? DollReadySymbol51 : DollReadySymbol60);
}
MYCLIENT_STATIC_HOOK(DollReadyHook, MyClientHook::Priority::Normal, DollReadyTarget(), bool,
                    void* self, std::string_view name)
{ MYCLIENT_HOOK_TIME;
    if (!self) return false;
    if (self != pauseDollContext || dollBuiltFullId.empty()) return origin(self, name);
    const bool ready = origin(self, std::string_view(dollBuiltFullId)); // never force readiness to true
    static std::mutex noteMutex;
    static std::unordered_map<std::string, bool> notes;
    bool note = false;
    {
        std::lock_guard lock(noteMutex);
        if (notes.size() > 64) notes.clear();
        auto [it, inserted] = notes.emplace(dollBuiltFullId, ready);
        note = inserted || it->second != ready;
        it->second = ready;
    }
    if (note) MyClientLog::Get().info("Closet: own doll readiness uses built key (menu={} profile={} requestedMatches={} ready={})",
                                    dollTitleScope, dollProfileScope, name == dollBuiltFullId, ready);
    return ready;
}

// test341: the game makes a player's look (the pictures of skin and cape on the model) in the background, for whoever
// asks, and counts its users. The doll's interface is the way in that needs no player: of its own object it reads only
// the client (offset 8), and of the animation it is given it calls nothing but setDirty (slot 5). Both were read in the
// code of all six versions (2026-12-23). The name of a look is the skin's full id.
std::atomic<bool> dollBuildHooked{false};
struct LookAsker {
    const void* table = nullptr;
    ClientInstance* client;
};
AnimationComponent& NoAnimation()
{
    using Slot = void (*)(void*);
    static constexpr Slot nothing = [](void*) {};
    static const Slot table[16] = {nothing, nothing, nothing, nothing, nothing, nothing, nothing, nothing,
                                   nothing, nothing, nothing, nothing, nothing, nothing, nothing, nothing};
    static const Slot* object[4] = {table};
    return *reinterpret_cast<AnimationComponent*>(object);
}
using GiveLookBackFn = void (*)(ClientInstance&, std::string const&);
GiveLookBackFn GiveLookBackFunction()
{
    static const auto function = MyClientGame::ResolveFunction<GiveLookBackFn>(
        "?remove@ClientSkinSystem@@SAXAEAVIClientInstance@@AEBV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@@Z");
    return function;
}
// Asks for the look of `skin`. False = it cannot be asked for (your player then changes at once, as before test341).
bool AskForLook(ClientInstance& client, Skin::Ref const& skin)
{
    const auto* owner = skin.mSkinImpl.get();
    if (!owner || !dollBuildHooked.load() || !dollReadyHooked.load() || !GiveLookBackFunction()) return false;
    if (Skin::IsPersona(owner->mObject) || Skin::FullId(owner->mObject).empty()) return false;
    LookAsker asker{nullptr, &client};
    Skin::Images images{};
    images.mSkinImage = static_cast<Skin::Image const*>(&Skin::SkinImage(owner->mObject));
    images.mCapeImage = static_cast<Skin::Image const*>(&Skin::CapeImage(owner->mObject));
    DollBuildHook::origin(&asker, NoAnimation(), skin, images);
    return true;
}
bool LookFinished(ClientInstance& client, std::string const& name)
{
    LookAsker asker{nullptr, &client};
    return DollReadyHook::origin(&asker, std::string_view(name));
}

// SerializedSkinImpl::mPlayFabId exists only before 26.60.
void CopyPlayFabId(Skin::Impl& to, Skin::Impl& from)
{
    if (std::string* field = Skin::PlayFabId(to)) *field = *Skin::PlayFabId(from);
}

std::filesystem::path ClosetFile()
{
    wchar_t base[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return {};
    return std::filesystem::path(base) / L"MyClient" / L"closet_skin.bin";
}

std::string ClosetSkinId(MyClientSkin::Request const& request, uint32_t capeId)
{
    std::vector<uint8_t> pixels(request.rgba, request.rgba + static_cast<size_t>(request.width) * request.height * 4);
    char id[48];
    std::snprintf(id, sizeof(id), "MyClient_%08x%s", MyClientSkin::Hash(pixels, request.width, request.height),
                  request.slim ? "_slim" : "");
    return std::string(id) + (capeId ? "_c" + std::to_string(capeId) : "");
}

std::string ClosetSkinId(MyClientSkin::Request const& request)
{
    return ClosetSkinId(request, request.capeId);
}

// Resolve independent skin/cape edits into one immutable classic appearance snapshot.
// Never flatten a persona/custom geometry into a humanoid just to attach a cape.
bool PrepareClosetRequest(MyClientSkin::Request& request, Skin::Impl* source)
{
    if (request.operation > static_cast<uint32_t>(MyClientSkin::Operation::Cape) || !MyClientSkin::KnownCape(request.capeId)) return false;
    const bool capeEdit = request.operation == static_cast<uint32_t>(MyClientSkin::Operation::Cape);
    const uint32_t requestedCape = request.capeId;
    std::vector<uint8_t> cape;
    if (capeEdit && requestedCape) cape.assign(request.capeRgba, request.capeRgba + MyClientSkin::CapeBytes);
    if (capeEdit && closetHaveKept) {
        request = closetKept;
    } else if (capeEdit || (!request.width && closetHaveKept && closetKept.capeId)) {
        const auto original = closetOriginal;
        if (original) source = &original->mObject;
        if (capeEdit && !requestedCape && !closetHaveKept) {
            request.width = request.height = request.skinOverride = request.capeId = 0;
        } else {
            if (!source || !MyClientSkin::ClassicLayout(Skin::IsPersona(*source), Skin::GeometryName(*source), Skin::ResourcePatch(*source))) return false;
            const auto& image = static_cast<Skin::Image const&>(Skin::SkinImage(*source));
            const auto& bytes = image.mImageBytes;
            std::vector<uint8_t> pixels;
            if (!MyClientSkin::ToRgba(static_cast<uint32_t>(image.imageFormat), bytes.data(), bytes.size(), image.mWidth, image.mHeight, pixels)) return false;
            request.width = image.mWidth;
            request.height = image.mHeight;
            request.slim = Skin::ArmSizeType(*source) == Skin::ArmSize::Slim ? 1 : 0;
            request.skinOverride = 0;
            std::memcpy(request.rgba, pixels.data(), pixels.size());
            std::snprintf(request.name, sizeof(request.name), "%s", "Account skin");
        }
    }
    if (capeEdit) {
        request.capeId = requestedCape;
        if (requestedCape) std::memcpy(request.capeRgba, cape.data(), cape.size());
        if (!request.skinOverride && !requestedCape) request.width = request.height = 0;
    } else if (closetHaveKept) {
        request.capeId = closetKept.capeId;
        std::memcpy(request.capeRgba, closetKept.capeRgba, MyClientSkin::CapeBytes);
    }
    request.operation = static_cast<uint32_t>(MyClientSkin::Operation::Skin);
    return (!request.width && !request.height) || MyClientSkin::UsableRequest(request);
}

void KeepClosetSkin(MyClientSkin::Request const& request, MyClientLog::Logger& log)
{
    ResetClosetReapply(); // an explicit user choice gets a fresh budget; native updates do not
    {
        std::lock_guard lock(closetWornMutex);
        closetPreviewRequest = std::make_shared<MyClientSkin::Request>(request);
    }
    std::memcpy(&closetKept, &request, sizeof(closetKept));
    closetKept.name[sizeof(closetKept.name) - 1] = 0;
    closetHaveKept = true;
    closetKeptId = ClosetSkinId(closetKept);
    skinRequests.PublishCapeChoice(GetCurrentProcessId(), closetKept.capeId);
    SkinChangedForDolls(); // publish the new menu snapshot before its generation becomes visible
    std::error_code ec;
    const auto file = ClosetFile();
    if (file.empty()) return;
    std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(&closetKept), offsetof(MyClientSkin::Request, rgba));
    out.write(reinterpret_cast<const char*>(closetKept.rgba), static_cast<std::streamsize>(closetKept.width) * closetKept.height * 4);
    out.write(reinterpret_cast<const char*>(&closetKept.operation), sizeof(closetKept) - offsetof(MyClientSkin::Request, operation));
    if (!out) log.warn("Closet: the skin could not be saved for the next game start ({}).", file.string());
}

void ForgetClosetSkin()
{
    closetHaveKept = false;
    closetKeptId.clear();
    skinRequests.PublishCapeChoice(GetCurrentProcessId(), 0);
    {
        std::lock_guard lock(closetWornMutex);
        closetWornObject.reset();
        closetPreviewRequest.reset();
    }
    SkinChangedForDolls();
    std::error_code ec;
    const auto file = ClosetFile();
    if (!file.empty()) std::filesystem::remove(file, ec);
}

void LoadClosetSkin(MyClientLog::Logger& log)
{
    const auto file = ClosetFile();
    if (file.empty()) return;
    std::ifstream in(file, std::ios::binary);
    if (!in) return;
    static MyClientSkin::Request saved;
    std::memset(&saved, 0, sizeof(saved));
    in.read(reinterpret_cast<char*>(&saved), offsetof(MyClientSkin::Request, rgba));
    if (!in || saved.magic != MyClientSkin::RequestMagic || (saved.version < 1 || saved.version > MyClientSkin::RequestVersion) ||
        !MyClientSkin::UsableRequest(saved))
        return;
    in.read(reinterpret_cast<char*>(saved.rgba), static_cast<std::streamsize>(saved.width) * saved.height * 4);
    if (!in) return;
    if (saved.version == 1) saved.skinOverride = 1;
    else if (saved.version == 2) {
        // Before HD capes: the four numbers, then a 64x32 cape.
        in.read(reinterpret_cast<char*>(&saved.operation), offsetof(MyClientSkin::Request, capeRgba) - offsetof(MyClientSkin::Request, operation));
        static uint8_t classic[MyClientSkin::ClassicCapeBytes];
        in.read(reinterpret_cast<char*>(classic), sizeof(classic));
        if (!in || !MyClientSkin::UsableRequest(saved) || saved.operation || saved.skinOverride > 1) return;
        MyClientSkin::UpscaleClassicCape(classic, saved.capeRgba);
    }
    else if (saved.version == 3) {
        // r57-test14..r58-test76: the four numbers, then a 512x256 cape.
        in.read(reinterpret_cast<char*>(&saved.operation), offsetof(MyClientSkin::Request, capeRgba) - offsetof(MyClientSkin::Request, operation));
        static std::vector<uint8_t> v3(MyClientSkin::V3CapeBytes);
        in.read(reinterpret_cast<char*>(v3.data()), static_cast<std::streamsize>(v3.size()));
        if (!in || !MyClientSkin::UsableRequest(saved) || saved.operation || saved.skinOverride > 1) return;
        MyClientSkin::UpscaleCape(v3.data(), MyClientSkin::V3CapeWidth, saved.capeRgba);
    }
    else {
        in.read(reinterpret_cast<char*>(&saved.operation), sizeof(saved) - offsetof(MyClientSkin::Request, operation));
        if (!in || !MyClientSkin::UsableRequest(saved) || saved.operation || saved.skinOverride > 1) return;
    }
    saved.version = MyClientSkin::RequestVersion;
    saved.size = sizeof(saved);
    saved.name[sizeof(saved.name) - 1] = 0;
    std::memcpy(&closetKept, &saved, sizeof(closetKept));
    closetHaveKept = true;
    closetKeptId = ClosetSkinId(closetKept);
    skinRequests.PublishCapeChoice(GetCurrentProcessId(), closetKept.capeId);
    {
        std::lock_guard lock(closetWornMutex);
        closetPreviewRequest = std::make_shared<MyClientSkin::Request>(closetKept);
    }
    log.info("Closet: \"{}\" ({}x{}) is put on again in every world (saved; \"My own skin\" takes it off).",
             closetKept.name, closetKept.width, closetKept.height);
}

bool HookPlayerUpdateSkin();
bool HookSkinEcho();
uintptr_t SkinPacketHandlerTarget();

void TakeTitleSkinRequest()
{
    // Never compete with world sampling or hold up rendering while a callback is in progress.
    std::unique_lock lock(callbackMutex, std::try_to_lock);
    if (!lock.owns_lock() || !enabled.load() || !loaded.load()) return;
    callbackHolder.store("titleSkin", std::memory_order_relaxed);
    static MyClientSkin::Request request;
    const DWORD pid = GetCurrentProcessId();
    if (!skinRequests.TakePending(pid, request)) return;
    try {
        const uint32_t serial = request.serial;
        SkinObject source;
        {
            std::lock_guard seen(dollSeenMutex);
            for (const auto& [renderer, state] : menuDollStates)
                if (state && state->accountSkin) { source = state->accountSkin; break; }
        }
        if (!PrepareClosetRequest(request, source ? &source->mObject : nullptr)) {
            skinRequests.Finish(pid, serial, MyClientSkin::Result::Unsupported);
            return;
        }
        request.serial = serial;
        if (request.width == 0 && request.height == 0) {
            ForgetClosetSkin();
            skinRequests.Finish(pid, request.serial, MyClientSkin::Result::Saved);
        } else if (MyClientSkin::UsableRequest(request)) {
            KeepClosetSkin(request, MyClientLog::Get());
            SkinChangedForDolls();
            skinRequests.Finish(pid, request.serial, MyClientSkin::Result::Saved);
        } else {
            skinRequests.Finish(pid, request.serial, MyClientSkin::Result::Failed);
        }
    } catch (...) {
        skinRequests.Finish(pid, request.serial, MyClientSkin::Result::Failed);
        MyClientLog::Get().warn("Closet: title skin request could not be saved.");
    }
}

void HookClientPacketHandler(MyClientLog::Logger& log)
{
    {
        // no getSkinFromPlayer from 26.60 on
        const bool doll = Skin::DollSkinFromPlayer && MyClientGame::Target(DollSkinSymbol) && DollSkinHook::hook() == 0;
        const bool build = MyClientGame::Target(DollBuildSymbol) && DollBuildHook::hook() == 0;
        const bool ready = DollReadyTarget() && DollReadyHook::hook() == 0;
        dollReadyHooked.store(ready);
        log.info("Closet: own doll readiness hook={}", ready);
        dollBuildHooked.store(build);
        log.info("Closet look (test341): new looks are made before your player changes={}",
                 build && ready && GiveLookBackFunction() != nullptr);
        dollUpdateHooked = MyClientGame::Target(DollUpdateSymbol) && DollUpdateHook::hook() == 0;
        log.info("Closet: pause screen doll hook={} picture hook={} update hook={} (dirty={} context table={}; without it the table "
                 "is found from markLocalPlayerAsDirty)", doll, build, dollUpdateHooked, DollDirtyFunction() != nullptr,
                 DollContextTable() != nullptr);
    }
    {
        const bool canUse = MyClientGame::Target(CanUseSkinSymbol) && CanUseSkinHook::hook() == 0;
        const bool keep = MyClientGame::Target(KeepSkinSymbol) && KeepSkinHook::hook() == 0;
        log.info("Closet: skin checks hooked canUseSkin={} keepByMemory={}", canUse, keep);
        log.info("Closet: observe native skin changes and restore after player registration: hook={}", HookPlayerUpdateSkin());
    }
    (void)HandlerStartGameHook::_AutoHookCount; (void)HandlerActorDataHook::_AutoHookCount;
    (void)HandlerMoveDeltaHook::_AutoHookCount; (void)HandlerSetTimeHook::_AutoHookCount;
    const int hooked = (HandlerStartGameHook::hook() == 0) + (HandlerActorDataHook::hook() == 0) +
                       (HandlerMoveDeltaHook::hook() == 0) + (HandlerSetTimeHook::hook() == 0);
    log.info("Closet: client packet handler hooks {}/4", hooked);
    log.info("Closet echo (test332): hook={}", HookSkinEcho());
}

// Hands `packet` to the client's own PlayerSkinPacket handler. False when the handler was not seen yet.
bool HandleSkinLocally(Skin::Packet const& packet)
{
    using HandleFn = void (*)(void*, Skin::NetworkId const&, Skin::Packet const&);
    static const auto handle = reinterpret_cast<HandleFn>(SkinPacketHandlerTarget());
    void* handler = clientPacketHandler.load(std::memory_order_relaxed);
    if (!handle || !handler) return false;
    struct Handing {
        Handing() { closetHandingSkin = true; }
        ~Handing() { closetHandingSkin = false; }
    } handing;
    // An empty identifier (zero bytes: no NetherNet id, RakNet type). Not constructed: NetworkIdentifier's
    // constructor is the game's NetherNet code; MyClient never makes one.
    alignas(8) static const unsigned char source[Skin::NetworkIdentifierSize] = {};
    handle(handler, *reinterpret_cast<Skin::NetworkId const*>(source), packet);
    return true;
}

// (PlayerSkinPacket), so every player sees it. The player's own skin is changed in place into a
// classic skin: new picture, the built-in humanoid model (wide or slim arms), persona parts removed.
// A request made outside a world waits here until the next world tick.
// The skin the game draws a player with comes from the world's player list (as PlayerListPacket hands out every
// player's skin), not only from Player::mSkin: both said the new skin in the log while the model kept the old one
// (2026-10-28, also after a rejoin). The list entry of your player is given the new skin object too.
bool PutSkinInPlayerList(Level& level, Player& player, std::shared_ptr<Skin::Wrapper> const& skin)
{
    if (!skin) return false;
    auto& list = const_cast<MyClientGame::LevelRead::PlayerListMap&>(MyClientGame::LevelRead::PlayerList(level));
    const auto entry = list.find(ListKey(PlayerUuid(player)));
    if (entry == list.end()) return false;
    Skin::InListEntry(&entry->second).mSkinImpl = skin;
    return true;
}

// The game's 64x32-only cape check (client/CapeSizeGate.h): opened once at load, before the first skin. true = a cape
// of any size is registered as a texture.
std::atomic<bool> capeGateOpen{false};
void OpenCapeSizeGate()
{
    auto& log = MyClientLog::Get();
    try {
        const auto module = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(module + reinterpret_cast<const IMAGE_DOS_HEADER*>(module)->e_lfanew);
        const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
        std::vector<uint8_t*> jumps;
        size_t matches = 0;
        for (WORD i = 0; i < nt->FileHeader.NumberOfSections; i++, section++) {
            if (!(section->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
            uint8_t* begin = module + section->VirtualAddress;
            std::vector<size_t> starts;
            for (size_t off : MyClientCapeGate::FindSizeJumps(begin, begin + section->Misc.VirtualSize, &starts)) jumps.push_back(begin + off);
            matches += starts.size();
        }
        if (matches != 1) {
            log.warn("Capes: the game's cape size check was not found ({} matches); capes stay 64x32.", matches);
            return;
        }
        for (uint8_t* j : jumps) {
            DWORD old = 0;
            if (!VirtualProtect(j, 6, PAGE_EXECUTE_READWRITE, &old)) {
                log.warn("Capes: the game's cape size check could not be changed; capes stay 64x32.");
                return;
            }
            std::memcpy(j, MyClientCapeGate::kNop6, 6);
            VirtualProtect(j, 6, old, &old);
            FlushInstructionCache(GetCurrentProcess(), j, 6);
        }
        capeGateOpen = true;
        log.info("Capes: the game's cape size check at rva 0x{:X} now takes any size.", static_cast<uint64_t>(jumps[0] - 15 - module));
    } catch (...) {
        log.warn("Capes: searching the game's cape size check failed; capes stay 64x32.");
    }
}

// The cape's width: MyClientSkin::CapeWidth (the Closet's full picture) once the size check is open, else 64. For a test,
// %LOCALAPPDATA%\\MyClient\\cape_trial_size.txt may hold 64, 128, 256, 512 or 1024 to force one size.
uint32_t CapeTrialWidth()
{
    const uint32_t fallback = capeGateOpen ? MyClientSkin::CapeWidth : 64;
    wchar_t base[MAX_PATH]{};
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (!n || n >= MAX_PATH) return fallback;
    std::ifstream in(std::filesystem::path(base) / L"MyClient" / L"cape_trial_size.txt");
    unsigned value = 0;
    if (!(in >> value) || (value != 64 && value != 128 && value != 256 && value != 512 && value != 1024)) return fallback;
    return value;
}
void LogClosetSkin(const char* phase, const Skin::Impl& skin) noexcept
{
    try {
        auto& log = MyClientLog::Get();
        const auto id = [&](const char* field, const std::string& value) {
            // Native identifiers may embed account identifiers. Only show generated IDs.
            const bool generated = std::string_view(field) != "mFullId" &&
                (value.starts_with("MyClient_") || value.starts_with("OriginX_trial_cape_"));
            const bool safe = generated && value.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") == value.npos;
            log.info("Skin trial [{}]: {} length={} prefix={}", phase, field, value.size(),
                     safe ? std::string_view(value).substr(0, 40) : std::string_view(value.empty() ? "" : "[redacted]"));
        };
        id("mId", SkinView::Read<std::string>(skin, SkinView::Id));
        id("mFullId", SkinView::Read<std::string>(skin, SkinView::FullId));
        id("mCapeId", SkinView::Read<std::string>(skin, SkinView::CapeId));
        const auto& geometry = SkinView::Read<std::string>(skin, SkinView::GeometryName);
        const bool knownGeometry = geometry == "geometry.humanoid.custom" || geometry == "geometry.humanoid.customslim";
        log.info("Skin trial [{}]: mDefaultGeometryName={}", phase, knownGeometry ? std::string_view(geometry) : std::string_view(geometry.empty() ? "" : "[redacted]"));
        const std::string_view patch = SkinView::Read<std::string>(skin, SkinView::ResourcePatch);
        const bool knownPatch = patch == MyClientSkin::ResourcePatch(false) || patch == MyClientSkin::ResourcePatch(true);
        log.info("Skin trial [{}]: mResourcePatch bytes={} value={}", phase, patch.size(), knownPatch ? patch : std::string_view(patch.empty() ? "" : "[redacted]"));
        const auto json = [&](const char* field, const Skin::JsonValue& value) {
            // SDK storage is visible here. Avoid invoking unregistered stand-alone Json methods.
            size_t entries = 0;
            if (value.isArray() && value.value_.array_) entries = value.value_.array_->size();
            if (value.isObject() && value.value_.map_) entries = value.value_.map_->size();
            log.info("Skin trial [{}]: {} type={} entries={} storageBytes={}", phase, field,
                     static_cast<unsigned>(value.type()), entries, sizeof(value));
        };
        json("mGeometryData", SkinView::Read<Skin::JsonValue>(skin, SkinView::Geometry));
        json("mGeometryDataMutable", SkinView::Read<Skin::JsonValue>(skin, SkinView::MutableGeometry));
        const auto& engine = Skin::MinEngineVersion(skin);
        const auto& sem = engine.sem;
        log.info("Skin trial [{}]: mGeometryDataMinEngineVersion={}.{}.{} valid={} any={} command={} molang={}",
                 phase, sem.mMajor, sem.mMinor, sem.mPatch, sem.mValidVersion, sem.mAnyVersion,
                 static_cast<int>(engine.mCommandVersion), static_cast<int>(engine.mMolangVersion));
        log.info("Skin trial [{}]: mIsTrustedSkin={}", phase, static_cast<int>(Skin::IsTrustedSkin(skin)));
        log.info("Skin trial [{}]: mIsPremium={}", phase, bool(SkinView::Read<bool>(skin, SkinView::Premium)));
        log.info("Skin trial [{}]: mIsPersona={}", phase, bool(SkinView::Read<bool>(skin, SkinView::Persona)));
        log.info("Skin trial [{}]: mIsPersonaCapeOnClassicSkin={}", phase, bool(SkinView::Read<bool>(skin, SkinView::PersonaCape)));
        log.info("Skin trial [{}]: mIsPrimaryUser={}", phase, bool(SkinView::Read<bool>(skin, SkinView::Primary)));
        log.info("Skin trial [{}]: mOverridesPlayerAppearance={}", phase, bool(SkinView::Read<bool>(skin, SkinView::Overrides)));
        const std::string_view hash = SkinView::Read<std::string>(skin, SkinView::ProfileHash);
        const bool hex = hash.find_first_not_of("0123456789abcdefABCDEF") == hash.npos;
        log.info("Skin trial [{}]: mProfileHash length={} prefix={}", phase, hash.size(),
                 hex ? hash.substr(0, 8) : std::string_view("[redacted]"));
        const auto image = [&](const char* field, const Skin::Image& data) {
            log.info("Skin trial [{}]: {} format={} width={} height={} mUsage={} mAlphaUsage={} bytes={}", phase, field,
                     static_cast<unsigned>(data.imageFormat), data.mWidth, data.mHeight,
                     static_cast<unsigned>(data.mUsage), static_cast<unsigned>(data.mAlphaUsage), data.mImageBytes.size());
        };
        image("mSkinImage", Skin::SkinImage(skin));
        image("mCapeImage", SkinView::Read<Skin::Image>(skin, SkinView::CapeImage));
        log.info("Skin trial [{}]: mSkinAnimatedImages count={}", phase, Skin::AnimatedImages(skin).size());
        log.info("Skin trial [{}]: mPersonaPieces count={}", phase, Skin::PersonaPieces(skin).size());
    } catch (...) {}
}

std::atomic<unsigned> capeFillSerial{0};   // which cape fill of this run a log line belongs to

bool HasClassicClosetGeometry(const Skin::Impl& skin)
{
    const auto& geometry = Skin::Geometry(skin);
    // 26.60+ keeps the account skin's engine version unset (0.0.0, not valid) although its geometry is there and the
    // game draws it; requiring a valid version left Closet skins with no geometry there (an invisible player).
    return !Skin::IsPersona(skin) && geometry.isObject() && geometry.value_.map_ && !geometry.value_.map_->empty();
}

const Skin::JsonValue* FindGeometryMember(const Skin::JsonValue& object, std::string_view name)
{
    if (!object.isObject() || !object.value_.map_) return nullptr;
    for (const auto& [key, value] : *object.value_.map_)
        if (key.cstr_ && name == key.cstr_) return &value;
    return nullptr;
}

void LogClosetGeometrySource(const char* sourceName, const Skin::JsonValue& geometry) noexcept
{
    try {
        // Read the SDK's public storage without calling native JSON accessors.
        std::string keys, identifiers;
        size_t keyCount = 0;
        for (const auto& member : *geometry.value_.map_) {
            const char* name = member.first.cstr_;
            if (!name) continue;
            if (keyCount == 8) break;
            if (keyCount++ != 0) keys += ", ";
            keys += name;
        }
        const auto* models = FindGeometryMember(geometry, "minecraft:geometry");
        if (models && models->isArray() && models->value_.array_) {
            size_t identifierCount = 0;
            for (const auto* model : *models->value_.array_) {
                if (identifierCount == 4) break;
                const auto* description = model ? FindGeometryMember(*model, "description") : nullptr;
                const auto* identifier = description ? FindGeometryMember(*description, "identifier") : nullptr;
                if (!identifier || !identifier->isString() || !identifier->value_.string_) continue;
                const char* name = identifier->value_.string_->cstr_;
                if (!name) continue;
                if (identifierCount++ != 0) identifiers += ", ";
                identifiers += name;
            }
        }
        MyClientLog::Get().info("Closet: geometry source={} keys=[{}] identifiers=[{}]", sourceName, keys, identifiers);
    } catch (...) {} // Diagnostic formatting must not interrupt skin application.
}

// The game's classic skin models (client/ClassicSkinGeometry.h) parsed once by the game's own Json::Reader, so every
// node is the game's allocation like any other skin's geometry. Null when this build lacks the reader. The reader and
// the parsed value are kept for the whole run (never destroyed; a few kilobytes once).
const Skin::JsonValue* BuiltInClassicGeometry()
{
    static std::once_flag once;
    static const Skin::JsonValue* parsed = nullptr;
    std::call_once(once, [] {
        using ReaderCtor = void* (*)(void*);
        using ReaderParse = bool (*)(void*, const std::string&, Skin::JsonValue&, bool);
        static const auto construct = MyClientGame::ResolveFunction<ReaderCtor>("??0Reader@Json@@QEAA@XZ");
        static const auto parse = MyClientGame::ResolveFunction<ReaderParse>(
            "?parse@Reader@Json@@QEAA_NAEBV?$basic_string@DU?$char_traits@D@std@@V?$allocator@D@2@@std@@AEAVValue@2@_N@Z");
        auto& log = MyClientLog::Get();
        if (!construct || !parse) { log.warn("Closet: the game's JSON reader was not found; no built-in skin model"); return; }
        alignas(16) static unsigned char reader[0x100] = {};      // Json::Reader is 0xC0 bytes
        alignas(16) static unsigned char root[sizeof(Skin::JsonValue)] = {};   // all zero = a null value
        static const std::string text = MyClientClassicGeometry::Json();
        try {
            construct(reader);
            auto& value = *reinterpret_cast<Skin::JsonValue*>(root);
            const bool ok = parse(reader, text, value, false);
            const bool usable = ok && value.isObject() && value.value_.map_ && !value.value_.map_->empty();
            if (usable) parsed = &value;
            log.info("Closet: built-in classic skin model parsed={} usable={} ({} bytes)", ok, usable, text.size());
        } catch (...) { log.warn("Closet: parsing the built-in classic skin model failed"); }
    });
    return parsed;
}

void CopyClosetGeometry(Skin::Impl& target, const Skin::Impl& old)
{
    using CopyValue = void* (*)(Skin::JsonValue*, const Skin::JsonValue*);
    static const auto copy = MyClientGame::ResolveFunction<CopyValue>("??0Value@Json@@QEAA@AEBV01@@Z");
    const char* sourceName = "none";
    if (!copy || !Skin::Geometry(target).isNull() || !Skin::MutableGeometry(target).isNull()) {
        static std::atomic<bool> warned{false};
        if (!copy && !warned.exchange(true, std::memory_order_relaxed))
            MyClientLog::Get().warn("Closet: JsonValueCopy is unavailable; retaining the native geometry defaults");
    } else {
        const auto original = closetOriginal;
        const auto first = firstNativeClosetSkin.load();
        const Skin::Impl* source = nullptr;
        if (HasClassicClosetGeometry(old)) { source = &old; sourceName = "a"; }
        else if (original && HasClassicClosetGeometry(original->mObject)) { source = &original->mObject; sourceName = "b"; }
        else if (first && HasClassicClosetGeometry(first->mObject)) { source = &first->mObject; sourceName = "c"; }
        if (source) {
            copy(&Skin::Geometry(target), &Skin::Geometry(*source));
            // 2026-11-29 (author, 26.62.1, cape on -> invisible player): every fill of that run had an empty mutable
            // geometry (copied from an earlier Closet skin that had none); only the one with it filled was drawn
            // right. With no mutable copy in the source, the geometry itself is used for both.
            const bool mutableMissing = Skin::MutableGeometry(*source).isNull();
            copy(&Skin::MutableGeometry(target),
                 mutableMissing ? &Skin::Geometry(*source) : &Skin::MutableGeometry(*source));
            if (mutableMissing) {
                static std::atomic<int> told{0};
                if (told.fetch_add(1) < 3)
                    MyClientLog::Get().info("Closet: source {} had no mutable geometry; its geometry was copied into both", sourceName);
            }
            auto& to = Skin::MinEngineVersion(target);
            const auto& from = Skin::MinEngineVersion(*source);
            auto& toSem = to.sem;
            const auto& fromSem = from.sem;
            toSem.mMajor = fromSem.mMajor;
            toSem.mMinor = fromSem.mMinor;
            toSem.mPatch = fromSem.mPatch;
            toSem.mValidVersion = fromSem.mValidVersion;
            toSem.mAnyVersion = fromSem.mAnyVersion;
            to.mCommandVersion = from.mCommandVersion;
            to.mMolangVersion = from.mMolangVersion;
            LogClosetGeometrySource(sourceName, Skin::Geometry(*source));
        } else if (const Skin::JsonValue* builtIn = BuiltInClassicGeometry()) {
            // No classic skin to copy from (the account wears a persona skin): the game's own classic models.
            copy(&Skin::Geometry(target), builtIn);
            copy(&Skin::MutableGeometry(target), builtIn);
            sourceName = "d";
            static std::atomic<int> told{0};
            if (told.fetch_add(1) < 3) LogClosetGeometrySource("d", *builtIn);
        } else {
            static std::atomic<bool> warned{false};
            if (!warned.exchange(true, std::memory_order_relaxed))
                MyClientLog::Get().warn("Closet: no classic skin with geometry and a valid engine version");
        }
    }
    if (std::string_view(sourceName) == "none") MyClientLog::Get().info("Closet: geometry source=none");
}

// The Closet's skin written into a skin object: `old` is the skin it replaces (cape and account data are kept from it).
// `own` = impl is a skin object of its own (not old itself). id gets the skin's MyClient_ id.
void FillClosetSkin(Skin::Impl& impl, Skin::Impl& old, bool own, MyClientSkin::Request const& request, char (&id)[48], bool includeOriginXCape)
{
    const auto capeId = includeOriginXCape ? request.capeId : 0u;
    const uint32_t w = request.width, h = request.height;
    const bool slim = request.slim != 0;
    const bool wasPersona = Skin::IsPersona(old);
    Skin::Image image(Skin::SkinImage(old));   // keeps the usage flags
    image.imageFormat = Skin::ImageFormat::RGBA8Unorm;
    image.mWidth = w;
    image.mHeight = h;
    image.mDepth = 1;
    image.mImageBytes = Skin::Blob(request.rgba, static_cast<size_t>(w) * h * 4);
    if (own)
    {
        CopyPlayFabId(impl, old);   // 26.60 dropped the member
        const auto original = closetOriginal;
        const auto& capeSource = !capeId && original ? original->mObject : old;
        Skin::CapeId(impl) = Skin::CapeId(capeSource);
        Skin::Image cape(Skin::CapeImage(capeSource));
        if (capeId) {
            // r57-test37: the 512x256 cape was never drawn, 64x32 was. r57-test38 trial: one size per cape to find the
            // largest the game draws (Founder 64x32, Member 128x64, Patron 256x128, Creator and others 512x256).
            // r57-test38 result (user): 64x32 and 128x64 are drawn, 256x128 and 512x256 are not. Every cape is 128x64.
            // r57-test39: at 128x64 no cape was drawn (test38's Member showed only after a 64x32 one). 64x32 until the
            // size limit is found (TODO: cape HD, option 2).
            const uint32_t outW = CapeTrialWidth();
            const uint32_t outH = outW / 2;
            static std::vector<uint8_t> scaled;
            scaled.assign(static_cast<size_t>(outW) * outH * 4, 0);
            const uint32_t sx = MyClientSkin::CapeWidth / outW, sy = MyClientSkin::CapeHeight / outH;
            for (uint32_t y = 0; y < outH; ++y)
                for (uint32_t x = 0; x < outW; ++x)
                    for (uint32_t c = 0; c < 4; ++c) {
                        uint32_t sum = 0;
                        for (uint32_t dy = 0; dy < sy; ++dy)
                            for (uint32_t dx = 0; dx < sx; ++dx)
                                sum += request.capeRgba[((y * sy + dy) * MyClientSkin::CapeWidth + (x * sx + dx)) * 4 + c];
                        scaled[(static_cast<size_t>(y) * outW + x) * 4 + c] = static_cast<uint8_t>(sum / (sx * sy));
                    }
            cape.imageFormat = Skin::ImageFormat::RGBA8Unorm;
            cape.mWidth = outW;
            cape.mHeight = outH;
            cape.mDepth = 1;
            cape.mImageBytes = Skin::Blob(scaled.data(), scaled.size());
            Skin::CapeId(impl) = std::string("OriginX_trial_cape_") + std::to_string(capeId);
            MyClientLog::Get().info("Capes fill #{}: cape {} written as {}x{} (trial size file; skin cape image replaced)",
                                    capeFillSerial.fetch_add(1) + 1, request.capeId, outW, outH);
        }
        static_cast<Skin::Image&>(Skin::CapeImage(impl)) = std::move(cape);
        Skin::SkinColor(impl) = Skin::SkinColor(old);
        Skin::IsPrimaryUser(impl) = static_cast<bool>(Skin::IsPrimaryUser(old));
        Skin::AnimationData(impl) = std::string{};
    }
    static_cast<Skin::Image&>(Skin::SkinImage(impl)) = std::move(image);

    const std::string instance = MyClientSkin::InstanceId(ClosetSkinId(request, capeId), skinInstanceSerial.fetch_add(1));
    std::snprintf(id, sizeof(id), "%s", instance.c_str());
    Skin::Id(impl) = std::string(id);
    Skin::FullId(impl) = std::string(id) + Skin::CapeId(impl);
    Skin::ResourcePatch(impl) = std::string(MyClientSkin::ResourcePatch(slim));
    Skin::GeometryName(impl) = std::string(MyClientSkin::NativeGeometryName(slim));
    Skin::ArmSizeType(impl) = slim ? Skin::ArmSize::Slim : Skin::ArmSize::Wide;
    Skin::AnimatedImages(impl).clear();   // a persona's blinking eyes would cover the new face
    Skin::PersonaPieces(impl).clear();
    Skin::PieceTintColors(impl).clear();
    Skin::IsPersonaCapeOnClassicSkin(impl) = wasPersona && !Skin::CapeId(impl).empty();
    Skin::IsPersona(impl) = false;
    Skin::IsPremium(impl) = false;
    Skin::IsTrustedSkin(impl) = Skin::Trusted::True;   // an untrusted skin may be drawn as a default one
    if (own) CopyClosetGeometry(impl, old);
    LogClosetSkin("closet fill", impl);
}

// Serialized input only: neither a cape id nor a ready skin proves a dedicated GPU cape registration.
void NoteCapeRenderInput(const char* who, const Skin::Impl* skin)
{
    if (!loaded.load()) return;
    if (!skin) {
        MyClientLog::Get().info("Capes render input: who={} skinPresent=false nativeCapeTexture=unknown nativeCapeGeometry=unknown", who);
        return;
    }
    const auto& image = Skin::CapeImage(*skin);
    MyClientLog::Get().info("Capes render input: who={} skinPresent=true capeIdPresent={} originXCape={} width={} height={} format={} bytes={} capePatchDeclared={} fill#={} nativeCapeTexture=unknown nativeCapeGeometry=unknown (serialized data only)",
        who, !Skin::CapeId(*skin).empty(), MyClientCapes::IsOriginXCape(Skin::CapeId(*skin)), image.mWidth, image.mHeight,
        static_cast<uint32_t>(image.imageFormat), image.mImageBytes.size(), Skin::ResourcePatch(*skin).find("\"cape\"") != std::string::npos, capeFillSerial.load());
}

std::atomic<bool> closetReapplyWanted{false};
std::atomic<bool> closetEchoReapplyWanted{false};   // a cape-less echo was dropped; put the choice on again locally
bool closetSentThisWorld = false;   // the Closet's skin was sent to the server in this world

// test332: the client's PlayerSkinPacket handler. Asked once, before it is hooked (the table compares its first bytes).
uintptr_t SkinPacketHandlerTarget()
{
    static const uintptr_t target = MyClientGame::Target("?handle@LegacyClientNetworkHandler@@UEAAXAEBVNetworkIdentifier@@AEBVPlayerSkinPacket@@@Z");
    return target;
}
// The server sends the skin we just put on back to us, without the cape. Dropping it in Player::updateSkin (below) was too
// late: the handler had already moved the picture bookkeeping to the copy, so you were see-through until the choice was
// put on again (test331 log: the copy 43 ms after the change, the choice again 97 ms after it). Here it is dropped before
// the game takes it, so nothing changes and nothing is put on again.
bool IsOwnSkinEcho(Skin::Packet const& packet)
{
    if (closetHandingSkin || closetApplyDepth || !loaded.load()) return false;
    { std::lock_guard lock(closetWornMutex); if (!closetPreviewRequest) return false; }
    const auto client = MyClientGame::Client();
    auto* local = client ? LocalPlayerOf(*client) : nullptr;
    if (!local) return false;
    const Skin::Uuid own = PlayerUuid(*local);
    if (std::memcmp(&Skin::PacketUuid(const_cast<Skin::Packet&>(packet)), &own, sizeof(own)) != 0) return false;
    const auto& incoming = Skin::PacketSkin(packet).mSkinImpl;
    const auto& ref = Skin::Of(*local);
    const auto* worn = ref ? ref->mSkinImpl.get() : nullptr;
    if (!incoming || !worn || incoming.get() == worn) return false;
    return MyClientSkin::IsOwnEcho(Skin::Id(incoming->mObject), !Skin::CapeId(incoming->mObject).empty(), Skin::Id(worn->mObject));
}
MYCLIENT_TYPE_INSTANCE_HOOK(HandlerPlayerSkinHook, MyClientHook::Priority::Normal, ClientPacketHandler, SkinPacketHandlerTarget(),
                      void, Skin::NetworkId const& source, Skin::Packet const& packet)
{ MYCLIENT_HOOK_TIME;
    bool echo = false;
    try { echo = IsOwnSkinEcho(packet); } catch (...) {}
    if (echo) {
        const double ms = (std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count() -
                           closetChangeNs.load()) / 1e6;
        MyClientLog::Get().info("Closet echo (test332): the server's copy of the skin you wear was dropped before the game took it, {:.0f} ms after the change", ms);
        return;
    }
    origin(source, packet);
}

// Let the native account/packet transaction finish with its original ref. Mutating that const ref in place
// made the caller's texture/model bookkeeping disagree with Player::mSkin after returning. Reapply the
// saved choice from the world tick only after native player-list registration has completed.
// The hook's `this` is the Player (an empty stand-in type, like SkinCheckGate: no SDK header).
struct PlayerGate {};
MYCLIENT_TYPE_INSTANCE_HOOK(PlayerUpdateSkinHook, MyClientHook::Priority::Normal, PlayerGate,
                      MyClientGame::Target("?updateSkin@Player@@QEAAXAEBVSerializedSkinRef@@H@Z"), void,
                      Skin::Ref const& skin, int clientSubId)
{ MYCLIENT_HOOK_TIME;
    if (!MyClientHook::Present(this)) return;
    const ClosetThreadSample sample("native-skin-update");
    const auto nativeCaller = _ReturnAddress();
    std::shared_ptr<Skin::Packet> capeEcho; // independent native object; never mutate the const input
    if (!closetApplyDepth && loaded.load()) {
        try {
            std::shared_ptr<const MyClientSkin::Request> desired;
            { std::lock_guard lock(closetWornMutex); desired = closetPreviewRequest; }
            const auto client = MyClientGame::Client();
            auto* local = client ? LocalPlayerOf(*client) : nullptr;
            const auto incoming = skin.mSkinImpl;
            if (local && local == reinterpret_cast<Player*>(this) && desired && incoming &&
                Skin::CapeId(incoming->mObject).empty() && !Skin::IsPersona(incoming->mObject)) {
                // r57-test24: the pixel comparison never matched (no "echo matched" line while the cape-less copy
                // came back 5 times). The copy carries the Closet's own generated id ("MyClient_..."), which only the
                // Closet makes, so that id with no cape while a cape is wanted is the echo.
                // r57-test27: replacing the echo with a freshly made skin left the player transparent (the new
                // object's picture never reached the renderer) and still no cape. The echo is now let through; the
                // watcher below queues the normal reapply, which puts the cape on locally and is not sent to the
                // server again within 16 s (so no new echo comes back).
                // 2026-11-19 (test58, author: the cape flickers and is gone): letting the echo through took the cape
                // off about 50 ms after it was put on, and the reapply that followed got the next echo, over and
                // over. When this player already wears the same generated skin with the cape, the echo is dropped
                // (it carries the same picture, only without the cape), so the cape stays on.
                // r58-test76 (author: flickers while the Closet is open, ~20 s, 108 fills): the echo is the copy sent
                // to the server, the worn skin the local copy; each fill numbers its id (_OX<n>), so the exact id
                // match never held. r58-test77: the server copy also has no "_c<cape>" (the cape is not sent), so
                // the ids are compared by the skin picture they were made from.
                const auto* wornNow = Skin::Of(*this) ? Skin::Of(*this)->mSkinImpl.get() : nullptr;
                if (desired->capeId != 0 && Skin::Id(incoming->mObject).rfind("MyClient_", 0) == 0 && wornNow &&
                    wornNow != incoming.get() && !Skin::CapeId(wornNow->mObject).empty() &&
                    MyClientSkin::SameSkinPicture(Skin::Id(wornNow->mObject), Skin::Id(incoming->mObject))) {
                    static ULONGLONG dropLogAt = 0;
                    if (GetTickCount64() - dropLogAt > 10000) {
                        dropLogAt = GetTickCount64();
                        MyClientLog::Get().info("Closet: cape-less echo of our skin dropped; the choice is put on again locally");
                    }
                    // r58-test78/79 (author: in a single-player world the skin turns see-through after the echo until the
                    // pause screen; Hive is fine): skipping updateSkin, or calling it again with the worn ref, leaves the
                    // caller's texture bookkeeping on the echo. The world tick now puts the saved choice on again
                    // locally (a full application, not sent to the server within 16 s), as r58-test77 did after the
                    // echo, but without the cape-less frame in between.
                    closetEchoReapplyWanted.store(true);
                    return;
                } else if (desired->capeId != 0 && Skin::Id(incoming->mObject).rfind("MyClient_", 0) == 0) {
                    static ULONGLONG echoLogAt = 0;
                    if (GetTickCount64() - echoLogAt > 10000) {
                        echoLogAt = GetTickCount64();
                        MyClientLog::Get().info("Closet: cape-less echo of our skin seen; local reapply without a server send");
                    }
                } else if (false) {
                    using Factory = std::shared_ptr<Packet> (*)(int);
                    static const auto create = MyClientGame::ResolveFunction<Factory>("?createPacket@MinecraftPackets@@SA?AV?$shared_ptr@VPacket@@@std@@W4MinecraftPacketIds@@@Z");
                    if (create) {
                        if (auto packet = create(Skin::PlayerSkinPacketId))
                            capeEcho = std::reinterpret_pointer_cast<Skin::Packet>(packet);
                    }
                    if (capeEcho && Skin::PacketSkin(*capeEcho).mSkinImpl && Skin::PacketSkin(*capeEcho).mSkinImpl != incoming) {
                        char id[48];
                        FillClosetSkin(Skin::PacketSkin(*capeEcho).mSkinImpl->mObject, incoming->mObject, true, *desired, id);
                        HMODULE callerModule = nullptr;
                        if (nativeCaller) GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                                           reinterpret_cast<LPCWSTR>(nativeCaller), &callerModule);
                        const HMODULE gameModule = GetModuleHandleW(nullptr);
                        MyClientLog::Get().info("Closet: cape-less native echo matched saved picture; private local cape restored (caller={} gameRva={} packet origin unconfirmed)",
                                               nativeCaller, callerModule && callerModule == gameModule ?
                                               reinterpret_cast<uintptr_t>(nativeCaller) - reinterpret_cast<uintptr_t>(gameModule) : 0);
                    } else capeEcho.reset();
                }
            }
        } catch (...) { capeEcho.reset(); }
    }
    if (capeEcho) {
        ClosetApplyScope applying;
        origin(Skin::PacketSkin(*capeEcho), clientSubId);
        std::lock_guard lock(closetWornMutex);
        closetWornObject = Skin::Of(*this) ? Skin::Of(*this)->mSkinImpl : SkinObject{};
    } else origin(skin, clientSubId);
    if (!loaded.load()) return;
    try {
        std::shared_ptr<const MyClientSkin::Request> desired;
        {
            std::lock_guard lock(closetWornMutex);
            desired = closetPreviewRequest;
        }
        if (!desired) return;
        const auto client = MyClientGame::Client();
        auto* local = client ? LocalPlayerOf(*client) : nullptr;
        const auto* current = Skin::Of(*this) ? Skin::Of(*this)->mSkinImpl.get() : nullptr;
        if (local && local == reinterpret_cast<Player*>(this) && desired->capeId) {
            const auto incoming = skin.mSkinImpl;
            MyClientLog::Get().info("Closet trace: updateSkin returned (deliberate={} inputPresent={} inputCape={} inputOriginXCape={} localPresent={} localCape={} localOriginXCape={} wantedCape={})",
                                   closetApplyDepth != 0, bool(incoming),
                                   incoming && !Skin::CapeId(incoming->mObject).empty(),
                                   incoming && MyClientCapes::IsOriginXCape(Skin::CapeId(incoming->mObject)), current != nullptr,
                                   current && !Skin::CapeId(current->mObject).empty(),
                                   current && MyClientCapes::IsOriginXCape(Skin::CapeId(current->mObject)), desired->capeId);
        }
        if (closetApplyDepth) return; // diagnostics must not enqueue our deliberate application
        if (local && local == reinterpret_cast<Player*>(this) && current &&
            !MyClientSkin::MatchesSelection(Skin::Id(current->mObject), ClosetSkinId(*desired))) {
            const auto& observed = current->mObject;
            closetMismatchKind.store((Skin::Id(observed).rfind("MyClient_", 0) == 0 ? 1u : 0u) |
                                     (!Skin::CapeId(observed).empty() ? 2u : 0u), std::memory_order_relaxed);
            closetReapplyWanted.store(true);
        }
    } catch (...) {}
}

bool HookPlayerUpdateSkin() { return PlayerUpdateSkinHook::hook() == 0; }
bool HookSkinEcho() { return SkinPacketHandlerTarget() && HandlerPlayerSkinHook::hook() == 0; }

// A fresh PlayerSkinPacket with a skin object of its own (null when the game's factory is not known).
std::shared_ptr<Skin::Packet> NewSkinPacket()
{
    using PacketFactory = std::shared_ptr<Packet> (*)(int);
    static const auto create = MyClientGame::ResolveFunction<PacketFactory>("?createPacket@MinecraftPackets@@SA?AV?$shared_ptr@VPacket@@@std@@W4MinecraftPacketIds@@@Z");
    return create ? std::reinterpret_pointer_cast<Skin::Packet>(create(Skin::PlayerSkinPacketId)) : nullptr;
}

// The choice as a skin object of its own, inside a fresh PlayerSkinPacket. Null (and logged) when it cannot be worn.
std::shared_ptr<Skin::Packet> NewClosetSkin(Player& player, MyClientSkin::Request& request)
{
    auto& log = MyClientLog::Get();
    auto& ref = Skin::Of(player);
    auto* owner = ref ? ref->mSkinImpl.get() : nullptr;
    request.name[sizeof(request.name) - 1] = 0;
    if (!owner || !MyClientSkin::UsableRequest(request))
    {
        log.warn("Closet: cannot wear \"{}\" ({}x{}): {}", std::string(request.name), request.width, request.height,
                 owner ? "not a classic skin size" : "the player has no skin object");
        return nullptr;
    }
    // The new skin goes into a skin object of its own (the packet's fresh one), not into the player's: the
    // model's picture is kept per skin object, so changing the player's object in place re-made the arms
    // (they are read from it every frame) but never the picture (2026-10-28: only the arm width changed).
    const auto skinPacket = NewSkinPacket();
    const SkinObject fresh = skinPacket ? Skin::PacketSkin(*skinPacket).mSkinImpl : nullptr;
    if (!fresh || fresh == ref->mSkinImpl) {
        log.warn("Closet: no private skin object was available; the player's current skin was kept.");
        return nullptr;
    }
    char id[48];
    FillClosetSkin(fresh->mObject, owner->mObject, true, request, id);
    return skinPacket;
}

// Your player changes into the skin of `skinPacket` now (made by NewClosetSkin from `request`), and the server is told.
MyClientSkin::Result PutOnClosetSkin(ClientInstance& client, Level& level, Player& player, MyClientSkin::Request& request,
                                     std::shared_ptr<Skin::Packet> const& skinPacket, const char* when)
{
    const ClosetThreadSample sample("wear-skin");
    ClosetApplyScope applying; // do not intercept this deliberate choice using the previous saved selection
    auto& log = MyClientLog::Get();
    MyClientSkin::Result result = MyClientSkin::Result::Failed;
    try
    {
        using UpdateSkinFn = void (*)(Player*, Skin::Ref const&, int);
        static const auto updateSkin = MyClientGame::ResolveFunction<UpdateSkinFn>("?updateSkin@Player@@QEAAXAEBVSerializedSkinRef@@H@Z");
        auto& ref = Skin::Of(player);
        auto* owner = ref ? ref->mSkinImpl.get() : nullptr;
        const uint32_t w = request.width, h = request.height;
        const std::string name = request.name;
        const SkinObject fresh = Skin::PacketSkin(*skinPacket).mSkinImpl;
        if (owner && fresh)
        {
            Skin::Impl& old = owner->mObject;
            Skin::Impl& impl = fresh->mObject;
            if (Skin::Id(old).rfind("MyClient_", 0) != 0) closetOriginal = ref->mSkinImpl;   // your own skin, for "My own skin"
            const bool slim = request.slim != 0;
            const bool wasPersona = Skin::IsPersona(old);
            const std::string id = Skin::Id(impl);

            const auto wearing = [&] {
                auto* now = ref ? ref->mSkinImpl.get() : nullptr;
                return now && Skin::Id(now->mObject) == id;
            };
            bool sent = false, heldBack = false, handled = false, viaHandler = false, viaUpdate = false, listed = false, direct = false;
            closetCanUse.store(-1);
            closetKeep.store(-1);
            {
                Skin::PacketUuid(*skinPacket) = PlayerUuid(player);
                Skin::PacketNewName(*skinPacket) = name;
                Skin::PacketOldName(*skinPacket) = std::string{};
                if (auto* sender = MyClientGame::PartyNetwork::GetPacketSender(&client);
                    MyClientGame::PartyNetwork::CanSend(sender))
                {
                    // Servers limit skin changes (Hive: "Please wait 15 seconds between changing skins", r57-test24).
                    // Reapplications within 16 s are local only.
                    static ULONGLONG lastSentAt = 0;
                    const ULONGLONG sendNow = GetTickCount64();
                    // r57-test25: the reapply makes a new id each time, so "same id" never held and Hive still
                    // refused; any send within 16 s of the last one is skipped (the server keeps the first).
                    // Only a reapply in the same world is held back (a new world or a choice made in the Closet is sent).
                    const bool reapply = closetReapply.attempts > 1;
                    if (!reapply || lastSentAt == 0 || sendNow - lastSentAt >= 16000) {
                        auto serverPacket = skinPacket;
                        if (request.capeId) {
                            serverPacket = NewSkinPacket();
                            if (!serverPacket || serverPacket == skinPacket ||
                                !Skin::PacketSkin(*serverPacket).mSkinImpl || Skin::PacketSkin(*serverPacket).mSkinImpl == fresh ||
                                Skin::PacketSkin(*serverPacket).mSkinImpl == ref->mSkinImpl) {
                                log.warn("Closet: no independent server skin packet was available");
                                LogOwnCapeResult(request, false);
                                return MyClientSkin::Result::Failed;
                            }
                            auto& serverSkin = Skin::PacketSkin(*serverPacket).mSkinImpl->mObject;
                            char plainId[48];
                            FillClosetSkin(serverSkin, old, true, request, plainId, false);
                            Skin::PacketUuid(*serverPacket) = PlayerUuid(player);
                            Skin::PacketNewName(*serverPacket) = name;
                            Skin::PacketOldName(*serverPacket) = std::string{};
                            const auto& remoteCape = Skin::CapeImage(serverSkin);
                            const auto& localCape = Skin::CapeImage(impl);
                            log.info("Closet trace: serverCapeSize={}x{} localCapeSize={}x{}",
                                     remoteCape.mWidth, remoteCape.mHeight, localCape.mWidth, localCape.mHeight);
                        }
                        if (MyClientCapes::IsOriginXCape(Skin::CapeId(Skin::PacketSkin(*serverPacket).mSkinImpl->mObject))) {
                            log.warn("Closet: refused to send an OriginX cape to the server");
                            LogOwnCapeResult(request, false);
                            return MyClientSkin::Result::Failed;
                        }
                        lastSentClosetPacket = serverPacket;
                        MyClientGame::PartyNetwork::Send(sender, reinterpret_cast<Packet&>(*serverPacket));
                        lastSentAt = sendNow;
                    } else {
                        heldBack = true;
                        if (loaded.load()) MyClientLog::Get().info("Closet: a skin was sent {} ms ago; put on locally, not sent to the server again", sendNow - lastSentAt);
                    }
                    sent = true;
                    closetSentThisWorld = true;
                }
                closetChangeNs.store(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
                try { handled = HandleSkinLocally(*skinPacket); } catch (...) { handled = false; }
                viaHandler = handled && wearing();
                if (!viaHandler && updateSkin)
                {
                    try { updateSkin(&player, Skin::PacketSkin(*skinPacket), 0); } catch (...) {}
                    viaUpdate = wearing();
                }
                try { listed = PutSkinInPlayerList(level, player, Skin::PacketSkin(*skinPacket).mSkinImpl); } catch (...) { listed = false; }
            }
            if (wearing())
            {
                std::lock_guard lock(closetWornMutex);
                closetWornObject = ref->mSkinImpl;
                closetWornUuid = PlayerUuid(player);
            }
            if (request.capeId) NoteCapeRenderInput("own", ref && ref->mSkinImpl ? &ref->mSkinImpl->mObject : nullptr);
            SkinChangedForDolls();
            log.info("Closet: wearing \"{}\"{} ({}x{}, {} arms{}){}{}{}{}{}", name, when, w, h, slim ? "slim" : "wide",
                     wasPersona ? ", was a persona skin" : "", heldBack ? ", put on locally only (the server got a skin moments ago)" : sent ? ", sent to the server" : ", NOT sent (no packet sender)",
                     viaHandler ? ", applied by the client's skin handler"
                     : viaUpdate ? ", applied by Player::updateSkin (the skin handler left it)"
                     : handled  ? ", the skin handler and Player::updateSkin did not take it"
                                : ", the client's skin handler was not found",
                     updateSkin ? "" : ", Player::updateSkin not found",
                     wearing() ? (direct ? ", set on the player directly" : "") : ", NOT on the player",
                     listed ? ", put in the player list" : ", NOT in the player list");
            log.info("Closet: the skin handler's checks: canUseSkin={} keepByMemory={}",
                     SkinCheckText(closetCanUse.load()), SkinCheckText(closetKeep.load()));
            result = sent && wearing() ? MyClientSkin::Result::Sent : MyClientSkin::Result::Failed;
        }
    }
    catch (...)
    {
        log.error("Closet: wearing the skin failed with an exception.");
    }
    LogOwnCapeResult(request, result == MyClientSkin::Result::Sent);
    return result;
}

// "My own skin": the skin object of `skinPacket` (yours, kept from before the Closet's) goes back on now, the same way a
// skin is worn.
MyClientSkin::Result PutBackOwnSkin(ClientInstance& client, Level& level, Player& player,
                                    std::shared_ptr<Skin::Packet> const& skinPacket)
{
    const ClosetThreadSample sample("take-off-skin");
    auto& log = MyClientLog::Get();
    try
    {
        using UpdateSkinFn = void (*)(Player*, Skin::Ref const&, int);
        static const auto updateSkin = MyClientGame::ResolveFunction<UpdateSkinFn>("?updateSkin@Player@@QEAAXAEBVSerializedSkinRef@@H@Z");
        auto& ref = Skin::Of(player);
        const SkinObject original = Skin::PacketSkin(*skinPacket).mSkinImpl;
        if (!ref || !original) return MyClientSkin::Result::Failed;
        bool sent = false, listed = false;
        Skin::PacketUuid(*skinPacket) = PlayerUuid(player);
        Skin::PacketNewName(*skinPacket) = std::string{};
        Skin::PacketOldName(*skinPacket) = std::string{};
        if (auto* sender = MyClientGame::PartyNetwork::GetPacketSender(&client);
            MyClientGame::PartyNetwork::CanSend(sender))
        {
            lastSentClosetPacket = skinPacket;
            MyClientGame::PartyNetwork::Send(sender, reinterpret_cast<Packet&>(*skinPacket));
            sent = true;
        }
        try { HandleSkinLocally(*skinPacket); } catch (...) {}
        if (ref->mSkinImpl != original && updateSkin)
            try { updateSkin(&player, Skin::PacketSkin(*skinPacket), 0); } catch (...) {}
        if (ref->mSkinImpl.get() == nullptr || Skin::Id(ref->mSkinImpl->mObject).rfind("MyClient_", 0) == 0) ref->mSkinImpl = original;
        try { listed = PutSkinInPlayerList(level, player, ref->mSkinImpl); } catch (...) { listed = false; }
        log.info("Closet: your own skin is back on{}{}", sent ? ", sent to the server" : ", NOT sent (no packet sender)",
                 listed ? ", put in the player list" : ", NOT in the player list");
        if (!sent || ref->mSkinImpl != original) return MyClientSkin::Result::Failed;
        ForgetClosetSkin();
        closetOriginal.reset();
        return MyClientSkin::Result::Sent;
    }
    catch (...)
    {
        log.error("Closet: putting your own skin back failed with an exception.");
        return MyClientSkin::Result::Failed;
    }
}

// --- A change waits for its look (test341) ------------------------------------------------------------------------
// The author (2026-12-23): the skin is fine now, but with a cape you are still gone for a moment at every change. The game
// draws a player by the name of their look, and nothing at all until that look is made. For the other players it changes
// the name only when the look is finished, for your own at once. So the look is asked for first (AskForLook), your player
// goes on in the old one, and the change follows when the new one is there (LookWait). Several ticks long, so its parts
// are kept here: world tick and OnExit only, both under callbackMutex. What to wear is closetKept.
struct ClosetChange {
    std::shared_ptr<Skin::Packet> skin;   // null = no change is waiting
    bool ownSkin = false;                 // "My own skin" goes back on
    const char* when = "";                // for the log
    uint32_t serial = 0;                  // the menu's request, answered when the change is made (0 = none)
    MyClientSkin::LookWait wait;
};
ClosetChange closetChange;
MyClientSkin::LookUses closetLooks;

struct GiveLookBack {
    ClientInstance& client;
    void operator()(std::string const& name) const
    {
        if (const auto give = GiveLookBackFunction())
            try { give(client, name); } catch (...) {}
    }
};

void AnswerClosetRequest(uint32_t serial, MyClientSkin::Result result)
{
    if (serial) skinRequests.Finish(GetCurrentProcessId(), serial, result);
}

// Your player changes now.
void FinishClosetChange(ClientInstance& client, Level& level, Player& player)
{
    const ClosetChange change = std::exchange(closetChange, {});
    if (!closetLooks.Coming().empty())
        MyClientLog::Get().info("Closet look (test341): {} after {} ms, your player changes now",
                                change.wait.Ready() ? "finished" : "NOT finished", GetTickCount64() - change.wait.asked);
    auto result = change.ownSkin ? PutBackOwnSkin(client, level, player, change.skin)
                                 : PutOnClosetSkin(client, level, player, closetKept, change.skin, change.when);
    closetEchoReapplyWanted.store(false);   // everything was just put on anew
    if (change.ownSkin) SkinChangedForDolls();
    else if (result == MyClientSkin::Result::Failed) result = MyClientSkin::Result::Saved;   // kept, and tried again
    const auto& ref = Skin::Of(player);
    const auto* worn = ref ? ref->mSkinImpl.get() : nullptr;
    const auto* wanted = Skin::PacketSkin(*change.skin).mSkinImpl.get();
    if (worn && wanted && Skin::FullId(worn->mObject) == Skin::FullId(wanted->mObject)) closetLooks.Changed(GiveLookBack{client});
    else closetLooks.Dropped(GiveLookBack{client});
    AnswerClosetRequest(change.serial, result);
}

void StartClosetChange(ClientInstance& client, Level& level, Player& player, ClosetChange change)
{
    closetChange = std::move(change);
    closetChange.wait.Start(GetTickCount64());
    const auto& skin = Skin::PacketSkin(*closetChange.skin);
    bool asked = false;
    try { asked = AskForLook(client, skin); } catch (...) {}
    if (asked) closetLooks.Ask(Skin::FullId(skin.mSkinImpl->mObject));
    else FinishClosetChange(client, level, player);
}

// Every world tick.
void TickClosetChange(ClientInstance& client, Level& level, Player& player)
{
    if (!closetChange.skin) return;
    bool finished = false;
    try { finished = LookFinished(client, closetLooks.Coming()); } catch (...) {}
    if (closetChange.wait.Change(GetTickCount64(), finished)) FinishClosetChange(client, level, player);
}

// The world is left before the change was made: a choice is kept for the next world.
void DropClosetChange()
{
    const ClosetChange change = std::exchange(closetChange, {});
    if (!change.skin) return;
    if (change.ownSkin) ForgetClosetSkin();
    AnswerClosetRequest(change.serial, MyClientSkin::Result::Saved);
}

// Puts the kept choice (closetKept) on. False = it could not be made into a skin.
bool WearClosetSkin(ClientInstance& client, Level& level, Player& player, const char* when, uint32_t serial = 0)
{
    std::shared_ptr<Skin::Packet> skin;
    try { skin = NewClosetSkin(player, closetKept); }
    catch (...) { MyClientLog::Get().error("Closet: making the skin failed with an exception."); }
    if (!skin) { LogOwnCapeResult(closetKept, false); return false; }
    StartClosetChange(client, level, player, {std::move(skin), false, when, serial, {}});
    return true;
}

void TakeOffClosetSkin(ClientInstance& client, Level& level, Player& player, uint32_t serial)
{
    if (!Skin::Of(player)) { AnswerClosetRequest(serial, MyClientSkin::Result::Failed); return; }
    if (!closetOriginal)
    {
        ForgetClosetSkin();
        MyClientLog::Get().info("Closet: the Closet's skin is off (your own skin was already on in this world).");
        AnswerClosetRequest(serial, MyClientSkin::Result::Sent);
        return;
    }
    std::shared_ptr<Skin::Packet> skin;
    try { skin = NewSkinPacket(); } catch (...) {}
    if (!skin) { AnswerClosetRequest(serial, MyClientSkin::Result::Failed); return; }
    Skin::PacketSkin(*skin).mSkinImpl = closetOriginal;
    StartClosetChange(client, level, player, {std::move(skin), true, "", serial, {}});
}

// --- OriginX capes on the other OriginX users in your world (capes design 2026-11-12, CapeChannel.h) ------------
// Once a second: the XUIDs of the players in the player list go to the HUD, which asks the Worker which capes they
// wear; a player whose cape changed gets their own skin again with that cape, handed to this game's own skin packet
// handler only (HandleSkinLocally): nothing is sent to the server, so only you see it. Persona skins and skins of a
// size the Closet cannot hold are left as they are. The pictures are the HUD's (%LOCALAPPDATA%\MyClient\capes\<id>.rgba).
MyClientCapes::Channel capeChannel;
struct CapeApplyRecord {
    uint32_t cape;
    uint64_t lastSeenTick;
};
std::unordered_map<std::string, CapeApplyRecord> capesApplied;   // xuid -> cape put on in this world
const Level* capesLevel = nullptr;

const std::vector<uint8_t>* CapePicture(uint32_t id)
{
    static std::vector<uint8_t> pictures[static_cast<uint32_t>(MyClientSkin::Cape::Developer) + 1];
    if (id == 0 || !MyClientSkin::KnownCape(id)) return nullptr;
    auto& picture = pictures[id];
    if (picture.size() != MyClientSkin::CapeBytes) {
        wchar_t base[MAX_PATH]{};
        const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
        if (!n || n >= MAX_PATH) return nullptr;
        std::ifstream in(std::filesystem::path(base) / L"MyClient" / L"capes" / (std::to_wstring(id) + L".rgba"), std::ios::binary);
        std::vector<uint8_t> bytes(MyClientSkin::CapeBytes);
        if (!in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) return nullptr;
        picture = std::move(bytes);
    }
    return &picture;
}

bool PutCapeOn(Level& level, PlayerListEntry& entry, uint32_t cape)
{
    using PacketFactory = std::shared_ptr<Packet> (*)(int);
    static const auto createPacket = MyClientGame::ResolveFunction<PacketFactory>("?createPacket@MinecraftPackets@@SA?AV?$shared_ptr@VPacket@@@std@@W4MinecraftPacketIds@@@Z");
    const auto* picture = CapePicture(cape);
    if (!createPacket || !picture) return false;
    auto* owner = Skin::InListEntry(&entry).mSkinImpl.get();   // mSkin is held by value; its skin object may be null (checked)
    if (!owner) return false;
    Skin::Impl& old = owner->mObject;
    if (Skin::IsPersona(old)) return false;
    auto const& skin = reinterpret_cast<Skin::Image const&>(Skin::SkinImage(old));
    auto const& bytes = skin.mImageBytes;
    const uint32_t w = skin.mWidth, h = skin.mHeight;
    if (!MyClientCapes::UsableSkinSize(w, h)) return false;
    static std::vector<uint8_t> rgba;
    if (!MyClientSkin::ToRgba(static_cast<uint32_t>(skin.imageFormat), bytes.data(), bytes.size(), w, h, rgba) ||
        rgba.size() < static_cast<size_t>(w) * h * 4) return false;
    static MyClientSkin::Request request;   // ~1 MB: not on the stack
    std::memset(&request, 0, sizeof(request));
    request.width = w; request.height = h;
    const std::string& geometry = Skin::GeometryName(old);
    request.slim = geometry.find("Slim") != std::string::npos || geometry.find("slim") != std::string::npos;
    std::memcpy(request.rgba, rgba.data(), static_cast<size_t>(w) * h * 4);
    std::snprintf(request.name, sizeof(request.name), "OriginX cape");
    request.capeId = cape;
    std::memcpy(request.capeRgba, picture->data(), MyClientSkin::CapeBytes);
    const auto packet = std::reinterpret_pointer_cast<Skin::Packet>(createPacket(Skin::PlayerSkinPacketId));
    if (!packet) return false;
    const auto fresh = Skin::PacketSkin(*packet).mSkinImpl;
    if (!fresh || fresh == Skin::InListEntry(&entry).mSkinImpl) return false;
    char id[48];
    FillClosetSkin(fresh->mObject, old, true, request, id);
    Skin::PacketUuid(*packet) = FromListKey(MyClientGame::LevelRead::Uuid(entry));
    Skin::PacketNewName(*packet) = std::string{};
    Skin::PacketOldName(*packet) = std::string{};
    const auto uuid = MyClientGame::LevelRead::Uuid(entry);
    const bool handled = HandleSkinLocally(*packet); // this game only, never sendToServer
    // The handler can rebuild the player list: reacquire by UUID instead of retaining entry across it.
    const auto& list = MyClientGame::LevelRead::PlayerList(level);
    const auto applied = list.find(uuid);
    const auto object = applied != list.end() ? Skin::InListEntry(&applied->second).mSkinImpl : SkinObject{};
    NoteCapeRenderInput("other", object ? &object->mObject : nullptr);
    return handled;
}

void PublishOriginMarks(const OriginMarks::Table& table, uint64_t now)
{
    OriginMarks::Publish(table);
    static unsigned lastCount = 0;
    static uint64_t lastLog = 0;
    const auto alloc = OriginMarks::statMarkAlloc.load(std::memory_order_relaxed);
    const unsigned count = table.count + (table.self.tier != 0);
    if (count != lastCount || (count && now - lastLog >= 30000)) {
        MyClientLog::Get().info("Origin marks: marks={} alloc={}", count, alloc);
        lastCount = count; lastLog = now;
    }
}

// Cape HD diagnosis (TODO "マント高画質（案 2）"): 26.51's query.has_cape reads player+0xAB0 -> [0] -> +0xF8 (non-zero =
// has a cape). Logs that slot and its neighbours when they change (and every 30 s), so a 64x32 cape and a 128x64 one
// can be compared: whether the game keeps a cape object at all for the larger size. 26.51 only (offsets from its image).
#ifndef MYCLIENT_GAME_VERSION
#define MYCLIENT_GAME_VERSION "1.26.51"
#endif
void LogNativeCapeSlot(Player& player, uint64_t now)
{
    if (std::string_view(MYCLIENT_GAME_VERSION) != "1.26.51") return;
    static uint64_t lastLog = 0;
    static uintptr_t lastSlot[6]{};
    static bool lastOk = false;
    const auto* bytes = reinterpret_cast<const char*>(&player);
    uintptr_t holder = 0, object = 0, slot[6]{};
    bool ok = ReadableBytes(bytes + 0xAB0, 8);
    if (ok) { std::memcpy(&holder, bytes + 0xAB0, 8); ok = ReadableBytes(reinterpret_cast<const void*>(holder), 8); }
    if (ok) { std::memcpy(&object, reinterpret_cast<const void*>(holder), 8); ok = ReadableBytes(reinterpret_cast<const char*>(object) + 0xE8, 6 * 8); }
    if (ok) std::memcpy(slot, reinterpret_cast<const char*>(object) + 0xE8, sizeof slot);
    const bool changed = ok != lastOk || std::memcmp(slot, lastSlot, sizeof slot) != 0;
    if (!changed && now - lastLog < 30000) return;
    lastLog = now;
    lastOk = ok;
    std::memcpy(lastSlot, slot, sizeof slot);
    if (!ok) { MyClientLog::Get().info("Capes native slot: unreadable (holder={:#x} object={:#x})", holder, object); return; }
    // +0xF8 (has_cape) and, if it looks like a pointer, the first 4 qwords it points at.
    uintptr_t inner[4]{};
    const bool innerOk = slot[2] && ReadableBytes(reinterpret_cast<const void*>(slot[2]), sizeof inner);
    if (innerOk) std::memcpy(inner, reinterpret_cast<const void*>(slot[2]), sizeof inner);
    MyClientLog::Get().info("Capes native slot: +E8={:#x} +F0={:#x} +F8={:#x} (has_cape={}) +100={:#x} +108={:#x} +110={:#x} "
                            "[+F8]={} {:#x} {:#x} {:#x} {:#x} fill#={}",
                            slot[0], slot[1], slot[2], slot[2] != 0, slot[3], slot[4], slot[5],
                            innerOk ? "read" : "none", inner[0], inner[1], inner[2], inner[3], capeFillSerial.load());
}

void TickCapes(Level& level, Player& player)
{
    static uint64_t last = 0;
    const uint64_t now = GetTickCount64();
    if (now - last < 1000) return;
    last = now;
    LogNativeCapeSlot(player, now);
    if (capesLevel != &level) { capesApplied.clear(); capesLevel = &level; }
    const DWORD pid = GetCurrentProcessId();
    if (!capeChannel.Data() && !capeChannel.Open(pid, true)) { PublishOriginMarks({}, now); return; }
    auto& list = const_cast<MyClientGame::LevelRead::PlayerListMap&>(MyClientGame::LevelRead::PlayerList(level));
    const ListKeyType self = ListKey(PlayerUuid(player));
    std::string own;
    std::vector<PlayerListEntry*> others;
    for (auto& [uuid, entry] : list) {
        if (uuid == self) { own = MyClientGame::LevelRead::Xuid(entry); continue; }
        if (others.size() < MyClientCapes::MaxPlayers && !MyClientGame::LevelRead::Xuid(entry).empty()) others.push_back(&entry);
    }
    std::vector<uint32_t> wanted(others.size(), 0);
    if (!capeChannel.Lock()) { PublishOriginMarks({}, now); return; }
    auto& shared = *capeChannel.Data();
    OriginMarks::Table marks;
    if (!list.empty() && MyClientCapes::Valid(shared, pid) && MyClientCapes::AnswerFresh(shared.hudAt, now)) {
        const auto fill = [](OriginMarks::Row& row, std::string_view name, uint32_t tier) {
            if (!tier || tier > 7 || name.empty() || name.size() >= OriginMarks::NameMax) return false;
            std::memcpy(row.name, name.data(), name.size());
            row.tier = static_cast<uint8_t>(tier);
            return true;
        };
        if (!own.empty() && own == shared.ownXuid) fill(marks.self, MyClientGame::PartyNetwork::NameOf(player), shared.ownTier);
        if (shared.showMarks) {
            for (const auto* entry : others) {
                for (uint32_t i = 0; i < shared.count; ++i) {
                    if (MyClientGame::LevelRead::Xuid(*entry) != shared.xuids[i]) continue;
                    if (marks.count < OriginMarks::MaxUsers &&
                        fill(marks.rows[marks.count], MyClientGame::LevelRead::Name(*entry), shared.flags[i] & 15)) ++marks.count;
                    break;
                }
            }
        }
    }
    // The HUD's answers belong to the list as it was: read them before the list is written again.
    // Kept between ticks (review I6): a HUD answer stays good for AnswerKeepMs, so a slow HUD loop does not take every
    // cape off and put it back again.
    static std::unordered_map<std::string, uint32_t> answered;
    static uint64_t answeredAt = 0;
    if (MyClientCapes::Valid(shared, pid) && MyClientCapes::AnswerFresh(shared.hudAt, now) && shared.hudAt != answeredAt) {
        answeredAt = shared.hudAt;
        for (uint32_t i = 0; i < shared.count; ++i) answered[shared.xuids[i]] = shared.capes[i];
    }
    if (!MyClientCapes::AnswerFresh(answeredAt, now)) answered.clear();
    if (own != shared.ownXuid) shared.ownTier = 0;
    MyClientCapes::CopyXuid(shared.ownXuid, own);
    uint8_t reorderedFlags[MyClientCapes::MaxPlayers]{};
    if (MyClientCapes::Valid(shared, pid) && MyClientCapes::AnswerFresh(shared.hudAt, now)) {
        for (size_t j = 0; j < others.size(); ++j)
            for (uint32_t i = 0; i < shared.count; ++i)
                if (MyClientGame::LevelRead::Xuid(*others[j]) == shared.xuids[i]) { reorderedFlags[j] = shared.flags[i]; break; }
    }
    std::memcpy(shared.flags, reorderedFlags, sizeof shared.flags);
    shared.count = static_cast<uint32_t>(others.size());
    for (size_t i = 0; i < others.size(); ++i) {
        MyClientCapes::CopyXuid(shared.xuids[i], MyClientGame::LevelRead::Xuid(*others[i]));
        const auto it = answered.find(shared.xuids[i]);
        shared.capes[i] = it == answered.end() ? 0 : static_cast<uint8_t>(it->second);
        wanted[i] = shared.capes[i];
    }
    shared.dllAt = now;
    capeChannel.Unlock();
    PublishOriginMarks(marks, now);
    static uint64_t capeTick = 0; // only advance after a successful snapshot
    const uint64_t tick = ++capeTick;
    std::vector<uint32_t> applied(others.size(), 0);
    for (size_t i = 0; i < others.size(); ++i) {
        const auto it = capesApplied.find(MyClientGame::LevelRead::Xuid(*others[i]));
        if (it == capesApplied.end()) continue;
        auto& record = it->second;
        applied[i] = record.cape;
        static unsigned reuses = 0, reappearances = 0; // world tick only
        const bool afterGap = tick - record.lastSeenTick > 1;
        unsigned& samples = afterGap ? reappearances : reuses;
        if (wanted[i] && applied[i] == wanted[i] && samples < 3)
            MyClientLog::Get().info("Audit: cape apply record reused afterListGap={} count={}", afterGap, ++samples);
        record.lastSeenTick = tick;
    }
    for (size_t i : MyClientCapes::NeedsApply(wanted, applied)) {
        if (!wanted[i]) { capesApplied.erase(MyClientGame::LevelRead::Xuid(*others[i])); continue; }   // the server's skin comes back with their next skin change
        bool ok = false;
        try { ok = PutCapeOn(level, *others[i], wanted[i]); } catch (...) { ok = false; }
        capesApplied[MyClientGame::LevelRead::Xuid(*others[i])] = {wanted[i], tick};   // tried once per change, whatever the result
        MyClientLog::Get().info("Capes: other player's cape {} local handler {} (visual result unconfirmed)",
                               wanted[i], ok ? "accepted" : "failed (persona, unusual skin, or unavailable resources)");
    }
}

// After the texture packs were reloaded in a world your arms (first person) were drawn transparent (2026-11-03): the
// reload dropped the picture made from your skin and nothing asked for it again. Your skin is handed to the game's
// skin handler again, locally (nothing is sent to the server). The handler skips a skin the player already wears,
// so for that moment the player holds an empty skin object (the packet's own), then the handler or
// Player::updateSkin puts yours back and makes its picture again.
void RefreshOwnSkinLook(Level& level, Player& player)
{
    const ClosetThreadSample sample("refresh-own-skin");
    if (!loaded.load()) return;
    auto& log = MyClientLog::Get();
    try
    {
        using PacketFactory = std::shared_ptr<Packet> (*)(int);
        using UpdateSkinFn = void (*)(Player*, Skin::Ref const&, int);
        static const auto createPacket = MyClientGame::ResolveFunction<PacketFactory>("?createPacket@MinecraftPackets@@SA?AV?$shared_ptr@VPacket@@@std@@W4MinecraftPacketIds@@@Z");
        static const auto updateSkin = MyClientGame::ResolveFunction<UpdateSkinFn>("?updateSkin@Player@@QEAAXAEBVSerializedSkinRef@@H@Z");
        auto& ref = Skin::Of(player);
        if (!ref || !createPacket) return;
        const SkinObject current = ref->mSkinImpl;
        if (!current) return;
        std::shared_ptr<Skin::Packet> skinPacket;
        if (auto packet = createPacket(Skin::PlayerSkinPacketId))
            skinPacket = std::reinterpret_pointer_cast<Skin::Packet>(packet);
        if (!skinPacket) return;
        const SkinObject blank = Skin::PacketSkin(*skinPacket).mSkinImpl;
        if (!blank || blank == current) return;
        struct RestoreSkin {
            Player& player;
            SkinObject original;

            void Restore() noexcept {
                if (auto& skin = Skin::Of(player); skin && skin->mSkinImpl != original)
                    skin->mSkinImpl = original;
            }

            ~RestoreSkin() noexcept { Restore(); }
        } restoreSkin{player, current};
        ref->mSkinImpl = blank;
        Skin::PacketUuid(*skinPacket) = PlayerUuid(player);
        Skin::PacketSkin(*skinPacket).mSkinImpl = current;
        Skin::PacketNewName(*skinPacket) = std::string{};
        Skin::PacketOldName(*skinPacket) = std::string{};
        bool handled = false, viaUpdate = false;
        try { handled = HandleSkinLocally(*skinPacket); } catch (...) { handled = false; }
        const bool viaHandler = handled && ref && ref->mSkinImpl == current;
        if (!viaHandler && updateSkin)
        {
            try { updateSkin(&player, Skin::PacketSkin(*skinPacket), 0); } catch (...) {}
            viaUpdate = ref && ref->mSkinImpl == current;
        }
        restoreSkin.Restore();   // never leave the empty one on
        bool listed = false;
        try { listed = PutSkinInPlayerList(level, player, current); } catch (...) { listed = false; }
        SkinChangedForDolls();
        log.info("Texture packs: your skin was handed to the game again after the reload ({}{})",
                 viaHandler ? "by the skin handler" : viaUpdate ? "by Player::updateSkin" : "neither took it, put back as it was",
                 listed ? ", in the player list" : "");
    }
    catch (...)
    {
        log.warn("Texture packs: handing your skin to the game again failed with an exception.");
    }
}

// A new world (or a new player object): the Closet starts over there. Called before the request is looked at.
bool closetNativeSkinLogged = false;

void NoteClosetWorld(ClientInstance& client, Player& player)
{
    static const void* seen = nullptr;
    if (!closetNewWorld.exchange(false) && seen == &player) return;
    seen = &player;
    DropClosetChange();
    closetLooks.Left(GiveLookBack{client});
    closetNativeSkinLogged = false;
    firstNativeClosetSkin.store(nullptr);
    closetOriginal.reset();
    closetWorldSince = GetTickCount64();
    ResetClosetReapply();
    closetSentThisWorld = false;
    closetWaitingForList.store(false);
    std::lock_guard lock(closetWornMutex);
    closetWornObject.reset();
}

void WearRequestedSkin(ClientInstance& client, Level& level, Player& player)
{
    if (closetChange.skin) return; // one change at a time; the next one is taken when this one is made
    if (!LocalSkinListReady(level, player)) return; // leave the request pending until native registration exists
    static MyClientSkin::Request request;   // ~256 KB: not on the stack
    const DWORD pid = GetCurrentProcessId();
    if (!loaded.load() || !skinRequests.TakePending(pid, request)) return;
    const uint32_t serial = request.serial;
    const auto current = Skin::Of(player) ? Skin::Of(player)->mSkinImpl : SkinObject{};
    if (!PrepareClosetRequest(request, current ? &current->mObject : nullptr)) {
        LogOwnCapeResult(request, false);
        AnswerClosetRequest(serial, MyClientSkin::Result::Unsupported);
        return;
    }
    request.serial = serial;
    if (request.width == 0 && request.height == 0)
        TakeOffClosetSkin(client, level, player, serial);
    else if (MyClientSkin::UsableRequest(request)) {
        // The user's chosen source survives native menu/profile changes even if application must retry.
        KeepClosetSkin(request, MyClientLog::Get());
        if (!WearClosetSkin(client, level, player, "", serial)) AnswerClosetRequest(serial, MyClientSkin::Result::Saved);
    }
    else AnswerClosetRequest(serial, MyClientSkin::Result::Failed);
}

// Tells the server the skin your player wears now (the Closet's, put on locally in place of the account's).
void SendWornSkin(PacketSender* sender, Player& player)
{
    closetSentThisWorld = true;   // once per world, whatever happens
    try
    {
        using PacketFactory = std::shared_ptr<Packet> (*)(int);
        static const auto createPacket = MyClientGame::ResolveFunction<PacketFactory>("?createPacket@MinecraftPackets@@SA?AV?$shared_ptr@VPacket@@@std@@W4MinecraftPacketIds@@@Z");
        auto& ref = Skin::Of(player);
        if (!createPacket || !ref || !ref->mSkinImpl) return;
        std::shared_ptr<Skin::Packet> skinPacket;
        if (auto packet = createPacket(Skin::PlayerSkinPacketId)) skinPacket = std::reinterpret_pointer_cast<Skin::Packet>(packet);
        if (!skinPacket) return;
        Skin::PacketUuid(*skinPacket) = PlayerUuid(player);
        if (MyClientCapes::IsOriginXCape(Skin::CapeId(ref->mSkinImpl->mObject))) {
            // OriginX capes are for OriginX users only (review C1): the server gets the same skin with your own cape.
            const auto fresh = Skin::PacketSkin(*skinPacket).mSkinImpl;
            if (!fresh || fresh == ref->mSkinImpl || !closetHaveKept) return;
            static MyClientSkin::Request plain;
            std::memcpy(&plain, &closetKept, sizeof(plain));
            plain.capeId = 0;
            char id[48];
            FillClosetSkin(fresh->mObject, ref->mSkinImpl->mObject, true, plain, id);
        }
        else Skin::PacketSkin(*skinPacket).mSkinImpl = ref->mSkinImpl;
        Skin::PacketNewName(*skinPacket) = std::string(closetKept.name);
        Skin::PacketOldName(*skinPacket) = std::string{};
        if (MyClientCapes::IsOriginXCape(Skin::CapeId(Skin::PacketSkin(*skinPacket).mSkinImpl->mObject))) return;   // never to the server
        lastSentClosetPacket = skinPacket;
        MyClientGame::PartyNetwork::Send(sender, reinterpret_cast<Packet&>(*skinPacket));
        if (loaded.load()) MyClientLog::Get().info("Closet: \"{}\" sent to the server for this world.", closetKept.name);
    }
    catch (...)
    {
        if (loaded.load()) MyClientLog::Get().warn("Closet: sending the skin to the server failed with an exception.");
    }
}

// Puts the kept skin on again a few seconds into every world (the game sent the account's skin on joining), and
// tells in the log what the pause screen's doll was given.
void KeepClosetSkinOn(ClientInstance& client, Level& level, Player& player)
{
    if (!loaded.load()) return;
    static ULONGLONG dollLogAt = 0;
    static uint32_t dollLogged = 0, updatesLogged = 0;
    const ULONGLONG now = GetTickCount64();
    const uint32_t asked = closetDollAsked.load(std::memory_order_relaxed);
    const uint32_t updates = dollUpdates.load(std::memory_order_relaxed);
    if ((asked != dollLogged || (updates != updatesLogged && dollGeneration.load() > 1)) && now - dollLogAt >= 30000)
    {
        dollLogged = asked;
        updatesLogged = updates;
        dollLogAt = now;
        MyClientLog::Get().info("Closet: dolls updated {} frames, told your skin changed {} times ({} other contexts); "
                              "the doll asked for your skin {} times: given the Closet's {}, empty {}; "
                              "built with the Closet's picture {} times",
                              updates, dollDirtied.load(), dollOtherContexts.load(), asked, closetDollGiven.load(),
                              closetDollEmpty.load(), closetDollPictured.load());
    }
    // A native notification must not reset the same world's retry interval or attempt limit.
    if (closetReapplyWanted.exchange(false)) {
        if (!closetMismatchLogged) {
            closetMismatchLogged = true;
            const unsigned kind = closetMismatchKind.load(std::memory_order_relaxed);
            MyClientLog::Get().info("Closet: native skin differs from saved choice (generatedId={} capePresent={} wantedCape={}); bounded reapply queued",
                                   (kind & 1) != 0, (kind & 2) != 0, closetKept.capeId);
        }
    }
    if (!closetHaveKept || closetChange.skin) return;
    if (!clientPacketHandler.load(std::memory_order_relaxed)) return;   // the world's handler is not known yet
    auto& ref = Skin::Of(player);
    auto* wearing = ref ? ref->mSkinImpl.get() : nullptr;
    if (!wearing) return;
    if (!LocalSkinListReady(level, player)) {
        if (!closetWaitingForList.exchange(true))
            MyClientLog::Get().info("Closet: keeping the account skin until local player skin registration is ready");
        return;
    }
    if (closetWaitingForList.exchange(false))
        MyClientLog::Get().info("Closet: local player skin registration ready; applying the saved choice");
    if (closetEchoReapplyWanted.exchange(false)) {
        // Not limited by the reapply budget (each echo follows one send), but counted as a reapply so it is not sent.
        closetReapply.Tried(now);
        if (closetReapply.attempts < 2) closetReapply.attempts = 2;
        WearClosetSkin(client, level, player, " again after the server's cape-less copy");
        return;
    }
    if (MyClientSkin::MatchesSelection(Skin::Id(wearing->mObject), closetKeptId))
    {
        {
            std::lock_guard lock(closetWornMutex);
            if (!closetWornObject)
            {
                closetWornObject = ref->mSkinImpl;
                closetWornUuid = PlayerUuid(player);
                SkinChangedForDolls();
            }
        }
        // The current native instance already belongs to the saved choice; send once for this world if needed.
        if (!closetSentThisWorld) {
            auto* sender = MyClientGame::PartyNetwork::GetPacketSender(&client);
            if (MyClientGame::PartyNetwork::CanSend(sender)) SendWornSkin(sender, player);
        }
        return;
    }
    if (!closetReapply.CanTry(now)) {
        if (closetReapply.attempts >= 5 && !closetLimitLogged) {
            closetLimitLogged = true;
            MyClientLog::Get().warn("Closet: saved choice reapply stopped after 5 attempts in this world; choose again to retry");
        }
        return;
    }
    closetReapply.Tried(now);
    WearClosetSkin(client, level, player, closetReapply.attempts == 1 ? " again in this world" : " again in this world (it was taken off)");
}

void PublishTabList(const MyClientTabList::Shared& snapshot, bool known)
{
    tabListChannel.Publish(GetCurrentProcessId(), snapshot, known ? GetTickCount64() : 0);
}

namespace InventoryLayout = MyClientGame::InventoryLayout;
namespace Nbt = MyClientGame::Nbt;

void PublishShulkers(const MyClientShulker::Shared& snapshot, bool known)
{
    // at == 0 tells the HUD there is no trustworthy data.
    shulkerChannel.Publish(GetCurrentProcessId(), snapshot, known ? GetTickCount64() : 0);
}

// An entry's data value (NBT "Damage", a short), 0 when it has none: tipped arrows keep their potion there.
int EntryAux(Nbt::TagMap const& fields)
{
    auto const damage = fields.find("Damage");
    return damage != fields.end() && damage->second.Holds(Nbt::Type::Short) ? damage->second.Get<Nbt::ShortTag>().data : 0;
}

// Reads the stacks stored inside a shulker box item (NBT list "Items").
void ReadShulker(MyClientShulker::Collector& shulkers, ItemStack const& stack)
{
    if (!shulkers.Begin(MyClientGame::TypeNameOf(stack))) return;
    // LeviLamina exposes NBT as plain containers (no getList/getCompound helpers); read mTags directly.
    auto const* tag = Nbt::Of(InventoryLayout::UserData(stack));
    if (!tag) return;
    auto const items = tag->tags.find("Items");
    if (items == tag->tags.end() || !items->second.Holds(Nbt::Type::List)) return;
    int read = 0;
    for (auto const* entry : items->second.Get<Nbt::ListTag>().items)
    {
        if (read++ >= 27) break;
        if (!Nbt::Holds(entry, Nbt::Type::Compound)) continue;
        auto const& fields = Nbt::AsCompound(*entry).tags;
        auto const name = fields.find("Name");
        auto const count = fields.find("Count");
        if (name == fields.end() || count == fields.end()) continue;
        if (!name->second.Holds(Nbt::Type::String) || !count->second.Holds(Nbt::Type::Byte)) continue;
        const uint32_t n = static_cast<unsigned char>(count->second.Get<Nbt::ByteTag>().data);
        if (n > 0) shulkers.Add(MyClientShulker::ItemIconId(name->second.Get<Nbt::StringTag>().data, EntryAux(fields)), n);
    }
}

// --- Shulker hover popup ---------------------------------------------------------------------
// ContainerScreenController (inventory, chests, ...) reports the slot under the pointer. When that
// slot holds a shulker box its contents go to the HUD, which draws the popup at the mouse cursor.
// Hooks stay installed until process exit; `hoverOn` gates them while the mod is disabled.
MyClientShulker::HoverChannel hoverChannel;
HANDLE hoverWake = nullptr;   // MyClientCursorSprite::WakeEventName: set when a new box is hovered
std::mutex hoverMutex;
std::atomic<bool> hoverOn{false};
MyClientShulker::HoverBox hoverBox{};
bool hoverActive = false;
const void* hoverOwner = nullptr;   // the screen that reported the hover; compared, never dereferenced
std::string hoverCollection;        // the slot the last hover named (hoverMutex)
int hoverIndex = -1;
// Item Counter: the slot under the pointer, whatever it holds (hoverMutex).
std::string countCollection;
int countIndex = -1;
const void* countOwner = nullptr;
// Member function returning a reference: same x64 ABI as a free function taking `this` first.
using SlotItemFn = ItemStack const& (*)(ContainerScreenController const*, std::string const&, int);
SlotItemFn slotItem = nullptr;

// Hover popup: the stacks of a shulker box item by slot (NBT "Slot"), so the HUD can draw the box's grid.
// False when an entry cannot be trusted (the popup then stays hidden).
bool ReadShulkerSlots(MyClientShulker::HoverBox& box, ItemStack const& stack)
{
    box = {};
    MyClientShulker::CopyName(box.name, sizeof(box.name), MyClientGame::TypeNameOf(stack));
    auto const* tag = Nbt::Of(InventoryLayout::UserData(stack));
    if (!tag) return true;   // never filled: empty box
    auto const items = tag->tags.find("Items");
    if (items == tag->tags.end() || !items->second.Holds(Nbt::Type::List)) return true;
    for (auto const* entry : items->second.Get<Nbt::ListTag>().items)
    {
        if (!Nbt::Holds(entry, Nbt::Type::Compound)) continue;
        auto const& fields = Nbt::AsCompound(*entry).tags;
        auto const name = fields.find("Name");
        auto const count = fields.find("Count");
        auto const slot = fields.find("Slot");
        if (name == fields.end() || count == fields.end() || slot == fields.end()) continue;
        if (!name->second.Holds(Nbt::Type::String) || !count->second.Holds(Nbt::Type::Byte) || !slot->second.Holds(Nbt::Type::Byte)) continue;
        const uint32_t n = static_cast<unsigned char>(count->second.Get<Nbt::ByteTag>().data);
        const int at = static_cast<unsigned char>(slot->second.Get<Nbt::ByteTag>().data);
        // Enchanted: the stack's own tags hold a non-empty "ench" list (the glint in the popup).
        bool enchanted = false;
        if (auto const extra = fields.find("tag"); extra != fields.end() && extra->second.Holds(Nbt::Type::Compound))
        {
            auto const& own = extra->second.Get<Nbt::CompoundTag>().tags;
            auto const ench = own.find("ench");
            enchanted = ench != own.end() && ench->second.Holds(Nbt::Type::List) && !ench->second.Get<Nbt::ListTag>().items.empty();
        }
        if (!MyClientShulker::PutSlot(box, at, MyClientShulker::ItemIconId(name->second.Get<Nbt::StringTag>().data, EntryAux(fields)), n, enchanted)) return false;
    }
    return true;
}

uint32_t hoverGuiScale100 = 0;   // the game's GUI scale x100 when the popup was last filled, 0 = unknown (hoverMutex)

void PublishHover(uint64_t now)
{
    // The compositor puts the HUD's picture of this box at the cursor on every game frame (CursorSpriteChannel.h),
    // only while it is the box shown here. A new box only once the HUD can read it: a publish that missed the lock would
    // otherwise leave the HUD drawing the old box under a key the compositor no longer accepts. "None" always at once.
    const bool published = hoverChannel.Publish(GetCurrentProcessId(), hoverBox, hoverActive, hoverActive ? now : 0, hoverGuiScale100);
    if (!published && hoverActive) return;
    const uint64_t key = hoverActive ? MyClientCursorSprite::Key(&hoverBox, sizeof(hoverBox)) : 0;
    MyClientCompositor::SetCursorSpriteKey(key, hoverActive ? now : 0);
    // A new box: wake the HUD so it draws the picture now (not on every tick's re-publish of the same box).
    static uint64_t wokenFor = 0;
    if (key && key != wokenFor && hoverWake) SetEvent(hoverWake);
    wokenFor = key;
}

// The game's GUI scale (screen pixels per GUI pixel) x100, so the HUD draws the popup at the size of the game's
// own slots. 0 when it cannot be read or is out of range (the HUD then keeps its own size).
uint32_t GameGuiScale100()
{
    const auto client = MyClientGame::Client();
    if (!client) return 0;
    const auto gui = MyClientGame::JavaChatGui::Gui(*client);
    if (!gui.data) return 0;
    const float scale = InventoryLayout::Scale(*gui.data);
    return scale >= 1.0f && scale <= 10.0f ? static_cast<uint32_t>(scale * 100.0f + 0.5f) : 0;
}

void OnSlotHovered(ContainerScreenController const* screen, std::string const& collection, int index)
{
    MyClientShulker::HoverBox box{};
    bool found = false;
    if (slotItem && index >= 0)
    {
        auto const& stack = slotItem(screen, collection, index);
        if (InventoryLayout::Count(stack) && MyClientShulker::IsShulkerBox(MyClientGame::TypeNameOf(stack)))
        {
            found = ReadShulkerSlots(box, stack);
            // test125 (author, 26.62.1): the popup did not show for the first hovers. The first few say why.
            static std::atomic<int> told{0};
            if (told.fetch_add(1) < 12)
                MyClientLog::Get().info("Shulker hover: {} read={} used={} userData={} guiScale={} wanted={} at={}ms",
                    MyClientGame::TypeNameOf(stack), found, box.used, InventoryLayout::UserData(stack) != nullptr, GameGuiScale100(),
                    MyClientGame::ShulkerHoverWanted(), GetTickCount64() % 100000);
        }
    }
    const uint32_t guiScale = found ? GameGuiScale100() : 0;
    std::lock_guard guard(hoverMutex);
    hoverGuiScale100 = guiScale;
    hoverActive = found;
    hoverBox = found ? box : MyClientShulker::HoverBox{};
    hoverOwner = screen;
    hoverCollection = collection;
    hoverIndex = index;
    countCollection = collection;
    countIndex = index;
    countOwner = screen;
    PublishHover(GetTickCount64());
}

void OnSlotUnhovered(ContainerScreenController const* screen, std::string const& collection, int index)
{
    std::lock_guard guard(hoverMutex);
    // 2026-11-29 (author, 26.62.1): the popup sometimes did not react. Moving straight to the next slot may report
    // that slot's hover before the old slot's unhover, which ended the new popup; only the shown slot's unhover counts.
    if (!MyClientShulker::UnhoverEnds(hoverCollection, hoverIndex, collection, index)) {
        static std::atomic<int> told{0};
        if (hoverActive && told.fetch_add(1) < 6)
            MyClientLog::Get().info("Shulker hover: unhover of {}#{} after the hover of {}#{} kept the popup", collection, index,
                                    hoverCollection, hoverIndex);
        return;
    }
    if (countOwner == screen) { countIndex = -1; countOwner = nullptr; }
    if (hoverOwner != screen) return;
    hoverActive = false;
    hoverBox = {};
    PublishHover(0);
}

// Keeps the popup alive while its screen is open. A closed screen stops ticking, so the HUD drops
// the popup after HoverStaleMs even when no "unhovered" call arrives.
void OnScreenTick(ContainerScreenController const* screen)
{
    std::lock_guard guard(hoverMutex);
    if (hoverActive && hoverOwner == screen) PublishHover(GetTickCount64());
}

// The HUD draws its own popup over a hovered shulker box: the game's tooltip (which also lists the contents)
// is hidden for that slot so the two do not overlap. Other items keep their tooltip.
bool itemCountShown = false;          // the Item Counter popup is up (hoverMutex)
const void* itemCountScreen = nullptr;

const void* tooltipHiddenOn = nullptr;   // the screen whose tooltip we switched off (hoverMutex); compared only
void HideGameTooltip(ContainerScreenController* screen)
{
    if (!screen) return;
    std::lock_guard guard(hoverMutex);
    const bool hide = (MyClientGame::ShulkerHoverWanted() && hoverActive && hoverOwner == screen) ||
                      (itemCountShown && itemCountScreen == screen);   // Item Counter's popup replaces it too
    // 2026-11-29 (author, 26.62.1): once a preview had shown, no other item showed its tooltip: the game does not
    // switch it back on by itself, so we do, once our popup is gone.
    switch (MyClientShulker::TooltipAction(hide, tooltipHiddenOn == screen)) {
    case MyClientShulker::Tooltip::Hide: InventoryLayout::SetShowHoverText(*screen, false); tooltipHiddenOn = screen; break;
    case MyClientShulker::Tooltip::Restore: InventoryLayout::SetShowHoverText(*screen, true); tooltipHiddenOn = nullptr; break;
    case MyClientShulker::Tooltip::Leave: break;
    }
}

// --- Inventory HUD ----------------------------------------------------------------------------
// The three rows of the own inventory, written on every world tick while the HUD has the module on.
MyClientInventoryHud::Channel inventoryHudChannel;

void PublishInventoryHud(const Inventory& inventory, int size)
{
    namespace Hud = MyClientInventoryHud;
    const uint64_t now = GetTickCount64();
    if (!inventoryHudChannel.IsOpen() || !inventoryHudChannel.IsWanted(GetCurrentProcessId(), now)) return;
    Hud::Slot slots[Hud::Slots]{};
    for (int i = 0; i < Hud::Slots && Hud::InventorySlot(i) < size; ++i)
    {
        const ItemStack& stack = InventoryLayout::StackAt(inventory, Hud::InventorySlot(i));
        const auto count = InventoryLayout::Count(stack);
        const Item* item = count ? InventoryLayout::ItemOf(stack) : nullptr;
        if (!item) continue;
        const int wears = InventoryLayout::MaxDamage(*item);
        slots[i] = Hud::MakeSlot(MyClientGame::TypeNameOf(stack), InventoryLayout::Aux(stack), count, MyClientGame::IsEnchanted(stack),
                                 wears > 0 ? MyClientGame::DamageOf(stack) : 0, wears);
    }
    inventoryHudChannel.Publish(slots, now);
}

// --- Item Counter -----------------------------------------------------------------------------
// While Alt is held over a slot (and the HUD has the feature on), the item there is counted in the inventory,
// inside shulker boxes (in the inventory and in the open container) and in the open container itself.
// The open container's items come from the player's ContainerManagerModel: its models whose name is not one of
// the player's own (ItemCountChannel.h IsOpenContainerModel). The names are logged once each, to check them.
MyClientItemCount::Channel itemCountChannel;
uint64_t itemCountAt = 0;

uint64_t CountInShulker(ItemStack const& stack, std::string const& type)
{
    auto const* tag = Nbt::Of(InventoryLayout::UserData(stack));
    if (!tag) return 0;
    auto const items = tag->tags.find("Items");
    if (items == tag->tags.end() || !items->second.Holds(Nbt::Type::List)) return 0;
    uint64_t total = 0;
    int read = 0;
    for (auto const* entry : items->second.Get<Nbt::ListTag>().items)
    {
        if (read++ >= 64) break;
        if (!Nbt::Holds(entry, Nbt::Type::Compound)) continue;
        auto const& fields = Nbt::AsCompound(*entry).tags;
        auto const name = fields.find("Name");
        auto const count = fields.find("Count");
        if (name == fields.end() || count == fields.end()) continue;
        if (!name->second.Holds(Nbt::Type::String) || !count->second.Holds(Nbt::Type::Byte)) continue;
        if (name->second.Get<Nbt::StringTag>().data != type) continue;
        total += static_cast<unsigned char>(count->second.Get<Nbt::ByteTag>().data);
    }
    return total;
}

// Schematic's list of materials: every stack, and what is in shulker boxes.
void AddCarried(ItemStack const& stack, MyClientSchematic::Materials::Carried& carried)
{
    if (!InventoryLayout::Count(stack) || !InventoryLayout::ItemOf(stack)) return;
    const std::string type = MyClientGame::TypeNameOf(stack);
    carried.Add(type, InventoryLayout::Count(stack));
    if (!MyClientShulker::IsShulkerBox(type)) return;
    auto const* tag = Nbt::Of(InventoryLayout::UserData(stack));
    if (!tag) return;
    auto const items = tag->tags.find("Items");
    if (items == tag->tags.end() || !items->second.Holds(Nbt::Type::List)) return;
    int read = 0;
    for (auto const* entry : items->second.Get<Nbt::ListTag>().items)
    {
        if (read++ >= 64) break;
        if (!Nbt::Holds(entry, Nbt::Type::Compound)) continue;
        auto const& fields = Nbt::AsCompound(*entry).tags;
        auto const name = fields.find("Name");
        auto const count = fields.find("Count");
        if (name == fields.end() || count == fields.end()) continue;
        if (!name->second.Holds(Nbt::Type::String) || !count->second.Holds(Nbt::Type::Byte)) continue;
        carried.Add(name->second.Get<Nbt::StringTag>().data, static_cast<unsigned char>(count->second.Get<Nbt::ByteTag>().data));
    }
}

void AddCounted(ItemStack const& stack, std::string const& type, uint64_t& direct, uint64_t& inShulkers)
{
    const uint32_t count = InventoryLayout::Count(stack);
    if (!count) return;
    const std::string name = MyClientGame::TypeNameOf(stack);
    if (name == type) direct += count;
    if (name != type && MyClientShulker::IsShulkerBox(name)) inShulkers += CountInShulker(stack, type);
}

// The open container's stacks. False = no container model (only the inventory is open).
bool CountOpenContainer(Player& player, std::string const& type, MyClientItemCount::Counts& counts, std::string& seen)
{
    const auto& manager = InventoryLayout::ManagerOf(player);
    if (!manager) return false;
    bool any = false;
    for (auto const& [name, model] : InventoryLayout::ModelsOf(*manager))
    {
        if (!model) continue;
        const int size = InventoryLayout::Size(*model);
        if (seen.size() < 400) seen += name + "(" + std::to_string(size) + ") ";
        if (!MyClientItemCount::IsOpenContainerModel(name) || size <= 0 || size > 256) continue;
        any = true;
        for (int i = 0; i < size; ++i) AddCounted(InventoryLayout::StackAt(*model, i), type, counts.container, counts.shulkers);
    }
    return any;
}

void TickItemCount(ContainerScreenController const* screen)
{
    if (!itemCountChannel.IsOpen() || !slotItem) return;
    const DWORD pid = GetCurrentProcessId();
    const uint64_t now = GetTickCount64();
    std::string collection;
    int index = -1;
    {
        std::lock_guard guard(hoverMutex);
        if (countOwner == screen) { collection = countCollection; index = countIndex; }
    }
    const auto hide = [&] {
        std::lock_guard guard(hoverMutex);
        if (itemCountShown) { itemCountChannel.Hide(pid); itemCountShown = false; itemCountScreen = nullptr; }
    };
    if (index < 0) { std::lock_guard guard(hoverMutex); if (itemCountScreen == screen) { itemCountChannel.Hide(pid); itemCountShown = false; itemCountScreen = nullptr; } return; }
    if ((GetAsyncKeyState(VK_MENU) & 0x8000) == 0 || !itemCountChannel.Wanted(pid, now)) { hide(); return; }
    if (now - itemCountAt < 100) return;   // counted a moment ago (the popup stays fresh for StaleMs)
    itemCountAt = now;
    auto const& stack = slotItem(screen, collection, index);
    if (!InventoryLayout::Count(stack)) { hide(); return; }
    const auto client = MyClientGame::Client();
    auto* player = client ? LocalPlayerOf(*client) : nullptr;
    if (!player) { hide(); return; }
    const std::string type = MyClientGame::TypeNameOf(stack);
    MyClientItemCount::Counts counts;
    Inventory* inventory = MyClientGame::InventoryOf(*player);
    if (!inventory) { hide(); return; }
    const int slots = InventoryLayout::Size(*inventory);
    if (slots > 0 && slots <= 256)
        for (int slot = 0; slot < slots; ++slot) AddCounted(InventoryLayout::StackAt(*inventory, slot), type, counts.inventory, counts.shulkers);
    if (ItemStack const* offhand = MyClientGame::OffhandOf(AsActor(*player)))
        AddCounted(*offhand, type, counts.inventory, counts.shulkers);
    std::string seen;
    const bool container = CountOpenContainer(*player, type, counts, seen);
    // ItemStackBase::getName / getMaxStackSize are not in LeviLamina's import library: use the Item's
    // virtual buildDescriptionName and its mMaxStackSize field instead.
    Item const* item = InventoryLayout::ItemOf(stack);
    std::string name = item ? InventoryLayout::Description(*item, stack) : std::string{};   // virtual
    if (name.empty()) name = std::string(MyClientShulker::StripNamespace(type));
    const int maxStack = item ? static_cast<int>(InventoryLayout::MaxStackSize(*item)) : 64;
    itemCountChannel.Publish(pid, type, name, counts, maxStack, container, now);
    {
        std::lock_guard guard(hoverMutex);
        itemCountShown = true;
        itemCountScreen = screen;
    }
    // Once per item kind and screen (at most 30 lines): what was counted, and the container models' names.
    static const void* loggedScreen = nullptr;
    static std::string loggedType;
    static int logged = 0;
    if ((loggedScreen != screen || loggedType != type) && logged < 30)
    {
        loggedScreen = screen; loggedType = type; ++logged;
        MyClientLog::Get().info(
            "Item Counter: {} '{}' inventory={} shulkers={} container={} (open container={}, max stack {}); container models: {}",
            type, name, counts.inventory, counts.shulkers, counts.container, container, maxStack, seen);
    }
}

void ClearHover()
{
    std::lock_guard guard(hoverMutex);
    hoverActive = false;
    hoverBox = {};
    hoverOwner = nullptr;
    hoverCollection.clear();
    hoverIndex = -1;
    PublishHover(0);
}

MYCLIENT_STATIC_HOOK(SlotHoveredHook, MyClientHook::Priority::Normal,
                      MyClientGame::Symbols::SlotHovered(), ui::ViewRequest, ContainerScreenController* screen, std::string const& collectionName, int index)
{ MYCLIENT_HOOK_TIME;
    const auto result = origin(screen, collectionName, index);
    if (hoverOn.load(std::memory_order_relaxed))
        try {
            MyClientProfile::Scope prof(MyClientProfile::Screen);
            OnSlotHovered(screen, collectionName, index);
            TickItemCount(screen);
            HideGameTooltip(screen);
        } catch (...) {}
    return result;
}

MYCLIENT_STATIC_HOOK(SlotUnhoveredHook, MyClientHook::Priority::Normal,
                      MyClientGame::Symbols::SlotUnhovered(), ui::ViewRequest, ContainerScreenController* screen, std::string const& collectionName, int index)
{ MYCLIENT_HOOK_TIME;
    const auto result = origin(screen, collectionName, index);
    if (hoverOn.load(std::memory_order_relaxed))
        try { OnSlotUnhovered(screen, collectionName, index); } catch (...) {}
    return result;
}

MYCLIENT_STATIC_HOOK(ScreenTickHook, MyClientHook::Priority::Normal,
                      MyClientGame::Symbols::ScreenTick(), ui::DirtyFlag, ContainerScreenController* screen)
{ MYCLIENT_HOOK_TIME;
    const auto result = origin(screen);
    if (hoverOn.load(std::memory_order_relaxed))
        try {
            MyClientProfile::Scope prof(MyClientProfile::Screen);
            OnScreenTick(screen);
            TickItemCount(screen);
            HideGameTooltip(screen);   // after the game's tick, which may switch its tooltip back on
        } catch (...) {}
    return result;
}

// Returns false when the popup cannot work in this game build (the reason is logged).
bool EnableShulkerHover(MyClientLog::Logger& log)
{
    static bool hovered = false, unhovered = false, ticked = false;
    if (!hoverChannel.Data() && !hoverChannel.Open(GetCurrentProcessId(), true))
    {
        log.warn("Shulker hover popup unavailable: shared memory could not be created (Windows error {}).", GetLastError());
        return false;
    }
    if (!hoverWake)   // optional: without it the HUD notices the box on its next pass
        hoverWake = CreateEventW(nullptr, FALSE, FALSE, MyClientCursorSprite::WakeEventName(GetCurrentProcessId()).c_str());
    if (!slotItem) slotItem = reinterpret_cast<SlotItemFn>(MyClientGame::Symbols::SlotItem());
    if (!slotItem)
    {
        log.warn("Shulker hover popup unavailable: ContainerScreenController::_getItemStack not found.");
        return false;
    }
    // Manual registration checks errors; the macro's automatic-use counter is unused here.
    (void)SlotHoveredHook::_AutoHookCount; (void)SlotUnhoveredHook::_AutoHookCount; (void)ScreenTickHook::_AutoHookCount;
    if (!hovered) hovered = MyClientGame::Symbols::SlotHovered() && SlotHoveredHook::hook() == 0;
    if (!unhovered) unhovered = MyClientGame::Symbols::SlotUnhovered() && SlotUnhoveredHook::hook() == 0;
    if (!ticked) ticked = MyClientGame::Symbols::ScreenTick() && ScreenTickHook::hook() == 0;
    if (!hovered)
    {
        log.warn("Shulker hover popup unavailable: ContainerScreenController::_onContainerSlotHovered hook failed.");
        return false;
    }
    if (!unhovered) log.warn("Shulker hover popup: unhover hook failed; the popup closes only by timeout.");
    if (!ticked) log.warn("Shulker hover popup: screen tick hook failed; each hover shows for {} ms only.", MyClientShulker::HoverStaleMs);
    hoverOn.store(true);
    log.info("Shulker hover popup ready.");
    return true;
}

void PublishResources(const MyClientResources::Counts& counts, bool known)
{
    // at == 0 tells the HUD there is no trustworthy data (it shows ---).
    resourceChannel.Publish(GetCurrentProcessId(), counts, known ? GetTickCount64() : 0);
}

MyClientMap::Channel mapChannel;
MyClientMap::Shared mapState{};
Level* mapLevel = nullptr;
std::string mapWorldIdentity,mapServerIdentity;
size_t mapCursor = 0;
void ClearMap() {
    mapState = {}; mapLevel = nullptr; mapCursor = 0; mapWorldIdentity.clear();mapServerIdentity.clear();
    if (mapChannel.Data() && mapChannel.Lock()) {
        mapChannel.Data()->at = 0; mapChannel.Data()->mobCount = 0;
        mapChannel.Data()->locality = 0; mapChannel.Data()->realm = 0;
        mapChannel.Unlock();
    }
}
// The game's save folders (...\games\com.mojang\minecraftWorlds) on this PC.
std::vector<std::filesystem::path> WorldFolders() {
    namespace fs = std::filesystem;
    std::vector<fs::path> roots; std::error_code ec;
    if (const wchar_t* appData = _wgetenv(L"APPDATA"))
        for (fs::directory_iterator it(fs::path(appData) / L"Minecraft Bedrock" / L"Users", ec), end; !ec && it != end; it.increment(ec))
            roots.push_back(it->path() / L"games" / L"com.mojang" / L"minecraftWorlds");
    if (const wchar_t* local = _wgetenv(L"LOCALAPPDATA"))
        roots.push_back(fs::path(local) / L"Packages" / L"Microsoft.MinecraftUWP_8wekyb3d8bbwe" / L"LocalState" / L"games" / L"com.mojang" / L"minecraftWorlds");
    return roots;
}

// A save folder on this PC for this world: by its id when the game gives one, else by its name (levelname.txt).
// Only asked when the game says it is not on a server or a Realm, so a server never matches by its name.
bool LocalWorldOnThisPc(const std::string& id, const std::string& name) {
    static std::string checkedKey; static bool checked = false;
    const std::string key = id + "\n" + name;
    if (key == checkedKey) return checked;
    namespace fs = std::filesystem;
    bool byId = false, byName = false; int scanned = 0;
    for (auto const& root : WorldFolders()) {
        std::error_code ec;
        if (MyClientMap::ValidLevelId(id) && fs::exists(root / fs::path(id) / L"level.dat", ec) && !ec) { byId = true; break; }
        if (name.empty()) continue;
        for (fs::directory_iterator it(root, ec), end; !ec && it != end && scanned < 500 && !byName; it.increment(ec), ++scanned) {
            std::ifstream in(it->path() / L"levelname.txt", std::ios::binary);
            std::string line; if (in && std::getline(in, line)) {
                while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
                byName = line == name;
            }
        }
    }
    checkedKey = key; checked = byId || byName;
    MyClientLog::Get().info("Minimap: own-world check id='{}' byId={} byName={} (scanned {} folders)", id, byId, byName, scanned);
    return checked;
}

// Minimap faces (MapFaces.h): another player's face from their skin, cached by the skin's full id. False for a
// persona skin, no skin yet or a picture that is not a classic skin: the HUD keeps the white dot.
MyClientMapFaces::Channel mapFacesChannel;
bool PlayerFace(Player& other, uint32_t out[MyClientMapFaces::Side * MyClientMapFaces::Side]) {
    struct Cached { bool ok = false; std::array<uint32_t, MyClientMapFaces::Side * MyClientMapFaces::Side> pixels{}; };
    static std::unordered_map<std::string, Cached> cache;
    try {
        auto const& ref = Skin::Of(other);
        auto const* owner = ref ? reinterpret_cast<std::shared_ptr<Skin::Wrapper> const&>(ref->mSkinImpl).get() : nullptr;
        if (!owner) return false;
        const std::string key = Skin::FullId(owner->mObject);
        if (key.empty()) return false;
        auto found = cache.find(key);
        if (found == cache.end()) {
            if (cache.size() >= 64) cache.clear();
            Cached cached;
            auto const& image = reinterpret_cast<Skin::Image const&>(Skin::SkinImage(owner->mObject));
            std::vector<uint8_t> rgba;
            if (MyClientSkin::ClassicLayout(Skin::IsPersona(owner->mObject), Skin::GeometryName(owner->mObject), Skin::ResourcePatch(owner->mObject)) &&
                MyClientSkin::ToRgba(static_cast<uint32_t>(image.imageFormat), image.mImageBytes.data(), image.mImageBytes.size(),
                                     image.mWidth, image.mHeight, rgba))
                cached.ok = MyClientMapFaces::ExtractFace(rgba.data(), image.mWidth, image.mHeight, cached.pixels.data());
            found = cache.emplace(key, cached).first;
        }
        if (!found->second.ok) return false;
        std::memcpy(out, found->second.pixels.data(), sizeof(found->second.pixels));
        return true;
    } catch (...) { return false; }
}

void SampleMap(ClientInstance& client, Level& level, Player& player) {
    using namespace MyClientMap;
    namespace Map = MyClientGame::WorldMap;
    if (!mapChannel.Data() && !mapChannel.Open(GetCurrentProcessId(), true)) return;
    bool want = false, mobs = false;
    if (!mapChannel.Lock()) return;
    auto* shared = mapChannel.Data();
    if (Valid(*shared, GetCurrentProcessId()) && Fresh(shared->hudAt, GetTickCount64())) {
        want = shared->wantMap != 0; mobs = shared->wantMobs != 0;
    }
    mapChannel.Unlock();
    if (!want) { ClearMap(); return; }
    using RegionFn = BlockSource* (*)(const Actor*);
    static const auto getRegion = MyClientGame::ResolveFunction<RegionFn>(MyClientGame::Symbols::DimensionBlockSource);
    auto* region = getRegion ? getRegion(&AsActor(player)) : Map::ClientRegion(client);
    if (!region) { ClearMap(); return; }
    Map::Position at{};
    int dimension = 0;
    if (!Map::ActorPosition(AsActor(player), at) || !Map::DimensionOf(*region, dimension) ||
        !std::isfinite(at.x) || !std::isfinite(at.z) || !std::isfinite(at.y) ||
        std::abs(at.x) > 30000000 || std::abs(at.z) > 30000000) { ClearMap(); return; }
    std::string levelId; try { levelId = Map::LevelId(level); } catch (...) { levelId.clear(); }
    const std::string levelName = Map::LevelName(level);
    const std::string world = MyClientMap::WorldIdentity(levelName, levelId, sizeof(mapState.world));
    // Recheck eligibility each tick: never carry a previous server's permission through a transition.
    uint32_t locality = 0; bool realm = false; std::string host;
    try { locality = MyClientGame::MapConnectionLocality(); } catch (...) { locality = 0; }
    try { realm = MyClientGame::isInRealm(client); } catch (...) { realm = false; }
    try { uint32_t port = 0, transport = 0; MyClientGame::CurrentServer(host, port, transport); } catch (...) { host.clear(); }
    {
        static std::string lastDecision;
        const std::string decision = "locality=" + std::to_string(locality) + " host='" + host + "' realm=" + std::to_string(realm) +
                                     " levelId='" + levelId + "'";
        if (decision != lastDecision) { lastDecision = decision; MyClientLog::Get().info("Minimap: connection {}", decision); }
    }
    // Unknown connection, no server address, the game says it is not on a server or a Realm, and this world's
    // save folder is on this PC => the player's own world.
    if (locality == 0 && host.empty() && !realm) {
        bool inServer = true;
        try { inServer = Map::InServer(client); } catch (...) { inServer = true; }
        static int loggedServer = -1;
        if (loggedServer != int(inServer)) { loggedServer = int(inServer); MyClientLog::Get().info("Minimap: game says in a server={}", inServer); }
        if (!inServer && LocalWorldOnThisPc(levelId, levelName)) locality = 1;
    }
    if (mapLevel != &level || mapState.dimension != dimension || world != mapWorldIdentity || host != mapServerIdentity) {
        mapState = {}; mapCursor = 0; mapLevel = &level;mapWorldIdentity=world;mapServerIdentity=host;
        CopyText(mapState.world, sizeof(mapState.world), world);
        CopyText(mapState.server, sizeof(mapState.server), host);
        mapState.originX = int(std::floor(at.x)) - Window/2;
        mapState.originZ = int(std::floor(at.z)) - Window/2;
    }
    int ox = int(std::floor(at.x)) - Window/2, oz = int(std::floor(at.z)) - Window/2;
    Shift(mapState, ox-mapState.originX, oz-mapState.originZ);
    mapState.originX=ox; mapState.originZ=oz; mapState.dimension=dimension;
    mapState.x=at.x;mapState.y=at.y;mapState.z=at.z;mapState.yaw=Map::ActorYaw(AsActor(player));
    mapState.locality=locality;mapState.realm=realm?1u:0u;mapState.mobCount=0;
    const int minHeight=Map::MinimumHeight(*region);
    // Map stage 3: each cell's biome by the game's name (BiomeTable.h). Cached per Biome object; looked up so a
    // game build without it only leaves the Biomes view empty.
    using MapBiomeFn = Biome const* (*)(BlockSource const*, World::BlockPos const*);
    static const auto mapBiome = MyClientGame::ResolveFunction<MapBiomeFn>(MyClientGame::Symbols::Biome);
    static bool biomeReported = false;
    if (!biomeReported) { biomeReported = true; if (!mapBiome) MyClientLog::Get().warn("Minimap: biome read failed (no Biome function)"); }
    static std::unordered_map<const Biome*, uint8_t> biomeIndex;
    static const Level* biomeLevel = nullptr;   // the game's Biome objects belong to the level
    if (biomeLevel != &level) { biomeIndex.clear(); biomeLevel = &level; }
    auto biomeAt = [&](int bx, int by, int bz) -> uint8_t {
        if (!mapBiome) return 0;
        try {
            const World::BlockPos pos{bx, by, bz};
            const Biome* b = mapBiome(region, &pos);
            if (!b) return 0;
            auto it = biomeIndex.find(b);
            if (it != biomeIndex.end()) return it->second;
            const std::string name = Map::BiomeName(*b);
            const uint8_t n = MyClientMap::BiomeIndex(name);
            if (n == MyClientMap::BiomeUnknown) MyClientLog::Get().info("Biomes: unknown biome '{}'", name);
            if (biomeIndex.size() < 1024) biomeIndex.emplace(b, n);
            return n;
        } catch (...) { return 0; }
    };
    // Each block type's id and map colour, read once (both checked: 26.70.3 moved BlockType's fields). Where the
    // layout table has no colour offset (0), it is found from known blocks (MapColorFinder.h); until then only the
    // fallback colours by name are drawn.
    struct TypeInfo { std::string name; Map::Color color; uint16_t block = 0; };   // block: BlockTable.h
    static std::unordered_map<const BlockType*, TypeInfo> typeInfo;
    static const Level* typeLevel = nullptr;
    static MyClientGame::MapColorFinder::Finder colorFinder;
    static int colorSearches = 0;
    if (typeLevel != &level) { typeInfo.clear(); typeLevel = &level; }
    const unsigned fixedColor = Map::Layout::BlockColor[MyClientGame::ClientLayout::VersionIndex];
    auto infoOf = [&](const BlockType* type) -> const TypeInfo& {
        auto it = typeInfo.find(type);
        if (it != typeInfo.end()) return it->second;
        TypeInfo info{MyClientGame::TypeNameOf(*type), Map::Color{0, 0, 0, 0}};
        info.block = MyClientMap::BlockIndex(info.name);
        const auto* bytes = reinterpret_cast<const std::byte*>(type);
        if (fixedColor) info.color = Map::MapColor(*type);
        else if (MyClientGame::ReadableMemory(bytes, MyClientGame::MapColorFinder::kTo)) {
            int at = colorFinder.Found();
            if (at < 0 && MyClientGame::MapColorFinder::RefOf(info.name)) {
                at = colorFinder.Feed(info.name, bytes);
                if (at >= 0) {
                    MyClientLog::Get().info("Minimap: BlockType map colour at {:#x} (found from '{}').", at, info.name);
                    typeInfo.clear();   // the types read before have no colour yet
                } else if (++colorSearches <= 8)
                    MyClientLog::Get().info("Minimap: map colour not settled by '{}' ({} candidates).", info.name, colorFinder.Candidates());
            }
            if (at >= 0) std::memcpy(&info.color, bytes + at, sizeof info.color);
        }
        if (typeInfo.size() > 4096) typeInfo.clear();
        return typeInfo.emplace(type, std::move(info)).first->second;
    };
    for(int n=0;n<768;++n) {
        const size_t i=mapCursor++ % (Window*Window);
        mapState.biomes[i]=0;mapState.blocks[i]=0;mapState.under[i]=0;
        const int x=ox+int(i%Window),z=oz+int(i/Window);
        int y=Map::AboveTopSolidBlock(*region,x,z);
        if(y<=minHeight) {mapState.cells[i]=0;continue;}
        if(dimension==1) {
            y=int(std::floor(at.y))-1; bool found=false;
            for(int down=0;down<64 && y>minHeight;++down,--y) {
                const auto* type=Map::BlockTypeOf(Map::BlockAt(*region,World::GamePos({x,y,z})));
                if(type && infoOf(type).color.a>0) {found=true;break;}
            }
            if(!found){mapState.cells[i]=0;continue;}
        } else --y;
        // The block's map colour, or a fixed one by name for blocks the biome tints (grass, leaves, water...); 0: none.
        auto colourOf=[&](const BlockType* type)->uint32_t {
            if(!type) return 0;
            const auto& typeData=infoOf(type);
            const auto color=typeData.color;
            auto byte=[](float v){return uint32_t(std::clamp(v,0.f,1.f)*255.f);};
            uint32_t rgb=(byte(color.r)<<16)|(byte(color.g)<<8)|byte(color.b);
            if(color.a>0 && rgb!=0) return rgb;
            const std::string& name=typeData.name;
            rgb=MyClientMap::FallbackColor(name);
            static std::set<std::string> logged;
            if(logged.size()<16 && logged.insert(name).second)
                MyClientLog::Get().info("Minimap: '{}' has no map colour (a={:.2f}); fallback {:06x}", name, color.a, rgb);
            return rgb;
        };
        // Blocks with no colour (glass, lanterns...) are looked through, as the game's map does. Before, such a cell
        // was left as it was saved, so cells saved while the colours were read wrong (26.70.3, test239-241) stayed blue.
        if(dimension!=1) {
            const int seen=MyClientMap::FirstColoured(y,minHeight,16,[&](int by){
                return colourOf(Map::BlockTypeOf(Map::BlockAt(*region,World::GamePos({x,by,z}))));});
            if(seen==MyClientMap::FirstColouredNone){mapState.cells[i]=0;continue;}
            y=seen;
        }
        const auto* type=Map::BlockTypeOf(Map::BlockAt(*region,World::GamePos({x,y,z})));
        if(!type) {mapState.cells[i]=0;continue;}
        const auto& typeData=infoOf(type);
        const uint32_t rgb=colourOf(type);
        if(!rgb){mapState.cells[i]=0;continue;}
        const uint16_t ownBlock=typeData.block;   // before other blocks are looked up (typeInfo may be emptied)
        unsigned depth=0;
        if(typeData.name.find("water")!=std::string::npos) {
            for(int d=1;d<=16 && y-d>=minHeight;++d) {
                const auto* below=Map::BlockTypeOf(Map::BlockAt(*region,World::GamePos({x,y-d,z})));
                if(!below || infoOf(below).name.find("water")==std::string::npos)break;
                ++depth;
            }
        }
        mapState.cells[i]=Cell(rgb,depth,true);
        mapState.heights[i]=static_cast<int16_t>(std::clamp(y,-32768,32767));
        mapState.biomes[i]=biomeAt(x,y,z);
        // Which block it is, for its own picture on the map, and the one under it: the bed of water (up to 16 deep), or
        // the ground a plant stands on (a tall one is two or three of the same block).
        mapState.blocks[i]=ownBlock;
        for(int by=y-1-int(depth),down=0;down<3 && depth<16 && by>=minHeight;--by,++down) {
            const auto* below=Map::BlockTypeOf(Map::BlockAt(*region,World::GamePos({x,by,z})));
            if(!below)break;
            if(below==type)continue;
            mapState.under[i]=infoOf(below).block;
            break;
        }
    }
    // Faces are gathered here and written in one go below (no lock held while the game is asked), before the Map
    // channel names their slots.
    static MyClientMapFaces::Shared faceState{};
    faceState.count = 0;
    MyClientMapFaces::Shared* faces = mobs && AutoMobs(locality,realm) ? &faceState : nullptr;
    if(mobs && AutoMobs(locality,realm)) {
        using TypeFn=int (*)(const Actor*);   // Actor::getEntityTypeId: ActorType, an int-sized enum
        static const auto getType=MyClientGame::ResolveFunction<TypeFn>(MyClientGame::Symbols::EntityTypeId);
        if(getType) for(auto* other:MyClientGame::LevelRead::RuntimeActors(level)) {
            if(!other || other==&AsActor(player) || mapState.mobCount>=MaxMobs)continue;
            const auto categories=Map::Categories(*other);
            const bool isPlayer=(categories & Map::PlayerCategory)!=0;
            if(!isPlayer && !(categories & Map::MobCategory))continue;
            Map::Position p{};
            if(!Map::ActorPosition(*other,p))continue;
            float dx=p.x-at.x,dz=p.z-at.z;
            if(!std::isfinite(dx) || !std::isfinite(dz) || dx*dx+dz*dz>64*64)continue;
            uint16_t face = 0;   // the face's slot + 1 (MapFaces.h), 0 = the white dot
            if(isPlayer && faces && faces->count < uint32_t(MyClientMapFaces::MaxFaces) &&
               PlayerFace(World::AsPlayer(*other), faces->pixels[faces->count]))
                face = static_cast<uint16_t>(++faces->count);
            mapState.mobs[mapState.mobCount++]={p.x,p.z,uint32_t(getType(other)),
                uint8_t((categories & Map::MonsterCategory)!=0),uint8_t(isPlayer),face};
        }
    }
    if (faces && (mapFacesChannel.Data() || mapFacesChannel.Open(GetCurrentProcessId(), true)) && mapFacesChannel.Lock()) {
        auto* dest = mapFacesChannel.Data();
        dest->magic = MyClientMapFaces::Magic; dest->version = MyClientMapFaces::Version;
        dest->size = sizeof(MyClientMapFaces::Shared); dest->pid = GetCurrentProcessId();
        std::memcpy(dest->pixels, faces->pixels, sizeof(MyClientMapFaces::Shared::pixels[0]) * faces->count);
        dest->count = faces->count; dest->at = GetTickCount64();
        mapFacesChannel.Unlock();
    } else if (faces) {
        // Faces not written: no slot may point at them.
        for (uint32_t i = 0; i < mapState.mobCount; ++i) mapState.mobs[i].pad = 0;
    }
    mapState.at=GetTickCount64();
    if(mapChannel.Lock()) {
        auto* dest=mapChannel.Data();auto hudAt=dest->hudAt;auto wantMap=dest->wantMap, wantMobs=dest->wantMobs, wantCaveNow=dest->wantCave;
        *dest=mapState;dest->magic=Magic;dest->version=Version;dest->size=sizeof(Shared);dest->pid=GetCurrentProcessId();
        dest->hudAt=hudAt;dest->wantMap=wantMap;dest->wantMobs=wantMobs;dest->wantCave=wantCaveNow;mapChannel.Unlock();
    }
}

void PublishEmpty()
{
    PublishOriginMarks({}, GetTickCount64());
    ClearMap();
    PublishResources({}, false);
    PublishShulkers({}, false);
    inventoryHudChannel.Hide();
    ClearHover();
    PublishTabList({}, false);
    MyClientGame::ClearArmor();
    MyClientGame::ClearParty();
    const auto frame = MyClientGame::EmptyFrame();
    MyClientBridgePublish(&frame);
}

void CopyName(char* out, size_t size, std::string const& name)
{
    if (!out || !size) return;
    const size_t n = std::min(name.size(), size - 1);
    std::memcpy(out, name.data(), n);
    out[n] = 0;
}

// Health Warning: the local player's health in points (1 = half a heart) for Shared.clockReserved, 0 = unknown.
uint32_t SampleHealth(Player& player)
{
    try
    {
        // ActorAttribute::getHealth is what Actor::getHealth (LeviLamina) calls; looked up so a game build
        // without it only switches the warning off.
        using HealthFn = int (*)(EntityContext const&);
        static const auto getHealth = MyClientGame::ResolveFunction<HealthFn>(MyClientGame::Symbols::Health);
        static bool reported = false;
        if (!reported)
        {
            reported = true;
            MyClientLog::Get().info("Health Warning: health={}", getHealth != nullptr);
        }
        if (!getHealth) return 0;
        return MyClientFeatures::EncodeHealth(getHealth(World::ContextOf(AsActor(player))));
    }
    catch (...) {}
    return 0;
}

// Debug Menu: the block under the crosshair, the biome and the light where the player stands.
MyClientFeatures::Debug SampleDebug(ClientInstance& client, Player& player, HitResult const& hit)
{
    MyClientFeatures::Debug debug{};
    debug.lookFace = MyClientFeatures::NoLook;
    try
    {
        using RegionFn = BlockSource* (*)(const Actor*);   // returns a reference: the same as a pointer here
        // BlockSource has several bases: called as plain functions (see ResolveFunction).
        using BiomeFn = Biome const* (*)(BlockSource const*, World::BlockPos const*);
        using LightFn = MyClientGame::BlockInfo::LightPair* (*)(BlockSource const*, MyClientGame::BlockInfo::LightPair*, World::BlockPos const*);
        static const auto getRegion = MyClientGame::ResolveFunction<RegionFn>(MyClientGame::Symbols::DimensionBlockSource);
        static const auto getBiome = MyClientGame::ResolveFunction<BiomeFn>(MyClientGame::Symbols::Biome);
        static const auto getLight = MyClientGame::ResolveFunction<LightFn>(MyClientGame::Symbols::BrightnessPair);
        static bool reported = false;
        if (!reported)
        {
            reported = true;
            MyClientLog::Get().info("Debug Menu: biome={} light={}", getBiome != nullptr, getLight != nullptr);
        }
        BlockSource* region = getRegion ? getRegion(&AsActor(player)) : MyClientGame::WorldMap::ClientRegion(client);
        if (!region) return debug;
        if (MyClientGame::HitResultView::IsTile(hit))
        {
            const World::BlockPos& look = World::PosOf(MyClientGame::HitResultView::Block(hit));
            debug.lookX = look.x; debug.lookY = look.y; debug.lookZ = look.z;
            debug.lookFace = MyClientGame::HitResultView::Face(hit) <= 5 ? MyClientGame::HitResultView::Face(hit) : MyClientFeatures::NoLook;
            if (const auto* block = MyClientGame::WorldMap::BlockAt(*region, MyClientGame::HitResultView::Block(hit)))
                CopyName(debug.lookBlock, sizeof(debug.lookBlock), MyClientGame::TypeNameOf(*block));
        }
        // The feet: the bottom of the player's box (the position of a player is at the eyes).
        const auto* playerBox = MyClientGame::AabbOf(AsActor(player));
        if (!playerBox) return debug;
        const World::Box& box = World::BoxOf(*playerBox);
        const World::BlockPos feet{(int)std::floor((box.min.x + box.max.x) * 0.5f), (int)std::floor(box.min.y + 0.01f),
                            (int)std::floor((box.min.z + box.max.z) * 0.5f)};
        if (getBiome)
            if (const Biome* biome = getBiome(region, &feet))
                CopyName(debug.biome, sizeof(debug.biome), MyClientGame::WorldMap::BiomeName(*biome));
        if (getLight)
        {
            MyClientGame::BlockInfo::LightPair light{};
            if (getLight(region, &light, &feet))
            {
                debug.skyLight = light.sky;
                debug.blockLight = light.block;
                debug.lightKnown = 1;
            }
        }
    }
    catch (...) {}
    return debug;
}

// Block Details: the name, tags and tool of the block under the crosshair, and whether the held item harvests it.
// Read again only when the block or the held item changes (the same Block object = the same block state).
MyClientFeatures::Look SampleLook(ClientInstance& client, Player& player, HitResult const& hit)
{
    static Block const* lastBlock = nullptr;
    static std::string lastHeld;
    static MyClientFeatures::Look last{};
    MyClientFeatures::Look look{};
    try
    {
        if (!MyClientGame::HitResultView::IsTile(hit)) { lastBlock = nullptr; return look; }
        using RegionFn = BlockSource* (*)(const Actor*);   // returns a reference: the same as a pointer here
        using NameFn = std::string* (*)(const Block*, std::string*);   // returns a std::string (WorldTypes.h CallReturning)
        static const auto getRegion = MyClientGame::ResolveFunction<RegionFn>(MyClientGame::Symbols::DimensionBlockSource);
        static const auto getName = MyClientGame::ResolveFunction<NameFn>(MyClientGame::Symbols::BlockDescriptionName);
        BlockSource* region = getRegion ? getRegion(&AsActor(player)) : MyClientGame::WorldMap::ClientRegion(client);
        if (!region) return look;
        const auto* selected = MyClientGame::WorldMap::BlockAt(*region, MyClientGame::HitResultView::Block(hit));
        if (!selected) return look;
        const auto& block = *selected;
        ItemStack const* held = MyClientGame::SelectedItemOf(player);
        Item const* heldItem = held ? InventoryLayout::ItemOf(*held) : nullptr;
        const std::string heldId = heldItem ? MyClientGame::TypeNameOf(*held) : std::string{};
        if (&block == lastBlock && heldId == lastHeld) return last;

        BlockType const* typeOf = MyClientGame::WorldMap::BlockTypeOf(&block);
        if (!typeOf) return look;
        BlockType const& type = *typeOf;
        if (getName) CopyName(look.name, sizeof(look.name), World::CallReturning(getName, &block));
        else CopyName(look.name, sizeof(look.name), "@" + MyClientGame::BlockInfo::DescriptionId(type));   // the HUD finds it in the game's .lang
        std::string tags;
        const auto addTag = [&](std::string const& text) {
            if (text.empty() || tags.size() + text.size() + 1 >= sizeof(look.tags)) return;
            if (("," + tags + ",").find("," + text + ",") != std::string::npos) return;
            if (!tags.empty()) tags += ',';
            tags += text;
        };
        MyClientGame::BlockInfo::ForEachTag(type, addTag);
        MyClientGame::BlockInfo::ForEachTag(block, addTag);
        CopyName(look.tags, sizeof(look.tags), tags);
        CopyName(look.held, sizeof(look.held), heldId);
        look.requiresTool = MyClientGame::BlockInfo::RequiresCorrectTool(type) ? 1 : 0;
        look.canHarvest = !look.requiresTool || (heldItem && MyClientGame::BlockInfo::CanDestroySpecial(*heldItem, block)) ? 1 : 0;
        look.known = 1;

        static std::vector<std::string> logged;
        const std::string& id = MyClientGame::TypeNameOf(block);
        if (logged.size() < 40 && std::find(logged.begin(), logged.end(), id) == logged.end())
        {
            logged.push_back(id);
            MyClientLog::Get().info("Block Details: {} name='{}' requiresTool={} harvest={} held={} tags={}", id,
                                                            look.name, look.requiresTool, look.canHarvest, heldId, tags);
        }
        lastBlock = &block;
        lastHeld = heldId;
        last = look;
    }
    catch (...) { look = {}; }
    return look;
}

void AddStack(MyClientGame::ArrowCounter& counter, MyClientResources::Counter& resources, ItemStack const& stack)
{
    const uint32_t count = InventoryLayout::Count(stack);
    if (!count) return;
    const auto name = MyClientGame::TypeNameOf(stack);
    counter.Add(name, count);
    resources.Add(name, count);
}

// Hive game detection, test159: the sidebar title stays the same in every Hive game (2026-12-03 log), so log the
// sidebar's lines too, once per change and at most 40 times. A line holding a player's name from the player list is
// logged as "<player>"; lines are cut at 60 bytes, at most 15 lines.
bool sidebarOnHive = false;   // the last LogHiveDetection result (the host check is costly)
// test185 (2026-12-06 log: Murder Mystery's clock and the countdowns used up both budgets before SkyWars and BedWars):
// a change of numbers only is not logged (the texts are compared with every digit as '#'), and both budgets start
// again each time the hub's sidebar ("Level x/100") comes back, so every game played from the hub gets its own.
int hiveSidebarLogged = 0, hiveScreenLogged = 0;
// The game of the Hive match being played (HiveStats::MatchDetector): sent to the HUD as a word in the sidebar title.
HiveStats::MatchDetector hiveMatch;
void NoteHiveMatch(bool changed, const char* from)
{
    if (changed)
        MyClientLog::Get().info("Hive match: {} (from the {})", hiveMatch.game >= 0 ? HiveStats::kGames[hiveMatch.game].id : "none", from);
}
std::string HiveShape(std::string text)
{
    for (char& c : text) if (c >= '0' && c <= '9') c = '#';
    return text;
}
void LogSidebarLines(Objective const& objective, std::vector<std::string> const& players)
{
    static std::string last;
    int& logged = hiveSidebarLogged;
    std::vector<std::pair<int, std::string>> rows;
    namespace Score = MyClientGame::ScoreboardView;
    for (auto const& [id, score] : Score::Scores(objective)) {
        IdentityDefinition const* def = id.definition;
        if (!def || rows.size() >= 15) continue;
        std::string text = Score::IsFakePlayer(*def) ? Score::IdentityText(*def) : std::string("<player>");
        std::string plain;
        for (size_t i = 0; i < text.size(); i++) {
            if (static_cast<unsigned char>(text[i]) == 0xC2 && i + 2 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0xA7) { i += 2; continue; }
            plain += text[i];
        }
        for (auto const& name : players)
            if (name.size() >= 3 && plain.find(name) != std::string::npos) { plain = "<player>"; break; }
        if (plain.size() > 60) plain.resize(60);
        rows.emplace_back(score, plain);
    }
    std::sort(rows.begin(), rows.end(), [](auto const& a, auto const& b) { return a.first > b.first; });
    std::string joined;
    for (auto const& r : rows) { joined += " | "; joined += r.second; }
    const std::string shape = HiveShape(joined);
    if (shape == last) return;
    last = shape;
    std::vector<std::string> lines;
    for (auto const& r : rows) lines.push_back(r.second);
    NoteHiveMatch(hiveMatch.Sidebar(lines), "sidebar");
    // Every game's waiting lobby shows "Level x/y" (x/75, x/25...), the main hub may not (an event line instead),
    // so each lobby starts the budgets again: one game's busy sidebar must not silence the next games.
    bool lobby = false;
    for (auto const& r : rows) {
        using D = HiveStats::MatchDetector;
        lobby |= D::StartsWith(D::Trim(r.second), "Level ") && r.second.find('/') != std::string::npos;
    }
    if (lobby) {
        if (logged > 0 || hiveScreenLogged > 0)
            MyClientLog::Get().info("Hive logging: in a lobby, the sidebar and screen text budgets start again");
        logged = 0;
        hiveScreenLogged = 0;
    }
    if (logged >= 40) return;
    logged++;
    MyClientLog::Get().info("Hive sidebar lines ({}):{}", rows.size(), joined);
}

// Hive game detection, test162 (author's pick 2026-12-04): the sidebar's lines do not name the game either (only
// "Level x/100"). Hive shows the game's name on screen right after joining, so log the title, subtitle, action bar,
// tip and popup texts when they change, on Hive only and at most 80 times. 26.51.1 only: GuiData's layout is the
// SDK's there (other builds are not checked). Player names are hidden as in the sidebar lines; texts are cut at 80 bytes.
std::string HivePlain(std::string const& text, std::vector<std::string> const& players)
{
    std::string plain;
    for (size_t i = 0; i < text.size() && plain.size() < 80; i++) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c == 0xC2 && i + 2 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0xA7) { i += 2; continue; }
        if (c == '\n' || c == '\r') { plain += " / "; continue; }
        plain += text[i];
    }
    for (auto const& name : players)
        for (size_t at; name.size() >= 3 && (at = plain.find(name)) != std::string::npos;) plain.replace(at, name.size(), "<player>");
    return plain;
}
void LogHiveScreenTexts(std::vector<std::string> const& players)
{
    static int exe = -2;
    if (exe == -2) {
        const auto* image = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + reinterpret_cast<const IMAGE_DOS_HEADER*>(image)->e_lfanew);
        exe = GameRva::FindExe(nt->FileHeader.TimeDateStamp, nt->OptionalHeader.SizeOfImage);
    }
    if (exe != 1) return;   // 26.51.1
    int& logged = hiveScreenLogged;
    const auto client = MyClientGame::Client();
    if (!client) return;
    const auto owner = MyClientGame::JavaChatGui::Gui(*client);   // keeps GuiData alive while reading
    const GuiData* gui = owner.data;
    if (!gui) return;
    struct Slot { const char* what; std::string const* text; };
    const auto texts = MyClientGame::JavaChatGui::Texts(*gui);
    const Slot slots[] = {{"title", texts.title}, {"subtitle", texts.subtitle}, {"action bar", texts.actionBar},
                          {"tip", texts.tip}, {"popup", texts.popup}};
    static std::string last[5];
    // Every change is shown to the match detector; only the first 80 are logged.
    for (int i = 0; i < 5; i++) {
        std::string const& text = *slots[i].text;
        if (text.size() > 4096) continue;   // not a string we understand
        std::string plain = HivePlain(text, players);
        std::string shape = HiveShape(plain);
        if (shape == last[i]) continue;
        last[i] = std::move(shape);
        if (plain.empty()) continue;
        NoteHiveMatch(hiveMatch.ScreenText(plain), "screen text");
        if (logged >= 80) continue;
        logged++;
        MyClientLog::Get().info("Hive screen text ({}): {}", slots[i].what, plain);
    }
}

// Hive Statistic: which server and which sidebar this is. Logged once per change, so the real Hive sidebar
// strings can be collected for the game table. The host is checked at most once a second (it copies the
// connection info). Returns whether this is The Hive (the HUD shows the stats only there).
bool LogHiveDetection(const std::string& display, const std::string& name)
{
    static std::string lastHost, lastDisplay, lastName;
    static bool first = true;
    static uint64_t checkedAt = 0;
    const uint64_t now = GetTickCount64();
    std::string host = lastHost;
    if (first || now - checkedAt >= 1000) { checkedAt = now; host = MyClientGame::ConnectionHost(); }
    const bool hostChanged = first || host != lastHost;
    const bool hive = MyClientParty::HiveDomain(host);
    sidebarOnHive = hive;
    if (!hostChanged && display == lastDisplay && name == lastName) return hive;
    first = false;
    if (hostChanged)
        MyClientLog::Get().info("Hive判定: {} ({})", hive ? "true" : "false", host.empty() ? "local" : host);
    const std::string both = display + " " + name;
    const int game = both.size() > 1 ? HiveStats::DetectGame(both) : -1;
    // The result only: the scoreboard's own text can hold player names (release-checklist 2026-11-20, item 4).
    MyClientLog::Get().info("ゲーム判定: {}", game >= 0 ? HiveStats::kGames[game].id : "none");
    MyClientLog::Get().debug("ゲーム判定の元: scoreboard mDisplayName=\"{}\" mName=\"{}\"", display, name);
    lastHost = host; lastDisplay = display; lastName = name;
    return hive;
}

// test327 (temporary, remove after optimization phase 2): this tick split into parts (Bottleneck.h). Each part is the
// time since the previous mark; what no part claims is "other".
uint64_t TickNowNs()
{
    static const uint64_t freq = [] { LARGE_INTEGER f{}; QueryPerformanceFrequency(&f); return static_cast<uint64_t>(f.QuadPart); }();
    LARGE_INTEGER c{};
    QueryPerformanceCounter(&c);
    const uint64_t q = static_cast<uint64_t>(c.QuadPart);
    return q / freq * 1'000'000'000ull + q % freq * 1'000'000'000ull / freq;
}
struct TickClock {
    uint64_t start = TickNowNs(), mark = start, parts = 0;
    uint64_t Part(MyClientBottleneck::TickPart part)
    {
        const uint64_t now = TickNowNs(), spent = now - mark;
        MyClientBottleneck::tickParts.Add(part, spent);
        parts += spent;
        mark = now;
        return spent;
    }
    void Skip() { mark = TickNowNs(); }
    ~TickClock()
    {
        const uint64_t total = TickNowNs() - start;
        if (total > parts) MyClientBottleneck::tickParts.Add(MyClientBottleneck::Other, total - parts);
        MyClientBottleneck::tickParts.EndCall(total);
    }
};

void Sample(Level& tickedLevel)
{
    MyClientProfile::Scope prof(MyClientProfile::Tick);
    namespace Bn = MyClientBottleneck;
    Bn::tickThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    TickClock tickClock;   // before the lock: its end is counted after the lock is let go
    const char* holder = callbackHolder.load(std::memory_order_relaxed);
    std::lock_guard lock(callbackMutex);
    callbackHolder.store("tick", std::memory_order_relaxed);
    if (tickClock.Part(Bn::LockWait) > 1'000'000 && holder) Bn::tickParts.lockHolder.store(holder, std::memory_order_relaxed);
    if (!enabled.load()) return;
    auto frame = MyClientGame::EmptyFrame();
    try
    {
        auto client = MyClientGame::Client();
        auto level = MyClientGame::WorldLevel();
        // Never read the integrated server's player, another world or a cached
        // player from before a world transition. Resolve everything per tick.
        if (!client || !level || &tickedLevel != &*level)
        {
            PublishEmpty();
            return;
        }
        auto* player = LocalPlayerOf(*client);
        if (!player || !MyClientGame::InventoryOf(*player))
        {
            PublishEmpty();
            return;
        }

        {
            // The game's own player list of this world / server (names only).
            tickClock.Skip();
            MyClientTabList::Collector tab;
            std::vector<std::string> playerNames;
            for (auto const& entry : MyClientGame::LevelRead::PlayerList(*level)) {
                const auto& name = MyClientGame::LevelRead::Name(entry.second);
                tab.Add(name);
                playerNames.push_back(name);
            }
            tickClock.Part(Bn::Players);
            std::string sidebarDisplay, sidebarName;
            try
            {
                // Sidebar title / objective name: lets the HUD tell which Hive game this is.
                using DisplayFn = DisplayObjective const* (*)(Scoreboard const*, std::string const&);
                static const auto getDisplay = MyClientGame::ResolveFunction<DisplayFn>(MyClientGame::Symbols::DisplayObjective);
                auto const& scoreboard = MyClientGame::LevelRead::Scoreboard(*level);
                const auto* display = getDisplay ? getDisplay(&scoreboard, "sidebar") : nullptr;
                using namespace MyClientGame::ScoreboardView;
                if (const auto* objective = display ? DisplayedObjective(*display) : nullptr)
                {
                    // The detected match game goes first (the title is cut at 160 bytes) as a word the HUD's
                    // DetectGame knows ("skywars"...). The HUD only matches the title, it never shows it.
                    const std::string matchWord = sidebarOnHive ? hiveMatch.Word() : std::string();
                    tab.SetTitle((matchWord.empty() ? "" : matchWord + " ") + DisplayName(*objective) + " " + Name(*objective));
                    sidebarDisplay = DisplayName(*objective);
                    sidebarName = Name(*objective);
                    if (sidebarOnHive) LogSidebarLines(*objective, playerNames);
                }
            }
            catch (...) {}
            tab.SetHive(LogHiveDetection(sidebarDisplay, sidebarName));
            if (sidebarOnHive) { try { LogHiveScreenTexts(playerNames); } catch (...) {} }
            tickClock.Part(Bn::Scoreboard);
            MyClientGame::NoteHitboxActors(nullptr, nullptr, 0, 0);
            MyClientHitboxWorld::SetBodies(nullptr, 0);
            if (MyClientGame::HitboxRequested())
            {
                try
                {
                    // The bodies around, and the own one (author, 2026-12-24; seen in third person). While they are drawn in the world the game itself hides what is behind
                    // something. Otherwise each edge is cut in 8 segments and a segment only counts as
                    // visible when a block-ray from our eye reaches it, so nothing behind a wall is shown.
                    // Any block (glass included) stops the ray: the check errs on the side of hiding.
                    // Actor's member functions as plain ones (`this` first; a returned Vec3 goes through a buffer).
                    using EyeFn = Vec3* (*)(const Actor*, Vec3*);
                    using RegionFn = BlockSource* (*)(const Actor*);   // returns a reference: the same as a pointer here
                    using TypeFn = int (*)(const Actor*);              // ActorType, an int-sized enum
                    using SpectatorFn = bool (*)(const Actor*);
                    static const auto getEye = MyClientGame::ResolveFunction<EyeFn>(MyClientGame::Symbols::EyePos);
                    static const auto getRegion = MyClientGame::ResolveFunction<RegionFn>(MyClientGame::Symbols::DimensionBlockSource);
                    static const auto getType = MyClientGame::ResolveFunction<TypeFn>(MyClientGame::Symbols::EntityTypeId);
                    static const auto isSpectator = MyClientGame::ResolveFunction<SpectatorFn>(MyClientGame::Symbols::IsSpectator);
                    auto* self = LocalPlayerOf(*client);
                    // getEyePos / getDimensionBlockSource are not exported in every build (the latter is a
                    // folded function): fall back to the actor's position (a player's is at the eyes) and the client's own region.
                    BlockSource* regionPtr = self && getRegion ? getRegion(&AsActor(*self)) : MyClientGame::WorldMap::ClientRegion(*client);
                    // The game's function is one tick behind the body (MyClientHitboxLook::EyesNow).
                    const auto eyesOf = [](Actor& actor) {
                        const Vec3 at = PositionOf(actor);
                        World::Motion motion;
                        if (!getEye || !World::MotionOf(actor, motion)) return at;
                        const Vec3 eyes = World::CallReturning(getEye, &actor), &was = *motion.previous, &is = *motion.position;
                        const auto now = MyClientHitboxLook::EyesNow({eyes.x, eyes.y, eyes.z}, {was.x, was.y, was.z}, {is.x, is.y, is.z});
                        return Vec3{now.x, now.y, now.z};
                    };
                    static bool reported = false;
                    if (!reported) {
                        reported = true;
                        MyClientLog::Get().info(
                            "Hitbox: eye={} region={} type={} spectator={}", getEye ? "game" : "position",
                            getRegion ? "actor" : (regionPtr ? "client" : "none"), getType != nullptr, isSpectator != nullptr);
                    }
                    if (self && regionPtr)
                    {
                        const Vec3 eye = eyesOf(AsActor(*self));   // without the function a player's position, which is at the eyes
                        auto const& region = *regionPtr;
                        const std::function<bool(BlockSource const&, Block const&, bool)> anyBlock =
                            [](BlockSource const&, Block const&, bool) { return true; };
                        const uint32_t filter = MyClientGame::HitboxFilter();
                        struct Candidate { float d2; Actor* actor; uint8_t kind; };
                        std::vector<Candidate> candidates;
                        for (Actor* other : MyClientGame::LevelRead::RuntimeActors(*level))
                        {
                            if (!other || other == &AsActor(*self) || MyClientGame::WorldMap::Invisible(*other)) continue;
                            uint8_t kind;
                            if (MyClientGame::IsPlayer(*other)) kind = 0;
                            else if ((MyClientGame::WorldMap::Categories(*other) & MyClientGame::WorldMap::ItemCategory) || (getType && getType(other) == World::kItemEntity)) kind = 1;
                            else if (MyClientGame::WorldMap::Categories(*other) & MyClientGame::WorldMap::MobCategory) kind = 3;
                            else kind = 2;
                            if (!((filter >> kind) & 1u)) continue;
                            if (kind == 0 && isSpectator && isSpectator(other)) continue;
                            const auto* candidateBox = MyClientGame::AabbOf(*other);
                            if (!candidateBox) continue;
                            const World::Box& bb = World::BoxOf(*candidateBox);
                            const float cx = (bb.min.x + bb.max.x) * 0.5f - eye.x, cz = (bb.min.z + bb.max.z) * 0.5f - eye.z;
                            const float d2 = cx * cx + cz * cz;
                            if (d2 <= 64.f * 64.f) candidates.push_back({d2, other, kind});
                        }
                        std::sort(candidates.begin(), candidates.end(), [](Candidate const& a, Candidate const& b) { return a.d2 < b.d2; });
                        if (candidates.size() > MyClientTabList::MaxBoxes) candidates.resize(MyClientTabList::MaxBoxes);
                        // The game draws each actor between its last two tick positions; the actor and its
                        // position now let the per-frame hook move the box along with it (see NoteHitboxActors).
                        static std::unordered_map<Actor*, Vec3> lastBoxPos;   // tick thread
                        static Vec3 lastEye{}; static bool haveLastEye = false;
                        std::unordered_map<Actor*, Vec3> nextBoxPos;
                        float eyeMoved[3] = {0, 0, 0};
                        if (haveLastEye) {
                            eyeMoved[0] = lastEye.x - eye.x; eyeMoved[1] = lastEye.y - eye.y; eyeMoved[2] = lastEye.z - eye.z;
                            if (eyeMoved[0] * eyeMoved[0] + eyeMoved[1] * eyeMoved[1] + eyeMoved[2] * eyeMoved[2] > 8.f * 8.f) eyeMoved[0] = eyeMoved[1] = eyeMoved[2] = 0;
                        }
                        lastEye = eye; haveLastEye = true;
                        std::vector<void*> boxActors;
                        std::vector<float> boxPositions;
                        std::vector<MyClientHitboxWorld::Body> bodies;
                        const bool inWorld = MyClientHitboxWorld::Drawing();
                        for (auto const& cand : candidates) {
                            const auto* candidateBox = MyClientGame::AabbOf(*cand.actor);
                            if (!candidateBox) continue;
                            const World::Box& aabb = World::BoxOf(*candidateBox);
                            const Vec3 at = PositionOf(*cand.actor);
                            boxActors.push_back(cand.actor);
                            boxPositions.insert(boxPositions.end(), {at.x, at.y, at.z});
                            MyClientTabList::Box box{};
                            const int type = getType ? getType(cand.actor) : 0;
                            const auto off = MyClientHitboxLook::PictureOffset(type);
                            box.min[0] = aabb.min.x + off.x; box.min[1] = aabb.min.y + off.y; box.min[2] = aabb.min.z + off.z;
                            box.max[0] = aabb.max.x + off.x; box.max[1] = aabb.max.y + off.y; box.max[2] = aabb.max.z + off.z;
                            box.kind = cand.kind;
                            // Where the box and the eye were a tick ago: the game draws both in between (HitboxOcclusion.h).
                            float moved[3] = {0, 0, 0};
                            if (auto it = lastBoxPos.find(cand.actor); it != lastBoxPos.end()) {
                                moved[0] = it->second.x - at.x; moved[1] = it->second.y - at.y; moved[2] = it->second.z - at.z;
                                if (moved[0] * moved[0] + moved[1] * moved[1] + moved[2] * moved[2] > 8.f * 8.f) moved[0] = moved[1] = moved[2] = 0;   // a teleport
                            }
                            nextBoxPos[cand.actor] = at;
                            const float eyes = eyesOf(*cand.actor).y - aabb.min.y;
                            bodies.push_back({cand.actor, {box.min[0], box.min[1], box.min[2]}, {box.max[0], box.max[1], box.max[2]},
                                              MyClientHitboxLook::EyeHeight(eyes, aabb.max.y - aabb.min.y), cand.kind, type, false});
                            const float eyeAt[3] = {eye.x, eye.y, eye.z};
                            if (!inWorld) MyClientHitbox::EdgeMasks(box, eyeAt, moved, eyeMoved, [&](const float from[3], const float to[3]) {
                                return !World::ClipHits(region, Vec3{from[0], from[1], from[2]}, Vec3{to[0], to[1], to[2]}, false,
                                                        World::kCollisionShape, 64, false, false, nullptr, anyBlock, false);
                            }, box.visible);
                            tab.AddBox(box);
                        }
                        lastBoxPos.swap(nextBoxPos);
                        const auto boxCount = static_cast<uint32_t>(boxActors.size());
                        Actor& own = AsActor(*self);
                        const auto* ownBox = (filter & 1u) && !MyClientGame::WorldMap::Invisible(own) && !(isSpectator && isSpectator(&own))
                                                 ? MyClientGame::AabbOf(own) : nullptr;
                        if (ownBox) {
                            const World::Box& aabb = World::BoxOf(*ownBox);
                            const Vec3 at = PositionOf(own);
                            boxActors.push_back(&own);
                            boxPositions.insert(boxPositions.end(), {at.x, at.y, at.z});
                            bodies.push_back({&own, {aabb.min.x, aabb.min.y, aabb.min.z}, {aabb.max.x, aabb.max.y, aabb.max.z},
                                              MyClientHitboxLook::EyeHeight(eye.y - aabb.min.y, aabb.max.y - aabb.min.y), 0, 0, true});
                        }
                        MyClientGame::NoteHitboxActors(boxActors.data(), boxPositions.data(), static_cast<uint32_t>(boxActors.size()), boxCount);
                        MyClientHitboxWorld::SetBodies(bodies.data(), static_cast<uint32_t>(bodies.size()));
                    }
                }
                catch (...) {}
            }
            tickClock.Part(Bn::Hitbox);
            Bn::tickParts.boxes.fetch_add(tab.Result().boxCount, std::memory_order_relaxed);
            PublishTabList(tab.Result(), true);
            MyClientCompositor::SetBoxes(tab.Result().boxes, std::min<uint32_t>(tab.Result().boxCount, MyClientTabList::MaxBoxes));
        }

        tickClock.Skip();
        try { SampleMap(*client, *level, *player); } catch (...) { ClearMap(); }
        tickClock.Part(Bn::Map);
        MyClientGame::TickParty();
        tickClock.Part(Bn::Party);
        MyClientGame::TickAutoRq();
        MyClientGame::TickChatHotkeys();
        MyClientGame::ApplyRenderDistance();
        MyClientGame::SampleArmor();
        tickClock.Skip();
        MyClientGame::SampleClock(MyClientGame::LevelRead::Time(*level), SampleDebug(*client, *player, MyClientGame::LevelRead::HitResult(*level)),   // getTime: virtual (ILevel)
                                  SampleLook(*client, *player, MyClientGame::LevelRead::HitResult(*level)), SampleHealth(*player));
        tickClock.Part(Bn::Clock);
        NoteClosetWorld(*client, *player);
        if (!closetNativeSkinLogged && Skin::Of(*player) && Skin::Of(*player)->mSkinImpl) {
            const auto& native = Skin::Of(*player)->mSkinImpl->mObject;
            if (!Skin::Id(native).starts_with("MyClient_") && !Skin::SkinImage(native).mImageBytes.empty()) {
                closetNativeSkinLogged = true;
                firstNativeClosetSkin.store(static_cast<SkinObject>(Skin::Of(*player)->mSkinImpl));
                LogClosetSkin("first native local skin", native);
            }
        }
        TickClosetChange(*client, *level, *player);
        WearRequestedSkin(*client, *level, *player);
        KeepClosetSkinOn(*client, *level, *player);
        if (MyClientGame::TakeSkinRefresh()) RefreshOwnSkinLook(*level, *player);
        PublishSkin(*player);
        tickClock.Part(Bn::Skin);
        try { TickCapes(*level, *player); } catch (...) { PublishOriginMarks({}, GetTickCount64()); }
        tickClock.Part(Bn::Capes);
        Inventory& inventory = *MyClientGame::InventoryOf(*player);   // checked non-null above
        const int slots = InventoryLayout::Size(inventory);
        // Bound traversal even if the layout or container is unexpected.
        if (slots > 0 && slots <= 256)
        {
            MyClientGame::ArrowCounter counter;
            MyClientResources::Counter resources;
            MyClientShulker::Collector shulkers;
            // Shulker contents (NBT) are read 5 times a second, not every tick: the HUD keeps them for
            // StaleMs (2 s), so this is never visible, and it saves most of the per-tick NBT work.
            static unsigned shulkerTick = 0;
            const bool scanShulkers = shulkerTick++ % 4 == 0;
            const bool scanCarried = scanShulkers && MyClientSchematicView::Wanted();
            MyClientSchematic::Materials::Carried carried;
            for (int slot = 0; slot < slots; ++slot)
            {
                auto const& stack = InventoryLayout::StackAt(inventory, slot);
                AddStack(counter, resources, stack);
                if (scanCarried) AddCarried(stack, carried);
                if (scanShulkers && InventoryLayout::Count(stack) && MyClientShulker::IsShulkerBox(MyClientGame::TypeNameOf(stack)))
                    ReadShulker(shulkers, stack);
            }
            if (scanShulkers) PublishShulkers(shulkers.Result(), shulkers.Valid());
            if (ItemStack const* offhand = MyClientGame::OffhandOf(AsActor(*player)))
            {
                AddStack(counter, resources, *offhand);
                if (scanCarried) AddCarried(*offhand, carried);
            }
            if (scanCarried) MyClientSchematicView::Carries(std::move(carried.items));
            counter.Write(frame);
            PublishResources(resources.Result(), resources.Valid());
            PublishInventoryHud(inventory, slots);
        }
        else
        {
            PublishResources({}, false);
            PublishShulkers({}, false);
            inventoryHudChannel.Hide();
        }
        tickClock.Part(Bn::Inventory);

        const auto& hit = MyClientGame::LevelRead::HitResult(*level);
        const bool tile = MyClientGame::HitResultView::IsTile(hit);
        const World::BlockPos& target = World::PosOf(MyClientGame::HitResultView::Block(hit));
        if (tile) MyClientGame::SetTarget(frame, target.x, target.y, target.z);
        MyClientCompositor::SetTarget(tile, target.x, target.y, target.z);

        if (!MyClientBridgePublish(&frame) && !warned)
        {
            warned = true;
            MyClientLog::Get().warn("HUD publication failed (Windows error {}).", GetLastError());
        }
    }
    catch (...)
    {
        PublishEmpty();
        if (!warned)
        {
            warned = true;
            MyClientLog::Get().error("Game data read failed; the HUD snapshot was cleared.");
        }
    }
}

void OnExit(ClientInstance& client)
{
    std::lock_guard lock(callbackMutex);
    callbackHolder.store("exit", std::memory_order_relaxed);
    if (enabled.load()) PublishEmpty();
    clientPacketHandler.store(nullptr);   // the next world's StartGame brings the new one
    lastSentClosetPacket.reset();
    firstNativeClosetSkin.store(nullptr);
    DropClosetChange();
    closetLooks.Left(GiveLookBack{client});   // now, while the game still counts them: later it could take one of the next world's
    closetNewWorld.store(true);
}

// The world tick and leaving the world, hooked by MyClient instead of LeviLamina's ClientLevelTickEvent /
// ClientExitLevelEvent (same places: ll/api/event/world/ClientLevelTickEvent.cpp, client/ClientExitLevelEvent.cpp,
// and like them before the game's own code). On 26.51 the addresses are in GameRvaTable.inc.
// The hooks' `this` is the ClientLevel / ClientInstance (empty stand-in types: no SDK header).
struct ClientLevelGate {};
struct ClientInstanceGate {};
MYCLIENT_TYPE_INSTANCE_HOOK(LevelTickHook, MyClientHook::Priority::Normal, ClientLevelGate,
                            MyClientGame::Symbol{"?$_subTick@ClientLevel@@QEAAXXZ"}, void)
{ MYCLIENT_HOOK_TIME;
    MyClientProfile::GameScope levelTickProf(MyClientProfile::LevelTick);   // test327: the whole world tick, the game's part included
    Level& level = World::AsLevel(*reinterpret_cast<ClientLevel*>(this));
    MyClientGame::NoteWorldTick(&level);
    if (enabled.load())
    {
        Sample(level);
    }
    try { MyClientTools::BeforeTick(); } catch (...) {}   // Freelook: the tick sees the body's direction
    origin();
    try {
        const auto client = MyClientTools::WantsHealth() ? MyClientGame::Client() : nullptr;
        Player* own = client ? LocalPlayerOf(*client) : nullptr;
        MyClientTools::AfterTick(own ? SampleHealth(*own) : 0);
    } catch (...) {}
}

MYCLIENT_TYPE_INSTANCE_HOOK(LevelExitHook, MyClientHook::Priority::Normal, ClientInstanceGate,
                            MyClientGame::Symbol{"?$onLevelExit@ClientInstance@@QEAAXXZ"}, void)
{ MYCLIENT_HOOK_TIME;
    MyClientGame::NoteWorldExit();
    MyClientTools::LeftWorld();
    MyClientSchematicView::LeftWorld();
    MyClientGame::NoteClient(nullptr);
    OnExit(reinterpret_cast<ClientInstance&>(*this));
    origin();
}

void Disable()
{
    enabled.store(false);
    MyClientFpsBenchmark::Stage1::Stop();
    MyClientGame::DisableFeatures();
    MyClientGame::DisableParty();
    // The world hooks stay in (MyClient's hooks are never taken out); they see enabled=false.
    // Wait for a running sample before closing shared memory.
    std::lock_guard lock(callbackMutex);
    callbackHolder.store("disable", std::memory_order_relaxed);
    MyClientBridgeShutdown();
    resourceChannel.Close();
    shulkerChannel.Close();
    inventoryHudChannel.Close();
    tabListChannel.Close();
    skinChannel.Close();
    skinRequests.Close();
    hoverOn.store(false);
    {
        std::lock_guard guard(hoverMutex);
        hoverActive = false;
        hoverOwner = nullptr;
        countOwner = nullptr;
        itemCountShown = false;
        itemCountScreen = nullptr;
        hoverChannel.Close();
        itemCountChannel.Close();
    }
}
}

#ifndef MYCLIENT_GAME_VERSION
#define MYCLIENT_GAME_VERSION "1.26.51"
#endif
#ifndef MYCLIENT_LOADER_VERSION
#define MYCLIENT_LOADER_VERSION "26.51.6"
#endif

// Copies the textures the HUD's icons need out of the game folder (GameDataMirror.h), once per game exe,
// on a low-priority thread. Nothing is copied when the stamp already matches.
void StartGameDataMirror()
{
    std::thread([]
    {
        // Below normal, not lowest: r57-test56 logs never showed the copy finishing (no HUD icons) while the game used
        // every core; at the lowest priority it may never get to run before the game is closed.
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        namespace fs = std::filesystem;
        const auto utf8 = [](const std::wstring& w) {
            std::string out;
            const int size = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
            if (size > 0) { out.resize(size); WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), out.data(), size, nullptr, nullptr); }
            return out;
        };
        wchar_t exe[MAX_PATH * 2] = {};
        const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH * 2);
        if (!n || n >= MAX_PATH * 2) {
            MyClientLog::Get().warn("Game textures for the HUD: no game exe path; nothing copied.");
            return;
        }
        const fs::path gameDir = fs::path(exe).parent_path();
        const fs::path root = MyClientGameData::MirrorRoot(gameDir.wstring());
        if (root.empty()) {
            MyClientLog::Get().warn("Game textures for the HUD: no mirror directory; nothing copied.");
            return;
        }
        const fs::path mirrors = root.parent_path();
        const auto removeMirror = [](const fs::path& path) {
            std::error_code error;
            fs::remove_all(path, error);
            if (error)
                MyClientLog::Get().warn("Game textures for the HUD: cleanup failed for '{}' ({}).",
                                        path.filename().string(), error.message());
        };
        // Only these two legacy entries lived directly under game-data.
        removeMirror(mirrors / L"stamp.txt");
        removeMirror(mirrors / L"data");

        const auto pruneMirrors = [&] {
            using Candidate = std::pair<fs::file_time_type, fs::path>;
            std::vector<Candidate> others;
            std::error_code error;
            for (fs::directory_iterator it(mirrors, error), end; !error && it != end; it.increment(error)) {
                const auto& path = it->path();
                const auto key = path.filename().wstring();
                if (path == root || key.size() != 16 || key.find_first_not_of(L"0123456789abcdef") != key.npos)
                    continue;
                std::error_code entryError;
                if (!fs::is_directory(it->symlink_status(entryError))) continue;
                const auto used = fs::last_write_time(path / L"stamp.txt", entryError);
                others.emplace_back(entryError ? fs::file_time_type::min() : used, path);
            }
            if (error == std::errc::no_such_file_or_directory) return;
            if (error) {
                MyClientLog::Get().warn("Game textures for the HUD: mirror enumeration failed ({}).", error.message());
                return;
            }
            std::sort(others.rbegin(), others.rend());
            // Reserve one of the five slots for the current game even if its stamp is missing.
            for (size_t i = 4; i < others.size(); ++i) removeMirror(others[i].second);
        };
        WIN32_FILE_ATTRIBUTE_DATA info{};
        if (!GetFileAttributesExW(exe, GetFileExInfoStandard, &info)) {
            MyClientLog::Get().warn("Game textures for the HUD: the game exe cannot be read (error {}); nothing copied.", GetLastError());
            return;
        }
        const std::string stamp = "v4|" + utf8(gameDir.wstring()) + "|" +
            std::to_string((static_cast<unsigned long long>(info.nFileSizeHigh) << 32) | info.nFileSizeLow) + "|" +
            std::to_string((static_cast<unsigned long long>(info.ftLastWriteTime.dwHighDateTime) << 32) | info.ftLastWriteTime.dwLowDateTime);
        if (MyClientGameData::ReadStamp(root) == stamp && MyClientGameData::HasLooseItemTextures(root.wstring())) {
            std::error_code touchError;
            fs::last_write_time(root / L"stamp.txt", fs::file_time_type::clock::now(), touchError);
            if (touchError)
                MyClientLog::Get().warn("Game textures for the HUD: stamp timestamp update failed ({}).", touchError.message());
            pruneMirrors();
            MyClientLog::Get().info("Game textures for the HUD: copy in '{}' is up to date.", utf8(root.wstring()));
            return;
        }
        try
        {
            std::error_code ec;
            const fs::path from = gameDir / L"data" / L"resource_packs";
            const fs::path to = root / L"data" / L"resource_packs";
            MyClientLog::Get().info("Game textures for the HUD: copying from the game folder (runs in the background).");
            fs::remove(root / L"stamp.txt", ec);
            if (ec) {
                MyClientLog::Get().warn("Game textures for the HUD: stamp cleanup failed ({}); archives 0 (entries 0, extracted 0, bad 0).", ec.message());
                return;
            }
            fs::remove_all(root / L"data", ec);
            if (ec) {
                // Keep going: loose files are copied with overwrite_existing, so they still win over old extracted ones,
                // and stopping here would leave no stamp, which makes the HUD ignore the mirror (TextureFolder).
                MyClientLog::Get().warn("Game textures for the HUD: old mirror cleanup failed ({}); copying over it.", ec.message());
                ec.clear();
            }
            pruneMirrors();
            size_t files = 0, failed = 0, packs = 0;
            size_t archives = 0, entries = 0, extracted = 0, bad = 0;
            unsigned long long bytes = 0;
            unsigned long long extractedBytes = 0;
            const auto copy = [&](bool early) {
                const auto wanted = [early](const std::string& rel) {
                    return MyClientGameData::Wanted(rel) && (!early || MyClientGameData::Priority(rel));
                };
                struct ArchiveSource { fs::path file, packTarget; std::string dir; };
                std::vector<ArchiveSource> pendingArchives;
                for (fs::directory_iterator pack(from, ec), end; !ec && pack != end; pack.increment(ec))
                {
                    std::error_code inner;
                    const bool directory = pack->is_directory(inner);
                    if (inner) { ++failed; continue; }
                    if (!directory) continue;
                    packs++;
                    for (fs::recursive_directory_iterator it(pack->path(), inner), stop; !inner && it != stop; it.increment(inner))
                    {
                        std::error_code fileError;
                        const bool regular = it->is_regular_file(fileError);
                        if (fileError) { ++failed; continue; }
                        if (!regular) continue;
                        const fs::path relative = fs::relative(it->path(), pack->path(), fileError);
                        if (fileError) { ++failed; continue; }
                        std::string rel = utf8(relative.generic_wstring());
                        std::transform(rel.begin(), rel.end(), rel.begin(), [](unsigned char c) { return (char)std::tolower(c); });
                        if (MyClientGameData::StartsWith(rel, "__brarchive/") && MyClientGameData::EndsWith(rel, ".brarchive")) {
                            ++archives;
                            const auto dir = MyClientGameData::BrArchiveDir(rel);
                            if (dir.empty()) ++bad;
                            // A textures archive can contain the two texture lists as well as images.
                            else if (!early || dir == "textures" || dir == "textures/ui" ||
                                     MyClientGameData::Priority(dir + "/"))
                                pendingArchives.push_back({it->path(), to / pack->path().filename(), dir});
                            continue;
                        }
                        if (!wanted(rel)) continue;
                        const auto size = it->file_size(fileError);
                        if (fileError) { ++failed; continue; }
                        const fs::path target = to / pack->path().filename() / relative;
                        fs::create_directories(target.parent_path(), fileError);
                        if (fileError) { ++failed; continue; }
                        if (fs::copy_file(it->path(), target, fs::copy_options::overwrite_existing, fileError)) { ++files; bytes += size; }
                        else ++failed;
                    }
                    if (inner) ++failed;
                }
                // All loose files are copied first, regardless of directory iteration order.
                // Parse the entire archive before any writes; keep at most one <=64 MiB payload in memory.
                for (const auto& archive : pendingArchives) {
                    std::error_code readError;
                    const auto size = fs::file_size(archive.file, readError);
                    if (readError) { ++failed; continue; } // transient I/O must be retried next start
                    if (size > 64ull * 1024 * 1024) { ++bad; continue; }
                    std::ifstream input(archive.file, std::ios::binary);
                    std::vector<uint8_t> data(static_cast<size_t>(size));
                    if (!input || !input.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()))) {
                        ++failed; continue;
                    }
                    std::vector<MyClientGameData::BrEntry> contents;
                    size_t dataStart = 0;
                    if (!MyClientGameData::ParseBrArchive(data.data(), data.size(), contents, dataStart)) { ++bad; continue; }
                    entries += contents.size();
                    for (const auto& entry : contents) {
                        std::string name = entry.name;
                        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
                        const std::string rel = archive.dir + "/" + name;
                        if (!wanted(rel)) continue;
                        const fs::path target = archive.packTarget / fs::path(rel);
                        std::error_code writeError;
                        fs::create_directories(target.parent_path(), writeError);
                        if (writeError) { ++failed; continue; }
                        // CREATE_NEW enforces loose-file priority, including Windows case-insensitive aliases.
                        HANDLE output = CreateFileW(target.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
                        if (output == INVALID_HANDLE_VALUE) {
                            const auto error = GetLastError();
                            if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) ++failed;
                            continue;
                        }
                        DWORD written = 0;
                        const bool ok = WriteFile(output, data.data() + dataStart + entry.offset, entry.size, &written, nullptr) && written == entry.size;
                        CloseHandle(output);
                        if (ok) { ++files; ++extracted; bytes += entry.size; extractedBytes += entry.size; }
                        else { ++failed; fs::remove(target, writeError); } // never leave a truncated extracted image
                    }
                }
            };
            const auto writeStamp = [&](const char* suffix) {
                return MyClientGameData::WriteStamp(root, stamp + suffix);
            };
            copy(true);
            if (files && writeStamp("|early"))
                MyClientLog::Get().info("Game textures for the HUD: early copy {} files.", files);

            // Keep the counts for extracted files: CREATE_NEW skips these on the full pass.
            files = extracted;
            bytes = extractedBytes;
            failed = packs = archives = entries = bad = 0;
            ec.clear();
            copy(false);
            if (ec || !files)
            {
                MyClientLog::Get().warn("Game textures for the HUD: nothing copied from '{}' ({}); archives {} (entries {}, extracted {}, bad {}).",
                                      utf8(from.wstring()), ec ? ec.message() : "no files", archives, entries, extracted, bad);
                return;
            }
            // The HUD uses the mirror only while stamp.txt is not empty (TextureFolder), so a copy with some
            // failures still gets a stamp. "|partial" makes it differ from the expected stamp, so the next start
            // retries the copy, while the HUD keeps the icons that were copied.
            const bool partial = failed != 0;
            if (!writeStamp(partial ? "|partial" : "")) ++failed;
            MyClientLog::Get().info("Game textures for the HUD: copied {} files ({} KB, {} failed) of {} packs to '{}'; archives {} (entries {}, extracted {}, bad {}).{}",
                                  files, bytes / 1024, failed, packs, utf8(root.wstring()), archives, entries, extracted, bad,
                                  failed ? " Incomplete copy; retried on next start." : "");
        }
        catch (const std::exception& e)
        {
            MyClientLog::Get().warn("Game textures for the HUD: copy stopped: {}", e.what());
        }
    }).detach();
}

// The two steps of starting MyClient, whoever calls them: LeviLamina's mod loader (ll_mod_load / ll_mod_enable
// below) or MyClient's own start without LeviLamina (client/Standalone.cpp).
namespace MyClientStart {
bool Load();
bool Enable();
}

#if !MYCLIENT_STANDALONE
extern "C" __declspec(dllexport) bool ll_mod_load(void*) { return MyClientStart::Load(); }
extern "C" __declspec(dllexport) bool ll_mod_enable(void*) { return MyClientStart::Enable(); }
#endif

namespace {
// "Layout probe:" lines (game/VtableProbe.h): once per (vtable, slot) the DLL calls, the vtable and the function it
// reached, as RVAs. A run on a game build with headers gives the vtables a header-less build is matched against.
std::atomic<std::uint64_t> probeSeen[1024];
void ProbeSlot(void* const* table, unsigned slot)
{
    static const auto image = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    const std::uintptr_t at = reinterpret_cast<std::uintptr_t>(table);
    const std::uint64_t key = (static_cast<std::uint64_t>(at - image) << 12) ^ slot ^ 1;
    for (std::size_t i = (key * 0x9E3779B97F4A7C15ull) >> 54, n = 0; n < std::size(probeSeen); ++n, i = (i + 1) % std::size(probeSeen)) {
        std::uint64_t have = probeSeen[i].load(std::memory_order_relaxed);
        if (have == key) return;
        if (have == 0 && probeSeen[i].compare_exchange_strong(have, key)) {
            MyClientLog::Get().info("Layout probe: vtable {:#x} slot {} -> {:#x}", at - image, slot,
                                    reinterpret_cast<std::uintptr_t>(table[slot]) - image);
            return;
        }
        if (have == key) return;
    }
}
}  // namespace

bool MyClientStart::Load()
{
    // Before anything else is touched: is this a game build sigs.json supports, and does every fatal signature
    // match? If not, nothing is hooked (docs/version-update.md says what to do with the logs).
    const MyClientSigs::Verdict verdict = MyClientSigs::Check(MYCLIENT_GAME_VERSION, true);
    if (!verdict.start)
    {
        MyClientLog::Get().error("OriginX does not start on this Minecraft ({}): {}. See logs/startup.log and logs/sigcheck.log.",
                                 verdict.version, verdict.why);
        MyClientSigs::ShowNotStarted(verdict.version, verdict.why);
        return false;
    }
    MyClientGame::InstallTitleVersionHook();
    MyClientGame::vtableProbe = &ProbeSlot;
    MyClientLog::Get().info("Crash diagnostics: unhandled-exception minidump installed={} (local logs folder; best effort)", MyClientCrash::Install());
    MyClientLog::Get().info("Crash diagnostics: reload AV observer installed={} (first chance only; four candidate slots plus one unhandled slot; heap corruption writes heap-*.txt)", MyClientCrash::vectoredHandler != nullptr);
    loaded.store(true);
    // A start-up that stops before OriginX is enabled writes every thread's call stack to logs/startup.log (HangWatch.h).
    // Standalone: the enable step waits for the game window, up to 120 s after load (Standalone.cpp), so a slow
    // first start is not a hang there before 150 s.
#if MYCLIENT_STANDALONE
    MyClientDiag::StartHangWatch(enableFinished, 150);
#else
    MyClientDiag::StartHangWatch(enableFinished);
#endif
    // Before any of MyClient's hooks patch them: the first bytes of every game function MyClient uses.
    MyClientGame::SnapshotSignatures(MYCLIENT_GAME_VERSION);
    // The game's code as it sits in memory, once per game build, for finding functions without LeviLamina (GameImageDump.cpp).
    MyClientGame::DumpGameImage(MYCLIENT_GAME_VERSION, [](const std::string& line) {
        try { MyClientLog::Get().info("{}", line); } catch (...) {}
    });
    OpenCapeSizeGate();   // before any skin is registered
    MyClientLog::Get().info("OriginX loaded (built " __DATE__ " " __TIME__ " UTC): arrows, target coordinates, render FPS, armor, hold-to-zoom, full bright and Hive party acceptance.");
    StartGameDataMirror();
    // Before the game makes its window's swap chain (enable comes ~8 s later, after it): only its creation is
    // hooked here, a D3D12 device cannot be made this early.
    if (!MyClientGame::StartDrawing(false))
        MyClientLog::Get().warn("In-game drawing could not start at load; it is tried again when the mod is enabled.");
    return true;
}

bool MyClientStart::Enable()
{
    if (enabled.load()) return true;
    struct Finished { ~Finished() { enableFinished.store(true); } } finished;   // every return below counts
    // Before any hook: LeviLamina's stubs still lead to the game here (SignatureDump.cpp).
    MyClientGame::ResolveSignaturesBeforeHooks();
    // Real addresses of the functions only called (not hooked), for running without LeviLamina (SignatureDump.cpp).
    MyClientGame::FindRealAddresses(MYCLIENT_GAME_VERSION, [](const std::string& line) {
        try { MyClientLog::Get().info("{}", line); } catch (...) {}
    });
    if (!MyClientBridgeInitialize())
    {
        MyClientLog::Get().error("Cannot create HUD channel (Windows error {}).", GetLastError());
        return false;
    }
    warned = false;
    if (!resourceChannel.Open(GetCurrentProcessId(), true))
        MyClientLog::Get().warn("Resource counter unavailable: shared memory could not be created (Windows error {}).", GetLastError());
    if (!shulkerChannel.Open(GetCurrentProcessId(), true))
        MyClientLog::Get().warn("Shulker preview unavailable: shared memory could not be created (Windows error {}).", GetLastError());
    if (!tabListChannel.Open(GetCurrentProcessId(), true))
        MyClientLog::Get().warn("Tab list unavailable: shared memory could not be created (Windows error {}).", GetLastError());
    if (!skinChannel.Open(GetCurrentProcessId(), true))
        MyClientLog::Get().warn("Skin picture unavailable: shared memory could not be created (Windows error {}).", GetLastError());
    if (!itemCountChannel.Open(GetCurrentProcessId(), true))
        MyClientLog::Get().warn("Item Counter unavailable: shared memory could not be created (Windows error {}).", GetLastError());
    if (!inventoryHudChannel.Open(GetCurrentProcessId(), true))
        MyClientLog::Get().warn("Inventory HUD unavailable: shared memory could not be created (Windows error {}).", GetLastError());
    if (!skinRequests.Open(GetCurrentProcessId(), true))
        MyClientLog::Get().warn("Closet skin switching unavailable: shared memory could not be created (Windows error {}).", GetLastError());
    try
    {
        if (!MyClientGame::EnableFeatures())
            MyClientLog::Get().error("Zoom/FPS/armor unavailable: game symbol, hook or feature channel initialization failed. Arrow/target sampling remains enabled.");
        else if (!MyClientFpsBenchmark::Stage1::Start())
            MyClientLog::Get().warn("FPS benchmark: temporary control unavailable.");
        EnableShulkerHover(MyClientLog::Get());
        HookClientPacketHandler(MyClientLog::Get());
        LoadClosetSkin(MyClientLog::Get());
        if (!MyClientGame::EnableParty())
            MyClientLog::Get().error("Hive party unavailable: receive hook or party channel initialization failed.");
        if (!worldHooked)
        {
            static bool tickIn = false, exitIn = false;
            const int tick = tickIn ? 0 : LevelTickHook::hook();
            const int exit = exitIn ? 0 : LevelExitHook::hook();
            tickIn = tick == 0;
            exitIn = exit == 0;
            worldHooked = tickIn && exitIn;
            if (!worldHooked)
                MyClientLog::Get().error("World hooks failed (ClientLevel::_subTick {}, ClientInstance::onLevelExit {}).", tick, exit);
        }
    }
    catch (...)
    {
        Disable();
        MyClientLog::Get().error("Client event registration failed; rolled back subscriptions.");
        return false;
    }
    if (!worldHooked)
    {
        Disable();
        MyClientLog::Get().error("Cannot follow the client's world (tick / exit hooks).");
        return false;
    }
    enabled.store(true);
    MyClientLog::Get().info("OriginX enabled; waiting for a world.");
    // Functions LeviLamina has no symbol for, by address (GameRva.cpp). Some hooks go in later (in a world, or when
    // a feature is first switched on), so the count is written again a minute later.
    MyClientLog::Get().info("Game functions by address: {}", MyClientGame::RvaReport());
    MyClientLog::Get().info("Own hooks (MinHook, not LeviLamina's): {} put in{}{}; MyClient's own log: {}", MyClientHook::Installed(),
                            *MyClientHook::LastError() ? "; last refusal " : "", MyClientHook::LastError(),
                            std::filesystem::path(MyClientLog::FilePath()).string());
    if (const std::string off = MyClientHook::DisabledReport(); !off.empty())
        MyClientLog::Get().warn("Hooks left out by disabled-hooks.txt (diagnostics; their features stay off): {}", off);
    std::thread([] {
        std::this_thread::sleep_for(std::chrono::seconds(20));
        try { if (loaded.load()) MyClientLog::Get().info("Game functions by address (20 s): {}", MyClientGame::RvaReport()); } catch (...) {}
        try { MyClientLog::Get().info("Own hooks (20 s): {} put in{}{}", MyClientHook::Installed(),
                                      *MyClientHook::LastError() ? "; last refusal " : "", MyClientHook::LastError()); } catch (...) {}
        // The busiest hooks, every 30 s from now on (the FPS regression of 2026-11: which hook runs how often).
        (void)MyClientHook::CallReport(1.0);   // start counting from here
        (void)MyClientHook::TimeReport(1.0);
        for (int round = 1;; ++round)
        {
            std::this_thread::sleep_for(std::chrono::seconds(10));
            // test305: own time per hook every 10 s (the server slowdown); call counts stay every 30 s
            try { MyClientLog::Get().info("Hook time (test305, 10 s): {}", MyClientHook::TimeReport(10.0)); } catch (...) {}
            if (round % 3 == 0)
                try { MyClientLog::Get().info("Hook calls per second (30 s): {}", MyClientHook::CallReport(30.0)); } catch (...) {}
        }
    }).detach();
    // Bytes at each game function MyClient uses, for signatures that work without LeviLamina (SignatureDump.cpp).
    MyClientGame::StartSignatureDump(MYCLIENT_GAME_VERSION, [](const std::string& line) {
        try { if (loaded.load()) MyClientLog::Get().info("{}", line); } catch (...) {}
    });
    MyClientGame::StartPatchScan(MYCLIENT_GAME_VERSION, [](const std::string& line) {
        try { if (loaded.load()) MyClientLog::Get().info("{}", line); } catch (...) {}
    });
    return true;
}

#if !MYCLIENT_STANDALONE
extern "C" __declspec(dllexport) bool ll_mod_disable(void*)
{
    Disable();
    // The 60 s snapshot may precede joining a world. Include functions first used during play.
    try { MyClientLog::Get().info("Game functions by address (disable): {}", MyClientGame::RvaReport()); } catch (...) {}
    try { MyClientLog::Get().info("Own hooks (disable): {} put in", MyClientHook::Installed()); } catch (...) {}
    return true;
}

#endif

// No ll_mod_unload: MyClient's hooks stay in the game's code.
// Disable is supported; unload/replacement requires restarting Minecraft.
