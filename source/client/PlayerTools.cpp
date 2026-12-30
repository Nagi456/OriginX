// See PlayerTools.h.
#include "PlayerTools.h"

#include "../PlayerTools.h"
#include "../ScreenAnimations.h"
#include "ClientSlots.h"
#include "GameRva.h"
#include "GameState.h"
#include "GlassFaces.h"
#include "GameSymbols.h"
#include "Log.h"
#include "OwnHook.h"
#include "PartyAdapter.h"
#include "game/GameCalls.h"
#include "game/GameOptions.h"
#include "game/JavaChatGui.h"
#include "game/PlayerToolsView.h"
#include "game/WorldMap.h"
#include "game/WorldTypes.h"

#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>

class MinecraftUIRenderContext;
class IClientInstance;
class UIControl;
class ScreenContext;

namespace MyClientTools {
namespace {
namespace Options = MyClientGame::GameOptions;
namespace View = MyClientGame::ToolsView;
namespace GameWorld = MyClientGame::World;
namespace Calls = MyClientGame::Calls;

// As FeatureAdapter's kGameOptionsUsable: the settings' slots are not known on 26.45.
constexpr bool settingsUsable = std::string_view(MYCLIENT_GAME_VERSION) != "1.26.45";
MyClientFeatures::Tools wanted{};   // flags 0 while the HUD's lease is stale
bool ownWorld = false, offTheHive = false, lookedStart = false;
bool fogHooked = false, dollHooked = false, iconsHooked = false, cameraReady = false, jumpFound = settingsUsable;
InputHold inputHold;
SneakToggle sneakToggle;
CameraTilt cameraTilt;
std::atomic<float> leanNow{0.f};   // Camera Tilt: degrees to the right, for where the game sets its camera up
// CPS Limiter: written by the game's frame, read where the mouse comes in.
std::atomic<std::uint32_t> clickLimits{0};   // Tools.extras, 0 = no limiting now
std::atomic<std::uint16_t> clicksHeldBack{0};
std::atomic<bool> mouseComesBy{false};       // the mouse's hook is in place
Freelook freelook;
const void* freelookPlayer = nullptr;
MyClientFeatures::Effects effects{};
using EffectLookup = const void* (*)(const void* actor, std::uint32_t id);
EffectLookup effectLookup = nullptr;

LocalPlayer* PlayerNow()
{
    const auto client = MyClientGame::Client();
    return client ? Calls::LocalPlayerOf(*client) : nullptr;
}
Actor& ActorOf(LocalPlayer& player) { return const_cast<Actor&>(GameWorld::AsActor(GameWorld::AsPlayer(player))); }

// ---- the game's own settings ----
std::filesystem::path NoteFile(const char* name)
{
    wchar_t local[MAX_PATH * 2] = {};
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH * 2);
    if (!n || n >= MAX_PATH * 2) return {};
    return std::filesystem::path(local) / L"MyClient" / (std::string("setting-") + name + ".txt");
}
Option* FindOption(IOptionRegistry& options, std::string_view tag)
{
    for (int id = 0; id < 1024; ++id) {
        const auto option = Options::Find(options, id);
        if (option && *option && Options::ImplOf(**option) && Options::SaveTag(Options::ImplOf(**option)) == tag) return *option;
    }
    return nullptr;
}

// One on/off setting held at a value (ScreenAnimations.h), with the player's own noted outside the game.
// With a device: a setting that has a value for each of them (options.txt: the tag, then "_mouse" or "_gamepad").
struct Held {
    std::string tag, line;   // line: its name in options.txt
    std::optional<Options::Device> device;
    bool forced;
    MyClientScreens::SettingHold hold;
    IOptionRegistry* seen = nullptr;
    Option* option = nullptr;
    bool missing = false;

    Held(const char* name, bool value) : tag(name), line(name), forced(value), hold(value, Noted(line)) {}
    Held(const char* name, Options::Device whose, bool value)
        : tag(name), line(tag + (whose == Options::Device::Mouse ? "_mouse" : whose == Options::Device::Touch ? "_touch" : "_gamepad")),
          device(whose), forced(value), hold(value, Noted(line)) {}
    static bool Noted(const std::string& name)
    {
        std::error_code ec;
        const auto file = NoteFile(name.c_str());
        return !file.empty() && std::filesystem::exists(file, ec);
    }
    std::optional<bool> Value() const { return device ? Options::BoolValueOf(*option, *device) : std::optional<bool>(Options::BoolValueOf(*option)); }
    void Update(IOptionRegistry& options, bool want)
    {
        if (seen != &options) {   // a new set of settings: looked at from the start, with what is noted
            seen = &options;
            option = nullptr;
            hold = MyClientScreens::SettingHold(forced, hold.Noted());
        }
        if (missing || hold.Idle(want)) return;
        if (!option && !(option = FindOption(options, tag))) {
            missing = true;
            MyClientLog::Get().warn("Player tools: the game's setting {} was not found", tag);
            return;
        }
        const auto current = Value();
        if (!current) {
            missing = true;
            MyClientLog::Get().warn("Player tools: the game's setting {} has no value", line);
            return;
        }
        const auto step = hold.Next(want, *current);
        if (step.noteChanged) {
            std::error_code ec;
            if (const auto file = NoteFile(line.c_str()); !file.empty()) {
                if (hold.Noted()) {
                    std::filesystem::create_directories(file.parent_path(), ec);
                    std::ofstream(file, std::ios::binary | std::ios::trunc) << (forced ? "0" : "1");
                } else std::filesystem::remove(file, ec);
            }
        }
        if (!step.set) return;
        if (device) Options::Load(*option, line, *step.set ? "1" : "0");
        else Options::Load(*option, *step.set ? "1" : "0");
        const bool now = Value().value_or(!*step.set);
        MyClientLog::Get().info("Player tools: the game's setting {} set to {} (now {})", line, *step.set, now);
        if (now != *step.set) missing = true;   // refused: not asked again every frame
    }
};

// The game's FOV setting in degrees, 0 = unknown.
float FovSetting()
{
    static IOptionRegistry* seen = nullptr;
    static Option* option = nullptr;
    const auto client = settingsUsable ? MyClientGame::Client() : nullptr;
    if (!client) return 0.f;
    auto& options = MyClientGame::getOptions(*client);
    if (seen != &options) { seen = &options; option = FindOption(options, "gfx_field_of_view"); }
    if (!option) return 0.f;
    const float value = View::At<float>(option, View::FloatOptionValue);
    return value >= 10.f && value <= 170.f ? value : 0.f;
}

// Which world this is: looked at once a second (it copies the connection's description), and at once when `fresh`.
void LookAtServer(bool fresh)
{
    static std::uint64_t at = 0;
    const std::uint64_t now = GetTickCount64();
    if (!fresh && at && now - at < 1000) return;
    at = now;
    const auto client = MyClientGame::Client();
    std::string host;
    bool own = false;
    if (client) {
        own = MyClientGame::MapConnectionLocality() == 1 || MyClientGame::isInRealm(*client);
        host = MyClientGame::ConnectionHost();
    }
    ownWorld = own;
    offTheHive = client && OffTheHive(own, host, false);
}

void HoldKeys(LocalPlayer* player, std::uint32_t flags, bool playing)
{
    static const void* held = nullptr;
    if (!player) { held = nullptr; inputHold = {}; sneakToggle = {}; return; }
    if (held != player) { held = player; inputHold = {}; sneakToggle = {}; }
    auto* input = const_cast<View::MoveInput*>(MyClientGame::Own::ComponentOf<View::MoveInput>(ActorOf(*player)));
    if (!input) return;
    const auto* abilities = (flags & SneakSwitch) ? MyClientGame::Own::ComponentOf<View::Abilities>(ActorOf(*player)) : nullptr;
    const std::uint32_t sneaked = sneakToggle.Next(input->raw.keys, (flags & SneakSwitch) != 0, playing, abilities && View::Flying(*abilities));
    const std::uint32_t next = inputHold.Next(sneaked, input->raw.stick[1], flags, playing);
    if (next != input->raw.keys) input->raw.keys = next;
}

constexpr std::uint32_t ClicksOn = 1u << 31;   // in clickLimits: limiting now (PackExtras stays below it)
constexpr const char* DollSymbol = "MyClient::HudPlayerRenderer::render(context, client, owner, pass)";
constexpr const char* EffectIconsSymbol = "MyClient::HudMobEffectsRenderer::render(context, client, owner, pass)";
constexpr const char* ActorBatchSymbol = "MyClient::DataDrivenRendererV2::tryAddActor(actor, renderer, shadow context)";
constexpr const char* FogSymbol = "MyClient::LevelRendererCamera::setupFog(screen context, sky intensity)";

// Camera Tilt: how far to lean in the frame about to be drawn. Level while Freelook looks around.
void LeanCamera(LocalPlayer* player, bool leaning)
{
    static std::chrono::steady_clock::time_point before{};
    const auto now = std::chrono::steady_clock::now();
    const float seconds = std::chrono::duration<float>(now - before).count();
    before = now;
    GameWorld::Motion motion;
    if (!player || !GameWorld::MotionOf(ActorOf(*player), motion)) { HoldCameraLevel(); return; }
    const auto* flags = leaning ? MyClientGame::Own::ComponentOf<View::StatusFlags>(ActorOf(*player)) : nullptr;
    const bool gliding = flags && View::Gliding(*flags);
    const float yaw = motion.rotation->y;
    const float side = SideSpeed(yaw, motion.position->x - motion.previous->x, motion.position->z - motion.previous->z);
    leanNow.store(cameraTilt.Step(leaning && !freelook.On(), yaw, side, seconds, gliding, gliding ? ElytraTilt(wanted.extras) : WalkTilt(wanted.extras)),
                  std::memory_order_relaxed);
}

// The player's directions, for the drawing of its model.
struct Facing { float *rot, *prev, *head; };
std::optional<Facing> FacingOf(void* player)
{
    Actor& actor = ActorOf(*static_cast<LocalPlayer*>(player));
    GameWorld::Motion motion;
    if (!GameWorld::MotionOf(actor, motion)) return std::nullopt;
    auto* head = const_cast<View::HeadTurn*>(MyClientGame::Own::ComponentOf<View::HeadTurn>(actor));
    return Facing{&motion.rotation->x, &motion.previousRotation->x, head ? &head->now : nullptr};
}

// The list of creatures the game draws together (not in every setting; it falls back to drawing one by one itself, for
// example for armour). Kept out of it, the player is drawn through ActorRenderHook, where KeepFace holds the face still.
MYCLIENT_INSTANCE_HOOK(ActorBatchHook, MyClientHook::Priority::Normal, MyClientGame::Target(ActorBatchSymbol), bool,
                       Actor& actor, const void* renderer, std::uint8_t shadow)
{
    if (freelook.DrawnAlone(&actor, freelookPlayer)) return false;
    return origin(actor, renderer, shadow);
}

// The game's own doll, drawn in the HUD's box: its control is moved and sized for this one drawing.
MYCLIENT_INSTANCE_HOOK(HudDollHook, MyClientHook::Priority::Normal, MyClientGame::Target(DollSymbol), void,
                       MinecraftUIRenderContext& context, IClientInstance& client, UIControl& owner, int pass)
{
    const std::uint32_t flags = wanted.flags;
    const KeepFace face(freelook.On() ? PlayerNow() : nullptr);
    if (!(flags & DollOn)) { origin(context, client, owner, pass); return; }
    const View::Point screen = View::ScreenSize(&owner);
    const DollSpot spot = PlaceDoll(wanted.dollX, wanted.dollY, wanted.dollHeight, screen.x, screen.y);
    if (spot.size <= 0.f) { origin(context, client, owner, pass); return; }
    auto& time = View::At<float>(this, View::DollTime);
    auto& position = View::At<View::Point>(&owner, View::ControlPosition);
    auto& bits = View::At<std::uint8_t>(&owner, View::ControlFlags);
    auto& size = View::At<View::Point>(&owner, View::ControlSize);
    const float timeWas = time;
    const auto positionWas = position, sizeWas = size;
    const std::uint8_t bitsWas = bits;
    if (flags & DollAlways) time = 1.f;
    position = {spot.x, spot.y};
    size = {spot.size, spot.size};
    bits = static_cast<std::uint8_t>(bits & ~1u);
    origin(context, client, owner, pass);
    position = positionWas;
    size = sizeWas;
    bits = bitsWas;
    if (flags & DollAlways) time = timeWas;
}

// The game's own effect icons. Here and not in a resource pack, which the player's own pack would win against.
MYCLIENT_INSTANCE_HOOK(HudEffectIconsHook, MyClientHook::Priority::Normal, MyClientGame::Target(EffectIconsSymbol), void,
                       MinecraftUIRenderContext& context, IClientInstance& client, UIControl& owner, int pass)
{
    if (!HidesGameEffects(wanted.flags, effectLookup != nullptr)) origin(context, client, owner, pass);
}

MYCLIENT_INSTANCE_HOOK(SetupFogHook, MyClientHook::Priority::Normal, MyClientGame::Target(FogSymbol), void,
                       ScreenContext& context, float skyIntensity)
{
    origin(context, skyIntensity);
    if (!(wanted.flags & FogOn)) return;
    const auto* under = &View::At<std::uint8_t>(this, View::FogUnderwater[MyClientGame::ClientLayout::VersionIndex]);
    if (under[0] || under[1] || under[2]) return;   // water, lava and powder snow keep the game's
    auto& fog = View::At<View::Fog>(this, View::FogDistance[MyClientGame::ClientLayout::VersionIndex]);
    TintFog(fog.color, fog.start, fog.end, wanted.fogRgb, wanted.fogDensity);
}

// GuiData::displayClientMessage: a line in the player's own chat, sent to nobody. Called as the game's text packet handler
// does for a plain line; 26.70 and later take one more flag, which the older ones never look at.
constexpr const char* ChatSymbol = "MyClient::GuiData::displayClientMessage(message, filtered message, flags)";
using ChatLine = void (*)(GuiData* gui, const std::string& message, const std::optional<std::string>& filtered, std::uint32_t, bool);
ChatLine chatLine = nullptr;
DeathNote deathNote;

int DimensionNow(LocalPlayer& player)
{
    using RegionFn = BlockSource* (*)(const Actor*);
    static const auto regionOf = MyClientGame::ResolveFunction<RegionFn>(MyClientGame::Symbols::DimensionBlockSource);
    const auto client = MyClientGame::Client();
    const BlockSource* region = regionOf ? regionOf(&ActorOf(player)) : client ? MyClientGame::WorldMap::ClientRegion(*client) : nullptr;
    int dimension = -1;
    return region && MyClientGame::WorldMap::DimensionOf(*region, dimension) ? dimension : -1;
}

void NoteDeath(LocalPlayer* player, std::uint32_t health)
{
    if (!(wanted.flags & DeathChat) || !chatLine) { deathNote.LeftWorld(); return; }
    MyClientGame::WorldMap::Position at{};
    if (!player || !MyClientGame::WorldMap::ActorPosition(ActorOf(*player), at)) return;
    int points = 0;
    const bool known = MyClientFeatures::DecodeHealth(health, points);
    const DeathSpot here{at.x, at.y, at.z, known && points <= 0 ? DimensionNow(*player) : -1};
    std::string text;
    if (!deathNote.Tick(known, points, here, text, (wanted.flags & JapaneseText) != 0)) return;
    const auto client = MyClientGame::Client();
    if (!client) return;
    const auto gui = MyClientGame::JavaChatGui::Gui(*client);   // keeps GuiData alive while it is used
    if (gui.data) chatLine(gui.data, text, std::nullopt, 0, false);
}

void SampleEffects(LocalPlayer* player)
{
    effects.at = 0; effects.count = 0;
    if (!(wanted.flags & EffectsWanted) || !player) return;
    std::uint16_t count = 0;
    if (effectLookup) for (std::uint32_t id = 1; id <= EffectIdMax && count < MyClientFeatures::EffectsMax; ++id) {
        const auto* found = static_cast<const View::MobEffect*>(effectLookup(&ActorOf(*player), id));
        if (!found || found->id != id || found->ticks == 0) continue;
        effects.list[count++] = {id, found->level, found->ticks < 0 ? -1 : found->ticks};
    }
    effects.count = count;
    effects.at = GetTickCount64();
}
}   // namespace

void Install()
{
    static bool done = false;
    if (done) return;
    done = true;
    (void)HudDollHook::_AutoHookCount; (void)SetupFogHook::_AutoHookCount; (void)HudEffectIconsHook::_AutoHookCount; (void)ActorBatchHook::_AutoHookCount;
    dollHooked = MyClientGame::Target(DollSymbol) && HudDollHook::hook() == 0;
    iconsHooked = MyClientGame::Target(EffectIconsSymbol) && HudEffectIconsHook::hook() == 0;
    fogHooked = MyClientGame::Target(FogSymbol) && SetupFogHook::hook() == 0;
    const bool alone = MyClientGame::Target(ActorBatchSymbol) && ActorBatchHook::hook() == 0;
    effectLookup = MyClientGame::ResolveFunction<EffectLookup>("MyClient::GetMobEffect(actor, effect id)");
    chatLine = MyClientGame::ResolveFunction<ChatLine>(ChatSymbol);
    MyClientLog::Get().info("Player tools: paper doll={} fog={} effects={} game's effect icons={} own chat={} own body drawn alone={}", dollHooked, fogHooked, effectLookup != nullptr, iconsHooked, chatLine != nullptr, alone);
}

void Request(const MyClientFeatures::Tools& tools, bool fresh)
{
    wanted = tools;
    if (!fresh) wanted.flags = 0;
}

void Publish(MyClientFeatures::Effects& out, unsigned long long now)
{
    const std::uint32_t ready = AutoSneak | SneakSwitch | (mouseComesBy.load(std::memory_order_relaxed) ? ClicksLimited : 0u) | (cameraReady ? TiltOn : 0u) | (MyClientGlass::Ready() ? GlassJoined : 0u) | SprintHold | SprintRun | FovOn | FovSteady | FreelookOn | (jumpFound ? AutoJump : 0u) |
                                (fogHooked ? FogOn : 0u) | (dollHooked ? DollOn | DollAlways : 0u) | (effectLookup ? EffectsWanted : 0u) | (chatLine ? DeathChat : 0u);
    if (effects.at && now - effects.at > 1000) effects.at = 0;   // no world any more
    out = effects;
    out.ready = ready;
    out.heldBack = clicksHeldBack.load(std::memory_order_relaxed);
}

void BeforeFrame(bool active, bool menuOpen)
{
    if (!active) wanted.flags = 0;
    // Written once, as the frame's last word: a 0 in between would let clicks past the limit.
    struct Limits { std::uint32_t now = 0; ~Limits() { clickLimits.store(now, std::memory_order_relaxed); } } limits;
    const auto client = MyClientGame::Client();
    if (!client) { HoldCameraLevel(); return; }
    if (settingsUsable) {
        static Held jumpKeys("ctrl_autojump", Options::Device::Mouse, true), jumpPad("ctrl_autojump", Options::Device::GamePad, true), dollHidden("gfx_hidepaperdoll", false);
        auto& options = MyClientGame::getOptions(*client);
        jumpKeys.Update(options, (wanted.flags & AutoJump) != 0);
        jumpPad.Update(options, (wanted.flags & AutoJump) != 0);
        dollHidden.Update(options, dollHooked && (wanted.flags & DollOn));
        jumpFound = !jumpKeys.missing;
    }

    LocalPlayer* player = Calls::LocalPlayerOf(*client);
    constexpr std::uint32_t needsServer = SprintRun | FreelookOn | SneakSwitch | TiltOn;
    // Never on the last server's answer: asked again for a new player and as each look starts.
    const bool lookStarts = (wanted.flags & FreelookOn) && !freelook.On();
    static const void* lookedFor = nullptr;
    if (player && (wanted.flags & needsServer)) LookAtServer(lookedFor != player || (lookStarts && !lookedStart));
    lookedFor = (wanted.flags & needsServer) ? player : nullptr;
    lookedStart = lookStarts;
    const bool playing = player && MyClientGame::isInWorldAndNotShowingAnyMenuScreens(*client);
    HoldKeys(player, OnServer(wanted.flags, ownWorld) & (offTheHive ? ~0u : ~SneakSwitch), playing);
    LeanCamera(player, playing && !menuOpen && offTheHive && (wanted.flags & TiltOn));
    if (playing && !menuOpen && (wanted.flags & ClicksLimited)) limits.now = wanted.extras | ClicksOn;

    if (freelookPlayer != player) { freelookPlayer = player; freelook.Forget(); }
    const bool look = playing && !menuOpen && (wanted.flags & FreelookOn) && offTheHive;
    if (player && look != freelook.On()) {
        GameWorld::Motion motion;
        if (GameWorld::MotionOf(ActorOf(*player), motion)) freelook.Frame(look, &motion.rotation->x, &motion.previousRotation->x);
    }
}

void CameraReady(bool hooked) { cameraReady = hooked; }
void HoldCameraLevel() { cameraTilt.Forget(); leanNow.store(0.f, std::memory_order_relaxed); }
float CameraLean() { return leanNow.load(std::memory_order_relaxed); }

float Fov(float now)
{
    if (!(wanted.flags & FovOn)) return now;
    return ToolFov(now, FovSetting(), wanted.fov, (wanted.flags & FovSteady) != 0);
}

void BeforeTick()
{
    if (!freelook.On()) return;
    GameWorld::Motion motion;
    if (LocalPlayer* player = PlayerNow(); player && player == freelookPlayer && GameWorld::MotionOf(ActorOf(*player), motion))
        freelook.BeforeTick(&motion.rotation->x, &motion.previousRotation->x);
    else freelook.Forget();
}

void AfterTick(std::uint32_t health)
{
    LocalPlayer* player = PlayerNow();
    if (freelook.On()) {
        GameWorld::Motion motion;
        if (player && player == freelookPlayer && GameWorld::MotionOf(ActorOf(*player), motion))
            freelook.AfterTick(&motion.rotation->x, &motion.previousRotation->x);
        else freelook.Forget();
    }
    SampleEffects(player);
    NoteDeath(player, health);
}
bool WantsHealth() { return (wanted.flags & DeathChat) != 0; }
void LeftWorld() { deathNote.LeftWorld(); }

bool PassClick(int action, int data)
{
    static ClickLimit limit;
    mouseComesBy.store(true, std::memory_order_relaxed);
    const std::uint32_t limits = clickLimits.load(std::memory_order_relaxed);
    const bool pass = limit.Pass(action, data, GetTickCount64(), LeftLimit(limits), RightLimit(limits), limits != 0);
    if (!pass) clicksHeldBack.store(PackHeld(limit.left, limit.right), std::memory_order_relaxed);
    return pass;
}
KeepFace::KeepFace(const void* actor)
{
    if (!actor || !freelook.On() || actor != freelookPlayer) return;
    void* player = const_cast<void*>(freelookPlayer);
    if (const auto facing = FacingOf(player)) { freelook.BeforeDraw(facing->rot, facing->prev, facing->head); player_ = player; }
}
KeepFace::~KeepFace()
{
    if (!player_) return;
    if (const auto facing = FacingOf(player_)) freelook.AfterDraw(facing->rot, facing->prev, facing->head);
}
bool KeepsClick(int action, int data) { return freelook.On() && action >= 1 && action <= 3 && data != 0; }
}   // namespace MyClientTools
