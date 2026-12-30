// Block Details in the look of Java's Jade (BlockLook.h): the lines about a block's state, mobs' names and hearts, and what
// was in a chest when it was last opened.
#include "../BlockLook.h"
#include <cassert>
#include <cstdio>
#include <string>

using namespace BlockLook;

static std::string Text(const std::string& id, const std::string& states)
{
    std::string out;
    for (const Line& line : Lines(id, states)) out += (out.empty() ? "" : "|") + line.label + ": " + line.value;
    return out;
}

int main()
{
    // Crops: how far they have grown, by the number their state ends at.
    assert(Text("minecraft:wheat", "growth=4") == "Growth: 57%");
    assert(Text("minecraft:wheat", "growth=0") == "Growth: 0%");
    assert(Text("minecraft:carrots", "growth=7") == "Growth: Mature");
    assert(Text("minecraft:beetroot", "growth=7") == "Growth: Mature");
    assert(Text("minecraft:pumpkin_stem", "facing_direction=0,growth=3") == "Growth: 42%");
    assert(Text("minecraft:nether_wart", "age=1") == "Growth: 33%" && Text("minecraft:nether_wart", "age=3") == "Growth: Mature");
    assert(Text("minecraft:cocoa", "age=2,direction=1") == "Growth: Mature");
    assert(Text("minecraft:sweet_berry_bush", "growth=3") == "Growth: Mature");
    assert(Text("minecraft:bamboo", "age_bit=1").empty() && Text("minecraft:cactus", "age=4").empty());
    // Redstone.
    assert(Text("minecraft:unpowered_comparator", "minecraft:cardinal_direction=north,output_lit_bit=0,output_subtract_bit=0") == "Mode: Compare|Power: Off");
    assert(Text("minecraft:powered_comparator", "output_lit_bit=1,output_subtract_bit=1") == "Mode: Subtract|Power: On");
    assert(Text("minecraft:unpowered_repeater", "repeater_delay=0") == "Delay: 1 tick|Power: Off");
    assert(Text("minecraft:powered_repeater", "repeater_delay=2") == "Delay: 3 ticks|Power: On");
    assert(Text("minecraft:redstone_wire", "redstone_signal=12") == "Power: 12");
    assert(Text("minecraft:lever", "lever_direction=up_east_west,open_bit=1") == "Power: On");
    // Filled a part at a time.
    assert(Text("minecraft:composter", "composter_fill_level=5") == "Level: 5/8");
    assert(Text("minecraft:beehive", "direction=0,honey_level=5") == "Honey: 5/5");
    assert(Text("minecraft:cauldron", "cauldron_liquid=water,fill_level=6") == "Level: 6/6");
    assert(Text("minecraft:respawn_anchor", "respawn_anchor_charge=1") == "Charge: 1/4");
    // Nothing to say; an add-on's block with a state of the same name says nothing it cannot know.
    assert(Text("minecraft:stone", "").empty() && Text("minecraft:trapdoor", "direction=0,open_bit=1").empty());
    assert(Text("addon:corn", "growth=4").empty());
    assert(State("a=1,growth=4,b=x", "growth") == "4" && State("overgrowth=4", "growth").empty() && State("growth=", "growth").empty());

    // Mobs: the game's number for the kind -> the name in its language files.
    assert(std::string(EntityId(11)) == "cow" && std::string(EntityId(61)) == "armor_stand" && std::string(EntityId(38)) == "enderman");
    assert(!EntityId(0) && !EntityId(255) && std::string(EntityId(63)) == "player");
    // Hearts of two points each, ten in a row; more than twenty hearts are a number.
    Hearts h = HeartsOf(14, 20);
    assert(h.full == 7 && h.half == 0 && h.empty == 3 && !h.asNumber);
    h = HeartsOf(5, 20);
    assert(h.full == 2 && h.half == 1 && h.empty == 7);
    h = HeartsOf(3, 3);
    assert(h.full == 1 && h.half == 1 && h.empty == 0);
    h = HeartsOf(100, 500);
    assert(h.asNumber);
    h = HeartsOf(25, 20);   // more than its own (absorption, a new maximum on the way)
    assert(h.full == 10 && h.empty == 0);
    assert(HeartsOf(0, 0).full == 0 && HeartsOf(0, 0).empty == 0);

    // Stacks of the same thing count together, in the order they lie; nine kinds are shown.
    MyClientFeatures::LookItem out[MyClientFeatures::LookItemsMax]{};
    unsigned left = 9;
    unsigned kinds = Merge({{"iron_ingot", 64}, {"coal", 30}, {"iron_ingot", 6}}, out, left);
    assert(kinds == 2 && left == 0 && std::string(out[0].name) == "iron_ingot" && out[0].count == 70 && out[1].count == 30);
    std::vector<Stack> many;
    for (int i = 0; i < 12; i++) many.push_back({"item_" + std::to_string(i), 1});
    kinds = Merge(many, out, left);
    assert(kinds == 9 && left == 3 && std::string(out[8].name) == "item_8");

    // Chests: remembered by place and kind of block, until the world is left.
    ChestMemory memory;
    assert(!memory.Find({0, 1, 2, 3}, "minecraft:chest"));
    memory.Put({0, 1, 2, 3}, "minecraft:chest", {{"coal", 3}});
    assert(memory.Find({0, 1, 2, 3}, "minecraft:chest")->size() == 1);
    assert(!memory.Find({1, 1, 2, 3}, "minecraft:chest"));            // the same place in the Nether
    assert(!memory.Find({0, 1, 2, 3}, "minecraft:barrel"));           // something else stands there now
    memory.Put({0, 1, 2, 3}, "minecraft:chest", {});
    assert(memory.Find({0, 1, 2, 3}, "minecraft:chest")->empty());    // known, and empty
    for (int i = 0; i < (int)ChestMemory::Most; i++) memory.Put({0, 100 + i, 0, 0}, "minecraft:barrel", {{"dirt", 1}});
    assert(!memory.Find({0, 1, 2, 3}, "minecraft:chest") && memory.Find({0, 100, 0, 0}, "minecraft:barrel"));   // the oldest goes
    memory.Clear();
    assert(!memory.Find({0, 100, 0, 0}, "minecraft:barrel"));

    // Nobody takes several stacks in one tick: that is the screen being taken down, not a chest being emptied.
    assert(TakenDown({{"coal", 3}, {"dirt", 1}}, {}));
    assert(!TakenDown({{"coal", 3}}, {}) && !TakenDown({}, {}) && !TakenDown({{"coal", 3}, {"dirt", 1}}, {{"dirt", 1}}));
    // One stack gone may be either: it is believed once the chest has stayed open and empty for a moment.
    assert(!EmptyForReal({{"coal", 3}}, {}, 0) && !EmptyForReal({{"coal", 3}}, {}, 2) && EmptyForReal({{"coal", 3}}, {}, 3));
    assert(EmptyForReal({}, {}, 0) && EmptyForReal({{"coal", 3}}, {{"coal", 2}}, 0) && !EmptyForReal({{"coal", 3}, {"dirt", 1}}, {}, 9));

    assert(IsContainer("minecraft:chest") && IsContainer("minecraft:trapped_chest") && IsContainer("minecraft:barrel") && IsContainer("minecraft:hopper") &&
           IsContainer("minecraft:red_shulker_box") && IsContainer("minecraft:undyed_shulker_box") && IsContainer("minecraft:waxed_oxidized_copper_chest") &&
           IsContainer("minecraft:dispenser") && IsContainer("minecraft:dropper") && IsContainer("minecraft:ender_chest"));
    assert(!IsContainer("minecraft:furnace") && !IsContainer("minecraft:stone") && !IsContainer("addon:chest"));
    // The other half of a double chest lies beside the one that was opened, across the way they face.
    assert(HalvesAlongX("minecraft:cardinal_direction=north") && HalvesAlongX("minecraft:cardinal_direction=south") && !HalvesAlongX("minecraft:cardinal_direction=west"));
    // The picture and the name of what it is, not of the block the game keeps for one state of it.
    for (const auto& [id, item] : std::initializer_list<std::pair<const char*, const char*>>{
             {"minecraft:powered_comparator", "comparator"}, {"minecraft:unpowered_repeater", "repeater"}, {"minecraft:wheat", "wheat"}, {"minecraft:potatoes", "potato"},
             {"minecraft:beetroot", "beetroot"}, {"minecraft:lit_furnace", "furnace"}, {"minecraft:redstone_wire", "redstone"}, {"minecraft:stone", "stone"},
             {"minecraft:farmland", "farmland"}, {"minecraft:grass_path", "grass_path"}, {"minecraft:water", "water"}, {"minecraft:oak_double_slab", "oak_slab"},
             {"minecraft:light_block", "light_block"}, {"addon:crate", "crate"}})
        assert(Picture(id) == item || !std::fprintf(stderr, "%s: %s\n", id, Picture(id).c_str()));
    assert(ItemName("minecraft:powered_comparator") == "item.comparator.name" && ItemName("minecraft:unpowered_repeater") == "item.repeater.name" &&
           ItemName("minecraft:wheat") == "item.wheat.name" && ItemName("minecraft:stone").empty() && ItemName("minecraft:potatoes").empty());
    // A chest's things are added up: more than a slot has room for is shortened, never rounded up.
    assert(CountText(64) == "64" && CountText(999) == "999" && CountText(1000) == "1k" && CountText(1728) == "1.7k" && CountText(3456) == "3.4k" && CountText(1999) == "1.9k" && CountText(12345) == "12k");
    std::puts("block look ok");
}
