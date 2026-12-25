#pragma once
// Schematic: is what stands in the world what the schematic wants there (design 2026-11-17 §6)? Rules only, nothing of the
// game: Schematic.cpp asks for each cell near the player. tests/schem_compare.cpp.
#include <cstdint>
#include <string_view>

namespace MyClientSchematic::Compare {
enum class Mark : std::uint8_t {
    Unseen,    // not looked at yet, or its chunk is not there
    Missing,   // nothing to stop the player there: the sample shows what to place
    Right,
    Turned,    // the right block, but it faces another way, hangs the wrong way up, ...: yellow
    Wrong,     // another block: red
};

inline bool Starts(std::string_view s, std::string_view with) { return s.substr(0, with.size()) == with; }
inline bool Ends(std::string_view s, std::string_view with) { return s.size() >= with.size() && s.substr(s.size() - with.size()) == with; }
inline std::string_view Plain(std::string_view name) { return Starts(name, "minecraft:") ? name.substr(10) : name; }

// States that say what goes on around the block (power, water, growth, what it is joined to), not how it was placed.
inline bool OfTheWorld(std::string_view state)
{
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

// The schematic is shown mirrored: which way such a block must face then is not worked out, so it is not asked.
inline bool TurnedByMirror(std::string_view state)
{
    for (const auto part : {"direction", "rotation", "facing", "orientation", "hinge", "attachment", "block_face", "huge_mushroom_bits"})
        if (state.find(part) != std::string_view::npos) return true;
    return false;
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
// Placing a block replaces these: they are not a mistake of the builder.
inline bool GivesWay(std::string_view name)
{
    name = Plain(name);
    for (const auto soft : {"air", "structure_void", "water", "flowing_water", "bubble_column", "lava", "flowing_lava", "fire", "soul_fire", "snow_layer", "short_grass", "tallgrass",
                            "tall_grass", "fern", "large_fern", "short_dry_grass", "tall_dry_grass", "deadbush", "seagrass", "vine", "glow_lichen", "leaf_litter", "light_block"})
        if (name == soft) return true;
    return Starts(name, "light_block_");
}

// `sameObject`: the game has one object for each block and its states. `sameStates()` is only asked when the names agree.
template <class SameStates>
Mark Judge(std::string_view wanted, std::string_view there, bool sameObject, SameStates&& sameStates)
{
    if (sameObject) return Mark::Right;
    if (Family(wanted) == Family(there)) return sameStates() ? Mark::Right : Mark::Turned;
    if (Plain(wanted) == "dirt" && Plain(there) == "grass_block") return Mark::Right;   // it grows over
    return GivesWay(there) ? Mark::Missing : Mark::Wrong;
}
}  // namespace MyClientSchematic::Compare
