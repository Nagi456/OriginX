#pragma once
// Schematic: what to bring for it (design 2026-11-17 §7.3). A block's name is mostly its item's name; the rest is here.
// Checked against Mojang's own lists of blocks and items (bedrock-samples, mojang-blocks.json / mojang-items.json), 26.x.
// tests/schem_compare.cpp.
#include "SchematicFile.h"
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace MyClientSchematic::Materials {
struct Material {
    std::string item;   // without "minecraft:"; empty: nothing to bring
    int count = 0;
};
inline int NumberOf(const PaletteBlock& b, std::string_view state)
{
    for (const auto& s : b.states)
        if (s.name == state && s.kind != State::String) return s.number;
    return 0;
}
inline std::string_view TextOf(const PaletteBlock& b, std::string_view state)
{
    for (const auto& s : b.states)
        if (s.name == state && s.kind == State::String) return s.text;
    return {};
}

inline Material Of(const PaletteBlock& b)
{
    if (b.Nothing()) return {};
    std::string name = b.name.rfind("minecraft:", 0) == 0 ? b.name.substr(10) : b.name;
    const auto starts = [&](std::string_view s) { return name.rfind(s, 0) == 0; };
    const auto ends = [&](std::string_view s) { return name.size() >= s.size() && name.compare(name.size() - s.size(), s.size(), s) == 0; };
    const auto cut = [&](std::string_view what, std::string_view with) { name.replace(name.find(what), what.size(), with); };

    // Liquids: only a source is placed.
    const bool water = name == "water" || name == "flowing_water" || name == "bubble_column";
    if (water || name == "lava" || name == "flowing_lava") return NumberOf(b, "liquid_depth") ? Material{} : Material{water ? "water_bucket" : "lava_bucket", 1};
    for (const auto none : {"piston_arm_collision", "sticky_piston_arm_collision", "moving_block", "fire", "soul_fire", "portal", "end_portal", "end_gateway", "unknown",
                            "invisible_bedrock", "light_block"})
        if (name == none) return {};

    static const std::pair<std::string_view, std::string_view> kOther[] = {
        {"standing_sign", "oak_sign"}, {"wall_sign", "oak_sign"}, {"darkoak_standing_sign", "dark_oak_sign"}, {"darkoak_wall_sign", "dark_oak_sign"},
        {"standing_banner", "banner"}, {"wall_banner", "banner"}, {"redstone_wire", "redstone"}, {"trip_wire", "string"}, {"unlit_redstone_torch", "redstone_torch"},
        {"daylight_detector_inverted", "daylight_detector"}, {"wheat", "wheat_seeds"}, {"beetroot", "beetroot_seeds"}, {"carrots", "carrot"}, {"potatoes", "potato"},
        {"melon_stem", "melon_seeds"}, {"pumpkin_stem", "pumpkin_seeds"}, {"cocoa", "cocoa_beans"}, {"sweet_berry_bush", "sweet_berries"},
        {"cave_vines", "glow_berries"}, {"cave_vines_body_with_berries", "glow_berries"}, {"cave_vines_head_with_berries", "glow_berries"}, {"bamboo_sapling", "bamboo"},
        {"reeds", "sugar_cane"}, {"torchflower_crop", "torchflower_seeds"}, {"pitcher_crop", "pitcher_pod"}, {"farmland", "dirt"}, {"grass_path", "dirt"},
        {"powder_snow", "powder_snow_bucket"}, {"candle_cake", "cake"}, {"grass", "grass_block"}, {"normal_stone_double_slab", "normal_stone_slab"}};
    for (const auto& [from, to] : kOther)
        if (name == from) return {std::string(to), 1};

    if (ends("_double_slab")) { cut("_double_slab", "_slab"); return {name, 2}; }
    if (name.find("double_cut_copper_slab") != std::string::npos) { cut("double_cut_copper_slab", "cut_copper_slab"); return {name, 2}; }
    if (ends("_standing_sign")) { cut("_standing_sign", "_sign"); return {name, 1}; }
    if (ends("_wall_sign")) { cut("_wall_sign", "_sign"); return {name, 1}; }
    if (ends("_coral_wall_fan")) { cut("_coral_wall_fan", "_coral_fan"); return {name, 1}; }
    if (ends("_candle_cake")) return {"cake", 1};
    if (starts("lit_") && name != "lit_pumpkin") return {name.substr(4), 1};
    if (name == "powered_repeater" || name == "unpowered_repeater") return {"repeater", 1};
    if (name == "powered_comparator" || name == "unpowered_comparator") return {"comparator", 1};

    // The second half of what one item places.
    if (NumberOf(b, "upper_block_bit") || NumberOf(b, "head_piece_bit") || TextOf(b, "minecraft:multi_block_part") == "top") return {name, 0};
    // Several in one block.
    if (name == "snow_layer") return {name, NumberOf(b, "height") + 1};
    if (name == "candle" || ends("_candle")) return {name, NumberOf(b, "candles") + 1};
    if (name == "sea_pickle") return {name, NumberOf(b, "cluster_count") + 1};
    if (name == "turtle_egg") {
        const auto eggs = TextOf(b, "turtle_egg_count");
        return {name, eggs == "two_egg" ? 2 : eggs == "three_egg" ? 3 : eggs == "four_egg" ? 4 : 1};
    }
    if (name == "pink_petals" || name == "wildflowers" || name == "leaf_litter") return {name, std::min(NumberOf(b, "growth"), 3) + 1};
    return {name, 1};
}

// The game's language files name most items by their id; these go by older ones.
inline constexpr std::pair<std::string_view, std::string_view> kNames[] = {
#include "SchemMaterialNames.inc"
};
// The keys to look a name up by, the likeliest first.
inline std::vector<std::string> NameKeys(const std::string& item)
{
    const auto at = std::lower_bound(std::begin(kNames), std::end(kNames), std::string_view(item), [](const auto& a, std::string_view b) { return a.first < b; });
    if (at != std::end(kNames) && at->first == item) return {std::string(at->second) + ".name"};
    return {"tile." + item + ".name", "item." + item + ".name", "item." + item};
}

// What the player carries, by item name (the DLL adds every stack up, those in shulker boxes too).
struct Carried {
    std::map<std::string, std::uint32_t> items;
    void Add(std::string_view name, std::uint32_t count)
    {
        if (name.substr(0, 10) == "minecraft:") name.remove_prefix(10);
        if (!name.empty() && count) items[std::string(name)] += count;
    }
};

struct Row {
    std::string item;
    int need = 0;
    std::vector<std::pair<int, int>> from;   // palette number, how many of the item each such block takes
};
// Every item the schematic takes, the most needed first.
inline std::vector<Row> List(const Structure_& data)
{
    std::vector<int> blocks(data.palette.size(), 0);
    for (const std::int16_t c : data.cells)
        if (c >= 0) ++blocks[static_cast<std::size_t>(c)];
    std::vector<Row> rows;
    std::unordered_map<std::string, std::size_t> known;
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        const Material m = Of(data.palette[i]);
        if (!blocks[i] || !m.count) continue;
        const auto [at, added] = known.emplace(m.item, rows.size());
        if (added) rows.push_back({m.item, 0, {}});
        rows[at->second].need += blocks[i] * m.count;
        rows[at->second].from.push_back({static_cast<int>(i), m.count});
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.need > b.need; });
    return rows;
}
// How many of them stand already: `placed` counts the right blocks by palette number (the DLL's compare).
inline int Placed(const Row& row, const std::vector<std::uint32_t>& placed)
{
    int n = 0;
    for (const auto& [palette, each] : row.from)
        if (static_cast<std::size_t>(palette) < placed.size()) n += static_cast<int>(placed[static_cast<std::size_t>(palette)]) * each;
    return n;
}
// How many fit in one slot.
inline int StackOf(std::string_view item)
{
    const auto ends = [&](std::string_view s) { return item.size() >= s.size() && item.substr(item.size() - s.size()) == s; };
    if (ends("bed") || item == "cake" || ends("_bucket") || ends("shulker_box")) return 1;
    return ends("_sign") || ends("banner") || item == "bucket" ? 16 : 64;
}
// "3 x 64 + 18"; empty when it is less than one stack, or the item does not stack.
inline std::string Stacks(std::string_view item, int count)
{
    const int size = StackOf(item);
    if (size == 1 || count < size) return {};
    return std::to_string(count / size) + " x " + std::to_string(size) + (count % size ? " + " + std::to_string(count % size) : std::string());
}
inline int Left(int need, int placed, int have) { return std::max(0, need - placed - have); }
}  // namespace MyClientSchematic::Materials
