#pragma once
// Schematic: is what stands in the world what the schematic wants there (design 2026-11-17 §6)? Rules only, nothing of the
// game: Schematic.cpp asks for each cell near the player. tests/schem_compare.cpp.
#include "SchemPlan.h"
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace MyClientSchematic::Compare {
enum class Mark : std::uint8_t {
    Unseen,    // not looked at yet, or its chunk is not there
    Missing,   // nothing to stop the player there: the sample shows what to place
    Right,
    Turned,    // the right block with another setting (upside down, a repeater's delay, ...): yellow
    Facing,    // the right block, but it faces another way: yellow, with an arrow where it should
    Wrong,     // another block: red
};
inline bool Warns(Mark m) { return m == Mark::Turned || m == Mark::Facing || m == Mark::Wrong; }   // has a coloured cube

inline bool Starts(std::string_view s, std::string_view with) { return s.substr(0, with.size()) == with; }
inline bool Ends(std::string_view s, std::string_view with) { return s.size() >= with.size() && s.substr(s.size() - with.size()) == with; }
inline std::string_view Plain(std::string_view name) { return Starts(name, "minecraft:") ? name.substr(10) : name; }

// The arm of a piston that is pushed out: it comes and goes with the signal.
inline bool PistonArm(std::string_view name) { name = Plain(name); return name == "piston_arm_collision" || name == "sticky_piston_arm_collision"; }

// States that say what goes on around the block (power, water, growth, what it is joined to), not how it was placed.
// Some do so on some blocks only: an iron door opens with a signal, a wooden one by hand too.
inline bool OfTheWorld(std::string_view state, std::string_view block = {})
{
    block = Plain(block);
    if (state == "lit") return Ends(block, "copper_bulb");
    if (state == "locked") return Ends(block, "repeater");
    if (state == "attached_bit") return block == "trip_wire" || block == "tripwire_hook";
    if (state == "open_bit") return block == "iron_door" || block == "iron_trapdoor" || block == "barrel" || block == "lever";
    for (const auto start : {"minecraft:connection_", "wall_connection_type_", "redstone_", "brewing_stand_slot_", "pale_moss_carpet_side_", "item_frame_"})
        if (Starts(state, start)) return true;
    for (const auto own : {"update_bit", "persistent_bit", "minecraft:corner", "wall_post_bit", "powered_bit", "rail_data_bit", "button_pressed_bit", "output_lit_bit", "triggered_bit",
                           "toggle_bit", "suspended_bit", "disarmed_bit", "liquid_depth", "age", "age_bit", "growth", "growing_plant_age", "kelp_age", "twisting_vines_age",
                           "weeping_vines_age", "propagule_stage", "bamboo_leaf_size", "bamboo_stalk_thickness", "moisturized_amount", "rehydration_level", "covered_bit",
                           "drag_down", "stability", "stability_check", "occupied_bit", "bite_counter", "books_stored", "composter_fill_level", "honey_level", "respawn_anchor_charge",
                           "sculk_sensor_phase", "bloom", "active", "can_summon", "natural", "tip", "big_dripleaf_tilt", "dripstone_thickness", "trial_spawner_state", "vault_state",
                           "creaking_heart_state", "potent_sulfur_state", "cracked_state", "brushed_progress", "explode_bit", "infiniburn_bit", "in_wall_bit", "powered_shelf_type",
                           "crafting", "ominous", "end_portal_eye_bit", "no_drop_bit", "allow_underwater_bit", "dead_bit", "deprecated"})
        if (state == own) return true;
    return false;
}

// States that say which way a block faces: a mirrored or turned schematic changes them (TurnedNumber / TurnedText).
inline bool Directional(std::string_view state)
{
    for (const auto part : {"direction", "rotation", "facing", "orientation", "hinge", "attachment", "block_face", "huge_mushroom_bits", "_axis"})
        if (state.find(part) != std::string_view::npos) return true;
    return false;
}

// Stored a quarter turn from the way it faces (a door that faces north is "east").
inline bool StoredAcross(std::string_view block) { return Ends(block, "door") && !Ends(block, "trapdoor"); }
// The same seen from two sides, so that the mirrored block has two right answers.
inline bool TwoSided(std::string_view block) { block = Plain(block); return Ends(block, "anvil") || block == "bell" || block == "grindstone"; }

// The value a state must have when the schematic is mirrored: along X east and west change places, along Z north and south.
// Nothing: how this state turns is not known, so it is not asked.
inline std::optional<int> MirroredNumber(std::string_view block, std::string_view state, int v, bool alongX)
{
    if (TwoSided(block)) return std::nullopt;
    const auto swap = [&](int a, int b) { return v == a ? b : v == b ? a : v; };
    if (state == "door_hinge_bit") return v ? 0 : 1;
    if (state == "facing_direction") return alongX ? swap(4, 5) : swap(2, 3);          // down, up, north, south, west, east
    if (state == "weirdo_direction" || (state == "direction" && Ends(block, "trapdoor")))
        return alongX ? swap(0, 1) : swap(2, 3);                                       // east, west, south, north
    if (state == "coral_direction") return alongX ? swap(0, 1) : swap(2, 3);           // west, east, north, south
    if (state == "direction") return alongX ? swap(1, 3) : swap(0, 2);                 // south, west, north, east
    if (state == "ground_sign_direction") return ((alongX ? 16 : 24) - v) % 16;        // sixteenths of a turn from south, by west
    if (state == "rail_direction") {   // 2..5 go up to the east, west, north, south; 6..9 curves: south-east, south-west, north-west, north-east
        constexpr int x[10] = {0, 1, 3, 2, 4, 5, 7, 6, 9, 8}, z[10] = {0, 1, 2, 3, 5, 4, 9, 8, 7, 6};
        if (v < 0 || v > 9) return std::nullopt;
        return alongX ? x[v] : z[v];
    }
    return std::nullopt;
}
inline std::optional<std::string> MirroredText(std::string_view block, std::string_view state, std::string_view v, bool alongX)
{
    if (TwoSided(block)) return std::nullopt;
    if (Ends(state, "_axis")) return std::string(v);
    if (state == "minecraft:cardinal_direction" && StoredAcross(block)) alongX = !alongX;
    else if (state != "minecraft:cardinal_direction" && state != "minecraft:facing_direction" && state != "minecraft:block_face" && state != "torch_facing_direction" &&
             state != "lever_direction" && state != "orientation")
        return std::nullopt;
    if (state == "lever_direction" && v.find('_') != std::string_view::npos) return std::string(v);   // on a floor or ceiling: along an axis
    const std::string_view one = alongX ? "east" : "north", other = alongX ? "west" : "south";
    for (const auto& [from, to] : {std::pair{one, other}, std::pair{other, one}})
        if (const auto at = v.find(from); at != std::string_view::npos)
            return std::string(v.substr(0, at)) + std::string(to) + std::string(v.substr(at + from.size()));
    return std::string(v);
}

// The same a quarter turn on, clockwise seen from above.
inline std::optional<int> QuarterNumber(std::string_view block, std::string_view state, int v)
{
    const auto next = [&](std::initializer_list<int> round) {
        for (auto it = round.begin(); it != round.end(); ++it)
            if (*it == v) return it + 1 == round.end() ? *round.begin() : *(it + 1);
        return v;
    };
    if (state == "door_hinge_bit") return v;
    if (state == "facing_direction") return next({2, 5, 3, 4});                        // north, east, south, west
    if (state == "weirdo_direction" || (state == "direction" && Ends(block, "trapdoor"))) return next({3, 0, 2, 1});
    if (state == "coral_direction") return next({2, 1, 3, 0});
    if (state == "direction") return next({0, 1, 2, 3});
    if (state == "ground_sign_direction") return (v + 4) % 16;
    if (state == "rail_direction") return v < 2 ? next({0, 1}) : v < 6 ? next({4, 2, 5, 3}) : next({6, 7, 8, 9});
    return std::nullopt;
}
inline std::optional<std::string> QuarterText(std::string_view state, std::string_view v)
{
    if (Ends(state, "_axis")) return std::string(v == "x" ? "z" : v == "z" ? "x" : v);
    if (state == "attachment") return std::string(v);
    if (state == "lever_direction" && v.find('_') != std::string_view::npos)
        return std::string(v.substr(0, v.find('_'))) + (Ends(v, "_north_south") ? "_east_west" : "_north_south");
    if (state != "minecraft:cardinal_direction" && state != "minecraft:facing_direction" && state != "minecraft:block_face" && state != "torch_facing_direction" &&
        state != "lever_direction" && state != "orientation")
        return std::nullopt;
    constexpr std::string_view round[] = {"north", "east", "south", "west"};
    for (int i = 0; i < 4; ++i)
        if (const auto at = v.find(round[i]); at != std::string_view::npos)
            return std::string(v.substr(0, at)) + std::string(round[(i + 1) % 4]) + std::string(v.substr(at + round[i].size()));
    return std::string(v);
}
// The value a state must have as the schematic stands. Nothing: not known, so it is not asked.
inline std::optional<int> TurnedNumber(std::string_view block, std::string_view state, int v, Plan::Turn turn)
{
    std::optional<int> out = v;
    if (turn.mirror != Plan::Mirror::None) out = MirroredNumber(block, state, v, turn.mirror == Plan::Mirror::X);
    for (int q = 0; q < turn.quarter && out; ++q) out = QuarterNumber(block, state, *out);
    return out;
}
inline std::optional<std::string> TurnedText(std::string_view block, std::string_view state, std::string_view v, Plan::Turn turn)
{
    std::optional<std::string> out{std::string(v)};
    if (turn.mirror != Plan::Mirror::None) out = MirroredText(block, state, v, turn.mirror == Plan::Mirror::X);
    for (int q = 0; q < turn.quarter && out; ++q) out = QuarterText(state, std::string(*out));
    return out;
}

// Where the arrow on a block that faces the wrong way points, in the file's own directions: a piston pushes there, an
// observer looks there, a dispenser or hopper gives there, a repeater's signal goes there. (Minecraft Wiki's block state
// tables; Mojang's list of blocks for which has which.) Nothing: it has no one front, or which it is is not known.
struct Way {
    int dir = 0;         // as Plan::FacingOf: 0 west, 1 east, 2 down, 3 up, 4 north, 5 south
    bool both = false;   // along a line, not to one side
};
inline std::optional<int> DirOf(std::string_view word)
{
    constexpr std::string_view names[] = {"west", "east", "down", "up", "north", "south"};
    for (int i = 0; i < 6; ++i) if (word == names[i]) return i;
    return std::nullopt;
}
inline std::optional<Way> WayOf(std::string_view block, std::string_view state, int v)
{
    block = Plain(block);
    if (v < 0) return std::nullopt;
    if (state == "facing_direction" && v < 6) {
        constexpr int plain[] = {2, 3, 4, 5, 0, 1}, piston[] = {2, 3, 5, 4, 1, 0};   // a piston's sides are kept the other way round
        if (block == "piston" || block == "sticky_piston") return Way{piston[v]};
        if (block == "barrel" || block == "jigsaw" || Ends(block, "_head") || Ends(block, "_skull") || Ends(block, "_stem") || Ends(block, "frame") || PistonArm(block))
            return std::nullopt;
        return Way{plain[v]};
    }
    constexpr int stairs[] = {1, 0, 5, 4}, around[] = {5, 0, 4, 1};
    if (v < 4 && (state == "weirdo_direction" || (state == "direction" && Ends(block, "trapdoor")))) return Way{stairs[v]};
    if (v < 4 && state == "direction")
        for (const auto known : {"bed", "bee_nest", "beehive", "chiseled_bookshelf", "loom", "tripwire_hook"})
            if (block == known) return Way{around[v]};
    if (state == "rail_direction" && v < 6) {   // straight ones; then those that climb
        constexpr int rails[] = {4, 1, 1, 0, 4, 5};
        return Way{rails[v], v < 2};
    }
    return std::nullopt;
}
inline std::optional<Way> WayOf(std::string_view block, std::string_view state, std::string_view v)
{
    block = Plain(block);
    if (Ends(state, "_axis")) return v == "x" ? std::optional(Way{1, true}) : v == "y" ? std::optional(Way{3, true}) : v == "z" ? std::optional(Way{5, true}) : std::nullopt;
    if (state == "orientation") v = v.substr(0, v.find('_'));
    if (state == "lever_direction" && v.find('_') != std::string_view::npos) return Way{Ends(v, "_north_south") ? 4 : 1, true};
    if (state == "torch_facing_direction" && v == "top") return Way{3};
    const auto dir = DirOf(v);
    if (!dir) return std::nullopt;
    if (state == "torch_facing_direction") return Way{*dir ^ 1};   // it is the wall's side
    if (state == "minecraft:facing_direction" || state == "minecraft:block_face" || state == "lever_direction" || state == "orientation") return Way{*dir};
    if (state != "minecraft:cardinal_direction") return std::nullopt;
    if (Ends(block, "repeater") || Ends(block, "comparator")) return Way{*dir ^ 1};   // its input side
    if (Ends(block, "anvil")) return Way{*dir, true};
    for (const auto front : {"furnace", "smoker", "chest", "lectern", "carved_pumpkin", "lit_pumpkin", "stonecutter_block", "_shelf", "calibrated_sculk_sensor", "_golem_statue", "fence_gate"})
        if (Ends(block, front)) return Way{*dir};
    return std::nullopt;
}

// One block the game has under two names (lit or not, powered or not, still or flowing).
inline std::string_view Family(std::string_view name)
{
    name = Plain(name);
    if (name == "lit_pumpkin") return name;   // a jack o'lantern: a block of its own
    for (const auto start : {"lit_", "unlit_", "powered_", "unpowered_", "flowing_"})
        if (Starts(name, start)) return name.substr(std::string_view(start).size());
    if (name == "daylight_detector_inverted") return "daylight_detector";
    return name;
}
// Placing a block replaces these, or they go away by themselves: they are not a mistake of the builder.
inline bool GivesWay(std::string_view name)
{
    name = Plain(name);
    for (const auto soft : {"air", "structure_void", "water", "flowing_water", "bubble_column", "lava", "flowing_lava", "fire", "soul_fire", "snow_layer", "short_grass", "tallgrass",
                            "tall_grass", "fern", "large_fern", "short_dry_grass", "tall_dry_grass", "deadbush", "seagrass", "vine", "glow_lichen", "leaf_litter", "light_block"})
        if (name == soft) return true;
    return Starts(name, "light_block_") || PistonArm(name) || name == "moving_block";
}

// `sameObject`: the game has one object for each block and its states. `states()` (Right, Turned or Facing) is only asked
// when the names agree.
template <class States>
Mark Judge(std::string_view wanted, std::string_view there, bool sameObject, States&& states)
{
    if (sameObject) return Mark::Right;
    if (Family(wanted) == Family(there)) return states();
    if (Plain(wanted) == "dirt" && Plain(there) == "grass_block") return Mark::Right;   // it grows over
    if (PistonArm(wanted) && GivesWay(there)) return Mark::Right;                       // nothing to place: a signal brings it
    return GivesWay(there) ? Mark::Missing : Mark::Wrong;
}
}  // namespace MyClientSchematic::Compare
