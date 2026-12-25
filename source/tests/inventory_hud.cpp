// Inventory HUD's data (InventoryHud.h): what the DLL writes for each slot, and what the HUD works out from it.
#include "../InventoryHud.h"
#include <cassert>
#include <cstdio>
#include <string>

namespace Inv = MyClientInventoryHud;

int main()
{
    // Pictures of the items that share one name.
    assert(Inv::IconId("minecraft:cobblestone", 0) == "cobblestone");
    assert(Inv::IconId("minecraft:potion", 0) == "potion_bottle_drinkable");       // water
    assert(Inv::IconId("minecraft:potion", 4) == "potion_bottle_drinkable");       // awkward: no effect of its own
    assert(Inv::IconId("minecraft:splash_potion", 22) == "potion_bottle_splash_heal");
    assert(Inv::IconId("minecraft:splash_potion", 14) == "potion_bottle_splash_moveSpeed");
    assert(Inv::IconId("minecraft:potion", 42) == "potion_bottle_moveSlowdown");   // the strong one, after slow falling
    assert(Inv::IconId("minecraft:lingering_potion", 46) == "potion_bottle_lingering_infested");
    assert(Inv::IconId("minecraft:lingering_potion", 12) == "potion_bottle_lingering_fireResistance");
    assert(Inv::IconId("minecraft:potion", 999) == "potion_bottle_drinkable" && Inv::IconId("minecraft:potion", -3) == "potion_bottle_drinkable");
    assert(Inv::IconId("minecraft:arrow", 22) == "tipped_arrow_healing" && Inv::IconId("minecraft:arrow", 0) == "arrow");
    assert(Inv::IconId("minecraft:bed", 0) == "white_bed" && Inv::IconId("minecraft:bed", 14) == "red_bed" && Inv::IconId("minecraft:bed", 8) == "light_gray_bed");
    assert(Inv::IconId("minecraft:bed", 16) == "white_bed");
    assert(Inv::IconId("minecraft:red_bed", 3) == "red_bed" && Inv::IconId("minecraft:bedrock", 3) == "bedrock");

    // A slot.
    Inv::Slot s = Inv::MakeSlot("minecraft:diamond_pickaxe", 0, 1, true, 400, 1561);
    assert(std::string(s.name) == "diamond_pickaxe" && s.count == 1 && s.flags == Inv::Glint && s.damage == 400 && s.maxDamage == 1561);
    s = Inv::MakeSlot("minecraft:cobblestone", 0, 55, false, 0, 0);
    assert(s.count == 55 && !s.flags && !s.maxDamage);
    assert(Inv::MakeSlot("minecraft:enchanted_golden_apple", 0, 1, false, 0, 0).flags == Inv::Glint);   // always shines
    assert(!Inv::MakeSlot("", 0, 5, false, 0, 0).count && !Inv::MakeSlot("minecraft:stone", 0, 0, false, 0, 0).count);
    s = Inv::MakeSlot("minecraft:wayfinder_armor_trim_smithing_template", 0, 1, false, 0, 0);
    assert(std::string(s.name) == "wayfinder_armor_trim_smithing_template");
    s = Inv::MakeSlot("mod:" + std::string(90, 'x'), 0, 1, false, 0, 0);
    assert(std::string(s.name) == std::string(sizeof(s.name) - 1, 'x'));
    s = Inv::MakeSlot("minecraft:iron_sword", 0, 1, false, -5, 250);
    assert(s.damage == 0 && s.maxDamage == 250);
    s = Inv::MakeSlot("minecraft:iron_sword", 0, 1, false, 900, 250);
    assert(s.damage == 250);
    assert(Inv::MakeSlot("minecraft:stone", 0, 1, false, 7, -1).maxDamage == 0);

    // The wear bar, as the game draws it: none on an unused tool, 13 pixels, green to red, never empty while it is whole.
    assert(Inv::BarPixels(Inv::MakeSlot("minecraft:iron_sword", 0, 1, false, 0, 250)) < 0);
    assert(Inv::BarPixels(Inv::MakeSlot("minecraft:stone", 0, 9, false, 0, 0)) < 0);
    assert(Inv::BarPixels(Inv::MakeSlot("minecraft:iron_sword", 0, 1, false, 125, 250)) == 7);
    assert(Inv::BarPixels(Inv::MakeSlot("minecraft:iron_sword", 0, 1, false, 1, 250)) == 13);
    assert(Inv::BarPixels(Inv::MakeSlot("minecraft:iron_sword", 0, 1, false, 249, 250)) == 0);
    assert(Inv::BarRgb(Inv::MakeSlot("minecraft:iron_sword", 0, 1, false, 125, 250)) == 0x807F00);
    assert(Inv::BarRgb(Inv::MakeSlot("minecraft:iron_sword", 0, 1, false, 250, 250)) == 0xFF0000);

    // The shared block.
    Inv::Shared d{};
    Inv::Init(d, 77);
    assert(Inv::Valid(d, 77) && !Inv::Valid(d, 78));
    assert(!Inv::Wanted(d, 5000));
    d.wantedAt = 5000;
    assert(Inv::Wanted(d, 5000) && Inv::Wanted(d, 5900) && !Inv::Wanted(d, 6500) && !Inv::Wanted(d, 4000));
    assert(!Inv::Fresh(d, 5000));
    d.at = 5000;
    assert(Inv::Fresh(d, 6000) && !Inv::Fresh(d, 8000));
    d.slots[3].name[sizeof(d.slots[3].name) - 1] = 'x';   // never trusted: the text always ends
    Inv::Slot copy[Inv::Slots];
    Inv::Copy(d, copy);
    assert(copy[3].name[sizeof(copy[3].name) - 1] == 0);

    // The 27 slots of the backpack are the inventory's 9 to 35 (0 to 8: the hotbar).
    assert(Inv::InventorySlot(0) == 9 && Inv::InventorySlot(26) == 35);
    std::puts("PASS inventory_hud");
}
