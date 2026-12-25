#pragma once
// Floating Panels: a private OriginX pack that splits the chest screens into themed panels that slide in
// (chest grid, inventory, hotbar) and shows the OriginX logo for a moment when a chest opens.
// Same pattern as MarksPack.h: its own folder under the generated-pack root, on the session stack only while wanted.
// Only backgrounds, positions and animation change; every collection binding and non-visual child of the game's
// chest panels stays (ui/chest_screen.json is the same in 1.26.40 – 1.26.70; tools/check_float_ui.py checks it).
#include "FloatTheme.h"
#include "LitePack.h"
#include "TexturePacks.h"
#include <cstdio>
#include <map>
#include <string>
#include <system_error>
#include <vector>

namespace FloatPack {
inline constexpr const char* Uuid = "44996ea0-90b3-4c83-9cea-1d4926011e5e";
inline constexpr const char* ModuleUuid = "53a74eee-1c5e-4319-9868-5282a9619811";
inline constexpr const char* FolderName = "OriginX_Float";

struct Options {
    FloatTheme::Id theme = FloatTheme::Id::Sakura;
    bool logo = true;
    std::string logoPng;  // the HUD's own logo; no logo when empty
};

namespace detail {
// Layout in UI units (the game's chest is 176 wide; sections keep its columns).
inline constexpr int kWidth = 176, kGap = 4, kLabelY = 4, kGridY = 14, kBottomPad = 6, kHotbarPad = 6;
inline int ChestHeight(int rows) { return kGridY + rows * 18 + kBottomPad; }
inline int InventoryHeight() { return kGridY + 3 * 18 + kBottomPad; }
inline int HotbarHeight() { return kHotbarPad + 18 + kHotbarPad; }
inline int RootHeight(int rows) { return ChestHeight(rows) + kGap + InventoryHeight() + kGap + HotbarHeight(); }

inline std::string Num(double v)
{
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.3f", v);
    std::string s(buf);
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}

inline std::string Colour(uint32_t argb)
{
    return "[" + Num(((argb >> 16) & 0xFF) / 255.0) + "," + Num(((argb >> 8) & 0xFF) / 255.0) + "," +
           Num((argb & 0xFF) / 255.0) + "]";
}

inline bool HasLogo(const Options& o) { return o.logo && !o.logoPng.empty(); }
inline bool HasDeco(const Options& o) { return FloatTheme::Of(o.theme).deco != FloatTheme::Deco::None; }

// One section: a positioned panel holding a sliding panel (background, decoration, label, grid).
inline std::string Section(const std::string& name, int y, int height, const std::string& slide, const std::string& fade,
                           const std::string& inner)
{
    return "{\"" + name + "\":{\"type\":\"panel\",\"size\":[" + std::to_string(kWidth) + "," + std::to_string(height) +
           "],\"anchor_from\":\"top_left\",\"anchor_to\":\"top_left\",\"offset\":[0," + std::to_string(y) +
           "],\"controls\":[{\"float_slide\":{\"type\":\"panel\",\"size\":[\"100%\",\"100%\"],\"offset\":\"@chest." + slide +
           "\",\"controls\":[{\"float_bg\":{\"type\":\"image\",\"texture\":\"textures/ui/originx_float/panel\",\"size\":[\"100%\",\"100%\"],"
           "\"layer\":0,\"alpha\":\"@chest." + fade + "\"}}" + inner + "]}}]}}";
}

inline std::string Deco(const Options& o, const char* anchor, int dx, int dy, const std::string& fade)
{
    if (!HasDeco(o)) return {};
    return ",{\"float_deco\":{\"type\":\"image\",\"texture\":\"textures/ui/originx_float/deco\",\"size\":[16,16],"
           "\"anchor_from\":\"" + std::string(anchor) + "\",\"anchor_to\":\"" + anchor + "\",\"offset\":[" + std::to_string(dx) +
           "," + std::to_string(dy) + "],\"layer\":1,\"alpha\":\"@chest." + fade + "\"}}";
}

inline std::string Logo(const Options& o)
{
    if (!HasLogo(o)) return {};
    return ",{\"float_logo\":{\"type\":\"stack_panel\",\"orientation\":\"horizontal\",\"size\":[\"100%c\",20],"
           "\"anchor_from\":\"top_middle\",\"anchor_to\":\"bottom_middle\",\"offset\":[0,-4],\"layer\":20,\"controls\":["
           "{\"float_logo_image\":{\"type\":\"image\",\"texture\":\"textures/ui/originx_float/logo\",\"size\":[20,20],"
           "\"alpha\":\"@chest.float_logo_fade\"}},"
           "{\"float_logo_gap\":{\"type\":\"panel\",\"size\":[4,20]}},"
           "{\"float_logo_text_panel\":{\"type\":\"panel\",\"size\":[\"100%c\",20],\"controls\":["
           "{\"float_logo_text\":{\"type\":\"label\",\"text\":\"OriginX\",\"localize\":false,\"color\":[1,1,1],\"shadow\":true,"
           "\"anchor_from\":\"left_middle\",\"anchor_to\":\"left_middle\",\"alpha\":\"@chest.float_logo_fade\"}}]}}]}}";
}

inline std::string Panel(const Options& o, bool large)
{
    const int rows = large ? 6 : 3;
    const std::string text = Colour(FloatTheme::Of(o.theme).text);
    const std::string grid = large ? "large_chest_grid" : "small_chest_grid";
    const int chestH = ChestHeight(rows), invY = chestH + kGap, hotY = invY + InventoryHeight() + kGap;

    const std::string chest = Section("float_chest_section", 0, chestH, "float_chest_slide", "float_chest_fade",
        Deco(o, "top_left", -9, -9, "float_chest_fade") +
        ",{\"chest_label@chest.chest_label\":{\"offset\":[7," + std::to_string(kLabelY) + "],\"color\":" + text +
        ",\"layer\":2,\"alpha\":\"@chest.float_chest_fade\"}}"
        ",{\"" + grid + "@chest." + grid + "\":{\"offset\":[7," + std::to_string(kGridY) +
        "],\"grid_item_template\":\"chest.float_container_item\",\"layer\":3}}");
    const std::string inventory = Section("float_inventory_section", invY, InventoryHeight(), "float_inventory_slide",
        "float_inventory_fade",
        Deco(o, "top_right", 9, -9, "float_inventory_fade") +
        ",{\"inventory_label@common.section_heading_label\":{\"text\":\"container.inventory\",\"offset\":[7," +
        std::to_string(kLabelY) + "],\"color\":" + text + ",\"layer\":2,\"alpha\":\"@chest.float_inventory_fade\"}}"
        ",{\"inventory_grid\":{\"type\":\"grid\",\"size\":[162,54],\"anchor_from\":\"top_left\",\"anchor_to\":\"top_left\","
        "\"offset\":[7," + std::to_string(kGridY) + "],\"grid_dimensions\":[9,3],\"grid_item_template\":\"chest.float_inventory_item\","
        "\"collection_name\":\"inventory_items\",\"layer\":3}}");
    const std::string hotbar = Section("float_hotbar_section", hotY, HotbarHeight(), "float_hotbar_slide", "float_hotbar_fade",
        ",{\"hotbar_grid@common.hotbar_grid_template\":{\"anchor_from\":\"top_left\",\"anchor_to\":\"top_left\",\"offset\":[7," +
        std::to_string(kHotbarPad) + "],\"grid_item_template\":\"chest.float_hotbar_item\",\"layer\":3}}");

    std::string details = large ? "{\"control_name\":\"@chest.selected_item_details\"}" : "{}";
    std::string lock = large ? "{\"control_name\":\"@common.item_lock_notification\"}" : "{}";
    return "{\"type\":\"panel\",\"controls\":["
           "{\"container_gamepad_helpers@common.container_gamepad_helpers\":{}},"
           "{\"selected_item_details_factory@common.selected_item_details_factory\":" + details + "},"
           "{\"item_lock_notification_factory@common.item_lock_notification_factory\":" + lock + "},"
           "{\"root_panel@common.root_panel\":{\"size\":[" + std::to_string(kWidth) + "," + std::to_string(RootHeight(rows)) +
           "],\"layer\":1,\"controls\":["
           "{\"common_panel@common.common_panel\":{\"$dialog_background\":\"chest.float_no_background\","
           "\"$close_button_layer\":30,\"$close_button_offset\":[10,-10]}},"
           "{\"chest_panel\":{\"type\":\"panel\",\"layer\":5,\"controls\":[" + chest + "," + inventory + "," + hotbar + ","
           "{\"inventory_take_progress_icon_button@common.inventory_take_progress_icon_button\":{}},"
           "{\"flying_item_renderer@common.flying_item_renderer\":{\"layer\":15}}]}}" + Logo(o) + ","
           "{\"inventory_selected_icon_button@common.inventory_selected_icon_button\":{}},"
           "{\"gamepad_cursor@common.gamepad_cursor_button\":{}}]}}]}";
}

// Offset or alpha animation for one section: held at the start for `wait` seconds, then eased into place.
// The first link starts on the screen's entrance, like the game's own container animations: chest screens are cached
// (inventory_screen_common has cache_screen), so an animation without it could play only on the first open.
inline std::string Anim(const std::string& name, const char* type, const std::string& from, const std::string& to,
                        double wait, double duration, const char* easing)
{
    const std::string start = ",\"play_event\":\"screen.entrance_push\"";
    const std::string go = "\"" + name + (wait > 0 ? "_go" : "") + "\":{\"anim_type\":\"" + type + "\"" + (wait > 0 ? "" : start) +
                           ",\"easing\":\"" + easing + "\",\"duration\":" + Num(duration) + ",\"from\":" + from + ",\"to\":" + to + "}";
    if (wait <= 0) return go;
    return "\"" + name + "\":{\"anim_type\":\"" + type + "\"" + start + ",\"easing\":\"linear\",\"duration\":" + Num(wait) +
           ",\"from\":" + from + ",\"to\":" + from + ",\"next\":\"@chest." + name + "_go\"}," + go;
}

inline std::string CellImages()
{
    auto cell = [](const char* name, const char* control, const char* binding, bool visible) {
        return std::string("{\"") + name + "@chest." + control + "\":{\"$cell_selected_binding_name|default\":\"#is_selected_slot\","
               "\"visible\":" + (visible ? "true" : "false") + ",\"bindings\":[{\"binding_name\":\"" + binding +
               "\",\"binding_name_override\":\"#visible\",\"binding_type\":\"collection\",\"binding_collection_name\":\"$item_collection_name\"}]}}";
    };
    return "\"float_cell_image\":{\"type\":\"image\",\"texture\":\"textures/ui/originx_float/slot\",\"layer\":1},"
           "\"float_cell_selected\":{\"type\":\"image\",\"texture\":\"textures/ui/originx_float/selected\",\"layer\":1},"
           "\"float_cell_panel\":{\"type\":\"panel\",\"controls\":[" +
           cell("cell_image", "float_cell_image", "(not $cell_selected_binding_name)", true) + "," +
           cell("cell_image_selected", "float_cell_selected", "$cell_selected_binding_name", false) + "]},"
           "\"float_no_background\":{\"type\":\"panel\"},"
           "\"float_container_item@common.container_item\":{\"$item_collection_name\":\"container_items\",\"$background_images\":\"chest.float_cell_panel\"},"
           "\"float_inventory_item@common.container_item\":{\"$item_collection_name\":\"inventory_items\",\"$background_images\":\"chest.float_cell_panel\"},"
           "\"float_hotbar_item@common.container_item\":{\"$item_collection_name\":\"hotbar_items\",\"$background_images\":\"chest.float_cell_panel\"}";
}
} // namespace detail

inline std::string ChestJson(const Options& o)
{
    using namespace detail;
    std::string j = "{\"namespace\":\"chest\",";
    j += Anim("float_chest_slide", "offset", "[0,-14]", "[0,0]", 0, 0.25, "out_cubic") + ",";
    j += Anim("float_inventory_slide", "offset", "[0,14]", "[0,0]", 0.05, 0.25, "out_cubic") + ",";
    j += Anim("float_hotbar_slide", "offset", "[0,20]", "[0,0]", 0.10, 0.25, "out_cubic") + ",";
    j += Anim("float_chest_fade", "alpha", "0", "1", 0, 0.25, "linear") + ",";
    j += Anim("float_inventory_fade", "alpha", "0", "1", 0.05, 0.25, "linear") + ",";
    j += Anim("float_hotbar_fade", "alpha", "0", "1", 0.10, 0.25, "linear") + ",";
    // Logo: in after 0.05 s, stays 0.5 s, gone after 0.3 s.
    j += "\"float_logo_fade\":{\"anim_type\":\"alpha\",\"play_event\":\"screen.entrance_push\",\"easing\":\"linear\",\"duration\":0.05,\"from\":0,\"to\":0,\"next\":\"@chest.float_logo_fade_in\"},"
         "\"float_logo_fade_in\":{\"anim_type\":\"alpha\",\"easing\":\"out_quad\",\"duration\":0.2,\"from\":0,\"to\":1,\"next\":\"@chest.float_logo_fade_hold\"},"
         "\"float_logo_fade_hold\":{\"anim_type\":\"alpha\",\"easing\":\"linear\",\"duration\":0.5,\"from\":1,\"to\":1,\"next\":\"@chest.float_logo_fade_out\"},"
         "\"float_logo_fade_out\":{\"anim_type\":\"alpha\",\"easing\":\"in_quad\",\"duration\":0.3,\"from\":1,\"to\":0},";
    j += CellImages() + ",";
    j += "\"small_chest_panel\":" + Panel(o, false) + ",";
    j += "\"large_chest_panel\":" + Panel(o, true) + "}";
    return j;
}

inline std::string NineSlice(const FloatTheme::Image& img)
{
    return "{\"nineslice_size\":" + std::to_string(img.slice / FloatTheme::kPx) + ",\"base_size\":[" +
           std::to_string(img.w / FloatTheme::kPx) + "," + std::to_string(img.h / FloatTheme::kPx) + "]}";
}

inline std::map<std::string, std::string> Files(const Options& o)
{
    std::map<std::string, std::string> f;
    const std::string dir = "textures/ui/originx_float/";
    f["ui/chest_screen.json"] = ChestJson(o);
    auto put = [&](const char* name, const FloatTheme::Image& img) {
        f[dir + name + ".png"] = LitePack::RgbaPng(img.w, img.h, img.rgba);
        f[dir + name + ".json"] = NineSlice(img);
    };
    put("panel", FloatTheme::Panel(o.theme));
    put("slot", FloatTheme::Slot(o.theme));
    put("selected", FloatTheme::Selected(o.theme));
    if (detail::HasDeco(o)) {
        const FloatTheme::Image d = FloatTheme::Decoration(o.theme);
        f[dir + "deco.png"] = LitePack::RgbaPng(d.w, d.h, d.rgba);
    }
    if (detail::HasLogo(o)) f[dir + "logo.png"] = o.logoPng;
    return f;
}

// The version follows the content: the game keeps what it loaded while a pack's version is unchanged.
inline std::string Version(const Options& o)
{
    std::uint32_t hash = 2166136261u;
    for (const auto& [path, bytes] : Files(o)) {
        for (const unsigned char c : path) hash = (hash ^ c) * 16777619u;
        hash = (hash ^ 0u) * 16777619u;
        for (const unsigned char c : bytes) hash = (hash ^ c) * 16777619u;
    }
    return "1,0," + std::to_string(hash % 1000000u + 2u);
}

inline std::string Manifest(const Options& o)
{
    const std::string v = Version(o);
    return std::string("{\"format_version\":2,\"header\":{\"name\":\"OriginX Floating Panels\",\"description\":\"OriginX floating container panels\",\"uuid\":\"") +
           Uuid + "\",\"version\":[" + v + "],\"min_engine_version\":[1,16,0]},\"modules\":[{\"type\":\"resources\",\"uuid\":\"" + ModuleUuid +
           "\",\"version\":[" + v + "]}]}";
}

inline std::filesystem::path Folder(const std::filesystem::path& local)
{
    const auto root = LitePack::GeneratedPackRoot(local);
    return root.empty() ? std::filesystem::path{} : root / FolderName;
}

inline bool Requested(const std::filesystem::path& local)
{
    const auto folder = Folder(local);
    return !folder.empty() && TexturePacks::ReadFile(folder / "requested.txt") == "on";
}

inline bool FolderMatches(const std::filesystem::path& folder, const Options& o)
{
    if (folder.empty() || TexturePacks::ReadFile(folder / "manifest.json") != Manifest(o)) return false;
    for (const auto& [path, bytes] : Files(o))
        if (TexturePacks::ReadFile(folder / path) != bytes) return false;
    return true;
}

// Writes the pack into any folder (the generated root, or a copy in the game's own resource_packs folder) and removes
// files an earlier theme left behind (a theme without decoration has no deco.png).
inline bool WriteFolder(const std::filesystem::path& folder, const Options& o)
{
    namespace fs = std::filesystem;
    if (folder.empty()) return false;
    const auto files = Files(o);
    bool ok = true;
    for (const auto& [path, bytes] : files)
        if (TexturePacks::ReadFile(folder / path) != bytes) ok = LitePack::WriteFile(folder / path, bytes) && ok;
    std::error_code ec;
    const fs::path images = folder / "textures/ui/originx_float";
    for (fs::directory_iterator it(images, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string rel = "textures/ui/originx_float/" + it->path().filename().string();
        if (!files.count(rel)) {
            std::error_code rm;
            fs::remove(it->path(), rm);
        }
    }
    const std::string manifest = Manifest(o);
    if (TexturePacks::ReadFile(folder / "manifest.json") != manifest) ok = LitePack::WriteFile(folder / "manifest.json", manifest) && ok;
    return ok;
}

inline bool Write(const std::filesystem::path& local, const Options& o, bool wanted)
{
    const auto folder = Folder(local);
    if (folder.empty()) return !wanted;
    // OFF removes only the stack entry (WithEntry); the files stay for reads already in flight.
    if (!wanted) return true;
    return WriteFolder(folder, o);
}

inline bool ProfileExists(const std::filesystem::path& local, const Options& o) { return FolderMatches(Folder(local), o); }

inline bool CommitRequest(const std::filesystem::path& local, bool wanted)
{
    const auto folder = Folder(local);
    return !folder.empty() && LitePack::WriteFile(folder / "requested.txt", wanted ? "on" : "off");
}

inline std::vector<TexturePacks::Entry> WithEntry(const std::vector<TexturePacks::Entry>& stack, bool wanted, const Options& o)
{
    std::vector<TexturePacks::Entry> result;
    if (wanted) result.push_back({Uuid, std::string("{\"pack_id\":\"") + Uuid + "\",\"version\":[" + Version(o) + "]}"});
    for (const auto& entry : stack) if (entry.uuid != Uuid) result.push_back(entry);
    return result;
}
} // namespace FloatPack
