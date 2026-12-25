#include "../FloatPack.h"
#include "../launcher/vendor/nlohmann/json.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
#include <set>
#include <string>

using FloatTheme::Id;
using json = nlohmann::json;

// Every value of the given key anywhere in the tree.
static void Collect(const json& j, const std::string& key, std::set<std::string>& out)
{
    if (j.is_object()) {
        for (auto it = j.begin(); it != j.end(); ++it) {
            if (it.key() == key && it.value().is_string()) out.insert(it.value().get<std::string>());
            Collect(it.value(), key, out);
        }
    } else if (j.is_array()) {
        for (const auto& v : j) Collect(v, key, out);
    }
}

static FloatPack::Options Make(Id theme, bool logo)
{
    FloatPack::Options o;
    o.theme = theme;
    o.logo = logo;
    o.logoPng = LitePack::TransparentPng(2, 2);
    return o;
}

int main(int argc, char** argv)
{
    if (argc > 1 && std::strcmp(argv[1], "--dump-chest") == 0) {
        std::cout << FloatPack::ChestJson(Make(Id::Sakura, true));
        return 0;
    }
    namespace fs = std::filesystem;
    const std::string png("\x89PNG\r\n\x1a\n", 8);

    for (int i = 0; i < static_cast<int>(Id::Count); ++i)
        for (bool logo : {true, false}) {
            const FloatPack::Options o = Make(static_cast<Id>(i), logo);
            const std::string text = FloatPack::ChestJson(o);
            const json j = json::parse(text);
            assert(j["namespace"] == "chest");
            assert(j.contains("small_chest_panel") && j.contains("large_chest_panel"));
            // The game's own pieces stay: collections and every non-visual child the screens need.
            for (const char* must : {"\"container_items\"", "\"inventory_items\"", "\"hotbar_items\"",
                                     "common.flying_item_renderer", "common.container_gamepad_helpers",
                                     "common.selected_item_details_factory", "common.item_lock_notification_factory",
                                     "common.inventory_take_progress_icon_button", "common.inventory_selected_icon_button",
                                     "common.gamepad_cursor_button", "common.root_panel", "common.common_panel"})
                assert(text.find(must) != std::string::npos);
            assert(text.find("pocket_containers") == std::string::npos);
            // Both chest sizes are split into the three sections.
            for (const char* panel : {"small_chest_panel", "large_chest_panel"}) {
                const std::string dumped = j[panel].dump();
                for (const char* section : {"float_chest_section", "float_inventory_section", "float_hotbar_section"})
                    assert(dumped.find(section) != std::string::npos);
            }
            // The close (X) button stays above the panels and off the chest grid (review 2026-12-12).
            for (const char* panel : {"small_chest_panel", "large_chest_panel"}) {
                const json& root = j[panel]["controls"][3]["root_panel@common.root_panel"];
                const json& common = root["controls"][0]["common_panel@common.common_panel"];
                assert(common["$close_button_layer"].get<int>() >= 20);
                const json& off = common["$close_button_offset"];
                assert(off.is_array() && off[1].get<int>() + 21 <= 14);   // the button's bottom above the grid (y 14)
            }
            // Every chain starts on the screen's entrance, so a cached screen plays it on every open.
            for (const char* first : {"float_chest_slide", "float_inventory_slide", "float_hotbar_slide",
                                      "float_chest_fade", "float_inventory_fade", "float_hotbar_fade", "float_logo_fade"})
                assert(j[first]["play_event"] == "screen.entrance_push");
            std::set<std::string> anims;
            Collect(j, "anim_type", anims);
            assert(anims.count("offset") && anims.count("alpha"));
            std::set<std::string> textures;
            Collect(j, "texture", textures);
            assert(textures.count("textures/ui/originx_float/panel"));
            assert(textures.count("textures/ui/originx_float/slot"));
            assert(textures.count("textures/ui/originx_float/selected"));
            assert(textures.count("textures/ui/originx_float/logo") == (logo ? 1u : 0u));
            const bool hasDeco = FloatTheme::Of(o.theme).deco != FloatTheme::Deco::None;
            assert(textures.count("textures/ui/originx_float/deco") == (hasDeco ? 1u : 0u));

            const auto files = FloatPack::Files(o);
            assert(files.count("ui/chest_screen.json") && files.at("ui/chest_screen.json") == text);
            for (const char* f : {"panel", "slot", "selected"}) {
                assert(files.count(std::string("textures/ui/originx_float/") + f + ".png"));
                const json meta = json::parse(files.at(std::string("textures/ui/originx_float/") + f + ".json"));
                assert(meta.contains("nineslice_size") && meta["base_size"].size() == 2);
            }
            assert(files.count("textures/ui/originx_float/logo.png") == (logo ? 1u : 0u));
            assert(files.count("textures/ui/originx_float/deco.png") == (hasDeco ? 1u : 0u));
            for (const auto& [path, bytes] : files)
                if (path.size() > 4 && path.compare(path.size() - 4, 4, ".png") == 0) assert(bytes.compare(0, 8, png) == 0);
            // The panel's nine-slice numbers are in UI units (the image is 4 px per unit).
            const json panelMeta = json::parse(files.at("textures/ui/originx_float/panel.json"));
            const FloatTheme::Image panel = FloatTheme::Panel(o.theme);
            assert(panelMeta["base_size"][0] == panel.w / 4 && panelMeta["nineslice_size"] == panel.slice / 4);
        }

    // Logo on but no picture available: no logo at all.
    {
        FloatPack::Options o = Make(Id::Sakura, true);
        o.logoPng.clear();
        assert(!FloatPack::Files(o).count("textures/ui/originx_float/logo.png"));
        assert(FloatPack::ChestJson(o).find("originx_float/logo") == std::string::npos);
    }

    // The version follows the content.
    assert(FloatPack::Version(Make(Id::Sakura, true)) == FloatPack::Version(Make(Id::Sakura, true)));
    assert(FloatPack::Version(Make(Id::Sakura, true)) != FloatPack::Version(Make(Id::Ocean, true)));
    assert(FloatPack::Version(Make(Id::Sakura, true)) != FloatPack::Version(Make(Id::Sakura, false)));
    assert(FloatPack::Manifest(Make(Id::Ocean, true)).find(FloatPack::Version(Make(Id::Ocean, true))) != std::string::npos);

    // Stack: first when wanted, gone when not, never twice.
    {
        const FloatPack::Options o = Make(Id::Sakura, true);
        std::vector<TexturePacks::Entry> stack{{"aaaa", "{\"pack_id\":\"aaaa\"}"}, {"bbbb", "{\"pack_id\":\"bbbb\"}"}};
        auto on = FloatPack::WithEntry(stack, true, o);
        assert(on.size() == 3 && on[0].uuid == FloatPack::Uuid && on[1].uuid == "aaaa" && on[2].uuid == "bbbb");
        assert(on[0].json.find(FloatPack::Version(o)) != std::string::npos);
        auto again = FloatPack::WithEntry(on, true, o);
        assert(again.size() == 3 && again[0].uuid == FloatPack::Uuid);
        auto off = FloatPack::WithEntry(on, false, o);
        assert(off.size() == 2 && off[0].uuid == "aaaa");
        for (const auto& e : off) assert(e.uuid != FloatPack::Uuid);
    }

    // Writing: a theme without decoration loses deco.png; the profile follows the options.
    {
        const fs::path local = fs::temp_directory_path() / "float_pack_test";
        fs::remove_all(local);
        const FloatPack::Options sakura = Make(Id::Sakura, true), classic = Make(Id::Classic, true);
        assert(!FloatPack::ProfileExists(local, sakura));
        assert(FloatPack::Write(local, sakura, true));
        const fs::path folder = FloatPack::Folder(local);
        assert(fs::exists(folder / "textures/ui/originx_float/deco.png"));
        assert(fs::exists(folder / "manifest.json") && fs::exists(folder / "ui/chest_screen.json"));
        assert(FloatPack::ProfileExists(local, sakura));
        assert(FloatPack::Write(local, classic, true));
        assert(!fs::exists(folder / "textures/ui/originx_float/deco.png"));
        assert(FloatPack::ProfileExists(local, classic) && !FloatPack::ProfileExists(local, sakura));
        assert(FloatPack::CommitRequest(local, true) && FloatPack::Requested(local));
        assert(FloatPack::CommitRequest(local, false) && !FloatPack::Requested(local));
        // A copy into another folder (the game's resource_packs) has the same files.
        const fs::path copy = local / "copy" / "OriginX_Float";
        assert(FloatPack::WriteFolder(copy, classic));
        assert(TexturePacks::ReadFile(copy / "ui/chest_screen.json") == FloatPack::ChestJson(classic));
        assert(TexturePacks::ReadFile(copy / "manifest.json") == FloatPack::Manifest(classic));
        // Not wanted: nothing is required and nothing breaks.
        assert(FloatPack::Write(local, classic, false));
        assert(FloatPack::Write(fs::path{}, classic, false) && !FloatPack::Write(fs::path{}, classic, true));
        fs::remove_all(local);
    }
    std::cout << "float_pack ok\n";
}
