#pragma once
// Auto Jump / Sneak / Sprint, FOV Changer, Fog Color, Freelook, Paper Doll and Potion Effects (test335): what the HUD
// asks of the DLL, and the logic both sides share. Nothing of the game here: tests/player_tools.cpp.
#include "ClientTimer.h"   // ClickWindow
#include "PartyData.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace MyClientTools {

constexpr int TicksASecond = 20;

// ---- Request.flags (HUD -> DLL) ----
constexpr uint32_t AutoJump = 1u, AutoSneak = 2u, SprintHold = 4u, SprintRun = 8u, FovOn = 16u, FovSteady = 32u, FogOn = 64u,
                   FreelookOn = 128u, DollOn = 256u, DollAlways = 512u, EffectsWanted = 1024u, DeathChat = 2048u, JapaneseText = 4096u,
                   SneakSwitch = 8192u, TiltOn = 16384u, ClicksLimited = 32768u, GlassJoined = 65536u;

// Potion Effects shows the player's effects itself: the game's own icons at the top right go meanwhile (the author saw both).
constexpr bool HidesGameEffects(uint32_t flags, bool readable) { return readable && (flags & EffectsWanted); }

// ---- the game's keys as MoveInputState::Flag (the raw state the key handlers write; the same bits in every version) ----
constexpr uint32_t KeySneak = 1u << 0, KeySprint = 1u << 8, KeyUp = 1u << 13, KeyDown = 1u << 14, KeySneakNow = 1u << 21,
                   KeySneakPressed = 1u << 23;   // set by a press of the sneak key, taken away by the tick that sends it

// Holds keys down for the player. Only what was put in is taken out again.
class InputHold {
    uint32_t ours_ = 0;
public:
    uint32_t Next(uint32_t raw, float stick, uint32_t flags, bool playing)
    {
        uint32_t want = 0;
        if (playing) {
            const bool back = (raw & KeyDown) != 0;
            if (flags & AutoSneak) want |= KeySneak | KeySneakNow;
            if ((flags & SprintRun) && !back) want |= KeyUp;
            const bool theirs = (raw & KeyUp) && !(ours_ & KeyUp);
            const bool forward = !back && (theirs || (want & KeyUp) || stick > .1f);
            if ((flags & (SprintHold | SprintRun)) && forward) want |= KeySprint;
        }
        const uint32_t kept = raw & ~(ours_ & ~want);
        ours_ = want & (ours_ | ~raw);
        return kept | want;
    }
};

// Auto Sneak's Toggle: a press of the sneak key sneaks until the next one. While flying the key is the game's (down).
class SneakToggle {
    bool on_ = false, held_ = false, marks_ = false;   // held_: the player's finger is on the key, as far as is known
    uint32_t last_ = 0, ours_ = 0;                     // what was left in the game's state, and the part of it put in here
    static constexpr uint32_t Both = KeySneak | KeySneakNow;
    uint32_t Leave(uint32_t raw) { last_ = raw; return raw; }
public:
    uint32_t Next(uint32_t raw, bool wanted, bool playing, bool flying)
    {
        const bool rose = (raw & Both & ~last_) != 0, marked = (raw & KeySneakPressed & ~last_) != 0;
        const bool pressed = rose || (marked && !held_);
        if (raw & KeySneakPressed) marks_ = true;
        if (!wanted || flying || !playing) {
            if (pressed) ours_ = 0;                    // the player's own press
            const uint32_t out = raw & ~ours_;
            ours_ = 0;
            held_ = false;
            if (playing || !wanted) on_ = false;       // a menu only lets go for a while
            return Leave(out);
        }
        const bool let = (last_ & KeySneak) && !(raw & KeySneak);
        if (pressed) {
            on_ = !on_;
            held_ = true;
        } else if (let) {
            if (held_) held_ = false;
            else if (!marks_) on_ = false;             // no marks in this game: the press under ours shows as its release
        }
        if (!on_) {
            ours_ = 0;
            return Leave(raw & ~Both);
        }
        ours_ = Both & (ours_ | ~raw);
        return Leave(raw | Both);
    }
};

// ---- Camera Tilt ----
// The view leans into a turn like an aircraft, and on foot also to the side the player moves to. It turns about the middle of
// the screen, so what the crosshair points at does not change.
constexpr float TiltWalkMost = 12.f, TiltElytraMost = 45.f;   // degrees at 100%
constexpr float DegreesToRadians = 3.14159265f / 180.f;
class CameraTilt {
    float yaw_ = 0.f, turn_ = 0.f, lean_ = 0.f, speed_ = 0.f;   // degrees, and degrees a second
    bool seen_ = false;
public:
    void Forget() { *this = {}; }
    // Once a frame. yaw: the player's, degrees, growing to the right; side: SideSpeed. wanted = false: back to level.
    // Returns how far to lean now, in degrees: above 0 = to the right.
    float Step(bool wanted, float yaw, float side, float seconds, bool gliding, int percent)
    {
        if (!std::isfinite(seconds) || seconds <= 0.f) return lean_;
        const float dt = std::min(seconds, .1f);
        float target = 0.f;
        if (wanted && std::isfinite(yaw)) {
            const float by = std::remainder(yaw - yaw_, 360.f);
            const bool turned = seen_ && std::fabs(by) <= 90.f;   // more in one frame: the game put the player there
            yaw_ = yaw;
            seen_ = true;
            turn_ += ((turned ? by / seconds : 0.f) - turn_) * (1.f - std::exp(-dt / (gliding ? .15f : .1f)));
            const float turning = std::tanh(turn_ / (gliding ? 90.f : 220.f));
            const float walking = gliding || !std::isfinite(side) ? 0.f : .6f * std::tanh(side / 5.f);
            target = (gliding ? TiltElytraMost : TiltWalkMost) * static_cast<float>(std::clamp(percent, 0, 100)) / 100.f * std::clamp(turning + walking, -1.f, 1.f);
            if (std::fabs(target) < .005f) target = 0.f;
        } else {
            seen_ = false;
            turn_ = 0.f;
        }
        // Critically damped: it starts and ends gently, never swings over, and is the same at any frame rate.
        const float quick = gliding ? 7.f : 12.f, rest = std::exp(-quick * dt), away = lean_ - target, push = (speed_ + quick * away) * dt;
        lean_ = target + (away + push) * rest;
        speed_ = (speed_ - quick * push) * rest;
        if (target == 0.f && std::fabs(lean_) < .01f && std::fabs(speed_) < .05f) lean_ = speed_ = 0.f;
        return lean_;
    }
};
// How fast the player moves to their right, in blocks a second, from the way of one tick.
inline float SideSpeed(float yaw, float dx, float dz)
{
    const float a = yaw * DegreesToRadians;
    return -(dx * std::cos(a) + dz * std::sin(a)) * static_cast<float>(TicksASecond);
}
// `view`: a view matrix by columns (x to the right, y up). Leaning to the right turns the picture the other way.
inline void LeanView(float (&view)[16], float degrees)
{
    const float a = degrees * DegreesToRadians, c = std::cos(a), s = std::sin(a);
    for (int i = 0; i < 16; i += 4) {
        const float x = view[i], y = view[i + 1];
        view[i] = c * x - s * y;
        view[i + 1] = s * x + c * y;
    }
}

// ---- CPS Limiter ----
// At the game's own mouse input: presses over the limit, and their releases, do not reach it. Buttons as MouseDevice::feed's.
struct ClickLimit {
    uint32_t left = 0, right = 0;   // held back so far
    bool Pass(int action, int data, uint64_t now, int maxLeft, int maxRight, bool playing)
    {
        if (action != 1 && action != 2) return true;
        const int i = action - 1, most = i ? maxRight : maxLeft;
        if (data == 0) { const bool pass = !kept_[i]; kept_[i] = false; return pass; }
        kept_[i] = playing && most > 0 && !passed_[i].Allow(now, most);
        if (kept_[i]) ++(i ? right : left);
        return !kept_[i];
    }
private:
    ClientTimer::ClickWindow passed_[2];
    bool kept_[2] = {};
};
// Tools.extras: Camera Tilt's two strengths (percent) and the CPS limits (0 = none).
constexpr int ClicksMax = 30;
inline uint32_t PackExtras(int walk, int elytra, int left, int right)
{
    return static_cast<uint32_t>(std::clamp(walk, 0, 100)) | static_cast<uint32_t>(std::clamp(elytra, 0, 100)) << 8 |
           static_cast<uint32_t>(std::clamp(left, 0, ClicksMax)) << 16 | static_cast<uint32_t>(std::clamp(right, 0, ClicksMax)) << 21;
}
constexpr int WalkTilt(uint32_t extras) { return static_cast<int>(extras & 255u); }
constexpr int ElytraTilt(uint32_t extras) { return static_cast<int>(extras >> 8 & 255u); }
constexpr int LeftLimit(uint32_t extras) { return static_cast<int>(extras >> 16 & 31u); }
constexpr int RightLimit(uint32_t extras) { return static_cast<int>(extras >> 21 & 31u); }
// Effects.heldBack: the two counts as bytes that wrap; the HUD adds up the steps.
constexpr uint16_t PackHeld(uint32_t left, uint32_t right) { return static_cast<uint16_t>((left & 255u) << 8 | (right & 255u)); }
struct HeldBack {
    uint32_t left = 0, right = 0;
    void Take(uint16_t now)
    {
        if (seen_) { left += ((now >> 8) - (last_ >> 8)) & 255; right += (now - last_) & 255; }
        seen_ = true;
        last_ = now;
    }
private:
    bool seen_ = false;
    uint16_t last_ = 0;
};

// Auto run is for the player's own worlds and Realms: on a server it is Hold W.
inline uint32_t OnServer(uint32_t flags, bool ownWorld)
{
    if (ownWorld || !(flags & SprintRun)) return flags;
    return (flags & ~SprintRun) | SprintHold;
}

// ---- FOV Changer ----
constexpr float FovMin = 30.f, FovMax = 150.f, FovDefault = 90.f;
inline float ClampFov(float fov) { return std::isfinite(fov) ? std::clamp(fov, FovMin, FovMax) : FovDefault; }
// `now`: the game's FOV this frame, `setting`: its own FOV setting (0 = unknown). Not steady: what the game does to it
// (sprinting, a bow, under water) is kept, in proportion.
inline float ToolFov(float now, float setting, float wanted, bool steady)
{
    wanted = ClampFov(wanted);
    if (steady || !std::isfinite(now) || !std::isfinite(setting) || setting < 1.f) return wanted;
    return std::clamp(wanted * now / setting, 1.f, 170.f);
}

// ---- Fog Color ----
constexpr float FogDensityMax = 5.f;
constexpr float FogStartsAt = .92f, FogRemovedAt = .99f;   // of the distance it ends at: the game's own fog; Optimization's "No fog"
inline void TintFog(float (&color)[4], float& start, float& end, uint32_t rgb, float density)
{
    color[0] = static_cast<float>((rgb >> 16) & 255) / 255.f;
    color[1] = static_cast<float>((rgb >> 8) & 255) / 255.f;
    color[2] = static_cast<float>(rgb & 255) / 255.f;
    const float by = std::isfinite(density) ? std::clamp(density, 1.f, FogDensityMax) : 1.f;   // never thinner than the game's
    if (start > end * FogRemovedAt) start = end * FogStartsAt;   // a colour nobody could see
    start /= by * by;   // closer and softer, not a wall of colour
    end /= by;
}

// ---- Freelook ----
// While it is on the player's rotation is the look's, except during the game's tick, which walks, mines and tells the
// server with the direction the body had when the key went down.
class Freelook {
    bool on_ = false;
    float body_[2] = {}, look_[2] = {}, drawn_[6] = {};   // drawn_: what the player had before its model was drawn
    static void Put(float* rot, float* prev, const float* to) { rot[0] = prev[0] = to[0]; rot[1] = prev[1] = to[1]; }
public:
    bool On() const { return on_; }
    // The game draws most creatures together, from a list it works through at the end (DataDrivenRendererV2). This one must
    // stay out of it: BeforeDraw / AfterDraw only reach a creature that is drawn on its own.
    bool DrawnAlone(const void* actor, const void* player) const { return on_ && actor && actor == player; }
    void Forget() { on_ = false; }   // the player object is gone
    void Frame(bool wanted, float* rot, float* prev)
    {
        if (wanted == on_) return;
        if (wanted) { body_[0] = rot[0]; body_[1] = rot[1]; }
        else Put(rot, prev, body_);
        on_ = wanted;
    }
    void BeforeTick(float* rot, float* prev)
    {
        if (!on_) return;
        look_[0] = rot[0]; look_[1] = rot[1];
        Put(rot, prev, body_);
    }
    void AfterTick(float* rot, float* prev)
    {
        if (!on_) return;
        body_[0] = rot[0]; body_[1] = rot[1];   // the game may have turned the player (a teleport)
        Put(rot, prev, look_);
    }
    // Around the drawing of the player's own model, which looks where the body does: the camera is already set up then.
    // head: the head's own direction, now and at the last tick; nullptr = not known.
    void BeforeDraw(float* rot, float* prev, float* head)
    {
        if (!on_) return;
        const float was[] = {rot[0], rot[1], prev[0], prev[1], head ? head[0] : 0.f, head ? head[1] : 0.f};
        for (int i = 0; i < 6; ++i) drawn_[i] = was[i];
        Put(rot, prev, body_);
        if (head) head[0] = head[1] = body_[1];
    }
    void AfterDraw(float* rot, float* prev, float* head)
    {
        if (!on_) return;
        rot[0] = drawn_[0]; rot[1] = drawn_[1]; prev[0] = drawn_[2]; prev[1] = drawn_[3];
        if (head) { head[0] = drawn_[4]; head[1] = drawn_[5]; }
    }
};
// Freelook, Auto Sneak's Toggle and Camera Tilt stay off on The Hive (its rules ban the first; the author's choice for the
// others). A server that does not say which one it is counts as The Hive.
inline bool OffTheHive(bool ownWorld, std::string_view server, bool tabHive)
{
    if (tabHive || MyClientParty::HiveDomain(server)) return false;
    return ownWorld || !server.empty();
}

// ---- Paper Doll ----
// The game's doll has its neck on the middle of its control, and a block is as big as the control is wide. The neck is
// 24 of the model's pixels above the feet, and 16 of them are .9375 blocks.
constexpr float DollBlocksHigh = 2.3f, DollBlocksWide = 1.5f, DollFootRoom = .2f, DollNeckHigh = 24 * .9375f / 16;
struct DollSpot { float x = 0, y = 0, size = 0; };   // the control's corner and side, in the game's screen units
// (x, y): the box's middle and `height` its height, all as parts of the screen's width / height.
inline DollSpot PlaceDoll(float x, float y, float height, float screenW, float screenH)
{
    if (!(screenW > 1.f) || !(screenH > 1.f)) return {};
    height = std::isfinite(height) ? std::clamp(height, .02f, 1.5f) : .1f;
    DollSpot out;
    out.size = screenH * height / DollBlocksHigh;
    const float feet = screenH * (y + height / 2) - out.size * DollFootRoom, neck = feet - out.size * DollNeckHigh;
    out.x = screenW * x - out.size / 2;
    out.y = neck - out.size / 2;
    return out;
}

// ---- Potion Effects ----
inline const char* EffectName(uint32_t id)
{
    static constexpr const char* names[] = {nullptr, "Speed", "Slowness", "Haste", "Mining Fatigue", "Strength", "Instant Health",
        "Instant Damage", "Jump Boost", "Nausea", "Regeneration", "Resistance", "Fire Resistance", "Water Breathing", "Invisibility",
        "Blindness", "Night Vision", "Hunger", "Weakness", "Poison", "Wither", "Health Boost", "Absorption", "Saturation", "Levitation",
        "Fatal Poison", "Conduit Power", "Slow Falling", "Bad Omen", "Village Hero", "Darkness", "Trial Omen", "Wind Charged", "Weaving",
        "Oozing", "Infested", "Raid Omen", "Breath of the Nautilus"};
    return id < sizeof(names) / sizeof(names[0]) ? names[id] : nullptr;
}
constexpr uint32_t EffectIdMax = 37;
// The game's own picture of an effect: textures/ui/<name>.png, nullptr for the ones it has none for.
inline const char* EffectIcon(uint32_t id)
{
    static constexpr const char* icons[] = {nullptr, "speed_effect", "slowness_effect", "haste_effect", "mining_fatigue_effect", "strength_effect",
        nullptr, nullptr, "jump_boost_effect", "nausea_effect", "regeneration_effect", "resistance_effect", "fire_resistance_effect",
        "water_breathing_effect", "invisibility_effect", "blindness_effect", "night_vision_effect", "hunger_effect", "weakness_effect",
        "poison_effect", "wither_effect", "health_boost_effect", "absorption_effect", nullptr, "levitation_effect", "poison_effect",
        "conduit_power_effect", "slow_falling_effect", "bad_omen_effect", "village_hero_effect", "darkness_effect", "trial_omen_effect",
        "wind_charged_effect", "weaving_effect", "oozing_effect", "infested_effect", "raid_omen_effect", "breath_of_the_nautilus_effect"};
    return id < sizeof(icons) / sizeof(icons[0]) ? icons[id] : nullptr;
}
// The game's own word for it: a key of its language files.
inline const char* EffectLangKey(uint32_t id)
{
    static constexpr const char* keys[] = {nullptr, "potion.moveSpeed", "potion.moveSlowdown", "potion.digSpeed", "potion.digSlowDown",
        "potion.damageBoost", "potion.heal", "potion.harm", "potion.jump", "potion.confusion", "potion.regeneration", "potion.resistance",
        "potion.fireResistance", "potion.waterBreathing", "potion.invisibility", "potion.blindness", "potion.nightVision", "potion.hunger",
        "potion.weakness", "potion.poison", "potion.wither", "potion.healthBoost", "potion.absorption", "potion.saturation", "potion.levitation",
        "potion.poison", "potion.conduitPower", "potion.slowFalling", "effect.badOmen", "effect.villageHero", "effect.darkness",
        "effect.trial_omen", "effect.wind_charged", "effect.weaving", "effect.oozing", "effect.infested", "effect.raid_omen", "effect.customNautilus"};
    return id < sizeof(keys) / sizeof(keys[0]) ? keys[id] : nullptr;
}
// `level`: the game's amplifier (0 = level I, which is not written).
inline std::wstring LevelText(int level)
{
    static constexpr const wchar_t* roman[] = {L"", L"II", L"III", L"IV", L"V", L"VI", L"VII", L"VIII", L"IX", L"X"};
    if (level <= 0) return {};
    return level < 10 ? std::wstring(roman[level]) : std::to_wstring(level + 1);
}
inline std::wstring TimeText(int ticks)
{
    if (ticks < 0) return L"\u221E";
    const int s = (ticks + TicksASecond - 1) / TicksASecond;
    const auto two = [](int n) { return (n < 10 ? L"0" : L"") + std::to_wstring(n); };
    if (s >= 3600) return std::to_wstring(s / 3600) + L":" + two(s / 60 % 60) + L":" + two(s % 60);
    return std::to_wstring(s / 60) + L":" + two(s % 60);
}
// Where a HUD part of this size is drawn so that all of it shows (0 = the window is not known).
inline int InsideWindow(int at, int size, int window) { return window <= 0 ? at : std::clamp(at, 0, std::max(0, window - size)); }
inline bool EndingSoon(int ticks) { return ticks >= 0 && ticks <= 10 * TicksASecond; }

// ---- Death Coordinates ----
inline const char* DimensionName(int dimension, bool japanese)
{
    if (japanese) return dimension == 0 ? "オーバーワールド" : dimension == 1 ? "ネザー" : dimension == 2 ? "ジ・エンド" : "";
    return dimension == 0 ? "Overworld" : dimension == 1 ? "Nether" : dimension == 2 ? "The End" : "";
}
// Where the player was: the eyes' position, as the game keeps it, and the dimension (-1 = unknown).
struct DeathSpot { double x = 0, y = 0, z = 0; int dimension = -1; };
constexpr double EyesAboveFeet = 1.62;
// The line for the player's own chat, with the game's colour codes.
inline std::string DeathText(const DeathSpot& at, bool japanese)
{
    const auto block = [](double v) { return std::to_string(static_cast<long long>(std::floor(v))); };
    std::string text = std::string("\xC2\xA7") + (japanese ? "c死んだ場所: " : "cDeath: ") + "\xC2\xA7" + "fX " + block(at.x) + ", Y " +
                       block(at.y - EyesAboveFeet + .01) + ", Z " + block(at.z);
    if (const char* name = DimensionName(at.dimension, japanese); *name) text += std::string(" \xC2\xA7") + "7(" + name + ")";
    return text;
}
// Notes where the player's health reached 0 and says it once they are alive again: on the death screen the line would fade.
class DeathNote {
    int last_ = -1;
    bool waiting_ = false;
    DeathSpot at_;
public:
    // True when `text` is to be said now.
    bool Tick(bool known, int health, const DeathSpot& here, std::string& text, bool japanese = false)
    {
        if (!known) return false;
        if (last_ > 0 && health <= 0) { at_ = here; waiting_ = true; }
        last_ = health;
        if (!waiting_ || health <= 0) return false;
        waiting_ = false;
        text = DeathText(at_, japanese);
        return true;
    }
    void LeftWorld() { *this = {}; }   // the next one is not told
};

}  // namespace MyClientTools
