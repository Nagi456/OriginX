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
        return Compare::Judge(wanted, there, sameObject, [&] { return sameStates ? Mark::Right : Mark::Turned; });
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

    // What a redstone signal changes, on the blocks where only a signal does.
    assert(Compare::OfTheWorld("lit", "waxed_copper_bulb") && !Compare::OfTheWorld("lit", "red_candle"));
    assert(Compare::OfTheWorld("locked", "unpowered_repeater"));
    assert(Compare::OfTheWorld("attached_bit", "tripwire_hook") && Compare::OfTheWorld("attached_bit", "trip_wire") && !Compare::OfTheWorld("attached_bit", "oak_hanging_sign"));
    assert(Compare::OfTheWorld("open_bit", "iron_door") && Compare::OfTheWorld("open_bit", "minecraft:iron_trapdoor") && Compare::OfTheWorld("open_bit", "barrel") &&
           Compare::OfTheWorld("open_bit", "lever") && !Compare::OfTheWorld("open_bit", "wooden_door") && !Compare::OfTheWorld("open_bit", "fence_gate"));
    // How each redstone block faces is always asked.
    for (const auto& [block, state] : std::vector<std::pair<const char*, const char*>>{
             {"piston", "facing_direction"}, {"sticky_piston", "facing_direction"}, {"observer", "minecraft:facing_direction"}, {"dispenser", "facing_direction"},
             {"dropper", "facing_direction"}, {"hopper", "facing_direction"}, {"unpowered_repeater", "minecraft:cardinal_direction"}, {"unpowered_repeater", "repeater_delay"},
             {"unpowered_comparator", "minecraft:cardinal_direction"}, {"unpowered_comparator", "output_subtract_bit"}, {"lever", "lever_direction"},
             {"stone_button", "facing_direction"}, {"redstone_torch", "torch_facing_direction"}, {"golden_rail", "rail_direction"}, {"tripwire_hook", "direction"},
             {"crafter", "orientation"}, {"lightning_rod", "facing_direction"}, {"iron_trapdoor", "direction"}, {"iron_door", "minecraft:cardinal_direction"}})
        assert(!Compare::OfTheWorld(state, block));

    // The arm of a pushed out piston comes and goes with the signal: nothing to place, and not a mistake in the way.
    assert(look("minecraft:piston_arm_collision", "minecraft:air") == Mark::Right && look("minecraft:sticky_piston_arm_collision", "minecraft:air") == Mark::Right);
    assert(look("minecraft:piston_arm_collision", "minecraft:stone") == Mark::Wrong);
    assert(look("minecraft:stone", "minecraft:piston_arm_collision") == Mark::Missing && look("minecraft:slime", "minecraft:moving_block") == Mark::Missing);

    for (const char* side : {"weirdo_direction", "minecraft:cardinal_direction", "facing_direction", "ground_sign_direction", "door_hinge_bit", "rail_direction"})
        assert(Compare::Directional(side));
    assert(Compare::Directional("pillar_axis") && !Compare::Directional("upside_down_bit") && !Compare::Directional("repeater_delay"));
    // Another way round is told apart from another setting: it gets an arrow.
    assert(Compare::Judge("piston", "piston", false, [] { return Mark::Facing; }) == Mark::Facing);

    // Mirrored: the way each block must face then. X swaps east and west, Z north and south.
    using Compare::MirroredNumber;
    using Compare::MirroredText;
    const auto both = [](const char* block, const char* state, int v, int x, int z) {
        const auto a = MirroredNumber(block, state, v, true), b = MirroredNumber(block, state, v, false);
        if (a != x || b != z) std::printf("%s %s %d: %d %d, wanted %d %d\n", block, state, v, a.value_or(-1), b.value_or(-1), x, z);
        return a == x && b == z;
    };
    assert(both("piston", "facing_direction", 0, 0, 0) && both("piston", "facing_direction", 1, 1, 1));     // down, up
    assert(both("piston", "facing_direction", 2, 2, 3) && both("piston", "facing_direction", 3, 3, 2));     // north, south
    assert(both("piston", "facing_direction", 4, 5, 4) && both("piston", "facing_direction", 5, 4, 5));     // west, east
    assert(both("oak_stairs", "weirdo_direction", 0, 1, 0) && both("oak_stairs", "weirdo_direction", 1, 0, 1));   // east, west
    assert(both("oak_stairs", "weirdo_direction", 2, 2, 3) && both("oak_stairs", "weirdo_direction", 3, 3, 2));   // south, north
    assert(both("iron_trapdoor", "direction", 0, 1, 0) && both("iron_trapdoor", "direction", 2, 2, 3));     // as stairs
    assert(both("tripwire_hook", "direction", 0, 0, 2) && both("tripwire_hook", "direction", 1, 3, 1));     // south, west, north, east
    assert(both("tripwire_hook", "direction", 2, 2, 0) && both("tripwire_hook", "direction", 3, 1, 3));
    assert(both("rail", "rail_direction", 0, 0, 0) && both("rail", "rail_direction", 1, 1, 1));             // straight
    assert(both("rail", "rail_direction", 2, 3, 2) && both("rail", "rail_direction", 4, 4, 5));             // up to the east, to the north
    assert(both("rail", "rail_direction", 6, 7, 9) && both("rail", "rail_direction", 7, 6, 8));             // south-east, south-west
    assert(both("rail", "rail_direction", 8, 9, 7) && both("rail", "rail_direction", 9, 8, 6));             // north-west, north-east
    assert(both("standing_sign", "ground_sign_direction", 0, 0, 8) && both("standing_sign", "ground_sign_direction", 4, 12, 4));   // south, west
    assert(both("standing_sign", "ground_sign_direction", 1, 15, 7) && both("standing_sign", "ground_sign_direction", 15, 1, 9));
    assert(both("wooden_door", "door_hinge_bit", 0, 1, 1) && both("wooden_door", "door_hinge_bit", 1, 0, 0));
    const auto words = [](const char* block, const char* state, const char* v, const char* x, const char* z) {
        return MirroredText(block, state, v, true) == std::string(x) && MirroredText(block, state, v, false) == std::string(z);
    };
    assert(words("observer", "minecraft:facing_direction", "east", "west", "east") && words("observer", "minecraft:facing_direction", "north", "north", "south"));
    assert(words("observer", "minecraft:facing_direction", "up", "up", "up"));
    assert(words("unpowered_repeater", "minecraft:cardinal_direction", "west", "east", "west"));
    assert(words("redstone_torch", "torch_facing_direction", "south", "south", "north") && words("redstone_torch", "torch_facing_direction", "top", "top", "top"));
    assert(words("lever", "lever_direction", "east", "west", "east") && words("lever", "lever_direction", "up_north_south", "up_north_south", "up_north_south"));
    assert(words("crafter", "orientation", "down_east", "down_west", "down_east") && words("crafter", "orientation", "north_up", "north_up", "south_up"));
    // Turned by quarters, clockwise seen from above.
    using Plan::Mirror;
    using Plan::Turn;
    const auto round = [](const char* block, const char* state, std::vector<int> v) {   // each one becomes the next
        for (std::size_t i = 0; i < v.size(); ++i) {
            const auto got = Compare::TurnedNumber(block, state, v[i], Turn(Mirror::None, 1));
            if (got != v[(i + 1) % v.size()]) { std::printf("%s %s %d -> %d\n", block, state, v[i], got.value_or(-1)); return false; }
        }
        return true;
    };
    assert(round("dispenser", "facing_direction", {2, 5, 3, 4}) && round("dispenser", "facing_direction", {0}) && round("dispenser", "facing_direction", {1}));
    assert(round("oak_stairs", "weirdo_direction", {3, 0, 2, 1}) && round("oak_trapdoor", "direction", {3, 0, 2, 1}));
    assert(round("tripwire_hook", "direction", {0, 1, 2, 3}) && round("standing_sign", "ground_sign_direction", {0, 4, 8, 12}) && round("standing_sign", "ground_sign_direction", {3, 7, 11, 15}));
    assert(round("rail", "rail_direction", {0, 1}) && round("rail", "rail_direction", {4, 2, 5, 3}) && round("rail", "rail_direction", {6, 7, 8, 9}));
    assert(round("tube_coral_wall_fan", "coral_direction", {2, 1, 3, 0}) && round("wooden_door", "door_hinge_bit", {0}) && round("wooden_door", "door_hinge_bit", {1}));
    const auto roundText = [](const char* block, const char* state, std::vector<std::string> v) {
        for (std::size_t i = 0; i < v.size(); ++i)
            if (Compare::TurnedText(block, state, v[i], Turn(Mirror::None, 1)) != v[(i + 1) % v.size()]) { std::printf("%s %s %s\n", block, state, v[i].c_str()); return false; }
        return true;
    };
    assert(roundText("observer", "minecraft:facing_direction", {"north", "east", "south", "west"}) && roundText("observer", "minecraft:facing_direction", {"up"}));
    assert(roundText("iron_door", "minecraft:cardinal_direction", {"north", "east", "south", "west"}));
    assert(roundText("crafter", "orientation", {"north_up", "east_up", "south_up", "west_up"}) && roundText("crafter", "orientation", {"down_north", "down_east", "down_south", "down_west"}));
    assert(roundText("lever", "lever_direction", {"up_north_south", "up_east_west"}) && roundText("lever", "lever_direction", {"north", "east", "south", "west"}));
    assert(roundText("oak_log", "pillar_axis", {"x", "z"}) && roundText("oak_log", "pillar_axis", {"y"}) && roundText("redstone_torch", "torch_facing_direction", {"top"}));
    // An anvil mirrored has two right answers, only turned it has one. A log keeps its axis in a mirror.
    assert(roundText("anvil", "minecraft:cardinal_direction", {"north", "east", "south", "west"}) &&
           !Compare::TurnedText("anvil", "minecraft:cardinal_direction", "east", Turn(Mirror::X, 1)) &&
           Compare::TurnedText("oak_log", "pillar_axis", "x", Turn(Mirror::X)) == std::string("x"));
    assert(Compare::TurnedNumber("jigsaw", "rotation", 2, Turn()) == 2 && !Compare::TurnedNumber("jigsaw", "rotation", 2, Turn(Mirror::None, 1)));
    // Mirrored first, turned then: a hopper to the west, mirrored along X looks east, a quarter more: south.
    assert(Compare::TurnedNumber("hopper", "facing_direction", 4, Turn(Mirror::X, 1)) == 3);

    // Where the arrow on a yellow block points: 0 west, 1 east, 2 down, 3 up, 4 north, 5 south.
    const auto points = [](const char* block, const char* state, int v, int dir, bool both = false) {
        const auto w = Compare::WayOf(block, state, v);
        if (!w || w->dir != dir || w->both != both) { std::printf("%s %s %d: %d\n", block, state, v, w ? w->dir : -1); return false; }
        return true;
    };
    const auto pointsText = [](const char* block, const char* state, const char* v, int dir, bool both = false) {
        const auto w = Compare::WayOf(block, state, std::string_view(v));
        if (!w || w->dir != dir || w->both != both) { std::printf("%s %s %s: %d\n", block, state, v, w ? w->dir : -1); return false; }
        return true;
    };
    // The game keeps a piston's sides the other way round from every other block's.
    assert(points("piston", "facing_direction", 2, 5) && points("sticky_piston", "facing_direction", 3, 4) && points("piston", "facing_direction", 4, 1) &&
           points("piston", "facing_direction", 5, 0) && points("piston", "facing_direction", 0, 2) && points("piston", "facing_direction", 1, 3));
    for (const char* block : {"dispenser", "dropper", "hopper", "stone_button", "lightning_rod", "end_rod", "ladder", "command_block", "minecraft:oak_wall_sign"})
        assert(points(block, "facing_direction", 2, 4) && points(block, "facing_direction", 3, 5) && points(block, "facing_direction", 4, 0) && points(block, "facing_direction", 5, 1));
    assert(pointsText("observer", "minecraft:facing_direction", "north", 4) && pointsText("observer", "minecraft:facing_direction", "down", 2));   // its face
    // A repeater's state is its input side; the arrow goes with the signal.
    assert(pointsText("unpowered_repeater", "minecraft:cardinal_direction", "north", 5) && pointsText("powered_comparator", "minecraft:cardinal_direction", "west", 1));
    assert(pointsText("furnace", "minecraft:cardinal_direction", "north", 4) && pointsText("anvil", "minecraft:cardinal_direction", "south", 5, true));
    assert(pointsText("crafter", "orientation", "north_up", 4) && pointsText("crafter", "orientation", "up_west", 3));
    assert(points("oak_stairs", "weirdo_direction", 0, 1) && points("oak_stairs", "weirdo_direction", 3, 4) && points("iron_trapdoor", "direction", 1, 0));
    assert(points("tripwire_hook", "direction", 0, 5) && points("bed", "direction", 1, 0) && points("rail", "rail_direction", 0, 4, true) && points("golden_rail", "rail_direction", 2, 1));
    assert(pointsText("redstone_torch", "torch_facing_direction", "west", 1) && pointsText("torch", "torch_facing_direction", "top", 3));   // away from its wall
    assert(pointsText("lever", "lever_direction", "east", 1) && pointsText("lever", "lever_direction", "up_east_west", 1, true));
    assert(pointsText("oak_log", "pillar_axis", "y", 3, true) && pointsText("oak_log", "pillar_axis", "x", 1, true));
    // Not known for sure, or no single way: no arrow.
    assert(!Compare::WayOf("barrel", "facing_direction", 2) && !Compare::WayOf("rail", "rail_direction", 6) && !Compare::WayOf("bell", "direction", 1) &&
           !Compare::WayOf("oak_door", "minecraft:cardinal_direction", std::string_view("north")) && !Compare::WayOf("skeleton_skull", "facing_direction", 2) &&
           !Compare::WayOf("unpowered_repeater", "repeater_delay", 2) && !Compare::WayOf("standing_sign", "ground_sign_direction", 4));

    // Stacks: how many the numbers in the list are to carry.
    using Materials::Stacks;
    assert(Stacks("stone", 210) == "3 x 64 + 18" && Stacks("stone", 128) == "2 x 64" && Stacks("stone", 64) == "1 x 64" && Stacks("stone", 63).empty() && Stacks("stone", 0).empty());
    assert(Stacks("oak_sign", 20) == "1 x 16 + 4" && Stacks("banner", 32) == "2 x 16" && Stacks("bed", 5).empty() && Stacks("water_bucket", 70).empty() && Stacks("red_shulker_box", 9).empty());

    // A door that faces north is stored as "east": its hinge side, not its face.
    assert(words("iron_door", "minecraft:cardinal_direction", "east", "east", "west") && words("iron_door", "minecraft:cardinal_direction", "north", "south", "north"));
    assert(words("iron_trapdoor", "minecraft:cardinal_direction", "east", "west", "east"));
    // Turned round they look the same, or how they are turned is not known: not asked.
    assert(!MirroredText("anvil", "minecraft:cardinal_direction", "east", true) && !MirroredNumber("bell", "direction", 1, true) &&
           !MirroredNumber("grindstone", "direction", 1, false) && !MirroredNumber("red_mushroom_block", "huge_mushroom_bits", 1, true) &&
           !MirroredNumber("glow_lichen", "multi_face_direction_bits", 4, true) && !MirroredNumber("jigsaw", "rotation", 1, true));
    // Mirrored twice, everything is as it was.
    for (const bool alongX : {true, false}) {
        for (const auto& [state, most] : std::vector<std::pair<const char*, int>>{{"facing_direction", 5}, {"weirdo_direction", 3}, {"direction", 3}, {"rail_direction", 9},
                                                                                 {"ground_sign_direction", 15}, {"door_hinge_bit", 1}, {"coral_direction", 3}})
            for (int v = 0; v <= most; ++v) assert(MirroredNumber("x", state, *MirroredNumber("x", state, v, alongX), alongX) == v);
        for (const char* v : {"down_east", "down_north", "down_south", "down_west", "up_east", "up_north", "up_south", "up_west", "west_up", "east_up", "north_up", "south_up"})
            assert(MirroredText("crafter", "orientation", *MirroredText("crafter", "orientation", v, alongX), alongX) == std::string(v));
    }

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
