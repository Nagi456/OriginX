#pragma once
// Block Details in the look of Java's Jade (author, 2026-12-26): what it says about a block's state, a mob, and a chest
// that was opened before. The DLL reads the game (client/BlockLook.cpp) and sends FeatureData.h LookMore, the HUD draws it.
// Pure: tests/block_look.cpp.
#include "FeatureData.h"
#include "SchemMaterials.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

namespace BlockLook {

// ---- A block's states: "name=value,name=value" ----
inline std::string State(std::string_view states, std::string_view name)
{
    while (!states.empty()) {
        const std::size_t end = std::min(states.find(','), states.size());
        const std::string_view one = states.substr(0, end);
        if (one.size() > name.size() && one.substr(0, name.size()) == name && one[name.size()] == '=')
            return std::string(one.substr(name.size() + 1));
        states.remove_prefix(std::min(end + 1, states.size()));
    }
    return {};
}

inline std::string CountText(std::uint32_t count)
{
    if (count < 1000) return std::to_string(count);
    const std::uint32_t tenth = count % 1000 / 100;
    return std::to_string(count / 1000) + (tenth && count < 10000 ? "." + std::to_string(tenth) : "") + "k";
}

// ---- What it is ----
// The item whose picture stands for a block ("powered_comparator" is a comparator, wheat is wheat and not its seeds).
inline std::string Picture(const std::string& id)
{
    const std::string name = id.substr(id.find(':') + 1);
    for (const std::string_view own : {"wheat", "beetroot", "farmland", "grass_path", "water", "lava", "powder_snow", "grass"})
        if (name == own) return name;
    MyClientSchematic::PaletteBlock block;
    block.name = id;
    const auto item = MyClientSchematic::Materials::Of(block).item;
    return item.empty() ? name : item.substr(item.find(':') + 1);
}
// The game's word for these is that of the item: "Comparator", not "Powered Comparator"; "Wheat", not "Crops". Empty: the block's own.
inline std::string ItemName(const std::string& id)
{
    const std::string item = Picture(id);
    return item == "comparator" || item == "repeater" || item == "wheat" ? "item." + item + ".name" : std::string{};
}

// ---- Its state ----
struct Line { std::string label, value; };

// The numbers the game's own blocks end at (bedrock-samples, blocks and loot tables).
inline std::vector<Line> Lines(std::string_view id, std::string_view states)
{
    std::vector<Line> out;
    constexpr std::string_view game = "minecraft:";
    if (id.substr(0, game.size()) != game) return out;
    id.remove_prefix(game.size());
    const auto number = [&](std::string_view state, int& value) {
        const std::string text = State(states, state);
        if (text.empty()) return false;
        value = std::atoi(text.c_str());
        return true;
    };
    int n = 0;
    struct Crop { std::string_view id, state; int grown; };
    static constexpr Crop kCrops[] = {
        {"wheat", "growth", 7}, {"carrots", "growth", 7}, {"potatoes", "growth", 7}, {"beetroot", "growth", 7}, {"melon_stem", "growth", 7},
        {"pumpkin_stem", "growth", 7}, {"sweet_berry_bush", "growth", 3}, {"torchflower_crop", "growth", 2}, {"pitcher_crop", "growth", 4},
        {"nether_wart", "age", 3}, {"cocoa", "age", 2},
    };
    for (const Crop& crop : kCrops)
        if (id == crop.id && number(crop.state, n))
            out.push_back({"Growth", n >= crop.grown ? std::string("Mature") : std::to_string(std::max(0, n) * 100 / crop.grown) + "%"});
    if (id == "unpowered_comparator" || id == "powered_comparator") {
        if (number("output_subtract_bit", n)) out.push_back({"Mode", n ? "Subtract" : "Compare"});
        if (number("output_lit_bit", n)) out.push_back({"Power", n ? "On" : "Off"});
    }
    if ((id == "unpowered_repeater" || id == "powered_repeater") && number("repeater_delay", n)) {
        out.push_back({"Delay", n <= 0 ? std::string("1 tick") : std::to_string(n + 1) + " ticks"});
        out.push_back({"Power", id == "powered_repeater" ? "On" : "Off"});
    }
    if (id == "lever" && number("open_bit", n)) out.push_back({"Power", n ? "On" : "Off"});
    if (number("redstone_signal", n)) out.push_back({"Power", std::to_string(n)});
    struct Part { std::string_view state; const char* label; int full; };
    static constexpr Part kParts[] = {
        {"composter_fill_level", "Level", 8}, {"honey_level", "Honey", 5}, {"fill_level", "Level", 6}, {"respawn_anchor_charge", "Charge", 4},
    };
    for (const Part& part : kParts)
        if (number(part.state, n)) out.push_back({part.label, std::to_string(n) + "/" + std::to_string(part.full)});
    return out;
}

// ---- Mobs ----
// The game's number for the kind (ActorType & 255) -> the word in its language files ("entity.<word>.name").
inline const char* EntityId(unsigned type)
{
    struct Kind { unsigned type; const char* id; };
    static constexpr Kind kKinds[] = {
        {10, "chicken"}, {11, "cow"}, {12, "pig"}, {13, "sheep"}, {14, "wolf"}, {15, "villager"}, {16, "mooshroom"}, {17, "squid"}, {18, "rabbit"},
        {19, "bat"}, {20, "iron_golem"}, {21, "snow_golem"}, {22, "ocelot"}, {23, "horse"}, {24, "donkey"}, {25, "mule"}, {26, "skeleton_horse"},
        {27, "zombie_horse"}, {28, "polar_bear"}, {29, "llama"}, {30, "parrot"}, {31, "dolphin"}, {32, "zombie"}, {33, "creeper"}, {34, "skeleton"},
        {35, "spider"}, {36, "zombie_pigman"}, {37, "slime"}, {38, "enderman"}, {39, "silverfish"}, {40, "cave_spider"}, {41, "ghast"},
        {42, "magma_cube"}, {43, "blaze"}, {44, "zombie_villager"}, {45, "witch"}, {46, "stray"}, {47, "husk"}, {48, "wither_skeleton"},
        {49, "guardian"}, {50, "elder_guardian"}, {51, "npc"}, {52, "wither"}, {53, "ender_dragon"}, {54, "shulker"}, {55, "endermite"},
        {57, "vindicator"}, {58, "phantom"}, {59, "ravager"}, {61, "armor_stand"}, {63, "player"}, {71, "ender_crystal"}, {74, "turtle"},
        {75, "cat"}, {83, "painting"}, {88, "leash_knot"}, {90, "boat"}, {84, "minecart"}, {96, "hopper_minecart"}, {97, "tnt_minecart"},
        {98, "chest_minecart"}, {99, "furnace_minecart"}, {100, "command_block_minecart"}, {104, "evocation_illager"}, {105, "vex"},
        {108, "pufferfish"}, {109, "salmon"}, {110, "drowned"}, {111, "tropicalfish"}, {112, "cod"}, {113, "panda"}, {114, "pillager"},
        {115, "villager_v2"}, {116, "zombie_villager_v2"}, {118, "wandering_trader"}, {121, "fox"}, {122, "bee"}, {123, "piglin"},
        {124, "hoglin"}, {125, "strider"}, {126, "zoglin"}, {127, "piglin_brute"}, {128, "goat"}, {129, "glow_squid"}, {130, "axolotl"},
        {131, "warden"}, {132, "frog"}, {133, "tadpole"}, {134, "allay"}, {138, "camel"}, {139, "sniffer"}, {140, "breeze"},
        {142, "armadillo"}, {144, "bogged"}, {146, "creaking"}, {147, "happy_ghast"}, {148, "copper_golem"}, {149, "nautilus"},
        {150, "zombie_nautilus"}, {151, "parched"}, {152, "camel_husk"}, {153, "sulfur_cube"}, {157, "trader_llama"}, {218, "chest_boat"},
    };
    for (const Kind& kind : kKinds)
        if (kind.type == type) return kind.id;
    return nullptr;
}

struct Hearts { int full, half, empty; bool asNumber; };
inline Hearts HeartsOf(int health, int most)
{
    health = std::max(health, 0);
    if (most > 40) return {0, 0, 0, true};
    const int all = (std::max(most, 0) + 1) / 2, points = std::min(health, std::max(most, 0));
    const int full = points / 2, half = points % 2;
    return {full, half, all - full - half, false};
}

// ---- What lies in a chest ----
struct Stack { std::string name; std::uint32_t count; };   // the picture's id, how many
using Stacks = std::vector<Stack>;

// The same things together, in the order they lie. Returns how many kinds fit; `left` = the kinds that did not.
inline unsigned Merge(const Stacks& stacks, MyClientFeatures::LookItem (&out)[MyClientFeatures::LookItemsMax], unsigned& left)
{
    std::vector<Stack> kinds;
    for (const Stack& stack : stacks) {
        const auto same = std::find_if(kinds.begin(), kinds.end(), [&](const Stack& k) { return k.name == stack.name; });
        if (same == kinds.end()) kinds.push_back(stack);
        else same->count += stack.count;
    }
    const unsigned shown = std::min<unsigned>(static_cast<unsigned>(kinds.size()), MyClientFeatures::LookItemsMax);
    for (unsigned i = 0; i < shown; ++i) {
        out[i] = {};
        const std::size_t n = std::min(kinds[i].name.size(), sizeof(out[i].name) - 1);
        std::memcpy(out[i].name, kinds[i].name.data(), n);
        out[i].count = kinds[i].count;
    }
    left = static_cast<unsigned>(kinds.size()) - shown;
    return shown;
}

inline bool IsContainer(std::string_view id)
{
    constexpr std::string_view game = "minecraft:";
    if (id.substr(0, game.size()) != game) return false;
    id.remove_prefix(game.size());
    const auto ends = [&](std::string_view with) { return id.size() >= with.size() && id.substr(id.size() - with.size()) == with; };
    return id == "chest" || id == "trapped_chest" || id == "ender_chest" || id == "barrel" || id == "hopper" || id == "dispenser" || id == "dropper" ||
           ends("shulker_box") || ends("copper_chest");
}
inline bool HalvesAlongX(std::string_view states)
{
    const std::string way = State(states, "minecraft:cardinal_direction");
    return way == "north" || way == "south";
}
inline bool TakenDown(const Stacks& before, const Stacks& now) { return now.empty() && before.size() >= 2; }
// `ticks`: how long it has looked empty with the screen open.
inline bool EmptyForReal(const Stacks& before, const Stacks& now, int ticks)
{
    return !TakenDown(before, now) && (!now.empty() || before.empty() || ticks >= 3);
}

// What was in each chest when you last had it open, until the world is left. The game itself only knows it while it is open.
class ChestMemory {
public:
    struct Place {
        int dimension, x, y, z;
        friend bool operator==(const Place& a, const Place& b) { return a.dimension == b.dimension && a.x == b.x && a.y == b.y && a.z == b.z; }
    };
    static constexpr std::size_t Most = 256;
    void Put(const Place& place, const std::string& block, Stacks stacks)
    {
        const auto at = std::find_if(chests_.begin(), chests_.end(), [&](const Chest& c) { return c.place == place; });
        if (at != chests_.end()) chests_.erase(at);
        if (chests_.size() >= Most) chests_.pop_front();
        chests_.push_back({place, block, std::move(stacks)});
    }
    const Stacks* Find(const Place& place, const std::string& block) const
    {
        for (const Chest& c : chests_)
            if (c.place == place) return c.block == block ? &c.stacks : nullptr;
        return nullptr;
    }
    void Clear() { chests_.clear(); }
private:
    struct Chest { Place place; std::string block; Stacks stacks; };
    std::deque<Chest> chests_;   // the last one put is at the back
};

}  // namespace BlockLook
