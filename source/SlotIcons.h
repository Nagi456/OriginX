#pragma once
// Inventory-style icons for any item id (Shulker Preview's popup). Like ItemIcons.h, every picture comes
// from the player's own Minecraft install: items use their flat texture (textures\item_texture.json),
// blocks are drawn as the small 3D cube the game shows in its inventory (blocks.json + terrain_texture.json).
// The pure parts (JSON reading, id -> textures, cube drawing) are unit-tested on the host.
#include "BackgroundMaker.h"
#include "BlockShapes.h"
#include "ItemIcons.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cwctype>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace SlotIcons {
namespace fs = std::filesystem;

// --- Minimal JSON reader (the game's pack files: objects, arrays, strings; comments allowed) ---------
struct Json {
    enum Type { Null, String, Other, Array, Object } type = Null;
    std::string text;                                     // String
    std::vector<Json> items;                              // Array
    std::vector<std::pair<std::string, Json>> members;    // Object
    const Json* Get(const std::string& key) const {
        if (type != Object) return nullptr;
        for (const auto& m : members) if (m.first == key) return &m.second;
        return nullptr;
    }
};

class JsonReader {
    const std::string& s_;
    size_t at_ = 0;
    int depth_ = 0;
    void Skip() {
        while (at_ < s_.size()) {
            const char c = s_[at_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { ++at_; continue; }
            if (c == '/' && at_ + 1 < s_.size() && s_[at_ + 1] == '/') { while (at_ < s_.size() && s_[at_] != '\n') ++at_; continue; }
            if (c == '/' && at_ + 1 < s_.size() && s_[at_ + 1] == '*') {
                const size_t end = s_.find("*/", at_ + 2);
                at_ = end == std::string::npos ? s_.size() : end + 2;
                continue;
            }
            break;
        }
    }
    bool ReadString(std::string& out) {
        if (at_ >= s_.size() || s_[at_] != '"') return false;
        ++at_;
        while (at_ < s_.size() && s_[at_] != '"') {
            char c = s_[at_++];
            if (c == '\\' && at_ < s_.size()) {
                c = s_[at_++];
                if (c == 'n') c = '\n'; else if (c == 't') c = '\t';
                else if (c == 'u') { at_ = std::min(s_.size(), at_ + 4); c = '?'; }   // ids and paths are ASCII
            }
            out += c;
        }
        if (at_ >= s_.size()) return false;
        ++at_;
        return true;
    }
    bool Value(Json& out) {
        Skip();
        if (at_ >= s_.size() || ++depth_ > 64) return false;
        bool ok = true;
        const char c = s_[at_];
        if (c == '"') { out.type = Json::String; ok = ReadString(out.text); }
        else if (c == '{' || c == '[') {
            const bool object = c == '{';
            out.type = object ? Json::Object : Json::Array;
            ++at_;
            Skip();
            if (at_ < s_.size() && s_[at_] == (object ? '}' : ']')) ++at_;
            else for (;;) {
                if (object) {
                    std::string key;
                    Skip();
                    if (!ReadString(key)) { ok = false; break; }
                    Skip();
                    if (at_ >= s_.size() || s_[at_++] != ':') { ok = false; break; }
                    out.members.emplace_back(std::move(key), Json{});
                    if (!Value(out.members.back().second)) { ok = false; break; }
                } else {
                    out.items.emplace_back();
                    if (!Value(out.items.back())) { ok = false; break; }
                }
                Skip();
                if (at_ < s_.size() && s_[at_] == ',') {
                    ++at_; Skip();
                    if (at_ < s_.size() && s_[at_] == (object ? '}' : ']')) { ++at_; break; }   // trailing comma
                    continue;
                }
                if (at_ < s_.size() && s_[at_] == (object ? '}' : ']')) { ++at_; break; }
                ok = false;
                break;
            }
        } else {   // number, true, false, null: not needed, skipped
            out.type = Json::Other;
            while (at_ < s_.size() && s_[at_] != ',' && s_[at_] != '}' && s_[at_] != ']' && !std::isspace(static_cast<unsigned char>(s_[at_]))) ++at_;
        }
        --depth_;
        return ok;
    }
public:
    explicit JsonReader(const std::string& s) : s_(s) {}
    bool Read(Json& out) { return Value(out); }
};

inline Json ParseJson(const std::string& text) {
    Json out;
    if (!JsonReader(text).Read(out)) return Json{};
    return out;
}

// --- Item id -> what to draw ---------------------------------------------------------------------
// Texture paths are relative to a resource pack ("textures/blocks/stone"), without extension.
struct Model {
    enum Kind { None, Flat, Cube } kind = None;
    std::string top, left, right;   // Flat uses `top`; a block's left is its west side, its right the south one (the front)
    std::vector<Box> boxes{Box{}};  // Cube: the whole block, or its parts (BlockShapes.h)
    Shade shade;                    // Cube: how dark its two sides are
    uint32_t tint = 0;              // 0x00RRGGBB multiplied in (grey foliage textures), 0 = none
    // terrain_texture.json "overlay_color" by texture path (the grass block's side): the texture's alpha marks where
    // the colour goes, the rest is opaque (Overlay).
    std::map<std::string, uint32_t> overlay;
    std::vector<std::string> more;  // Flat: further texture paths to try when `top` / `left` are missing
};

// First path of a "textures" value: "path" | ["path", ...] | {"path": "..."} | [{"path": ...}, ...].
inline std::string FirstPath(const Json* v) {
    if (!v) return {};
    if (v->type == Json::String) return v->text;
    if (v->type == Json::Array) return v->items.empty() ? std::string() : FirstPath(&v->items[0]);
    if (v->type == Json::Object) return FirstPath(v->Get("path"));
    return {};
}

// "overlay_color" ("#79c05a") of the first entry of a "textures" value, 0 = none.
inline uint32_t FirstOverlay(const Json* v) {
    if (!v) return 0;
    if (v->type == Json::Array) return v->items.empty() ? 0 : FirstOverlay(&v->items[0]);
    if (v->type != Json::Object) return 0;
    const Json* color = v->Get("overlay_color");
    if (!color || color->type != Json::String || color->text.size() != 7 || color->text[0] != '#') return 0;
    uint32_t rgb = 0;
    for (size_t i = 1; i < 7; ++i) {
        const char c = (char)std::tolower((unsigned char)color->text[i]);
        if (c >= '0' && c <= '9') rgb = rgb * 16 + (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') rgb = rgb * 16 + (uint32_t)(c - 'a' + 10);
        else return 0;
    }
    return rgb | 0x01000000u;   // the flag keeps black (#000000) apart from "none"
}

// The pack files the lookup needs, already parsed.
struct PackData {
    Json itemTextures;      // textures/item_texture.json -> texture_data
    Json terrainTextures;   // textures/terrain_texture.json -> texture_data
    Json blocks;            // blocks.json
};

// Item ids whose icon key in item_texture.json differs, most likely first.
inline std::vector<std::string> ItemKeys(const std::string& id) {
    std::vector<std::string> keys{id};
    const auto swapPrefix = [&](const char* prefix, const char* suffix) {
        if (StartsWith(id, prefix)) keys.push_back(id.substr(std::string(prefix).size()) + suffix);
    };
    const auto swapSuffix = [&](const std::string& suffix, const char* prefix) {
        if (EndsWith(id, suffix)) keys.push_back(prefix + id.substr(0, id.size() - suffix.size()));
    };
    swapPrefix("cooked_", "_cooked");
    swapPrefix("golden_", "_golden");
    if (StartsWith(id, "golden_")) keys.push_back("gold_" + id.substr(7));
    swapPrefix("enchanted_", "_enchanted");
    swapPrefix("written_", "_written");
    swapPrefix("writable_", "_writable");
    swapPrefix("glistering_", "_speckled");
    swapSuffix("_bucket", "bucket_");
    swapSuffix("_door", "door_");
    swapSuffix("_boat", "boat_");
    swapSuffix("_chest_boat", "chest_boat_");
    if (id == "wooden_door" || id == "oak_door") keys.push_back("door_wood");
    if (id == "frame" || id == "glow_frame") keys.push_back(id == "frame" ? "item_frame" : "glow_item_frame");
    if (EndsWith(id, "_hanging_sign")) {
        const std::string wood = id.substr(0, id.size() - 13);
        keys.push_back("sign_" + (wood == "dark_oak" ? std::string("darkoak") : wood) + "_hanging");
    }
    if (EndsWith(id, "_spawn_egg")) keys.push_back("spawn_egg");
    if (EndsWith(id, "_dye")) keys.push_back("dye_powder");
    return keys;
}

// Texture file names (without folder) an item id's icon may have in textures/items, most likely first. The item
// list keeps many icons under a shared key with an array of pictures ("axe": wood_axe, stone_axe, ...), or under an
// older name ("bow_standby", "record_cat", "boat_darkoak"), so the files are found by name (2026-10-28: the
// Shulker Preview and Block Details showed letters for these).
inline std::vector<std::string> ItemFileNames(const std::string& id) {
    std::vector<std::string> out;
    const auto add = [&](const std::string& n) { if (!n.empty() && std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n); };
    std::string base = id;
    const auto replaceStart = [](std::string s, const char* from, const char* to) {
        return StartsWith(s, from) ? std::string(to) + s.substr(std::string(from).size()) : s;
    };
    base = replaceStart(base, "golden_", "gold_");
    base = replaceStart(base, "wooden_", "wood_");
    add(base);
    const auto suffix = [&](const std::string& end) -> std::string {   // "acacia_boat" with "_boat" -> "acacia"
        return EndsWith(id, end) ? id.substr(0, id.size() - end.size()) : std::string();
    };
    const auto wood = [](std::string w) { return w == "dark_oak" ? std::string("darkoak") : w; };
    if (auto w = suffix("_chest_boat"); !w.empty()) add(w + "_chest_boat");
    else if (auto w2 = suffix("_boat"); !w2.empty()) { add("boat_" + wood(w2)); add(w2 + "_boat"); }
    if (id == "bamboo_raft") add("bamboo_raft");
    if (auto w = suffix("_hanging_sign"); !w.empty()) add("sign_" + wood(w) + "_hanging");
    else if (auto w2 = suffix("_sign"); !w2.empty()) { add(w2 == "oak" ? "sign" : "sign_" + wood(w2)); add(w2 + "_sign"); }
    if (auto c = suffix("_bundle"); !c.empty()) add("bundle_" + c);
    if (auto c = suffix("_harness"); !c.empty()) add("harness/harness_" + c);
    if (auto c = suffix("_bed"); !c.empty()) add("bed_" + (c == "light_gray" ? std::string("silver") : c));
    if (auto c = suffix("_dye"); !c.empty()) add("dye_powder_" + (c == "light_gray" ? std::string("silver") : c));
    if (auto x = suffix("_spear"); !x.empty()) add("spear/" + replaceStart(replaceStart(x, "golden", "gold"), "wooden", "wood") + "_spear");
    if (auto x = suffix("_seeds"); !x.empty()) add("seeds_" + x);
    if (auto x = suffix("_bucket"); !x.empty()) {
        static const std::pair<const char*, const char*> buckets[] = {{"tropical_fish", "tropical"}, {"powder_snow", "powder_snow"}};
        std::string b = x;
        for (const auto& [from, to] : buckets) if (x == from) b = to;
        add("bucket_" + b);
    }
    if (id == "bucket") add("bucket_empty");
    if (auto x = suffix("_minecart"); !x.empty()) add("minecart_" + x);
    if (id == "minecart") add("minecart_normal");
    if (StartsWith(id, "music_disc_")) add("record_" + id.substr(11));
    if (StartsWith(id, "cooked_")) { add(id.substr(7) + "_cooked"); if (id == "cooked_cod") add("fish_cooked"); }
    static const std::pair<const char*, const char*> renamed[] = {
        {"beef", "beef_raw"}, {"chicken", "chicken_raw"}, {"mutton", "mutton_raw"}, {"porkchop", "porkchop_raw"},
        {"rabbit", "rabbit_raw"}, {"cod", "fish_raw"}, {"salmon", "fish_salmon_raw"}, {"tropical_fish", "fish_clownfish_raw"},
        {"pufferfish", "fish_pufferfish_raw"}, {"cooked_cod", "fish_cooked"}, {"cooked_salmon", "fish_salmon_cooked"},
        {"bow", "bow_standby"}, {"crossbow", "crossbow_standby"}, {"book", "book_normal"}, {"enchanted_book", "book_enchanted"},
        {"writable_book", "book_writable"}, {"written_book", "book_written"}, {"clock", "clock_item"}, {"compass", "compass_item"},
        {"recovery_compass", "recovery_compass_item"}, {"lodestone_compass", "lodestonecompass_item"},
        {"redstone", "redstone_dust"}, {"sugar_cane", "reeds"}, {"slime_ball", "slimeball"}, {"totem_of_undying", "totem"},
        {"lapis_lazuli", "dye_powder_blue"}, {"ink_sac", "dye_powder_black"}, {"cocoa_beans", "dye_powder_brown"},
        {"bone_meal", "dye_powder_white"}, {"glow_ink_sac", "dye_powder_glow"}, {"fishing_rod", "fishing_rod_uncast"},
        {"baked_potato", "potato_baked"}, {"poisonous_potato", "potato_poisonous"}, {"popped_chorus_fruit", "chorus_fruit_popped"},
        {"melon_slice", "melon"}, {"glistering_melon_slice", "melon_speckled"}, {"fermented_spider_eye", "spider_eye_fermented"},
        {"glass_bottle", "potion_bottle_empty"}, {"potion", "potion_bottle_drinkable"}, {"splash_potion", "potion_bottle_splash"},
        {"lingering_potion", "potion_bottle_lingering"}, {"empty_map", "map_empty"}, {"filled_map", "map_filled"},
        {"firework_rocket", "fireworks"}, {"firework_star", "fireworks_charge"}, {"fire_charge", "fireball"},
        {"turtle_scute", "turtle_shell_piece"}, {"scute", "turtle_shell_piece"}, {"enchanted_golden_apple", "apple_golden"},
        {"golden_apple", "apple_golden"}, {"golden_carrot", "carrot_golden"}, {"experience_bottle", "experience_bottle"},
        {"banner", "banner_pattern"}, {"oak_door", "door_wood"}, {"wooden_door", "door_wood"}, {"iron_door", "door_iron"},
        {"nether_brick", "netherbrick"}, {"chainmail_helmet", "chainmail_helmet"},
        {"command_block_minecart", "minecart_command_block"}, {"tnt_minecart", "minecart_tnt"}, {"chest_minecart", "minecart_chest"},
        {"hopper_minecart", "minecart_hopper"}, {"furnace_minecart", "minecart_furnace"}, {"bundle", "bundle"},
    };
    for (const auto& [from, to] : renamed) if (id == from) add(to);
    if (auto c = suffix("_door"); !c.empty()) add("door_" + c);
    if (EndsWith(id, "_spawn_egg")) add("spawn_egg/spawn_egg_" + id.substr(0, id.size() - 10));
    return out;
}

// Blocks the game shows as a flat picture in the inventory (plants, torches, rails, ...).
inline bool FlatBlock(const std::string& id) {
    static const char* const cubes[] = {   // whole blocks named like one of the parts below
        "sea_lantern", "chain_command_block", "dried_kelp_block", "dripstone_block", "dirt_with_roots", "mangrove_roots", "muddy_mangrove_roots"};
    for (const char* c : cubes) if (id == c) return false;
    static const char* const parts[] = {
        "torch", "sapling", "rail", "ladder", "vine", "lantern", "chain", "lever",
        "tulip", "dandelion", "poppy", "orchid", "allium", "azure_bluet", "oxeye_daisy", "cornflower",
        "lily_of_the_valley", "wither_rose", "sunflower", "lilac", "rose_bush", "peony", "fern",
        "short_grass", "tall_grass", "dead_bush", "cobweb", "web", "kelp", "seagrass", "roots", "propagule",
        "dripstone", "_bud", "amethyst_cluster", "tripwire_hook", "fungus", "sprouts", "glow_lichen",
        "sculk_vein", "pink_petals", "spore_blossom", "frog_spawn", "frogspawn", "eyeblossom", "bush", "firefly",
        "waterlily", "lily_pad", "pitcher_plant", "cactus_flower", "dry_grass", "hanging_moss", "barrier", "structure_void",
        "sulfur_spike",
    };
    if (Contains(id, "mushroom") && !Contains(id, "block") && !Contains(id, "stem")) return true;
    if (Contains(id, "coral") && !Contains(id, "block")) return true;
    for (const char* p : parts) if (Contains(id, p)) return true;
    return false;
}

// Grey textures the game tints by biome; the inventory shows them in the default greens. (A block's "carried_textures" are
// green already.)
inline uint32_t FoliageTint(const std::string& id) {
    if (id == "spruce_leaves") return 0x619961;
    if (id == "birch_leaves") return 0x80A755;
    for (const char* wood : {"leaves", "leaves2", "oak_leaves", "jungle_leaves", "acacia_leaves", "dark_oak_leaves", "mangrove_leaves"})
        if (id == wood) return 0x48B518;
    if (id == "vine" || Contains(id, "fern") || id == "short_grass" || id == "tall_grass" || id == "waterlily" || id == "lily_pad") return 0x48B518;
    return 0;
}

// What a texture pack puts in place of one of the game's item pictures. Many of them share a key with an array ("helmet":
// leather, chainmail, iron, ...): the pack's picture is the one at the same place of its own array. "" = the same one.
inline std::string InPlaceOf(const PackData& pack, const std::string& path) {
    const auto& entries = pack.itemTextures.members;
    for (auto game = entries.rbegin(); game != entries.rend(); ++game) {   // the game's own list was merged last
        const Json* textures = game->second.Get("textures");
        if (!textures) continue;
        const bool list = textures->type == Json::Array;
        for (size_t i = 0; i < (list ? textures->items.size() : 1); ++i) {
            if (FirstPath(list ? &textures->items[i] : textures) != path) continue;
            const Json* now = pack.itemTextures.Get(game->first)->Get("textures");
            if (!now || now == textures) return {};
            const bool nowList = now->type == Json::Array;
            if (i >= (nowList ? now->items.size() : 1)) return {};
            const std::string found = FirstPath(nowList ? &now->items[i] : now);
            return found == path ? std::string() : found;
        }
    }
    return {};
}

inline Model Resolve(const PackData& pack, const std::string& id) {
    Model m;
    // 1) Items with their own icon (also blocks the game draws flat, like cake or doors).
    for (const auto& key : ItemKeys(id))
        if (const Json* entry = pack.itemTextures.Get(key)) {
            const std::string path = FirstPath(entry->Get("textures"));
            if (!path.empty()) { m.kind = Model::Flat; m.top = path; return m; }
        }
    // 2) Blocks: the faces from blocks.json ("carried_textures" is what the inventory uses). A few blocks keep
    // their old name there.
    const Json* block = pack.blocks.Get(id);
    if (!block) {
        static const std::pair<const char*, const char*> renamed[] = {
            {"grass_block", "grass"}, {"sea_lantern", "seaLantern"}, {"iron_chain", "chain"}, {"trip_wire", "tripWire"}};
        for (const auto& [now, old] : renamed)
            if (id == now) block = pack.blocks.Get(old);
    }
    if (block) {
        // (A sculk sensor's, a shrieker's and an end portal frame's "carried" pictures are only their inner parts.)
        const bool inner = Contains(id, "sculk_s") || id == "end_portal_frame" || id == "dried_ghast";
        const Json* carried = inner ? nullptr : block->Get("carried_textures");
        const Json* textures = carried ? carried : block->Get("textures");
        const auto terrain = [&](const Json* key) -> std::string {
            if (!key || key->type != Json::String) return {};
            const Json* entry = pack.terrainTextures.Get(key->text);
            if (!entry) return std::string();
            const std::string path = FirstPath(entry->Get("textures"));
            if (const uint32_t color = FirstOverlay(entry->Get("textures"))) m.overlay[path] = color;
            return path;
        };
        std::string up, south, west, side;
        if (textures && textures->type == Json::String) up = south = west = side = terrain(textures);
        else if (textures && textures->type == Json::Object) {
            side = terrain(textures->Get("side"));
            up = terrain(textures->Get("up"));
            south = terrain(textures->Get("south"));
            west = terrain(textures->Get("west"));
            if (side.empty()) side = !south.empty() ? south : terrain(textures->Get("north"));
            if (up.empty()) up = side;
            if (south.empty()) south = side;
            if (west.empty()) west = side;
            if (EndsWith(id, "pane"))   // its narrow sides have a picture of their own
                if (const std::string edge = terrain(textures->Get("east")); !edge.empty()) up = south = edge;
        }
        if (!up.empty() || !side.empty()) {
            m.tint = carried ? 0 : FoliageTint(id);
            // An item picture carried instead of faces: a bell, candles, sea pickles, leaf litter, ...
            if (StartsWith(up, "textures/items/")) { m.kind = Model::Flat; m.top = up; return m; }
            if (FlatBlock(id)) {
                // The part that says what it is: a spore blossom's petals hang under its leaves, a pitcher plant's flower is on top.
                const std::string down = id == "spore_blossom" && textures->type == Json::Object ? terrain(textures->Get("down")) : std::string();
                // Roots and the tripwire hook have their picture on the north (the south one is for a flower pot, or the wire).
                const bool north = textures->type == Json::Object && (Contains(id, "roots") || id == "tripwire_hook" || id == "sulfur_spike");
                const std::string front = north ? terrain(textures->Get("north")) : std::string();
                m.kind = Model::Flat;
                m.top = !down.empty() ? down : !front.empty() ? front : !side.empty() ? side : up;
                return m;
            }
            m.kind = Model::Cube;
            m.top = up.empty() ? side : up;
            m.left = west.empty() ? m.top : west;
            m.right = south.empty() ? m.top : south;
            m.boxes = Shape(id);
            m.shade = SideShade(id);
            return m;
        }
    }
    // 3) A texture file with the id's own name (tried by the loader in this order), then the names its icon file
    // is known to have (ItemFileNames).
    m.kind = Model::Flat;
    m.top = "textures/items/" + id;
    m.left = "textures/blocks/" + id;   // second choice for Flat
    for (const auto& name : ItemFileNames(id)) m.more.push_back("textures/items/" + name);
    for (const auto& path : m.more)
        if (const std::string own = InPlaceOf(pack, path); !own.empty()) {
            m.more.insert(m.more.begin(), m.top);
            m.top = own;
            break;
        }
    return m;
}

// --- Pictures ------------------------------------------------------------------------------------
using ItemIcons::Image;

// The shield has no item picture, its entry names the sheet its model is painted from: the front plate out of it, in the
// middle of a square. Anything smaller than that sheet is a picture already.
inline Image ShieldFront(const Image& in) {
    const int k = in.w / 64;
    if (k < 1 || in.h < 23 * k) return in;
    Image out;
    out.w = out.h = 22 * k;
    out.bgra.assign(static_cast<size_t>(out.w) * out.h, 0);
    for (int y = 0; y < 22 * k; ++y)
        for (int x = 0; x < 12 * k; ++x)
            out.bgra[static_cast<size_t>(y) * out.w + 5 * k + x] = in.bgra[static_cast<size_t>(k + y) * in.w + k + x];
    return out;
}

// The first square frame of a texture (animated textures are vertical strips).
inline Image FirstFrame(const Image& in) {
    if (in.h <= in.w || in.w <= 0) return in;
    Image out;
    out.w = out.h = in.w;
    out.bgra.assign(in.bgra.begin(), in.bgra.begin() + static_cast<size_t>(in.w) * in.w);
    return out;
}

// Overlay colour (terrain_texture.json): where the texture's alpha is set the colour is multiplied in (by that
// alpha), and the whole picture becomes opaque (the alpha was only the mask).
inline void Overlay(Image& image, uint32_t color) {
    if (!(color & 0x01000000u)) return;
    const uint32_t r = (color >> 16) & 0xFF, g = (color >> 8) & 0xFF, b = color & 0xFF;
    const auto mix = [](uint32_t c, uint32_t k, uint32_t a) { return (c * (255 - a) + c * k / 255 * a) / 255; };
    for (auto& p : image.bgra) {
        const uint32_t a = p >> 24;
        p = 0xFF000000u | (mix((p >> 16) & 0xFF, r, a) << 16) | (mix((p >> 8) & 0xFF, g, a) << 8) | mix(p & 0xFF, b, a);
    }
}

inline void Tint(Image& image, uint32_t rgb) {
    if (!rgb) return;
    const uint32_t r = (rgb >> 16) & 0xFF, g = (rgb >> 8) & 0xFF, b = rgb & 0xFF;
    for (auto& p : image.bgra)
        p = (p & 0xFF000000u) | ((((p >> 16) & 0xFF) * r / 255) << 16) | ((((p >> 8) & 0xFF) * g / 255) << 8) | ((p & 0xFF) * b / 255);
}

// Nearest texel at (u, v) in [0, 1), premultiplied, darkened by `shade`.
inline uint32_t Sample(const Image& t, float u, float v, float shade) {
    if (t.w <= 0 || t.h <= 0) return 0;
    int x = static_cast<int>(u * t.w), y = static_cast<int>(v * t.h);
    x = std::min(std::max(x, 0), t.w - 1);
    y = std::min(std::max(y, 0), t.h - 1);
    const uint32_t p = t.bgra[static_cast<size_t>(y) * t.w + x];
    const auto c = [&](int sh) { return static_cast<uint32_t>(((p >> sh) & 0xFF) * shade + 0.5f) << sh; };
    return (p & 0xFF000000u) | c(16) | c(8) | c(0);
}

// `at` from [from, to] onto [a, b].
inline float Along(float a, float b, float at, float from, float to) {
    return to > from ? a + (b - a) * (at - from) / (to - from) : a;
}

// A face's own picture by its pack path (Face::texture); null when there is none.
using FacePicture = std::function<const Image*(const std::string&)>;

// The inventory's 3D block in a size x size picture, 3x3 supersampled: the top, the west side (left) and the south one (right,
// darker), seen from 30 degrees above, an edge 10 of the slot's 16 pixels long. Nearer faces cover farther ones; through
// see-through parts the farther ones are seen.
inline Image RenderBoxes(const Image& top, const Image& left, const Image& right, int size, std::vector<Box> boxes, const FacePicture& picture = {}, Shade shade = {}) {
    Image out;
    if (size <= 0) return out;
    out.w = out.h = size;
    out.bgra.assign(static_cast<size_t>(size) * size, 0);
    struct Side { const Image* image; float uv[4]; };
    struct Part { const Box* box; Side top, left, right; float front; };
    for (Box& box : boxes) box = Settled(box);
    std::vector<Part> parts;
    for (const Box& box : boxes) {
        const auto side = [&](const Face& face, const Image& own) {
            const Image* image = face.texture.empty() ? &own : face.texture == "-" ? nullptr : picture ? picture(face.texture) : nullptr;
            Side out{image && image->w > 0 && image->h > 0 ? image : nullptr, {face.uv[0], face.uv[1], face.uv[2], face.uv[3]}};
            if (face.sheet && out.image) for (int i : {1, 3}) out.uv[i] *= static_cast<float>(image->w) / image->h;
            return out;
        };
        parts.push_back({&box, side(box.top, top), side(box.left, left), side(box.right, right), box.over ? 10.0f * (parts.size() + 1) : 0.0f});
    }
    const float a = size * 0.4419f;                 // half width of the whole block
    const float full = size * 0.5413f;              // side height of a whole block
    const float cx = size * 0.5f;
    const float y0 = (size - (a + full)) * 0.5f;    // top corner of a whole block's top face
    // Screen point of block point (u, v, z): x = cx + (u - v) a, y = y0 + (u + v) a / 2 + (1 - z) full. Along one
    // screen point, a larger u + v is nearer the viewer.
    struct Hit { float depth; uint32_t colour; };
    std::vector<Hit> hits;
    const int ss = 3;
    for (int py = 0; py < size; ++py)
        for (int px = 0; px < size; ++px) {
            uint32_t sum[4] = {0, 0, 0, 0};
            for (int sy = 0; sy < ss; ++sy)
                for (int sx = 0; sx < ss; ++sx) {
                    const float x = px + (sx + 0.5f) / ss, y = py + (sy + 0.5f) / ss;
                    const float dx = (x - cx) / a;
                    hits.clear();
                    for (const Part& part : parts) {
                        const Box& box = *part.box;
                        const auto hit = [&](const Side& side, float depth, float across, float down, float shade) {
                            if (!side.image) return;
                            const uint32_t c = Sample(*side.image, side.uv[0] + (side.uv[2] - side.uv[0]) * across, side.uv[1] + (side.uv[3] - side.uv[1]) * down, shade);
                            if (c) hits.push_back({depth + part.front, c});
                        };
                        {   // top face, z = z1
                            const float dy = (y - y0 - (1 - box.z1) * full) / a;
                            const float u = (dx + 2 * dy) * 0.5f, v = (2 * dy - dx) * 0.5f;
                            if (u >= box.u0 && u < box.u1 && v >= box.v0 && v < box.v1) {
                                hit(part.top, u + v, Along(1, 0, v, box.v0, box.v1), Along(0, 1, u, box.u0, box.u1), 1.0f);
                                continue;
                            }
                        }
                        {   // left (west) face, v = v1
                            const float u = dx + box.v1;
                            const float z = 1 - (y - y0 - (u + box.v1) * a * 0.5f) / full;
                            if (u >= box.u0 && u < box.u1 && z >= box.z0 && z < box.z1) {
                                hit(part.left, u + box.v1, Along(0, 1, u, box.u0, box.u1), Along(1, 0, z, box.z0, box.z1), shade.west);
                                continue;
                            }
                        }
                        {   // right (south) face, u = u1
                            const float v = box.u1 - dx;
                            const float z = 1 - (y - y0 - (box.u1 + v) * a * 0.5f) / full;
                            if (v >= box.v0 && v < box.v1 && z >= box.z0 && z < box.z1)
                                hit(part.right, box.u1 + v, Along(1, 0, v, box.v0, box.v1), Along(1, 0, z, box.z0, box.z1), shade.south);
                        }
                    }
                    std::stable_sort(hits.begin(), hits.end(), [](const Hit& l, const Hit& r) { return l.depth > r.depth; });
                    uint32_t through = 255;   // premultiplied, nearest first
                    for (const Hit& h : hits) {
                        for (int c = 0; c < 4; ++c) sum[c] += ((h.colour >> (c * 8)) & 0xFF) * through / 255;
                        through = through * (255 - (h.colour >> 24)) / 255;
                        if (!through) break;
                    }
                }
            uint32_t p = 0;
            for (int c = 0; c < 4; ++c) p |= std::min(255u, sum[c] / (ss * ss)) << (c * 8);
            out.bgra[static_cast<size_t>(py) * size + px] = p;
        }
    return out;
}

inline Image RenderBox(const Image& top, const Image& left, const Image& right, int size, Box box) {
    return RenderBoxes(top, left, right, size, {box});
}

// A whole block, or its bottom part (`height` < 1: a slab or carpet).
inline Image RenderCube(const Image& top, const Image& left, const Image& right, int size, float height) {
    Box box;
    box.z1 = std::min(std::max(height, 1.0f / 16), 1.0f);
    return RenderBox(top, left, right, size, box);
}

// The picture of what Resolve found. `texture(path, straight)`: a texture's first frame, premultiplied unless `straight`
// (an overlay mask: the colour under its see-through pixels is used); null when no pack has it.
using TextureOf = std::function<const Image*(const std::string&, bool)>;
inline Image Picture(const Model& m, const std::string& id, int size, const TextureOf& texture) {
    if (m.kind == Model::Cube) {
        const auto face = [&](const std::string& path) { return path.empty() ? nullptr : texture(path, m.overlay.count(path) != 0); };
        const Image* top = face(m.top);
        const Image* left = face(m.left);
        const Image* right = face(m.right);
        if (!top && !left && !right) return {};
        const auto overlaid = [&](const Image* image, const std::string& path) {
            Image out = *image;
            if (const auto it = m.overlay.find(path); it != m.overlay.end()) Overlay(out, it->second);
            return out;
        };
        Image t = top ? overlaid(top, m.top) : (left ? overlaid(left, m.left) : overlaid(right, m.right));
        Image l = left ? overlaid(left, m.left) : t, r = right ? overlaid(right, m.right) : t;
        Tint(t, m.tint); Tint(l, m.tint); Tint(r, m.tint);
        return RenderBoxes(t, l, r, size, m.boxes, [&](const std::string& path) { return texture(path, false); }, m.shade);
    }
    if (m.kind == Model::Flat) {
        const Image* flat = m.top.empty() ? nullptr : texture(m.top, false);
        if (!flat && !m.left.empty()) flat = texture(m.left, false);
        for (size_t i = 0; !flat && i < m.more.size(); i++) flat = texture(m.more[i], false);
        if (!flat) return {};
        Image out = id == "shield" ? ShieldFront(*flat) : *flat;
        Tint(out, m.tint);
        return out;
    }
    return {};
}

// Not drawn from the inventory's picture lists: leather armour is grey in the files (ItemIcons colours it), and an empty
// armour slot's picture is no item's.
inline bool DrawnFlat(const std::string& id) {
    return id == "leather_helmet" || id == "leather_chestplate" || id == "leather_leggings" || id == "leather_boots" ||
           id.rfind("empty_armor_slot_", 0) == 0;
}

// Which files a pack has. Each folder is listed once: asking Windows for every file by name (two names a picture, in some
// 60 packs) took more than half the time of a new picture (2026-12-24).
class PackFiles {
    std::map<std::wstring, std::unordered_set<std::wstring>> folders_;   // names in small letters, as Windows sees them
    static std::wstring Small(std::wstring s) {
        for (auto& c : s) c = static_cast<wchar_t>(std::towlower(static_cast<std::wint_t>(c)));
        return s;
    }
public:
    // `file`: below the pack's folder, with forward slashes ("textures/blocks/stone.png").
    bool Has(const fs::path& pack, const std::wstring& file) {
        const size_t slash = file.rfind(L'/');
        const fs::path folder = slash == std::wstring::npos ? pack : pack / file.substr(0, slash);
        const auto [known, fresh] = folders_.try_emplace(Small(folder.wstring()));
        if (fresh) {
            std::error_code ec;
            for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
                known->second.insert(Small(it->path().filename().wstring()));
        }
        return known->second.count(Small(slash == std::wstring::npos ? file : file.substr(slash + 1))) != 0;
    }
    size_t Listed() const { return folders_.size(); }
    void Clear() { folders_.clear(); }
};

#ifdef _WIN32
inline std::string ReadFile(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// The game folder and the player's active packs a look-up is made in.
struct Place { std::wstring gameDir; std::vector<fs::path> packs; };
// What a look-up gave: the picture (empty = the game has none; then `miss` says "id: paths tried") and the pack it came from.
struct Made {
    Image image;
    fs::path from;
    std::string miss, notes;        // notes, roots: where was looked, for icons_scan.txt (with a miss only)
    std::vector<fs::path> roots;
};

// Reads the packs' lists and files. No window drawing, so it can work on another thread than the HUD's.
class Reader {
    std::shared_ptr<const Place> place_;
    std::vector<fs::path> roots_;
    PackData data_;
    PackFiles files_;
    std::map<std::string, std::unique_ptr<Image>> textures_;   // by pack path; null = missing
    std::map<std::string, fs::path> from_;                     // by pack path: the pack folder it was read from
    std::string notes_;                 // where the lookup looked and what it found (top of icons_scan.txt)
    int decoded_ = 0, unreadable_ = 0;  // texture files read / found but not decodable
    std::string firstUnreadable_;

    void Reset(std::shared_ptr<const Place> place) {
        place_ = std::move(place);
        files_.Clear();
        textures_.clear();
        from_.clear();
        decoded_ = unreadable_ = 0;
        firstUnreadable_.clear();
        const std::wstring& gameDir = place_->gameDir;
        const std::vector<fs::path>& packs = place_->packs;
        // Active packs first, then the game's packs newest first (vanilla_1.xx carry newer content), base "vanilla" last.
        roots_.assign(packs.begin(), packs.end());
        const fs::path all = fs::path(gameDir) / L"data" / L"resource_packs";
        std::error_code ec;
        std::vector<fs::path> others;
        for (fs::directory_iterator it(all, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_directory(ec) && it->path().filename() != L"vanilla") others.push_back(it->path());
        const std::string listError = ec ? ec.message() : std::string();
        std::sort(others.rbegin(), others.rend());
        roots_.insert(roots_.end(), others.begin(), others.end());
        roots_.push_back(all / L"vanilla");
        // The lists of every pack, merged in that order (Json::Get returns the first match, so earlier packs win).
        data_ = {};
        data_.itemTextures.type = data_.terrainTextures.type = data_.blocks.type = Json::Object;
        const auto merge = [](Json& into, const Json* from) {
            if (from && from->type == Json::Object) into.members.insert(into.members.end(), from->members.begin(), from->members.end());
        };
        int withItems = 0, withTerrain = 0, withBlocks = 0;
        for (const auto& root : roots_) {
            const Json items = ParseJson(ReadFile(root / L"textures" / L"item_texture.json"));
            const Json terrain = ParseJson(ReadFile(root / L"textures" / L"terrain_texture.json"));
            const Json blocks = ParseJson(ReadFile(root / L"blocks.json"));
            withItems += items.Get("texture_data") ? 1 : 0;
            withTerrain += terrain.Get("texture_data") ? 1 : 0;
            withBlocks += blocks.type == Json::Object && !blocks.members.empty() ? 1 : 0;
            merge(data_.itemTextures, items.Get("texture_data"));
            merge(data_.terrainTextures, terrain.Get("texture_data"));
            merge(data_.blocks, &blocks);
        }
        const auto narrow = [](const std::wstring& w) {
            std::string out;
            for (wchar_t c : w) out += c < 0x80 ? static_cast<char>(c) : '?';
            return out;
        };
        notes_ = "Game folder: " + narrow(gameDir) + "\r\n" +
                 "data\\resource_packs: " + (fs::is_directory(all, ec) ? "found" : "MISSING") +
                 (listError.empty() ? "" : " (cannot list: " + listError + ")") + ", " + std::to_string(others.size()) + " packs besides vanilla, vanilla " +
                 (fs::is_directory(all / L"vanilla", ec) ? "found" : "MISSING") + "\r\n" +
                 "Active texture packs: " + std::to_string(packs.size()) + "\r\n" +
                 "item_texture.json read in " + std::to_string(withItems) + ", terrain_texture.json in " + std::to_string(withTerrain) +
                 ", blocks.json in " + std::to_string(withBlocks) + " of " + std::to_string(roots_.size()) + " packs\r\n";
    }

    // A texture by pack path ("textures/blocks/stone"), active packs first; nullptr when no pack has it.
    // straight: not premultiplied, for an overlay mask (the colour under its see-through pixels is used).
    const Image* Texture(const std::string& path, bool straight = false) {
        if (path.empty()) return nullptr;
        const std::string key = straight ? "~" + path : path;
        const auto known = textures_.find(key);
        if (known != textures_.end()) return known->second.get();
        auto& slot = textures_[key];
        Image image;
        if (fs::path root; Read(path, straight, image, root)) {
            slot = std::make_unique<Image>(FirstFrame(image));
            from_[path] = root;
        }
        return slot.get();
    }
    // The file itself, out of the first pack that has it.
    bool Read(const std::string& path, bool straight, Image& image, fs::path& from) {
        const std::wstring rel(path.begin(), path.end());
        for (const auto& root : roots_) {
            const bool png = files_.Has(root, rel + L".png"), tga = !png && files_.Has(root, rel + L".tga");
            if (!png && !tga) continue;
            const std::wstring base = (root / rel).wstring();
            image = {};
            if (png && ItemIcons::DecodeWic(base + L".png", image, !straight)) {}
            else if (tga && ItemIcons::DecodeTga(ReadFile(base + L".tga"), image, !straight)) {}
            else {
                if (unreadable_++ == 0) firstUnreadable_ = path + (png ? ".png" : ".tga");
                continue;
            }
            decoded_++;
            from = root;
            return true;
        }
        return false;
    }

public:
    // `place` is compared by address: a new one reads the lists again, also for the same folders (their files may have changed).
    // A block's or an item's own texture, not premultiplied: `which` picks its pack path from the lists (the map's blocks).
    const Image* Find(const std::shared_ptr<const Place>& place, const std::function<std::string(const PackData&)>& which) {
        if (place != place_) Reset(place);
        return Texture(which(data_), true);
    }
    // A whole texture sheet, not premultiplied (a mob's); not kept.
    Image Sheet(const std::shared_ptr<const Place>& place, const std::string& path) {
        if (place != place_) Reset(place);
        Image image;
        fs::path from;
        if (!Read(path, true, image, from)) return Image{};
        return image;
    }
    Made Make(const std::shared_ptr<const Place>& place, const std::string& id, int size) {
        if (place != place_) Reset(place);
        const Model model = Resolve(data_, id);
        Made made;
        made.image = Picture(model, id, size, [this](const std::string& path, bool straight) { return Texture(path, straight); });
        for (const std::string* p : {&model.top, &model.left}) if (made.from.empty() && from_.count(*p)) made.from = from_[*p];
        for (const auto& p : model.more) if (made.from.empty() && from_.count(p)) made.from = from_[p];
        if (made.image.bgra.empty()) {
            made.miss = id + (model.kind == Model::Cube ? " (block):" : ":");
            for (const std::string* p : {&model.top, &model.left, &model.right}) if (!p->empty()) made.miss += " " + *p;
            for (const auto& p : model.more) made.miss += " " + p;
            made.notes = notes_ + "Texture files read: " + std::to_string(decoded_) + ", found but unreadable: " + std::to_string(unreadable_) +
                         (firstUnreadable_.empty() ? std::string() : " (first: " + firstUnreadable_ + ")") + "\r\n";
            made.roots = roots_;
        }
        return made;
    }
};

// Icons by item id and size for one game folder and pack list (rebuilt when either changes). Misses are remembered too.
class Cache {
    struct Job { std::shared_ptr<const Place> place; std::string id; int size = 0; };
    std::shared_ptr<const Place> place_;
    std::map<std::string, ItemIcons::Icon> icons_;
    std::vector<std::string> misses_;   // "id: paths tried" for every id without a picture (icons_scan.txt)
    std::string notes_;
    std::vector<fs::path> roots_;
    Reader reader_;                                       // Get's; Later's thread has its own
    std::unique_ptr<BackgroundMaker<Job, Made>> later_;

    void At(const std::wstring& gameDir, const std::vector<fs::path>& packs) {
        if (place_ && place_->gameDir == gameDir && place_->packs == packs) return;
        Clear();
        place_ = std::make_shared<const Place>(Place{gameDir, packs});
    }
    bool NoGameFolder(const std::wstring& gameDir, const std::string& id) {
        if (!gameDir.empty()) return false;
        // Noted once so icons_scan.txt says why every icon is a letter.
        notes_ = "Game folder: unknown (the HUD could not read the game's exe path)\r\n";
        if (misses_.empty()) misses_.push_back(id + ": no game folder");
        return true;
    }
    static std::string Key(const std::string& id, int size) { return id + "|" + std::to_string(size); }
    void Keep(ItemIcons::Icon& icon, Made&& made) {
        icon.tried = true;
        icon.image = std::move(made.image);
        icon.from = std::move(made.from);
        if (made.miss.empty() || misses_.size() >= 200 || std::find(misses_.begin(), misses_.end(), made.miss) != misses_.end()) return;
        misses_.push_back(std::move(made.miss));
        notes_ = std::move(made.notes);
        roots_ = std::move(made.roots);
    }
public:
    ~Cache() { later_.reset(); Clear(); }
    const std::vector<std::string>& Misses() const { return misses_; }
    const std::vector<fs::path>& Roots() const { return roots_; }
    const std::string& Notes() const { return notes_; }
    void Clear() {
        place_.reset();   // A same-folder refresh must rebuild roots and texture lists too.
        if (later_) later_->Forget();
        for (auto& [key, icon] : icons_) if (icon.bitmap) DeleteObject(icon.bitmap);
        icons_.clear();
        misses_.clear();
        notes_.clear();
        roots_.clear();
    }
    // nullptr when the game has no picture for this item (the popup then shows a placeholder).
    const ItemIcons::Icon* Get(const std::wstring& gameDir, const std::vector<fs::path>& activePacks, const std::string& id, int size) {
        if (id.empty() || size <= 0 || NoGameFolder(gameDir, id)) return nullptr;
        At(gameDir, activePacks);
        auto& icon = icons_[Key(id, size)];
        if (!icon.tried) Keep(icon, reader_.Make(place_, id, size));
        return ItemIcons::MakeBitmap(icon) ? &icon : nullptr;
    }
    // Get without waiting: a picture not read yet is made on another thread (Collect takes it) and `pending` is set. It is
    // the one Get or, when the inventory has none (DrawnFlat too), ItemIcons::Cache gives. `first`: needed on screen now.
    const ItemIcons::Icon* Later(const std::wstring& gameDir, const std::vector<fs::path>& activePacks, const std::string& id, int size,
                                 bool first, bool& pending) {
        if (id.empty() || size <= 0 || NoGameFolder(gameDir, id)) return nullptr;
        At(gameDir, activePacks);
        const std::string key = Key(id, size);
        if (const auto known = icons_.find(key); known != icons_.end() && known->second.tried)
            return ItemIcons::MakeBitmap(known->second) ? &known->second : nullptr;
        if (!later_)
            later_ = std::make_unique<BackgroundMaker<Job, Made>>([reader = std::make_shared<Reader>()](const Job& job) {
                Made made;
                if (!DrawnFlat(job.id)) made = reader->Make(job.place, job.id, job.size);
                if (made.image.bgra.empty()) ItemIcons::LoadItem(job.place->gameDir, job.place->packs, job.id, made.image, made.from);
                return made;
            });
        later_->Ask(key, Job{place_, id, size}, first);
        pending = true;
        return nullptr;
    }
    // Takes the pictures Later asked for. True when any came.
    bool Collect() {
        if (!later_) return false;
        const auto done = later_->Take();
        for (const auto& [key, made] : done)
            if (auto& icon = icons_[key]; !icon.tried) Keep(icon, Made(made));
        return !done.empty();
    }
};
#endif

}  // namespace SlotIcons
