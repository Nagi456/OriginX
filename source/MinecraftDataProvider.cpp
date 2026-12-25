#include "MotionBlur.h"
#include "HudSession.h"
#include "MinecraftDataProvider.h"
#include "GameDataMirror.h"
#include "BridgeChannel.h"
#include "FeatureChannel.h"
#include "GameLanguage.h"
#include "PartyChannel.h"
#include "ResourceChannel.h"
#include "ShulkerChannel.h"
#include "TabListChannel.h"
#include "SkinChannel.h"
#include "ChatChannel.h"
#include "ReplayCameraChannel.h"
#include "ReplayVideoChannel.h"

namespace MinecraftDataProvider {
namespace {
MyClientMap::Channel mapChannel;
MyClientMap::Shared mapSnapshot{};
MyClientMapFaces::Channel mapFacesChannel;
MyClientMapFaces::Shared mapFacesSnapshot{};
ULONGLONG mapFacesOpenAttempt = 0;
ULONGLONG mapOpenAttempt=0;
bool mapWanted=false,mapMobsWanted=false,mapCaveWanted=true;
MyClientIpc::Channel channel;
MyClientFeatures::Channel features;
MyClientParty::Channel party;
MyClientResources::Channel resources;
MyClientResources::Shared resourceSnapshot{};
ULONGLONG resourceOpenAttempt = 0;
MyClientShulker::Channel shulkers;
MyClientShulker::Shared shulkerSnapshot{};
ULONGLONG shulkerOpenAttempt = 0;
MyClientShulker::HoverChannel shulkerHover;
MyClientShulker::Hover shulkerHoverSnapshot{};
ULONGLONG shulkerHoverOpenAttempt = 0;
MyClientTabList::Channel tabLists;
MyClientTabList::Shared tabListSnapshot{};
ULONGLONG tabListOpenAttempt = 0;
MyClientSkin::Channel skins;
MyClientReplayCameraChannel::Channel replayCamera;   // HUD -> DLL (this side creates it)
DWORD replayCameraPid = 0;
MyClientReplayVideo::Channel replayVideo;   // HUD <-> DLL, editor preview and export (this side creates it)
DWORD replayVideoPid = 0;
ULONGLONG skinOpenAttempt = 0;
uint32_t skinSerial = 0;          // of the channel (per game process)
uint32_t skinChanges = 0;         // goes up whenever skinRgba changed: the HUD redraws its head then
std::vector<uint8_t> skinRgba;    // kept after the game closes: the last skin seen
uint32_t skinW = 0, skinH = 0;
bool skinNoPicture = false;       // the game said: a persona / own-model skin (the default head is shown)
MyClientSkin::RequestChannel skinRequests;   // the Closet: "wear this skin" (opened when needed)
uint32_t skinRequestSerial = 0;              // of the last request written (0 = none)
MyClientJavaChat::Channel javaChat;
MyClientJavaChat::Snapshot lastJavaChat{};
MyClientChat::Channel chatRequests;          // Command Hotkeys: "say this" (opened when needed)
uint32_t chatRequestSerial = 0;
MyClientItemCount::Channel itemCount;       // Item Counter (opened when needed)
MyClientInventoryHud::Channel inventoryHud;   // Inventory HUD (the same)
MyClientSchematic::Channel schematic;       // Schematic (the same)
MyClientChat::Channel replayJoinRequests;    // Replay Mod: "join the replay server" (opened when needed)
uint32_t replayJoinSerial = 0;
MyClientParty::Shared partySnapshot{};
ULONGLONG partyOpenAttempt = 0;
MyClientFeatures::Telemetry featureSnapshot{};
MyClientFeatures::Server serverSnapshot{};
MyClientFeatures::Stats statsSnapshot{}, statsPrevious{}, statsRate{};
ULONGLONG statsPreviousAt = 0;
ULONGLONG featureOpenAttempt = 0;
DWORD processId = 0;
char armorItems[4][32] = {};   // Armor HUD icons: item id per slot from the DLL
ULONGLONG clockAt = 0, clockMovedAt = 0;   // Day Timer: last clock from the DLL, last time its value changed
int32_t clockTime = 0;
uint32_t healthField = 0;   // Health Warning, fresh with clockAt (MyClientFeatures::DecodeHealth)
MyClientFeatures::Debug debugSnapshot{};   // Debug Menu, fresh with clockAt
MyClientFeatures::Look lookSnapshot{};   // Block Details, fresh with clockAt
MinecraftDataProvider::Gpu gpuSnapshot{};   // Debug Menu: the game's GPU (stays while the DLL channel is open)
ULONGLONG lastOpenAttempt = 0;
Status status = Status::Disconnected;
bool arrowsKnown = false;
ULONGLONG inWorldAt = 0; // last time the DLL reported a local player (frame had inventory data)
uint32_t arrows = 0;
bool zoomRequested = false;
bool fullbrightRequested = false;
bool nametagRequested = false;
bool hitboxRequested = false;
bool nickRequested = false;
bool replayRequested = false;
bool replayBuffer = false;   // keep the session from joining so recording can start mid-game
bool hitEffectCrit = false, hitEffectMagic = false;   // Hit Effect module (DLL spawns the particles)
MyClientFeatures::Tools toolsField{};                  // the player's tools (PlayerTools.h)
MyClientFeatures::Effects effectsSnapshot{};
MyClientTools::HeldBack heldBack;                       // CPS Limiter: clicks kept from the game
uint32_t motionBlurField = 0;                          // Motion Blur (MyClientMotionBlur::Encode)
uint32_t blockAnimationField = 0;                      // Block Animation (MyClientFeatures::EncodeBlockAnimation)
uint32_t blockAnimationFlags = 0;                      // what the DLL says about it (BlockAnimationHooked), with comboAt
char gameLanguageCode[16] = {};                         // Game Language: the game's language (DLL -> HUD), fresh with stats.at
uint32_t gameLanguageFlags = 0;                         // LangSwitchable | LangFailed
uint32_t gameLanguageApplied = 0;                       // the last request the DLL carried out (langAppliedSeq)
bool gameLanguageOtherVersion = false;                  // the channel is a DLL's of another version: restart the game
bool gameLanguageWatch = false;                         // HUD -> DLL langWatch
std::string gameLanguageRequested;                      // the last code asked for, its number and when (ShownLanguage)
uint32_t gameLanguageRequestedSeq = 0;
uint64_t gameLanguageRequestedAt = 0;
bool leftHandRequested = false;   // Left Hand module (DLL mirrors the first-person held item)
uint32_t frameGenBits = 0;   // Frame Generation request (bits 27..31 of the autoRq field)
MinecraftDataProvider::ComboState comboSnapshot{};
uint64_t comboAt = 0;
float framePresentedFps = 0; uint32_t frameGenState = 0;   // from the DLL, with featureSnapshot
bool shulkerHoverRequested = false;   // Shulker Preview (DLL hides the game's tooltip under the HUD's popup)
bool hudMenuOpen = false;         // the HUD menu has the focus (the DLL closes the pause screen that causes)
uint32_t entityDistanceBits = 0;   // Optimization: entity render distance, already encoded for command.reserved
uint32_t frameGenWide = 0;          // Frame Generation multiplier x2..x10 for Shared.frameGenMultiplier, 0 = off
uint32_t optimizeBits = 0;         // Optimization extras, already encoded for Shared.optimize
char replayPath[264] = {};
char nickText[32] = {};
uint32_t hitboxFilter = 1;
HitboxLook hitboxLook;
bool outlineRequested = false;
bool texturesRequested = false;
uint32_t autoRqMode = 0;
uint32_t renderChunks = 0, renderCounter = 0;   // Render Distance request (0 chunks = none)
uint32_t texturesSeq = 0;
uint32_t outlineRgb = 0x50B4FF;
uint32_t zoomKey = 'C';
uint32_t zoomFactorX100 = 300;
TargetBlockData target;
BlockOutlineData block;
BlockOutlineScreenData screen;

void ClearSnapshot()
{
    arrowsKnown = false;
    arrows = 0;
    target = {};
    block = {};
    screen = {};
}
}

bool Initialize(HWND window)
{
    Shutdown();
    if (!IsWindow(window)) return false;
    GetWindowThreadProcessId(window, &processId);
    return processId != 0;
}

void Shutdown()
{
    if (features.Data() && features.Lock()) { features.Data()->command = {}; features.Unlock(); }
    features.Close(); comboSnapshot = {}; comboAt = 0; featureSnapshot = {}; serverSnapshot = {}; statsSnapshot = {}; statsPrevious = {}; statsRate = {}; statsPreviousAt = 0; featureOpenAttempt = 0;
    resources.Close(); resourceSnapshot = {}; resourceOpenAttempt = 0;
    mapChannel.Close(); mapSnapshot={}; mapOpenAttempt=0;
    mapFacesChannel.Close(); mapFacesSnapshot={}; mapFacesOpenAttempt=0;
    shulkers.Close(); shulkerSnapshot = {}; shulkerOpenAttempt = 0;
    shulkerHover.Close(); shulkerHoverSnapshot = {}; shulkerHoverOpenAttempt = 0;
    tabLists.Close(); tabListSnapshot = {}; tabListOpenAttempt = 0;
    skins.Close(); skinOpenAttempt = 0; skinSerial = 0;
    skinRequests.Close(); skinRequestSerial = 0;
    javaChat.Close();
    lastJavaChat = {};
    chatRequests.Close(); chatRequestSerial = 0;
    replayJoinRequests.Close(); replayJoinSerial = 0;
    itemCount.Close();
    inventoryHud.Close();
    schematic.Close();
    if (party.Data() && party.Lock()) { party.Data()->config = {}; party.Unlock(); }
    party.Close(); partySnapshot = {}; partyOpenAttempt = 0;
    replayCamera.Close(); replayCameraPid = 0;
    replayVideo.Close(); replayVideoPid = 0;
    channel.Close();
    processId = 0;
    lastOpenAttempt = 0;
    status = Status::Disconnected;
    inWorldAt = 0;
    zoomRequested = false;
    fullbrightRequested = false;
    nametagRequested = false;
    hitboxRequested = false;
    nickRequested = false;
    replayRequested = false;
    entityDistanceBits = 0;
    optimizeBits = 0;
    outlineRequested = false;
    texturesRequested = false; autoRqMode = 0; renderChunks = 0;
    ClearSnapshot();
}

void Tick(HWND window)
{
    DWORD currentPid = 0;
    if (!IsWindow(window) || !GetWindowThreadProcessId(window, &currentPid))
    {
        Shutdown();
        return;
    }
    if (currentPid != processId && !Initialize(window)) return;

    ClearSnapshot();
    const ULONGLONG now = GetTickCount64();
    // The feature data is kept from the last good read: a lock that is busy for a moment must not blank
    // it (the settings pages flashed "UNAVAILABLE"). It is cleared when the channel is closed or invalid.
    if(mapWanted && !mapChannel.Data() && (!mapOpenAttempt || now-mapOpenAttempt>=500)) {
        mapOpenAttempt=now;mapChannel.Open(processId,false);
    }
    if(mapChannel.Data() && mapChannel.Lock()) {
        auto* data=mapChannel.Data();
        if(MyClientMap::Valid(*data,processId)) {
            mapSnapshot=*data;data->hudAt=now;data->wantMap=mapWanted?1u:0u;data->wantCave=mapCaveWanted?1u:0u;
            data->wantMobs=mapWanted && mapMobsWanted && MyClientMap::AutoMobs(data->locality,data->realm!=0)?1u:0u;
            mapChannel.Unlock();
        } else {mapChannel.Unlock();mapChannel.Close();}
    }
    // The players' faces: read right after the map, so the slots its mobs name are the ones written with them.
    if(mapWanted && mapMobsWanted && !mapFacesChannel.Data() && (!mapFacesOpenAttempt || now-mapFacesOpenAttempt>=500)) {
        mapFacesOpenAttempt=now;mapFacesChannel.Open(processId,false);
    }
    if(mapFacesChannel.Data() && mapFacesChannel.Lock()) {
        if(MyClientMapFaces::Valid(*mapFacesChannel.Data(),processId)) {mapFacesSnapshot=*mapFacesChannel.Data();mapFacesChannel.Unlock();}
        else {mapFacesChannel.Unlock();mapFacesChannel.Close();mapFacesSnapshot={};}
    }
    partySnapshot = {};
    resourceSnapshot = {};
    shulkerSnapshot = {};
    shulkerHoverSnapshot = {};
    tabListSnapshot = {};
    if (!resources.Data() && (!resourceOpenAttempt || now - resourceOpenAttempt >= 500)) {
        resourceOpenAttempt = now; resources.Open(processId, false);
    }
    if (resources.Data() && resources.Lock()) {
        const auto snapshot = *resources.Data();
        resources.Unlock();
        if (MyClientResources::Valid(snapshot, processId)) resourceSnapshot = snapshot;
        else resources.Close();
    }
    if (!skins.Data() && (!skinOpenAttempt || now - skinOpenAttempt >= 500)) {
        skinOpenAttempt = now;
        if (skins.Open(processId, false)) skinSerial = 0;
    }
    if (skins.Data()) {
        std::vector<uint8_t> rgba;
        uint32_t w = 0, h = 0, flags = 0;
        if (skins.TakeIfNew(processId, skinSerial, rgba, w, h, flags)) {
            if (w && h) { skinRgba.swap(rgba); skinW = w; skinH = h; skinChanges++; skinNoPicture = false; }
            else if (flags & MyClientSkin::NoClassicPicture) {   // a persona / own-model skin: the default head
                skinRgba.clear(); skinW = skinH = 0; skinChanges++; skinNoPicture = true;
            }   // plain "none" (no player) keeps the last skin
        }
    }
    if (!shulkers.Data() && (!shulkerOpenAttempt || now - shulkerOpenAttempt >= 500)) {
        shulkerOpenAttempt = now; shulkers.Open(processId, false);
    }
    if (shulkers.Data() && shulkers.Lock()) {
        const auto snapshot = *shulkers.Data();
        shulkers.Unlock();
        if (MyClientShulker::Valid(snapshot, processId)) shulkerSnapshot = snapshot;
        else shulkers.Close();
    }
    if (!shulkerHover.Data() && (!shulkerHoverOpenAttempt || now - shulkerHoverOpenAttempt >= 500)) {
        shulkerHoverOpenAttempt = now; shulkerHover.Open(processId, false);
    }
    if (shulkerHover.Data() && shulkerHover.Lock()) {
        const auto snapshot = *shulkerHover.Data();
        shulkerHover.Unlock();
        if (MyClientShulker::Valid(snapshot, processId)) shulkerHoverSnapshot = snapshot;
        else shulkerHover.Close();
    }
    if (!tabLists.Data() && (!tabListOpenAttempt || now - tabListOpenAttempt >= 500)) {
        tabListOpenAttempt = now; tabLists.Open(processId, false);
    }
    if (tabLists.Data() && tabLists.Lock()) {
        const auto snapshot = *tabLists.Data();
        tabLists.Unlock();
        if (MyClientTabList::Valid(snapshot, processId)) tabListSnapshot = snapshot;
        else tabLists.Close();
    }
    if (!party.Data() && (!partyOpenAttempt || now - partyOpenAttempt >= 500)) {
        partyOpenAttempt = now; party.Open(processId, false);
    }
    if (party.Data() && party.Lock()) {
        partySnapshot = *party.Data(); party.Unlock();
        if (!MyClientParty::Valid(partySnapshot, processId)) { party.Close(); partySnapshot = {}; }
    }
    if (!features.Data() && (!featureOpenAttempt || now - featureOpenAttempt >= 500)) {
        featureOpenAttempt = now;
        uint32_t header[4] = {};
        // Game Language: a DLL of an older, smaller layout cannot be mapped at this size; its header still says so.
        if (!features.Open(processId, false))
            gameLanguageOtherVersion = MyClientFeatures::Channel::ReadHeader(processId, header) &&
                                       MyClientFeatures::OtherVersion(header[0], header[1], header[2]) && header[3] == processId;
    }
    if (!features.Data()) { comboSnapshot = {}; comboAt = 0; blockAnimationFlags = 0; gameLanguageCode[0] = 0; gameLanguageFlags = 0; featureSnapshot = {}; serverSnapshot = {}; statsSnapshot = {}; statsRate = {}; statsPreviousAt = 0; }
    if (features.Data() && features.Lock(2)) {
        const auto snapshot = *features.Data();
        features.Unlock();
        if (MyClientFeatures::Valid(snapshot, processId)) {
            std::memcpy(replayPath, snapshot.recPath, sizeof(replayPath)); replayPath[sizeof(replayPath) - 1] = 0;
            featureSnapshot = snapshot.telemetry; serverSnapshot = snapshot.server; statsSnapshot = snapshot.stats;
            comboSnapshot = {(snapshot.comboFlags & 1u) != 0, snapshot.combo}; comboAt = snapshot.comboAt;
            blockAnimationFlags = snapshot.blockAnimationFlags;
            effectsSnapshot = snapshot.effects;
            heldBack.Take(effectsSnapshot.heldBack);
            std::memcpy(gameLanguageCode, snapshot.langCurrent, sizeof(gameLanguageCode)); gameLanguageCode[sizeof(gameLanguageCode) - 1] = 0;
            gameLanguageFlags = snapshot.langFlags; gameLanguageApplied = snapshot.langAppliedSeq; gameLanguageOtherVersion = false;
            framePresentedFps = snapshot.presentedFps; frameGenState = snapshot.frameGen;
            std::memcpy(armorItems, snapshot.armorItems, sizeof(armorItems));
            for (auto& item : armorItems) item[sizeof(item) - 1] = 0;
            if (snapshot.clockAt) {
                // The first value after joining a world counts as moving until it proves otherwise.
                if (!clockAt || snapshot.clockTime != clockTime) clockMovedAt = now;
                clockTime = snapshot.clockTime;
            }
            clockAt = snapshot.clockAt;
            healthField = snapshot.clockReserved;
            debugSnapshot = snapshot.debug;
            lookSnapshot = snapshot.look;
            {
                char name[sizeof(snapshot.gpuName)];
                std::memcpy(name, snapshot.gpuName, sizeof(name)); name[sizeof(name) - 1] = 0;
                gpuSnapshot = {name, snapshot.gpuDirectX, snapshot.gpuFeatureLevel, snapshot.gpuVideoMb, snapshot.gpuVendor, snapshot.gpuDriver};
            }
            debugSnapshot.lookBlock[sizeof(debugSnapshot.lookBlock) - 1] = 0;
            debugSnapshot.biome[sizeof(debugSnapshot.biome) - 1] = 0;
            // Per-second call counts of the DLL's game hooks (shown in the detail screens for diagnosis).
            if (!statsPreviousAt) { statsPrevious = statsSnapshot; statsPreviousAt = now; }
            else if (now - statsPreviousAt >= 1000) {
                const double seconds = static_cast<double>(now - statsPreviousAt) / 1000.0;
                const auto rate = [&](uint32_t current, uint32_t previous) {
                    return static_cast<uint32_t>(static_cast<double>(static_cast<uint32_t>(current - previous)) / seconds + 0.5);
                };
                statsRate = {statsSnapshot.at,
                             rate(statsSnapshot.lightBuild, statsPrevious.lightBuild), rate(statsSnapshot.lightSplit, statsPrevious.lightSplit),
                             rate(statsSnapshot.lightCreate, statsPrevious.lightCreate), rate(statsSnapshot.nameTag, statsPrevious.nameTag),
                             rate(statsSnapshot.nameTagLocal, statsPrevious.nameTagLocal), rate(statsSnapshot.outline, statsPrevious.outline),
                             rate(statsSnapshot.tessColor, statsPrevious.tessColor), 0, 0, 0};
                statsPrevious = statsSnapshot; statsPreviousAt = now;
            }
        }
        else {
            // Game Language: a DLL of another channel version has no language fields, or not at this place (2026-11-28
            // review): say "restart" rather than "waiting" for ever.
            gameLanguageOtherVersion = MyClientFeatures::OtherVersion(snapshot.magic, snapshot.version, snapshot.size) && snapshot.pid == processId;
            features.Close(); featureSnapshot = {}; serverSnapshot = {}; statsSnapshot = {}; statsRate = {}; statsPreviousAt = 0; gameLanguageCode[0] = 0; gameLanguageFlags = 0;
        }
    }
    if (!channel.Data())
    {
        if (lastOpenAttempt && now - lastOpenAttempt < 500) return;
        lastOpenAttempt = now;
        if (!channel.Open(processId, false))
        {
            status = Status::Disconnected;
            return;
        }
    }

    const DWORD result = channel.Lock(0); // Never block the HUD render loop.
    if (result != WAIT_OBJECT_0)
    {
        if (result == WAIT_ABANDONED) channel.Unlock();
        status = Status::Stale;
        return;
    }
    const MyClientIpc::SharedData snapshot = *channel.Data();
    channel.Unlock();

    if (!MyClientIpc::HasValidHeader(snapshot, processId))
    {
        status = Status::InvalidData;
        channel.Close();
        return;
    }
    if (!snapshot.hasFrame)
    {
        status = Status::WaitingForData;
        return;
    }
    const ULONGLONG snapshotTime = GetTickCount64();
    if (snapshot.publishedAt > snapshotTime ||
        snapshotTime - snapshot.publishedAt > MyClientIpc::StaleAfterMs)
    {
        status = Status::Stale;
        return;
    }
    if (!IsValidFrame(snapshot.frame))
    {
        status = Status::InvalidData;
        return;
    }

    const auto& f = snapshot.frame;
    status = Status::Live;
    arrowsKnown = (f.flags & MYCLIENT_HAS_ARROWS) != 0;
    if (arrowsKnown) inWorldAt = GetTickCount64();
    arrows = f.arrowCount;
    if (f.flags & MYCLIENT_HAS_TARGET)
    {
        target = {true, f.blockX, f.blockY, f.blockZ};
    }
    if (f.flags & MYCLIENT_HAS_BOUNDS)
    {
        block = {true, f.minX, f.minY, f.minZ, f.maxX, f.maxY, f.maxZ};
    }
    if (f.flags & MYCLIENT_HAS_PROJECTION)
    {
        RECT clientRect{};
        if (!GetClientRect(window, &clientRect) || clientRect.right <= 0 ||
            clientRect.bottom <= 0 || clientRect.right > 32768 || clientRect.bottom > 32768)
            return;
        screen.valid = true;
        for (int i = 0; i < 8; ++i)
        {
            screen.points[i].x = HudSession::Project(f.points[i].x, clientRect.right);
            screen.points[i].y = HudSession::Project(f.points[i].y, clientRect.bottom);
        }
    }
}

// True only while the game is inside a world/server. The DLL's per-frame screen check (Stats.reserved,
// refreshed every frame on every screen) answers at once on leaving. Older DLLs fall back to the level
// tick's frame, which simply stops when the world is left, so it only ends once that frame goes stale.
bool IsInWorld()
{
    if (MyClientFeatures::Fresh(statsSnapshot.at, GetTickCount64(), 500) &&
        MyClientFeatures::HasFlag(statsSnapshot.reserved, MyClientFeatures::GameWorldKnown))
        return MyClientFeatures::HasFlag(statsSnapshot.reserved, MyClientFeatures::GameInWorld);
    return status == Status::Live && inWorldAt &&
           GetTickCount64() - inWorldAt <= 1500;
}

// True only when the DLL says for sure that no world or server is loaded (the title screen). An older DLL,
// or none, never says so, and then the menu still opens everywhere.
bool IsOutOfWorld()
{
    return MyClientFeatures::Fresh(statsSnapshot.at, GetTickCount64(), 500) &&
           MyClientFeatures::HasFlag(statsSnapshot.reserved, MyClientFeatures::GameWorldKnown) &&
           !MyClientFeatures::HasFlag(statsSnapshot.reserved, MyClientFeatures::GameInWorld);
}

// The DLL refreshes Stats.at from its per-frame render hook, which runs on every screen.
bool IsGameRunning()
{
    return status == Status::Live || MyClientFeatures::Fresh(statsSnapshot.at, GetTickCount64(), 3000);
}

int IsOnTitleScreen()
{
    if (!MyClientFeatures::Fresh(statsSnapshot.at, GetTickCount64(), 1000) ||
        !MyClientFeatures::HasFlag(statsSnapshot.reserved, MyClientFeatures::GameTitleKnown))
        return -1;
    return MyClientFeatures::HasFlag(statsSnapshot.reserved, MyClientFeatures::GameOnTitle) ? 1 : 0;
}

bool GetArrowCount(uint32_t& count)
{
    count = arrows;
    return arrowsKnown;
}
Status GetStatus() { return status; }
const wchar_t* GetStatusText()
{
    switch (status)
    {
    case Status::Disconnected: return L"DLL: not connected";
    case Status::WaitingForData: return L"DLL: waiting for game data";
    case Status::Live: return L"Game data: receiving";
    case Status::Stale: return L"Game data: stale";
    case Status::InvalidData: return L"Game data: incompatible / invalid";
    }
    return L"Game data: unknown";
}
const TargetBlockData& GetTargetBlockData() { return target; }
const BlockOutlineData& GetBlockOutlineData() { return block; }
const BlockOutlineScreenData& GetBlockOutlineScreenData() { return screen; }
void UpdateBlockOutlineData(const BlockOutlineData& data) { block = data; }
void UpdateBlockOutlineScreenData(const BlockOutlineScreenData& data) { screen = data; }
void ClearBlockOutlineData() { block = {}; screen = {}; target = {}; }
const std::vector<uint8_t>& GetSkin(uint32_t& width, uint32_t& height, uint32_t& changes) {
    width = skinW; height = skinH; changes = skinChanges; return skinRgba;
}
SkinRequestState RequestSkin(const std::vector<uint8_t>& rgba, uint32_t width, uint32_t height, bool slim, const std::string& name) {
    if (!processId) return SkinRequestState::NoGame;
    if (!skinRequests.Data() && !skinRequests.Open(processId, false)) return SkinRequestState::OldDll;   // a DLL without the Closet request
    uint32_t serial = 0;
    if (!skinRequests.Send(processId, rgba, width, height, slim, name, serial)) return SkinRequestState::Failed;
    skinRequestSerial = serial;
    return SkinRequestState::Waiting;
}
SkinRequestState SkinRequestAnswer() {
    if (!processId || !skinRequestSerial || !skinRequests.Data()) return SkinRequestState::None;
    switch (skinRequests.Answer(processId, skinRequestSerial)) {
    case MyClientSkin::Result::Sent: return SkinRequestState::Sent;
    case MyClientSkin::Result::Saved: return SkinRequestState::Saved;
    case MyClientSkin::Result::NoPlayer: return SkinRequestState::NoPlayer;
    case MyClientSkin::Result::Failed: return SkinRequestState::Failed;
    case MyClientSkin::Result::Unsupported: return SkinRequestState::Unsupported;
    default: return SkinRequestState::Waiting;
    }
}
SkinRequestState RequestCape(uint32_t id, const std::vector<uint8_t>& rgba) {
    if (!processId) return SkinRequestState::NoGame;
    if (!skinRequests.Data() && !skinRequests.Open(processId, false)) return SkinRequestState::OldDll;
    uint32_t serial = 0;
    if (!skinRequests.SendCape(processId, id, rgba, serial)) return SkinRequestState::Failed;
    skinRequestSerial = serial;
    return SkinRequestState::Waiting;
}
uint32_t CapeChoice() {
    if (!processId || (!skinRequests.Data() && !skinRequests.Open(processId, false))) return 0;
    return skinRequests.CapeChoice(processId);
}
bool JavaChatSnapshot(bool enabled, MyClientJavaChat::Snapshot& out) {
    // OFF can still be pending at the title: observe the actually applied profile even when requested OFF.
    if (!processId || (!javaChat.IsOpen() && !javaChat.Open(processId, false))) return false;
    if (!javaChat.ReadAndRequest(processId, enabled, out)) return false;
    lastJavaChat = out;
    return true;
}
int JavaChatJsonSupport() {
    return MyClientFeatures::JavaChatJsonSupportOf(featureSnapshot.fullbrightAvailable,
        MyClientFeatures::Fresh(statsSnapshot.at, GetTickCount64(), 3000));
}
int JavaChatAvailability() {
    return MyClientFeatures::JavaChatAvailabilityOf(featureSnapshot.fullbrightAvailable,
        MyClientFeatures::Fresh(statsSnapshot.at, GetTickCount64(), 3000));
}
bool JavaChatReady() { return lastJavaChat.ready && MyClientJavaChat::Fresh(lastJavaChat.at, GetTickCount64()); }
bool SkinHasNoPicture() { return skinNoPicture; }
ChatRequestState SendChatLine(const std::string& utf8) {
    if (!processId) return ChatRequestState::NoGame;
    const std::string line = MyClientChat::Clean(utf8);
    if (line.empty()) return ChatRequestState::Empty;
    if (!chatRequests.IsOpen() && !chatRequests.Open(processId, false)) return ChatRequestState::OldDll;   // a DLL without Command Hotkeys
    uint32_t serial = 0;
    if (!chatRequests.Send(processId, line, serial)) return ChatRequestState::Busy;
    chatRequestSerial = serial;
    return ChatRequestState::Waiting;
}
ChatRequestState ChatLineAnswer() {
    if (!processId || !chatRequestSerial || !chatRequests.IsOpen()) return ChatRequestState::None;
    switch (chatRequests.Answer(processId, chatRequestSerial)) {
    case MyClientChat::Result::Sent: return ChatRequestState::Sent;
    case MyClientChat::Result::NoPlayer: return ChatRequestState::NoPlayer;
    case MyClientChat::Result::Empty: return ChatRequestState::Empty;
    case MyClientChat::Result::Failed: return ChatRequestState::Failed;
    default: return ChatRequestState::Waiting;
    }
}
ReplayJoinState RequestReplayJoin(uint16_t port) {
    if (!processId) return ReplayJoinState::NoGame;
    if (!replayJoinRequests.IsOpen() && !replayJoinRequests.Open(processId, false, MyClientChat::ReplayJoinName))
        return ReplayJoinState::OldDll;   // a DLL that cannot join by itself: the HUD opens the link
    uint32_t serial = 0;
    if (!replayJoinRequests.Send(processId, "127.0.0.1:" + std::to_string(port), serial)) return ReplayJoinState::Busy;
    replayJoinSerial = serial;
    return ReplayJoinState::Waiting;
}
ReplayJoinState ReplayJoinAnswer() {
    if (!processId || !replayJoinSerial || !replayJoinRequests.IsOpen()) return ReplayJoinState::None;
    switch (replayJoinRequests.Answer(processId, replayJoinSerial)) {
    case MyClientChat::Result::Sent: return ReplayJoinState::Joining;
    case MyClientChat::Result::Failed: return ReplayJoinState::Failed;
    default: return ReplayJoinState::Waiting;
    }
}
void SetSkin(std::vector<uint8_t> rgba, uint32_t width, uint32_t height) {
    if (rgba.size() < static_cast<size_t>(width) * height * 4) return;
    skinRgba = std::move(rgba); skinW = width; skinH = height; skinChanges++;
}
bool GetResources(MyClientResources::Counts& counts) {
    counts = {};
    if (!MyClientResources::Fresh(resourceSnapshot.at, GetTickCount64())) return false;
    counts = resourceSnapshot.counts; return true;
}
void SetMapWanted(bool map,bool mobs,bool cave){mapWanted=map;mapMobsWanted=mobs;mapCaveWanted=cave;}
bool GetMap(MyClientMap::Shared& out){if(!MyClientMap::Fresh(mapSnapshot.at,GetTickCount64()))return false;out=mapSnapshot;return true;}
bool GetMapFaces(MyClientMapFaces::Shared& out){if(!MyClientMap::Fresh(mapFacesSnapshot.at,GetTickCount64()))return false;out=mapFacesSnapshot;return true;}
bool GetShulkers(MyClientShulker::Shared& out) {
    out = {};
    if (!MyClientShulker::Fresh(shulkerSnapshot.at, GetTickCount64())) return false;
    out = shulkerSnapshot; return true;
}
bool GetShulkerHover(MyClientShulker::HoverBox& out, uint32_t* guiScale100) {
    out = {};
    if (guiScale100) *guiScale100 = 0;
    if (!shulkerHoverSnapshot.active || !MyClientShulker::HoverFresh(shulkerHoverSnapshot.at, GetTickCount64())) return false;
    out = shulkerHoverSnapshot.box;
    if (guiScale100) *guiScale100 = shulkerHoverSnapshot.guiScale100;
    return true;
}
// Item Counter: the DLL's channel, opened once it exists (retried at most twice a second).
bool OpenItemCount() {
    if (itemCount.IsOpen()) return true;
    static uint64_t lastTry = 0;
    const uint64_t now = GetTickCount64();
    if (!processId || now - lastTry < 500) return false;
    lastTry = now;
    return itemCount.Open(processId, false);
}
void SetItemCounterWanted(bool on) {
    if (on && OpenItemCount()) itemCount.SetWanted(processId, GetTickCount64());
}
bool GetItemCount(MyClientItemCount::Shared& out) {
    out = {};
    return OpenItemCount() && itemCount.Read(processId, GetTickCount64(), out);
}
bool ItemCounterReady() { return OpenItemCount(); }
// Inventory HUD: its own channel, opened the same way (only while the module is on).
bool OpenInventoryHud() {
    if (inventoryHud.IsOpen()) return true;
    static uint64_t lastTry = 0;
    const uint64_t now = GetTickCount64();
    if (!processId || now - lastTry < 500) return false;
    lastTry = now;
    return inventoryHud.Open(processId, false);
}
void WantInventoryHud() {
    if (OpenInventoryHud()) inventoryHud.Want(processId, GetTickCount64());
}
bool GetInventoryHud(MyClientInventoryHud::Slot (&out)[MyClientInventoryHud::Slots]) {
    return inventoryHud.IsOpen() && inventoryHud.Read(processId, GetTickCount64(), out);
}
// Schematic: its own channel, opened the same way (only while the module is on).
bool OpenSchematic() {
    if (schematic.IsOpen()) return true;
    static uint64_t lastTry = 0;
    const uint64_t now = GetTickCount64();
    if (!processId || now - lastTry < 500) return false;
    lastTry = now;
    return schematic.Open(processId, false);
}
void SetSchematic(const MyClientSchematic::Request& want) {
    if (OpenSchematic()) schematic.Want(processId, want, GetTickCount64());
}
bool GetSchematic(MyClientSchematic::Status& out) {
    MyClientSchematic::Status now{};
    if (!OpenSchematic() || !schematic.Now(processId, GetTickCount64(), now)) return false;
    out = now;
    return true;
}
bool GetSchematicCounts(std::uint32_t load, std::vector<std::uint32_t>& placed, std::map<std::string, std::uint32_t>& held) {
    return OpenSchematic() && schematic.Counts(processId, load, placed, held);
}
bool GetTabList(MyClientTabList::Shared& out) {
    out = {};
    if (!MyClientTabList::Fresh(tabListSnapshot.at, GetTickCount64())) return false;
    out = tabListSnapshot; return true;
}
bool GetFps(float& fps) {
    fps = 0;
    if (!MyClientFeatures::Fresh(featureSnapshot.fpsAt, GetTickCount64()) ||
        !std::isfinite(featureSnapshot.fps) || featureSnapshot.fps <= 0 || featureSnapshot.fps > 10000) return false;
    fps = featureSnapshot.fps; return true;
}
ComboState Combo() {
    if (!features.Data() || !MyClientFeatures::Fresh(comboAt, GetTickCount64())) return {};
    return comboSnapshot;
}
bool GetWorldClock(int32_t& time, bool& moving) {
    const ULONGLONG now = GetTickCount64();
    if (!MyClientFeatures::Fresh(clockAt, now, 1500)) return false;
    time = clockTime;
    moving = clockMovedAt && now - clockMovedAt < 3000;
    return true;
}
bool GetPlayerHealth(int& points) {
    if (!MyClientFeatures::Fresh(clockAt, GetTickCount64(), 1500)) return false;
    return MyClientFeatures::DecodeHealth(healthField, points);
}
bool GetGpu(Gpu& out) {
    if (!features.Data() || gpuSnapshot.name.empty()) return false;
    out = gpuSnapshot;
    return true;
}
bool GetDebug(MyClientFeatures::Debug& out) {
    if (!MyClientFeatures::Fresh(clockAt, GetTickCount64(), 1500)) return false;
    out = debugSnapshot;
    return true;
}
bool GetLook(MyClientFeatures::Look& out) {
    if (!MyClientFeatures::Fresh(clockAt, GetTickCount64(), 1500) || !lookSnapshot.known) return false;
    out = lookSnapshot;
    out.name[sizeof(out.name) - 1] = out.tags[sizeof(out.tags) - 1] = out.held[sizeof(out.held) - 1] = 0;
    return true;
}
std::string GetArmorItem(unsigned slot) {
    if (slot >= 4 || !MyClientFeatures::Fresh(featureSnapshot.armorAt, GetTickCount64())) return {};
    return armorItems[slot];
}
std::wstring GameDirectoryUncached();
std::wstring GameDirectory() {
    // Asked several times per HUD frame: the answer only changes with the game process, so it is kept.
    static DWORD cachedFor = 0;
    static std::wstring cached;
    if (processId && processId == cachedFor && !cached.empty()) return cached;
    cachedFor = processId;
    cached = GameDirectoryUncached();
    return cached;
}
namespace {
uint64_t gameTextureRevision = 0;
}
uint64_t GameTextureRevision() {
    return gameTextureRevision;
}
std::wstring GameTextureDirectory() {
    static ULONGLONG checkedAt = 0;
    static bool checked = false;
    static std::wstring answer, previousGame;
    static std::string previousStamp;
    const ULONGLONG now = GetTickCount64();
    if (checked && now - checkedAt < 1000) return answer;
    checked = true;
    checkedAt = now;
    const auto game = GameDirectory();
    const auto root = MyClientGameData::MirrorRoot(game);
    auto stamp = root.empty() ? std::string() : MyClientGameData::ReadStamp(root);
    auto folder = MyClientGameData::TextureFolder(game, root, stamp);
    if (game != previousGame || stamp != previousStamp || folder != answer) ++gameTextureRevision;
    previousGame = game;
    previousStamp = std::move(stamp);
    answer = std::move(folder);
    return answer;
}
std::wstring GameDirectoryUncached() {
    if (!processId) return {};
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId);
    if (!process) return {};
    wchar_t path[MAX_PATH * 2] = {};
    DWORD size = MAX_PATH * 2;
    const bool ok = QueryFullProcessImageNameW(process, 0, path, &size) != 0;
    CloseHandle(process);
    if (!ok) return {};
    std::wstring dir(path, size);
    const auto slash = dir.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : dir.substr(0, slash);
}
MyClientFeatures::Armor GetArmor(unsigned slot) {
    if (slot >= 4 || !MyClientFeatures::Fresh(featureSnapshot.armorAt, GetTickCount64()) ||
        !MyClientFeatures::ValidArmor(featureSnapshot.armor[slot])) return {};
    return featureSnapshot.armor[slot];
}
bool GetCamera(Camera& out) {
    const auto& t = featureSnapshot;
    if (!MyClientFeatures::Fresh(t.camAt, GetTickCount64(), MyClientFeatures::CommandLeaseMs)) return false;
    const float v[] = {t.camX, t.camY, t.camZ, t.camYaw, t.camPitch, t.camFov};
    for (float f : v) if (!std::isfinite(f)) return false;
    if (t.camFov < 5.f || t.camFov > 170.f) return false;
    out = {t.camX, t.camY, t.camZ, t.camYaw, t.camPitch, t.camFov};
    return true;
}
bool IsZoomApplied() {
    return MyClientFeatures::Fresh(featureSnapshot.zoomAt, GetTickCount64(), MyClientFeatures::CommandLeaseMs) && featureSnapshot.zoomActive == 1;
}
namespace {
// Zoom, Full Bright and Nametag share one command record, so always write them together.
void WriteCommand() {
    if (!features.Data() || !features.Lock(2)) return;
    if (MyClientFeatures::Valid(*features.Data(), processId)) {
        std::memcpy(features.Data()->nick, nickText, sizeof(nickText));
        features.Data()->optimize = optimizeBits;
        features.Data()->frameGenMultiplier = frameGenWide;
        features.Data()->blockAnimation = blockAnimationField;
        features.Data()->motionBlur = motionBlurField;
        features.Data()->tools = toolsField;
        features.Data()->langWatch = gameLanguageWatch ? 1u : 0u;
        std::memcpy(features.Data()->hitboxRgb, hitboxLook.colors, sizeof(hitboxLook.colors));
        features.Data()->hitboxEye = hitboxLook.eye;
        features.Data()->hitboxLook = hitboxLook.look;
        features.Data()->hitboxPeriodMs = hitboxLook.periodMs;
        features.Data()->command = {GetTickCount64(), zoomRequested ? 1u : 0u, zoomKey,
                                    fullbrightRequested ? 1u : 0u, nametagRequested ? 1u : 0u,
                                    outlineRequested ? 1u : 0u, outlineRgb,
                                    texturesSeq, texturesRequested ? (MyClientFeatures::TexturesOn | (IsLiveTexturesAvailable() ? MyClientFeatures::TexturesLive : 0u)) : 0u, MyClientFeatures::EncodeAutoRqField(autoRqMode, renderChunks, renderCounter) | (leftHandRequested ? MyClientFeatures::LeftHandBit : 0u) | (hudMenuOpen ? MyClientFeatures::HudMenuBit : 0u) | (shulkerHoverRequested ? MyClientFeatures::ShulkerHoverBit : 0u) | frameGenBits, zoomFactorX100 | (hitboxRequested ? 0x10000u : 0u) | ((hitboxFilter & 0xFu) << 17) | (nickRequested ? 0x200000u : 0u) | (replayRequested ? 0x400000u : 0u) | (replayBuffer ? 0x20000000u : 0u) | (hitEffectCrit ? 0x40000000u : 0u) | (hitEffectMagic ? 0x80000000u : 0u) | entityDistanceBits};
    }
    features.Unlock();
}
}
void SetZoomRequested(bool requested, uint32_t key, uint32_t factorX100) {
    zoomRequested = requested; zoomKey = key; zoomFactorX100 = factorX100;
    WriteCommand();
}
bool IsFullbrightApplied() {
    return MyClientFeatures::Fresh(featureSnapshot.fullbrightAt, GetTickCount64(), MyClientFeatures::CommandLeaseMs) &&
           MyClientFeatures::HasFlag(featureSnapshot.fullbrightActive, MyClientFeatures::FlagFullbright);
}
bool IsFullbrightAvailable() { return MyClientFeatures::HasFlag(featureSnapshot.fullbrightAvailable, MyClientFeatures::FlagFullbright); }
// Name tag status rides on the FPS heartbeat (the DLL refreshes it every frame).
bool IsNametagApplied() {
    return MyClientFeatures::Fresh(featureSnapshot.fpsAt, GetTickCount64(), MyClientFeatures::CommandLeaseMs * 4) &&
           MyClientFeatures::HasFlag(featureSnapshot.fullbrightActive, MyClientFeatures::FlagNametag);
}
// Where Ping can be measured: the server the game is connected to (RakNet only).
bool GetPingTarget(std::string& host, int& port) {
    char text[64]; uint32_t number = 0;
    if (!MyClientFeatures::PingTarget(serverSnapshot, GetTickCount64(), text, number)) return false;
    host = text; port = static_cast<int>(number);
    return true;
}
// Calls per second of each hooked game function; false while the DLL's counters are not arriving.
bool GetHookRates(MyClientFeatures::Stats& rates) {
    if (!MyClientFeatures::Fresh(statsSnapshot.at, GetTickCount64(), 3000) || !statsPreviousAt || !statsRate.at) return false;
    rates = statsRate; return true;
}
// What the DLL says it holds for Block Outline (lease state and colour), for the detail screen.
bool GetOutlineEcho(bool& leaseFresh, uint32_t& rgb) {
    if (!MyClientFeatures::Fresh(statsSnapshot.at, GetTickCount64(), 3000)) return false;
    leaseFresh = (statsSnapshot.outlineEcho & 0x01000000u) != 0;
    rgb = statsSnapshot.outlineEcho & 0xFFFFFFu;
    return true;
}
void SetAutoRq(uint32_t mode) { autoRqMode = mode; WriteCommand(); }
void SetRenderDistance(uint32_t chunks, uint32_t counter) { renderChunks = chunks; renderCounter = counter; WriteCommand(); }
// Texture-pack switching: the HUD only reports "on" and a request counter; the DLL does the reload.
void SetTextures(bool on, uint32_t sequence) {
    texturesRequested = on;   // the in-world apply bit is added when the DLL reports FlagLiveTextures (WriteCommand)
    texturesSeq = sequence;
    WriteCommand();
}
bool IsTexturesAvailable() { return MyClientFeatures::HasFlag(featureSnapshot.fullbrightAvailable, MyClientFeatures::FlagTextures); }
bool IsLiveTexturesAvailable() { return MyClientFeatures::HasFlag(featureSnapshot.fullbrightAvailable, MyClientFeatures::FlagLiveTextures); }
bool FastScreensMissing() {
    return MyClientFeatures::Fresh(featureSnapshot.fpsAt, GetTickCount64(), MyClientFeatures::CommandLeaseMs * 4) &&
           !MyClientFeatures::HasFlag(featureSnapshot.fullbrightAvailable, MyClientFeatures::FlagFastScreens);
}
bool GetTextureReloads(uint32_t& count) {
    if (!MyClientFeatures::Fresh(statsSnapshot.at, GetTickCount64(), 3000)) return false;
    count = statsSnapshot.texReloads;
    return true;
}
bool IsNametagAvailable() { return MyClientFeatures::HasFlag(featureSnapshot.fullbrightAvailable, MyClientFeatures::FlagNametag); }
bool IsOutlineAvailable() { return MyClientFeatures::HasFlag(featureSnapshot.fullbrightAvailable, MyClientFeatures::FlagOutline); }
bool IsOutlineRunning() {
    return MyClientFeatures::Fresh(featureSnapshot.fpsAt, GetTickCount64(), MyClientFeatures::CommandLeaseMs * 4) &&
           MyClientFeatures::HasFlag(featureSnapshot.fullbrightActive, MyClientFeatures::FlagOutline);
}
bool IsOutlineColored() {
    return MyClientFeatures::Fresh(featureSnapshot.fpsAt, GetTickCount64(), MyClientFeatures::CommandLeaseMs * 4) &&
           MyClientFeatures::HasFlag(featureSnapshot.fullbrightActive, MyClientFeatures::FlagOutlineColored);
}
void SetOutlineRequested(bool requested, uint32_t rgb) {
    outlineRequested = requested;
    outlineRgb = rgb & 0xFFFFFFu;
    WriteCommand();
}
void SetEntityDistance(uint32_t blocks, bool players) {
    entityDistanceBits = MyClientFeatures::EncodeEntityDistance(blocks, players);
}
void SetOptimize(bool cullMobs, bool cullItems, bool cullMisc, bool hideNameTags, uint32_t playerBlocks, bool uncapFps, uint32_t extras) {
    optimizeBits = MyClientFeatures::EncodeOptimize(cullMobs, cullItems, cullMisc, hideNameTags, playerBlocks, uncapFps) | extras;
}
void SetReplayRequested(bool requested) {
    replayRequested = requested;
    WriteCommand();
}
void SetReplayBuffer(bool keep) {
    replayBuffer = keep;
}
DWORD GamePid() { return processId; }
void SetLeftHand(bool on) {
    leftHandRequested = on;
}
void SetFrameGen(bool on, int multiplier, int method, bool pacing) {
    frameGenBits = on ? MyClientFeatures::EncodeFrameGen(static_cast<uint32_t>(multiplier), static_cast<uint32_t>(method), pacing) : 0u;
    frameGenWide = on ? static_cast<uint32_t>(std::clamp(multiplier, 2, static_cast<int>(MyClientFeatures::FrameGenMaxMultiplier))) : 0u;
}
bool GetFrameGen(float& addedFps, uint32_t& state) {
    addedFps = 0; state = MyClientFeatures::FrameGenOff;
    if (!MyClientFeatures::Fresh(featureSnapshot.fpsAt, GetTickCount64()) || !std::isfinite(framePresentedFps) ||
        framePresentedFps < 0 || framePresentedFps > 10000 ||
        MyClientFeatures::FrameGenStateOf(frameGenState) > MyClientFeatures::FrameGenUnavailable) return false;
    addedFps = framePresentedFps; state = MyClientFeatures::FrameGenStateOf(frameGenState); return true;
}
uint32_t FrameGenRealFps() {
    float fps = 0; uint32_t state = 0;
    if (!GetFrameGen(fps, state) || state != MyClientFeatures::FrameGenRunning) return 0;
    return MyClientFeatures::FrameGenRealFpsOf(frameGenState);
}
void SetShulkerHover(bool on) {
    shulkerHoverRequested = on;
}
void SetHudMenuOpen(bool open) {
    if (hudMenuOpen == open) return;
    hudMenuOpen = open;
    WriteCommand();   // at once: the game opens its pause screen as soon as the menu takes the focus
}
int GameChatState() {
    if (!MyClientFeatures::Fresh(statsSnapshot.at, GetTickCount64(), 500) ||
        !(statsSnapshot.reserved & MyClientFeatures::GameChatKnown)) return -1;
    return (statsSnapshot.reserved & MyClientFeatures::GameChatOpen) ? 1 : 0;
}
bool IsGameMenuOpen() {
    if (!MyClientFeatures::Fresh(statsSnapshot.at, GetTickCount64(), 1000)) return false;
    return MyClientFeatures::HasFlag(statsSnapshot.reserved, MyClientFeatures::GameScreenKnown) &&
           MyClientFeatures::HasFlag(statsSnapshot.reserved, MyClientFeatures::GameMenuOpen);
}
void SetHitEffect(bool on, bool crit, bool magic) {
    hitEffectCrit = on && crit;
    hitEffectMagic = on && magic;
}
void SetMotionBlur(bool on, uint32_t strength) { motionBlurField = MyClientMotionBlur::Encode(on, strength); }
void SetTools(const MyClientFeatures::Tools& tools) { toolsField = tools; }
const MyClientTools::HeldBack& ClicksHeldBack() { return heldBack; }
uint32_t ToolsReady() { return features.Data() ? effectsSnapshot.ready : 0u; }
bool GetEffects(MyClientFeatures::Effects& out) {
    if (!features.Data() || !effectsSnapshot.at || !MyClientFeatures::Fresh(effectsSnapshot.at, GetTickCount64(), 2000) ||
        effectsSnapshot.count > MyClientFeatures::EffectsMax) return false;
    out = effectsSnapshot;
    return true;
}
void SetBlockAnimation(bool on, int amount) { blockAnimationField = MyClientFeatures::EncodeBlockAnimation(on, amount); }
// Game Language: the number lives in the channel (read and raised under its lock), so a restarted HUD or DLL can neither
// skip nor repeat a request.
uint32_t RequestGameLanguage(const char* code) {
    if (!code || !features.Data() || !features.Lock(2)) return 0;
    uint32_t sent = 0;
    if (MyClientFeatures::Valid(*features.Data(), processId)) {
        auto& shared = *features.Data();
        MyClientGameLanguage::CopyCode(shared.langRequest, code);
        shared.langRequestSeq = shared.langRequestSeq + 1 ? shared.langRequestSeq + 1 : 1;
        gameLanguageRequested = code; gameLanguageRequestedSeq = shared.langRequestSeq; gameLanguageRequestedAt = GetTickCount64();
        sent = shared.langRequestSeq;
    }
    features.Unlock();
    return sent;
}
// Toggle sound: the DLL plays it inside the game (FeatureData.h toggleSound). False when no running game takes it.
bool RequestToggleSound(uint32_t sound) {
    if (!MyClientFeatures::Fresh(statsSnapshot.at, GetTickCount64(), 1000)) return false;
    if (!features.Data() || !features.Lock(2)) return false;
    bool sent = false;
    if (MyClientFeatures::Valid(*features.Data(), processId)) {
        auto& shared = *features.Data();
        const uint32_t number = ((shared.toggleSound >> 4) + 1) & 0x0FFFFFFFu;
        shared.toggleSound = ((number ? number : 1u) << 4) | (sound & 0xFu);
        sent = true;
    }
    features.Unlock();
    return sent;
}
std::string GameLanguageCurrent() {
    const uint64_t now = GetTickCount64();
    if (!MyClientFeatures::Fresh(statsSnapshot.at, now, 3000)) return {};
    return MyClientGameLanguage::ShownLanguage(gameLanguageCode, gameLanguageRequested, gameLanguageRequestedSeq,
                                               gameLanguageApplied, gameLanguageRequestedAt, now);
}
int GameLanguageState() {
    return MyClientGameLanguage::HudState(features.Data() && MyClientFeatures::Fresh(statsSnapshot.at, GetTickCount64(), 3000),
                                          gameLanguageFlags, gameLanguageOtherVersion && !features.Data());
}
void GameLanguageAnswer(uint32_t& appliedSeq, uint32_t& flags) {
    const bool fresh = features.Data() && MyClientFeatures::Fresh(statsSnapshot.at, GetTickCount64(), 3000);
    appliedSeq = fresh ? gameLanguageApplied : 0;
    flags = fresh ? gameLanguageFlags : 0;
}
void SetGameLanguageWatch(bool on) { gameLanguageWatch = on; }
int BlockAnimationState() {
    if (!features.Data() || !MyClientFeatures::Fresh(comboAt, GetTickCount64())) return 0;
    return (blockAnimationFlags & MyClientFeatures::BlockAnimationHooked) ? 1 : 2;
}
bool GetReplayStatus(ReplayStatus& out) {
    const auto& t = featureSnapshot;
    if (!MyClientFeatures::Fresh(t.recAt, GetTickCount64(), 4000)) return false;
    out.bytes = t.recBytes; out.packets = t.recPackets; out.seconds = t.recSeconds;
    std::memcpy(out.path, replayPath, sizeof(out.path));
    return true;
}
void SetNickRequested(bool requested, const char* utf8Name) {
    nickRequested = requested;
    std::memset(nickText, 0, sizeof(nickText));
    if (utf8Name) {
        size_t n = std::strlen(utf8Name);
        if (n > sizeof(nickText) - 1) { n = sizeof(nickText) - 1; while (n > 0 && (static_cast<unsigned char>(utf8Name[n]) & 0xC0) == 0x80) n--; }
        std::memcpy(nickText, utf8Name, n);
    }
    WriteCommand();
}
void SetHitboxRequested(bool requested, uint32_t filter, const HitboxLook& look) {
    hitboxRequested = requested; hitboxFilter = filter; hitboxLook = look;
    WriteCommand();
}
void SetNametagRequested(bool requested) {
    nametagRequested = requested;
    WriteCommand();
}
void SetFullbrightRequested(bool requested) {
    fullbrightRequested = requested;
    WriteCommand();
}
bool IsZoomRequested() { return zoomRequested; }
void SetPartyRequested(bool enabled, const std::vector<std::wstring>& tags) {
    MyClientParty::Config config{};
    config.at = GetTickCount64(); config.enabled = enabled ? 1u : 0u;
    // Reject the whole config on invalid entries or overflow, never silently
    // accept only a prefix of the user's registered list.
    if (tags.size() > MyClientParty::MaxPlayers) config.enabled = 0;
    else for (const auto& wide : tags) {
        std::string tag;
        for (wchar_t c : wide) { if (static_cast<uint32_t>(c) > 127) { config.enabled = 0; break; } tag += static_cast<char>(c); }
        if (!MyClientParty::ValidTag(tag)) { config.enabled = 0; break; }
        std::memcpy(config.tags[config.count++], tag.c_str(), tag.size()+1);
    }
    if (!party.Data() || !party.Lock()) return;
    if (MyClientParty::Valid(*party.Data(), processId)) party.Data()->config = config;
    party.Unlock();
}
const wchar_t* GetPartyStatusText() {
    if (!party.Data() || !MyClientParty::Fresh(partySnapshot.at, GetTickCount64(), 2000)) return L"Hive: waiting for DLL / world";
    switch (partySnapshot.status) {
    case MyClientParty::Status::Waiting: return L"Hive: waiting for world";
    case MyClientParty::Status::Disabled: return L"Hive: off / check registered tags";
    case MyClientParty::Status::OtherServer: return L"Hive: server address not confirmed";
    case MyClientParty::Status::Ready: return L"Hive: waiting for registered invitation";
    case MyClientParty::Status::Sent: return L"Hive: accept command sent (unconfirmed)";
    case MyClientParty::Status::UnknownFormat: return L"Hive: unknown invite format (ignored)";
    case MyClientParty::Status::Failed: return L"Hive: command send failed";
    }
    return L"Hive: invalid status";
}
}

namespace MinecraftDataProvider {
// The replay camera path for the DLL (ReplayCameraChannel.h), every HUD tick while a game is attached.
void PublishReplayCamera(const std::vector<MyClientReplayCamera::Keyframe>& path, bool active, double timeMs, float speed, bool paused,
                         uint64_t timeAtMicros)
{
    if (!processId) return;
    if (replayCameraPid != processId || !replayCamera.Data()) {
        replayCameraPid = processId;
        if (!replayCamera.Open(processId, true)) return;
    }
    replayCamera.Publish(processId, path, active, timeMs, speed, paused, timeAtMicros);
}
}  // namespace MinecraftDataProvider

namespace MinecraftDataProvider {
bool ReplayVideo(const std::function<void(MyClientReplayVideo::Shared&)>& f)
{
    if (!processId) return false;
    if (replayVideoPid != processId || !replayVideo.IsOpen()) {
        replayVideoPid = processId;
        if (!replayVideo.Open(processId, true)) return false;
    }
    const DWORD pid = processId;
    return replayVideo.With([&](MyClientReplayVideo::Shared& s) {
        if (!MyClientReplayVideo::Valid(s, pid)) MyClientReplayVideo::Reset(s, pid);
        f(s);
    });
}
}  // namespace MinecraftDataProvider
