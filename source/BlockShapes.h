#pragma once
// The boxes the game's inventory draws for a block, and the picture on each of the three faces seen (Shulker Preview,
// Inventory HUD, Item Counter). Measured on real Bedrock inventories (minecraft.wiki "BE Creative Inventory" and its
// Bedrock icons, 2026-12-23): the right face is the block's south, where a furnace or a chest has its front, the left one
// its west. Pure code, tests/slot_icons.cpp.
#include <algorithm>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace SlotIcons {

inline bool Contains(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }
inline bool StartsWith(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }
inline bool EndsWith(const std::string& s, const std::string& p) { return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0; }

// One seen face of a box. `texture`: a pack path; "" = the block's own picture for that side, "-" = no face there.
// `own`: the part of the picture shown (left, top, right, bottom in 0..1 as seen) instead of the part under the face.
// `sheet`: a mob's sheet, 64 wide and 32 or 64 high depending on the pack: top and bottom count in its width.
struct Face {
    std::string texture;
    bool own = false, sheet = false;
    float uv[4] = {0, 0, 1, 1};
};

// A box in blocks (0..1): u south, v west, z up; the whole block by default.
struct Box {
    float u0 = 0, u1 = 1, v0 = 0, v1 = 1, z0 = 0, z1 = 1;
    bool over = false;   // painted over the boxes before it, as the game does a fence's bars
    Face top, left, right;
};

// Every face with the part of the picture it shows written down: by default the part under it, as the game maps it.
inline Box Settled(Box b) {
    const auto set = [](Face& f, float x0, float y0, float x1, float y1) {
        if (f.own) return;
        f.own = true;
        f.uv[0] = x0; f.uv[1] = y0; f.uv[2] = x1; f.uv[3] = y1;
    };
    set(b.top, 1 - b.v1, b.u0, 1 - b.v0, b.u1);
    set(b.left, b.u0, 1 - b.z1, b.u1, 1 - b.z0);
    set(b.right, 1 - b.v1, 1 - b.z1, 1 - b.v0, 1 - b.z0);
    return b;
}

// The same boxes `by` times as large around the block's middle: the inventory draws a few things larger than the world.
inline std::vector<Box> Grown(std::vector<Box> boxes, float by) {
    for (Box& b : boxes) {
        b = Settled(b);
        for (float* c : {&b.u0, &b.u1, &b.v0, &b.v1, &b.z0, &b.z1}) *c = 0.5f + (*c - 0.5f) * by;
    }
    return boxes;
}

// How bright the west and south sides are (the top is 1). Blocks that shine and things drawn by a mob's model have no shade.
struct Shade { float west = 0.73f, south = 0.5f; };
inline Shade SideShade(const std::string& id) {
    static const char* const lit[] = {"glowstone", "sea_lantern", "shroomlight", "froglight", "lit_pumpkin", "magma", "crying_obsidian", "blue_ice",
        "sculk_catalyst", "beacon", "conduit", "end_rod", "ender_chest", "enchanting_table", "_head", "skull", "copper_golem_statue"};
    for (const char* part : lit) if (Contains(id, part)) return {1, 1};
    if (EndsWith(id, "_shelf")) return {0.87f, 0.75f};
    return {};
}

inline std::vector<Box> Shape(const std::string& id) {
    const auto b = [](float u0, float u1, float v0, float v1, float z0, float z1) {   // corners in 16ths of a block
        Box box;
        box.u0 = u0 / 16; box.u1 = u1 / 16; box.v0 = v0 / 16; box.v1 = v1 / 16; box.z0 = z0 / 16; box.z1 = z1 / 16;
        return box;
    };
    const auto part = [](const std::string& texture, float x0, float y0, float x1, float y1, float w = 16, float h = 16) {
        Face f;
        f.texture = texture.empty() || texture == "-" ? texture : "textures/" + texture;
        f.own = true;
        f.uv[0] = x0 / w; f.uv[1] = y0 / h; f.uv[2] = x1 / w; f.uv[3] = y1 / h;
        return f;
    };
    const auto skin = [&](const std::string& sheet, float x0, float y0, float x1, float y1) {   // of a 64 pixel wide mob sheet
        Face f = part("entity/" + sheet, x0, y0, x1, y1, 64, 64);
        f.sheet = true;
        return f;
    };
    const auto dress = [](Box box, Face top, Face left, Face right) {
        box.top = std::move(top); box.left = std::move(left); box.right = std::move(right);
        return box;
    };
    const auto under = [](const char* texture) { Face f; f.texture = std::string("textures/blocks/") + texture; return f; };
    const auto over = [](Box box) { box.over = true; return box; };
    const auto is = [&](std::initializer_list<const char*> names) {
        return std::any_of(names.begin(), names.end(), [&](const char* n) { return id == n; });
    };
    const Face none = part("-", 0, 0, 0, 0), all = part("", 0, 0, 16, 16);

    if (Contains(id, "_slab")) return {b(0, 16, 0, 16, 0, 8)};
    if (Contains(id, "carpet")) return {b(0, 16, 0, 16, 0, 1)};
    if (Contains(id, "pressure_plate")) return {b(1, 15, 1, 15, 0, 1)};
    if (id == "snow_layer") return {b(0, 16, 0, 16, 0, 2)};
    if (Contains(id, "trapdoor")) return {b(0, 16, 0, 16, 0, 3)};
    if (EndsWith(id, "_button")) return {b(5, 11, 7, 9, 6, 10)};                         // a small box in the middle
    if (Contains(id, "stairs")) return {b(0, 16, 0, 16, 0, 8), b(0, 8, 0, 16, 8, 16)};   // the low step in front
    if (id == "bamboo_fence_gate") {   // like the others, its picture holds each part
        const Face post = part("", 0, 0, 2, 11), bar = part("", 3, 9, 7, 12), mid = part("", 8, 1, 10, 10);
        std::vector<Box> out;
        for (Box box : {b(0, 2, 7, 9, 5, 16), b(14, 16, 7, 9, 5, 16)}) out.push_back(dress(box, part("", 0, 0, 2, 2), post, post));
        for (Box box : {b(6, 8, 7, 9, 6, 15), b(8, 10, 7, 9, 6, 15)}) out.push_back(dress(box, part("", 8, 0, 10, 2), mid, mid));
        for (Box box : {b(2, 6, 7, 9, 6, 9), b(2, 6, 7, 9, 12, 15), b(10, 14, 7, 9, 6, 9), b(10, 14, 7, 9, 12, 15)}) out.push_back(dress(box, bar, bar, bar));
        return out;
    }
    if (id == "bamboo_fence") {
        const Face post = part("", 0, 0, 4, 16), bar = part("", 8, 0, 16, 3), end = part("", 0, 0, 2, 2);
        return {dress(b(0, 4, 6, 10, 0, 16), part("", 4, 0, 8, 4), post, post), dress(b(12, 16, 6, 10, 0, 16), part("", 4, 0, 8, 4), post, post),
                over(dress(b(-2, 18, 7, 9, 13, 15), bar, bar, end)), over(dress(b(-2, 18, 7, 9, 5, 7), bar, bar, end))};
    }
    if (Contains(id, "fence_gate"))                                                      // closed
        return {b(0, 2, 7, 9, 5, 16), b(14, 16, 7, 9, 5, 16), b(6, 8, 7, 9, 6, 15), b(8, 10, 7, 9, 6, 15),
                b(2, 6, 7, 9, 6, 9), b(2, 6, 7, 9, 12, 15), b(10, 14, 7, 9, 6, 9), b(10, 14, 7, 9, 12, 15)};
    if (EndsWith(id, "_fence") || id == "fence")                                         // two posts, two bars across them
        return {b(0, 4, 6, 10, 0, 16), b(12, 16, 6, 10, 0, 16), over(b(-2, 18, 7, 9, 13, 15)), over(b(-2, 18, 7, 9, 5, 7))};
    if (EndsWith(id, "_wall") || id == "border_block") {                                                         // two posts and the wall between
        const Face post = part("", 4, 0, 12, 16), cap = part("", 4, 4, 12, 12);
        return {dress(b(4, 12, 12, 20, 0, 16), cap, post, post), b(5, 11, 4, 12, 0, 13), dress(b(4, 12, -4, 4, 0, 16), cap, post, post)};
    }
    if (EndsWith(id, "pane") || EndsWith(id, "_bars")) return Grown({b(0, 16, 7, 9, 0, 16)}, 1.19f);
    if (EndsWith(id, "copper_chest")) return {b(0, 16, 0, 16, 0, 16)};
    if (EndsWith(id, "chest")) return {dress(b(0.6f, 15.4f, 0.6f, 15.4f, 0.6f, 15.4f), all, all, all)};
    if (EndsWith(id, "shulker_box")) {   // its model's sheet: the lid over the bottom
        std::string colour = id.substr(0, id.size() - 12);
        if (colour == "light_gray") colour = "silver";
        const std::string sheet = "shulker/shulker_" + colour;
        return {dress(b(0, 16, 0, 16, 0, 8), none, skin(sheet, 0, 44, 16, 52), skin(sheet, 16, 44, 32, 52)),
                over(dress(b(0, 16, 0, 16, 4, 16), skin(sheet, 16, 0, 32, 16), skin(sheet, 0, 16, 16, 28), skin(sheet, 16, 16, 32, 28)))};
    }
    if (id == "enchanting_table") return {b(0, 16, 0, 16, 0, 12)};
    if (StartsWith(id, "daylight_detector")) return {b(0, 16, 0, 16, 0, 6)};
    if (id == "end_portal_frame") return {b(0, 16, 0, 16, 0, 13)};
    if (id == "farmland") return {dress(b(0, 16, 0, 16, 0, 15), under("farmland_dry"), {}, {})};
    if (id == "grass_path") return {b(0, 16, 0, 16, 0, 15)};
    if (id == "lit_pumpkin") return {dress(b(0, 16, 0, 16, 0, 16), {}, {}, under("pumpkin_face_on"))};
    if (id == "loom") return {dress(b(0, 16, 0, 16, 0, 16), {}, {}, under("loom_front"))};
    if (id == "chiseled_bookshelf") return {dress(b(0, 16, 0, 16, 0, 16), {}, {}, under("chiseled_bookshelf_empty"))};
    if (id == "vault") return {dress(b(0, 16, 0, 16, 0, 16), {}, {}, under("vault_front_off"))};
    if (is({"barrel", "red_mushroom_block", "brown_mushroom_block"})) {   // their faces depend on the block's state
        const bool barrel = id == "barrel";
        const Face side = under(barrel ? "barrel_side" : id == "red_mushroom_block" ? "mushroom_block_skin_red" : "mushroom_block_skin_brown");
        return {dress(b(0, 16, 0, 16, 0, 16), barrel ? under("barrel_top") : side, side, side)};
    }
    if (id == "cactus")   // its sides stand a sixteenth inside, their thorns do not
        return {dress(b(0, 16, 0, 15, 0, 16), none, {}, none), dress(b(0, 15, 0, 16, 0, 16), none, none, {}), dress(b(0, 16, 0, 16, 0, 16), {}, none, none)};
    if (id == "heavy_core") {   // 8x8x8, drawn larger; its picture holds the top in one corner and the sides below
        const Face side = part("", 0, 8, 8, 16);
        return Grown({dress(b(4, 12, 4, 12, 3.4f, 11.4f), part("", 0, 0, 8, 8), side, side)}, 1.55f);
    }
    if (id == "dragon_egg")
        return {b(1, 15, 1, 15, 3, 8), b(2, 14, 2, 14, 1, 3), b(5, 11, 5, 11, 0, 1), b(2, 14, 2, 14, 8, 11), b(3, 13, 3, 13, 11, 13),
                b(4, 12, 4, 12, 13, 14), b(5, 11, 5, 11, 14, 15), b(6, 10, 6, 10, 15, 16)};
    if (is({"anvil", "chipped_anvil", "damaged_anvil", "deprecated_anvil"})) {
        const Face base = under("anvil_base");
        const auto iron = [&](Box box) { return dress(box, base, base, base); };
        return {iron(b(2, 14, 2, 14, 0, 4)), iron(b(3, 13, 4, 12, 4, 5)), iron(b(4, 12, 6, 10, 5, 10)), dress(b(0, 16, 3, 13, 10, 16), {}, base, base)};
    }
    if (id == "grindstone") {   // two legs with their joints, the wheel between them
        const Face leg = under("log_big_oak"), wheel = part("blocks/grindstone_round", 0, 0, 8, 12), disc = part("blocks/grindstone_side", 0, 0, 12, 12);
        const Face joint = part("blocks/grindstone_pivot", 0, 0, 6, 6), edge = part("blocks/grindstone_pivot", 6, 0, 8, 6);
        std::vector<Box> out;
        for (const float v : {2.0f, 12.0f}) {
            out.push_back(dress(b(6, 10, v, v + 2, 0, 7), leg, leg, leg));
            out.push_back(dress(b(5, 11, v, v + 2, 7, 13), edge, joint, edge));
        }
        out.push_back(dress(b(2, 14, 4, 12, 4, 16), wheel, disc, wheel));
        return out;
    }
    if (id == "stonecutter_block")
        return {dress(b(0, 16, 0, 16, 0, 9), {}, under("stonecutter2_side"), under("stonecutter2_side")),
                dress(b(8, 8, 1, 15, 9, 16), none, none, part("blocks/stonecutter2_saw", 1, 9, 15, 16))};
    if (id == "composter")   // open: the far walls' inner sides are seen
        return {dress(b(0, 16, 0, 16, 0, 2), under("composter_bottom"), {}, {}), b(0, 2, 0, 16, 2, 16), b(2, 14, 0, 2, 2, 16),
                b(2, 14, 14, 16, 2, 16), b(14, 16, 0, 16, 2, 16)};
    if (id == "lectern") {
        const Face base = under("lectern_base"), post = under("lectern_sides"), board = part("blocks/lectern_sides", 0, 0, 1, 4);
        std::vector<Box> out{dress(b(0, 16, 0, 16, 0, 2), base, base, base),
                             dress(b(4, 12, 4, 12, 2, 15), none, post, part("blocks/lectern_front", 0, 0, 8, 13))};
        for (int i = 0; i < 12; ++i) {   // the sloping desk, lower in front, in steps of a sixteenth
            const float u = 3.7f + i, z = 18.2f - i * 0.4142f;
            out.push_back(dress(b(u, u + 1, 0, 16, z - 4.3f, z), part("blocks/lectern_top", 0, 1.0f + i, 16, 2.0f + i), board,
                                i == 11 ? part("blocks/lectern_sides", 0, 0, 16, 4) : none));
        }
        return out;
    }
    if (is({"sculk_sensor", "calibrated_sculk_sensor"})) {
        const bool amethyst = id != "sculk_sensor";
        const Face blade = amethyst ? part("blocks/calibrated_sculk_sensor_amethyst", 0, 4, 16, 16) : part("blocks/sculk_sensor_tendril_inactive", 0, 8, 16, 16);
        const float high = amethyst ? 20.0f : 16.0f;
        return {b(0, 16, 0, 16, 0, 8), dress(b(0, 16, 8, 8, 8, high), none, blade, none), dress(b(8, 8, 0, 16, 8, high), none, none, blade)};
    }
    if (id == "sculk_shrieker") {
        const Face inner = under("sculk_shrieker_inner_top"), side = under("sculk_shrieker_side");
        return {dress(b(0, 16, 0, 16, 0, 8), inner, side, side), dress(b(1, 1, 1, 15, 8, 15), none, none, side), dress(b(1, 15, 1, 1, 8, 15), none, side, none),
                dress(b(1, 15, 1, 15, 8, 15), {}, side, side)};
    }
    if (id == "scaffolding") {   // four posts, the floor and a frame below
        std::vector<Box> out;
        for (const float z : {0.0f, 14.0f}) {
            const auto rail = [&](Box box) { return dress(box, under("scaffolding_bottom"), {}, {}); };
            for (Box box : {b(0, 2, 0, 16, z, z + 2), b(2, 14, 0, 2, z, z + 2), b(2, 14, 14, 16, z, z + 2), b(14, 16, 0, 16, z, z + 2)}) out.push_back(rail(box));
        }
        for (const float u : {0.0f, 14.0f}) for (const float v : {0.0f, 14.0f}) out.push_back(b(u, u + 2, v, v + 2, 2, 14));
        out.push_back(dress(b(0, 16, 0, 16, 16, 16), {}, none, none));
        return out;
    }
    if (is({"azalea", "flowering_azalea"})) {   // the far sides are seen through the leaves, with the stem in the middle
        const Face stem = under("azalea_plant"), side = under(id == "azalea" ? "azalea_side" : "flowering_azalea_side");
        return {dress(b(0, 0, 0, 16, 0, 16), none, none, side), dress(b(0, 16, 0, 0, 0, 16), none, side, none),
                dress(b(8, 8, 0, 16, 0, 16), none, none, stem), dress(b(0, 16, 0, 16, 0, 16), {}, side, side)};
    }
    if (id == "big_dripleaf") {
        const Face stem = under("big_dripleaf_stem"), tip = under("big_dripleaf_side2");
        return Grown({dress(b(12, 12, 4, 12, 0, 15), none, none, stem), dress(b(8, 16, 8, 8, 0, 15), none, stem, none),
                      dress(b(0, 16, 0, 16, 15, 15), under("big_dripleaf_top"), none, none), dress(b(16, 16, 0, 16, 11, 15), none, none, part("blocks/big_dripleaf_side2", 0, 0, 16, 4))}, 0.8f);
    }
    if (id == "small_dripleaf_block") {   // three small leaves on their stems
        const Face leaf = part("blocks/small_dripleaf_top", 0, 0, 8, 8), stem = under("small_dripleaf_stem_top");
        return Grown({dress(b(8, 8, 0, 16, 0, 14), none, none, stem), dress(b(0, 16, 8, 8, 0, 14), none, stem, none),
                      dress(b(8, 16, 8, 16, 5, 5), leaf, none, none), dress(b(8, 16, 0, 8, 9, 9), leaf, none, none), dress(b(0, 8, 4, 12, 13, 13), leaf, none, none)}, 0.9f);
    }
    if (id == "beacon")
        return {dress(b(2, 14, 2, 14, 0, 3), under("obsidian"), under("obsidian"), under("obsidian")),
                dress(b(3, 13, 3, 13, 3, 14), under("beacon"), under("beacon"), under("beacon")), dress(b(0, 16, 0, 16, 0, 16), under("glass"), under("glass"), under("glass"))};
    if (is({"slime", "slime_block"})) return {b(3, 13, 3, 13, 3, 13), b(0, 16, 0, 16, 0, 16)};
    if (is({"chorus_flower", "chorus_plant"}))
        return {b(2, 14, 2, 14, 0, 16), b(0, 16, 2, 14, 2, 14), b(2, 14, 0, 16, 2, 14)};
    if (id == "decorated_pot") {
        const Face clay = part("blocks/decorated_pot_base", 0, 13, 14, 27, 32, 32), neck = part("blocks/decorated_pot_base", 0, 8, 8, 11, 32, 32);
        return {dress(b(1, 15, 1, 15, 0.7f, 16.4f), clay, part("", 1, 0, 15, 16), part("", 1, 0, 15, 16)),
                dress(b(4, 12, 4, 12, 16.4f, 19), part("blocks/decorated_pot_base", 8, 0, 16, 8, 32, 32), neck, neck)};
    }
    if (id == "dried_ghast")
        return Grown({dress(b(3, 13, 3, 13, 2.6f, 12.6f), part("blocks/dried_ghast_state_1_top", 0, 0, 10, 10), part("blocks/dried_ghast_state_1_right", 0, 0, 10, 10),
                      part("blocks/dried_ghast_state_1_front", 0, 0, 10, 10))}, 1.3f);
    if (id == "conduit") return Grown({dress(b(5, 11, 5, 11, 4.7f, 10.7f), part("", 6, 0, 12, 6, 24, 12), part("", 0, 6, 6, 12, 24, 12), part("", 6, 6, 12, 12, 24, 12))}, 1.87f);
    if (id == "end_rod")
        return {dress(b(6, 10, 6, 10, 0, 1), part("", 2, 2, 6, 6), part("", 2, 6, 6, 7), part("", 2, 6, 6, 7)),
                dress(b(7, 9, 7, 9, 1, 16), part("", 2, 0, 4, 2), part("", 0, 0, 2, 15), part("", 0, 0, 2, 15))};
    if (EndsWith(id, "lightning_rod"))
        return {dress(b(7, 9, 7, 9, 0, 12), none, part("", 0, 4, 2, 16), part("", 0, 4, 2, 16)),
                dress(b(6, 10, 6, 10, 12, 16), part("", 0, 0, 4, 4), part("", 0, 0, 4, 4), part("", 0, 0, 4, 4))};
    if (EndsWith(id, "_shelf"))   // a panel with a bar above and one below
        return Grown({dress(b(5, 8, 0, 16, 4, 12), none, part("", 0, 4, 3, 12, 32, 32), part("", 0, 4, 16, 12, 32, 32)),
                dress(b(5, 11, 0, 16, 0, 4), part("", 0, 0, 16, 5, 32, 32), part("", 0, 12, 6, 16, 32, 32), part("", 0, 12, 16, 16, 32, 32)),
                dress(b(5, 11, 0, 16, 12, 16), part("", 0, 0, 16, 5, 32, 32), part("", 0, 0, 6, 4, 32, 32), part("", 0, 0, 16, 4, 32, 32))}, 1.08f);
    if (EndsWith(id, "copper_golem_statue")) {   // feet, body, head and the ball on its rod
        const char* age = Contains(id, "exposed") ? "_exposed" : Contains(id, "weathered") ? "_weathered" : Contains(id, "oxidized") ? "_oxidized" : "";
        const std::string sheet = std::string("copper_golem/copper_golem") + age;
        const auto box = [&](float u, float v, float z0, float z1, Face top, Face left, Face right) {
            return dress(b(8 - u, 8 + u, 8 - v, 8 + v, z0, z1), std::move(top), std::move(left), std::move(right));
        };
        return {box(1.8f, 3.5f, 0, 4.4f, none, skin(sheet, 0, 31, 4, 36), skin(sheet, 4, 31, 12, 36)), box(2.6f, 3.5f, 4.4f, 9.7f, none, skin(sheet, 0, 21, 6, 27), skin(sheet, 6, 21, 14, 27)),
                box(4.4f, 3.5f, 9.7f, 14.1f, skin(sheet, 10, 0, 18, 10), skin(sheet, 0, 10, 10, 15), skin(sheet, 10, 10, 18, 15)),
                box(0.9f, 0.9f, 14.1f, 16.5f, none, skin(sheet, 37, 10, 39, 14), skin(sheet, 39, 10, 41, 14)),
                box(1.8f, 1.8f, 16.5f, 20, skin(sheet, 41, 0, 45, 4), skin(sheet, 37, 4, 41, 8), skin(sheet, 41, 4, 45, 8))};
    }
    // Heads, 8 x 8 x 8 on their mob's sheet, half as large again in the inventory.
    static const std::pair<const char*, const char*> heads[] = {
        {"skeleton_skull", "skeleton/skeleton"}, {"wither_skeleton_skull", "skeleton/wither_skeleton"}, {"zombie_head", "zombie/zombie"},
        {"creeper_head", "creeper/creeper"}, {"player_head", "steve"}, {"skull", "skeleton/skeleton"}, {"piglin_head", "piglin/piglin"}};
    for (const auto& [head, sheet] : heads) {
        if (id != head) continue;
        const float wide = id == "piglin_head" ? 10.0f : 8.0f;
        return Grown({dress(b(4, 12, 8 - wide / 2, 8 + wide / 2, 4, 12), skin(sheet, 8, 0, 8 + wide, 8), skin(sheet, 0, 8, 8, 16), skin(sheet, 8, 8, 8 + wide, 16))}, 1.5f);
    }
    if (id == "dragon_head") {
        const auto s = [&](float x0, float y0, float x1, float y1) { return part("entity/dragon/dragon", x0, y0, x1, y1, 256, 256); };
        const Face horn = s(2, 2, 6, 6);
        return Grown({dress(b(0, 9, 3.5f, 12.5f, 5, 14), s(128, 30, 144, 46), s(112, 46, 128, 62), s(128, 46, 144, 62)),
                      dress(b(3, 6, 5, 6.5f, 14, 16), horn, horn, horn), dress(b(3, 6, 9.5f, 11, 14, 16), horn, horn, horn),
                      dress(b(9, 17, 4.5f, 11.5f, 5, 9), s(192, 44, 204, 60), s(176, 60, 192, 65), s(192, 60, 204, 65))}, 1.2f);
    }
    return {Box{}};
}

}  // namespace SlotIcons
