#pragma once
// Inventory HUD: the 27 slots of your own inventory (not the hotbar) on the screen while you play.
// Own mapping (MyClient.InventoryHud.v1.<pid>, the DLL creates it), so an older DLL or HUD only loses this feature.
//   HUD -> DLL: wantedAt (the module is on; refreshed on every pass of its loop, stale after WantedMs).
//   DLL -> HUD: the slots, written on every world tick while wanted; at == 0 = nothing yet.
#include "ShulkerChannel.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <type_traits>

namespace MyClientInventoryHud {
constexpr uint32_t Magic = 0x4d434948, Version = 1;   // "MCIH"
constexpr uint64_t WantedMs = 1000, StaleMs = 2000;
constexpr int Slots = 27, Columns = 9, Rows = 3;
constexpr uint8_t Glint = 1;   // Slot::flags: drawn with the enchantment glint

struct Slot {
    char name[48];               // the picture's id ("cobblestone", "potion_bottle_splash_heal")
    uint8_t count, flags;        // count 0 = empty
    uint16_t damage, maxDamage;  // maxDamage 0 = does not wear
    uint16_t pad;
};
struct Shared {
    uint32_t magic, version, size, pid;
    uint64_t wantedAt, at;
    Slot slots[Slots];
};
static_assert(sizeof(Slot) == 56 && offsetof(Slot, count) == 48 && offsetof(Slot, damage) == 50 && offsetof(Slot, maxDamage) == 52);
static_assert(sizeof(Shared) == 32 + 27 * 56 && offsetof(Shared, wantedAt) == 16 && offsetof(Shared, at) == 24 && offsetof(Shared, slots) == 32);
static_assert(std::is_trivially_copyable<Shared>::value);

inline void Init(Shared& d, uint32_t pid) { d = {}; d.magic = Magic; d.version = Version; d.size = sizeof(Shared); d.pid = pid; }
inline bool Valid(const Shared& d, uint32_t pid) { return d.magic == Magic && d.version == Version && d.size == sizeof(Shared) && d.pid == pid; }
inline bool Recent(uint64_t at, uint64_t now, uint64_t limit) { return at != 0 && at <= now && now - at <= limit; }
inline bool Wanted(const Shared& d, uint64_t now) { return Recent(d.wantedAt, now, WantedMs); }
inline bool Fresh(const Shared& d, uint64_t now) { return Recent(d.at, now, StaleMs); }
// The inventory's own number of slot `i` of the three rows: 0 to 8 are the hotbar.
constexpr int InventorySlot(int i) { return 9 + i; }

// The id of the picture of an item. Potions and beds are one item each in the game, their kind is in the data value
// (a potion's id, a bed's colour); arrows as in Shulker Preview. Anything else: the item's id.
inline std::string IconId(std::string_view id, int aux)
{
    const std::string name(MyClientShulker::StripNamespace(id));
    if (name == "bed") {
        static const char* const kColor[] = {"white", "orange", "magenta", "light_blue", "yellow", "lime", "pink", "gray",
                                             "light_gray", "cyan", "purple", "blue", "brown", "green", "red", "black"};
        return std::string(kColor[aux >= 0 && aux < 16 ? aux : 0]) + "_bed";
    }
    const char* bottle = name == "potion" ? "potion_bottle" : name == "splash_potion" ? "potion_bottle_splash"
                         : name == "lingering_potion" ? "potion_bottle_lingering" : nullptr;
    if (!bottle) return MyClientShulker::ItemIconId(name, aux);
    static const char* const kEffect[] = {   // by potion id; nullptr: no effect of its own (water, awkward, ...)
        nullptr, nullptr, nullptr, nullptr, nullptr, "nightVision", "nightVision", "invisibility", "invisibility",
        "jump", "jump", "jump", "fireResistance", "fireResistance", "moveSpeed", "moveSpeed", "moveSpeed",
        "moveSlowdown", "moveSlowdown", "waterBreathing", "waterBreathing", "heal", "heal", "harm", "harm",
        "poison", "poison", "poison", "regeneration", "regeneration", "regeneration", "damageBoost", "damageBoost",
        "damageBoost", "weakness", "weakness", "wither", "turtleMaster", "turtleMaster", "turtleMaster", "slowFall",
        "slowFall", "moveSlowdown", "windCharged", "weaving", "oozing", "infested"};
    const char* effect = aux >= 0 && aux < int(sizeof(kEffect) / sizeof(kEffect[0])) ? kEffect[aux] : nullptr;
    if (!effect) return name == "potion" ? "potion_bottle_drinkable" : bottle;
    return std::string(bottle) + "_" + effect;
}

// One stack as the HUD gets it; an empty slot when there is nothing to show.
inline Slot MakeSlot(std::string_view id, int aux, uint32_t count, bool enchanted, int damage, int maxDamage)
{
    Slot s{};
    if (!count || id.empty()) return s;
    MyClientShulker::CopyName(s.name, sizeof(s.name), IconId(id, aux));
    s.count = static_cast<uint8_t>(std::min<uint32_t>(count, 255));
    if (enchanted || MyClientShulker::AlwaysGlints(id)) s.flags |= Glint;
    s.maxDamage = static_cast<uint16_t>(std::clamp(maxDamage, 0, 65535));
    s.damage = static_cast<uint16_t>(std::clamp(damage, 0, int(s.maxDamage)));
    return s;
}

// The wear bar under a used tool: its lit pixels (0 to 13), below 0 when there is no bar.
inline int BarPixels(const Slot& s)
{
    if (!s.maxDamage || !s.damage) return -1;
    return static_cast<int>(13.0f * (s.maxDamage - s.damage) / s.maxDamage + 0.5f);
}
inline uint32_t BarRgb(const Slot& s)
{
    const uint32_t red = s.maxDamage ? (255u * s.damage + s.maxDamage / 2u) / s.maxDamage : 0u;
    return red << 16 | (255u - red) << 8;
}

// The slots out of shared memory: every name ends.
inline void Copy(const Shared& d, Slot (&out)[Slots])
{
    std::memcpy(out, d.slots, sizeof(out));
    for (Slot& s : out) s.name[sizeof(s.name) - 1] = 0;
}
}

#ifdef _WIN32
namespace MyClientShulker {
template <> struct ChannelTraits<MyClientInventoryHud::Shared> {
    static constexpr const wchar_t* Name = L"Local\\MyClient.InventoryHud.v1.";
    static constexpr uint32_t Magic = MyClientInventoryHud::Magic, Version = MyClientInventoryHud::Version;
};
}
namespace MyClientInventoryHud {
class Channel : public MyClientShulker::BasicChannel<Shared> {
public:
    bool IsOpen() { return Data() != nullptr; }
    // HUD: the module is on.
    void Want(DWORD pid, uint64_t now)
    {
        if (!Data() || !Lock()) return;
        if (Valid(*Data(), pid)) Data()->wantedAt = now;
        Unlock();
    }
    // HUD: the slots, false when the DLL has not written them lately.
    bool Read(DWORD pid, uint64_t now, Slot (&out)[Slots])
    {
        if (!Data() || !Lock()) return false;
        const bool ok = Valid(*Data(), pid) && Fresh(*Data(), now);
        if (ok) Copy(*Data(), out);
        Unlock();
        return ok;
    }
    // DLL: is the module on? (A block left broken by a HUD that died while it held the lock is made anew.)
    bool IsWanted(DWORD pid, uint64_t now)
    {
        if (!Data() || !Lock()) return false;
        if (!Valid(*Data(), pid)) Reset(pid);
        const bool wanted = Wanted(*Data(), now);
        Unlock();
        return wanted;
    }
    // DLL: no inventory to show (left the world).
    void Hide()
    {
        if (!Data() || !Data()->at || !Lock()) return;
        Data()->at = 0;
        Unlock();
    }
    void Publish(const Slot (&slots)[Slots], uint64_t now)
    {
        if (!Data() || !Lock()) return;
        std::memcpy(Data()->slots, slots, sizeof(slots));
        Data()->at = now;
        Unlock();
    }
};
}
#endif
