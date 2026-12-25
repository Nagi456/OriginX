// Is what stands in the world what the schematic wants there (client/SchemCompare.h), and what the schematic is made of (SchemMaterials.h).
#include "../client/SchemCompare.h"
#include "../SchemMaterials.h"
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
using namespace MyClientSchematic;
using Compare::Mark;

static PaletteBlock Block(const std::string& name, std::vector<State> states = {})
{
    PaletteBlock b;
    b.name = "minecraft:" + name;
    b.states = std::move(states);
    return b;
}
static State Num(const std::string& name, int v, State::Kind kind = State::Byte)
{
    State s;
    s.name = name; s.kind = kind; s.number = v;
    return s;
}
static State Text(const std::string& name, const std::string& v)
{
    State s;
    s.name = name; s.kind = State::String; s.text = v;
    return s;
}
static bool Needs(const PaletteBlock& b, const std::string& item, int count)
{
    const auto m = Materials::Of(b);
    if (m.item != item || m.count != count) std::printf("%s: %s x%d, wanted %s x%d\n", b.name.c_str(), m.item.c_str(), m.count, item.c_str(), count);
    return m.item == item && m.count == count;
}

int main()
{
    // One cell. The same block object of the game = right; the names decide the rest.
    const auto look = [](const char* wanted, const char* there, bool sameObject = false, bool sameStates = false) {
        return Compare::Judge(wanted, there, sameObject, [&] { return sameStates; });
    };
    assert(look("minecraft:stone", "minecraft:stone", true) == Mark::Right);
    assert(look("minecraft:oak_stairs", "minecraft:oak_stairs", false, true) == Mark::Right);    // only what the world changes differs
    assert(look("minecraft:oak_stairs", "minecraft:oak_stairs") == Mark::Turned);
    assert(look("minecraft:oak_stairs", "minecraft:spruce_stairs") == Mark::Wrong);
    assert(look("minecraft:oak_stairs", "minecraft:air") == Mark::Missing);
    // What a player builds through: water, plants and snow in the way are not a wrong block, only still to be replaced.
    for (const char* soft : {"minecraft:water", "minecraft:flowing_water", "minecraft:lava", "minecraft:short_grass", "minecraft:tall_grass", "minecraft:snow_layer",
                             "minecraft:fire", "minecraft:light_block_0", "minecraft:structure_void"})
        assert(look("minecraft:stone", soft) == Mark::Missing);
    // One block under two names, by what goes on around it.
    assert(look("minecraft:furnace", "minecraft:lit_furnace", false, true) == Mark::Right);
    assert(look("minecraft:lit_redstone_lamp", "minecraft:redstone_lamp", false, true) == Mark::Right);
    assert(look("minecraft:unpowered_repeater", "minecraft:powered_repeater") == Mark::Turned);
    assert(look("minecraft:unlit_redstone_torch", "minecraft:redstone_torch", false, true) == Mark::Right);
    assert(look("minecraft:water", "minecraft:flowing_water", false, true) == Mark::Right);
    assert(look("minecraft:dirt", "minecraft:grass_block") == Mark::Right);     // grass grows over it
    assert(look("minecraft:grass_block", "minecraft:dirt") == Mark::Wrong);
    // States nobody sets by placing the block.
    for (const char* own : {"update_bit", "persistent_bit", "redstone_signal", "powered_bit", "growth", "age", "minecraft:connection_north", "wall_connection_type_east",
                            "minecraft:corner", "liquid_depth", "moisturized_amount", "wall_post_bit", "redstone_west"})
        assert(Compare::OfTheWorld(own));
    for (const char* set : {"pillar_axis", "upside_down_bit", "weirdo_direction", "minecraft:cardinal_direction", "minecraft:vertical_half", "open_bit", "facing_direction",
                            "repeater_delay", "output_subtract_bit", "candles", "height", "upper_block_bit"})
        assert(!Compare::OfTheWorld(set));

    for (const char* side : {"weirdo_direction", "minecraft:cardinal_direction", "facing_direction", "ground_sign_direction", "door_hinge_bit", "rail_direction"})
        assert(Compare::TurnedByMirror(side));
    assert(!Compare::TurnedByMirror("pillar_axis") && !Compare::TurnedByMirror("upside_down_bit"));

    // What to bring.
    assert(Needs(Block("stone"), "stone", 1) && Needs(Block("air"), "", 0) && Needs(Block("structure_void"), "", 0));
    assert(Needs(Block("oak_double_slab"), "oak_slab", 2) && Needs(Block("double_cut_copper_slab"), "cut_copper_slab", 2) &&
           Needs(Block("waxed_oxidized_double_cut_copper_slab"), "waxed_oxidized_cut_copper_slab", 2) && Needs(Block("oak_slab"), "oak_slab", 1));
    assert(Needs(Block("wooden_door", {Num("upper_block_bit", 0)}), "wooden_door", 1) && Needs(Block("wooden_door", {Num("upper_block_bit", 1)}), "wooden_door", 0));
    assert(Needs(Block("bed", {Num("head_piece_bit", 0)}), "bed", 1) && Needs(Block("bed", {Num("head_piece_bit", 1)}), "bed", 0));
    assert(Needs(Block("sunflower", {Num("upper_block_bit", 1)}), "sunflower", 0));
    assert(Needs(Block("standing_sign"), "oak_sign", 1) && Needs(Block("wall_sign"), "oak_sign", 1) && Needs(Block("spruce_wall_sign"), "spruce_sign", 1) &&
           Needs(Block("darkoak_standing_sign"), "dark_oak_sign", 1) && Needs(Block("wall_banner"), "banner", 1) && Needs(Block("oak_hanging_sign"), "oak_hanging_sign", 1));
    assert(Needs(Block("lit_furnace"), "furnace", 1) && Needs(Block("lit_deepslate_redstone_ore"), "deepslate_redstone_ore", 1) && Needs(Block("lit_pumpkin"), "lit_pumpkin", 1));
    assert(Needs(Block("redstone_wire"), "redstone", 1) && Needs(Block("powered_repeater"), "repeater", 1) && Needs(Block("unpowered_comparator"), "comparator", 1) &&
           Needs(Block("unlit_redstone_torch"), "redstone_torch", 1) && Needs(Block("trip_wire"), "string", 1) && Needs(Block("daylight_detector_inverted"), "daylight_detector", 1));
    assert(Needs(Block("wheat"), "wheat_seeds", 1) && Needs(Block("carrots"), "carrot", 1) && Needs(Block("potatoes"), "potato", 1) && Needs(Block("beetroot"), "beetroot_seeds", 1) &&
           Needs(Block("cocoa"), "cocoa_beans", 1) && Needs(Block("reeds"), "sugar_cane", 1) && Needs(Block("melon_stem"), "melon_seeds", 1) && Needs(Block("cave_vines"), "glow_berries", 1));
    assert(Needs(Block("snow_layer", {Num("height", 3, State::Int)}), "snow_layer", 4) && Needs(Block("red_candle", {Num("candles", 2, State::Int)}), "red_candle", 3) &&
           Needs(Block("sea_pickle", {Num("cluster_count", 1, State::Int)}), "sea_pickle", 2) &&
           Needs(Block("turtle_egg", {Text("turtle_egg_count", "three_egg")}), "turtle_egg", 3));
    assert(Needs(Block("water", {Num("liquid_depth", 0, State::Int)}), "water_bucket", 1) && Needs(Block("flowing_water", {Num("liquid_depth", 3, State::Int)}), "", 0) &&
           Needs(Block("flowing_lava", {Num("liquid_depth", 0, State::Int)}), "lava_bucket", 1) && Needs(Block("bubble_column"), "water_bucket", 1));
    assert(Needs(Block("piston_arm_collision"), "", 0) && Needs(Block("fire"), "", 0) && Needs(Block("portal"), "", 0) && Needs(Block("farmland"), "dirt", 1) &&
           Needs(Block("grass_path"), "dirt", 1) && Needs(Block("fire_coral_wall_fan"), "fire_coral_fan", 1) && Needs(Block("powder_snow"), "powder_snow_bucket", 1));

    // The list: need, placed (from the DLL, by palette number) and what is in the inventory.
    Structure_ s;
    s.sx = 5; s.sy = 1; s.sz = 1;
    s.palette = {Block("stone"), Block("oak_slab"), Block("oak_double_slab"), Block("air"), Block("bed", {Num("head_piece_bit", 1)})};
    s.cells = {0, 0, 1, 2, 4};
    const auto rows = Materials::List(s);
    assert(rows.size() == 2);
    const auto& stone = rows[0].item == "stone" ? rows[0] : rows[1];
    const auto& slab = rows[0].item == "stone" ? rows[1] : rows[0];
    assert(stone.need == 2 && slab.item == "oak_slab" && slab.need == 3);
    assert(Materials::Placed(stone, {1, 0, 0, 0, 0}) == 1 && Materials::Placed(slab, {1, 1, 1, 0, 0}) == 3 && Materials::Placed(slab, {}) == 0);
    assert(Materials::Left(10, 4, 3) == 3 && Materials::Left(10, 4, 30) == 0 && Materials::Left(10, 12, 0) == 0);

    // The game's own names: which keys of its language files to try, in order.
    const auto keys = [](const char* item) { return Materials::NameKeys(item); };
    assert(keys("oak_planks").front() == "tile.planks.oak.name" && keys("white_wool").front() == "tile.wool.white.name");
    assert((keys("oak_stairs") == std::vector<std::string>{"tile.oak_stairs.name", "item.oak_stairs.name", "item.oak_stairs"}));
    for (std::size_t i = 1; i < std::size(Materials::kNames); ++i) assert(Materials::kNames[i - 1].first < Materials::kNames[i].first);

    // What is carried, by item name.
    Materials::Carried carried;
    carried.Add("minecraft:stone", 64);
    carried.Add("minecraft:stone", 10);
    carried.Add("minecraft:oak_slab", 3);
    carried.Add("", 5);
    carried.Add("minecraft:oak_slab", 0);
    assert(carried.items.size() == 2 && carried.items.at("stone") == 74 && carried.items.at("oak_slab") == 3);
    std::puts("schem_compare OK");
}
