// Custom Inventory: the pack's inventory screen and its two drawn pictures. `--dump` prints the JSON for
// tools/check_inventory_ui.py.
#include "../LitePack.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <set>

static std::string Read(const std::filesystem::path& p)
{
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

int main(int argc, char** argv)
{
    namespace fs = std::filesystem;
    const std::string json = InventoryLook::Json();
    if (argc > 1 && std::strcmp(argv[1], "--dump") == 0) { std::cout << json; return 0; }

    // Only the player's inventory changes: the crafting table's screen shares the game's player_inventory, which stays.
    assert(json.find("\"inventory_screen@crafting.inventory_screen_base\"") != std::string::npos);
    assert(json.find("\"crafting_screen") == std::string::npos);
    assert(json.find("\"player_inventory@common.root_panel\"") == std::string::npos);
    // A texture pack with an inventory of its own does not show through (the author's, 2026-12-23): the screen shows our
    // content, not the shared one a pack replaces, and the panels and slots are our pictures.
    assert(json.find("\"$screen_content\": \"crafting.originx_inventory_content\"") != std::string::npos);
    for (const char* theirs : {"crafting.recipe_inventory_screen_content", "crafting.player_inventory", "common.common_panel", "common.inventory_panel_bottom_half",
                               "common.hotbar_grid_template", "dialog_background", "crafting.container_cell_images", "textures/ui/cell_image"})
        assert(json.find(theirs) == std::string::npos);
    // Every slot is still one of the game's collections.
    for (const char* c : {"inventory_items", "hotbar_items", "armor_items", "offhand_items", "crafting_input_items", "crafting_output_items"})
        assert(json.find(c) != std::string::npos);

    std::set<std::string> names;
    for (const auto& [name, p] : InventoryLook::Pictures()) {
        assert(names.insert(name).second && json.find("textures/ui/originx_inventory/" + std::string(name) + "\"") != std::string::npos);
        assert(p.w > 0 && p.h > 0 && p.px.size() == static_cast<size_t>(p.w) * static_cast<size_t>(p.h));
        std::set<uint32_t> colours;
        size_t clear = 0;
        for (const uint32_t c : p.px) { if (c >> 24 != 255) { assert(c == 0); ++clear; } colours.insert(c); }
        assert(colours.size() >= 3 && clear <= 12);   // a panel's round corners, nothing else
    }
    assert(names == (std::set<std::string>{"table", "table_slot", "slot", "items", "armor", "offhand"}));

    const fs::path dir = fs::temp_directory_path() / "inventory_look_test";
    fs::remove_all(dir);
    LitePack::Options o = LitePack::NothingOn();
    const int off = LitePack::ContentVersion(o);
    o.inventory = true;
    assert(LitePack::ContentVersion(o) != off);
    assert(LitePack::Write(dir, o));
    assert(Read(dir / "ui/inventory_screen.json") == json);
    for (const std::string& name : names) assert(Read(dir / ("textures/ui/originx_inventory/" + name + ".png")).rfind("\x89PNG", 0) == 0);
    o.inventory = false;   // off: the screen is gone; its pictures stay, for a game that still has the old one up
    assert(LitePack::Write(dir, o));
    assert(!fs::exists(dir / "ui/inventory_screen.json") && fs::exists(dir / "textures/ui/originx_inventory")   /* the old screen may still be up */);
    fs::remove_all(dir);
    std::cout << "inventory_look ok\n";
}
