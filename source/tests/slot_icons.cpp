#include <algorithm>
#include "../SlotIcons.h"
#include <cassert>
#include <cmath>
#include <fstream>
#include <iostream>
// Shulker Preview icons: the pack JSON reader, item id -> textures, and the inventory cube.
int main()
{
    using namespace SlotIcons;
    const Json j = ParseJson(R"({ // comment
        "a": "x", "b": [ {"path": "p1"}, "p2" ], /* block */ "c": {"path": "q"}, "n": 1.5, "t": true, "e": {}, "z": [1,2,], })");
    assert(j.type == Json::Object && j.Get("a")->text == "x");
    assert(FirstPath(j.Get("b")) == "p1" && FirstPath(j.Get("c")) == "q" && FirstPath(j.Get("a")) == "x");
    assert(j.Get("n")->type == Json::Other && j.Get("e")->type == Json::Object && j.Get("z")->items.size() == 2);
    assert(ParseJson("{\"a\": ").type == Json::Null && ParseJson("").type == Json::Null);

    PackData pack;
    pack.itemTextures = ParseJson(R"({"apple": {"textures": "textures/items/apple"},
        "beef_cooked": {"textures": "textures/items/beef_cooked"}, "bucket_water": {"textures": ["textures/items/bucket_water"]},
        "cake": {"textures": "textures/items/cake"}})");
    pack.terrainTextures = ParseJson(R"({"deepslate": {"textures": "textures/blocks/deepslate/deepslate"},
        "furnace_top": {"textures": "textures/blocks/furnace_top"}, "furnace_side": {"textures": "textures/blocks/furnace_side"},
        "furnace_front": {"textures": "textures/blocks/furnace_front_off"}, "stone_slab": {"textures": ["textures/blocks/stone_slab_top"]},
        "torch_on": {"textures": "textures/blocks/torch_on"}, "leaves_oak": {"textures": "textures/blocks/leaves_oak"},
        "grass_carried_top": {"textures": "textures/blocks/grass_carried"}, "grass_top": {"textures": "textures/blocks/grass_top"}})");
    pack.blocks = ParseJson(R"({"deepslate": {"textures": "deepslate"},
        "furnace": {"textures": {"up": "furnace_top", "down": "furnace_top", "side": "furnace_side", "south": "furnace_front"}},
        "smooth_stone_slab": {"textures": "stone_slab"}, "torch": {"textures": "torch_on"}, "oak_leaves": {"textures": "leaves_oak"},
        "grass_block": {"textures": {"up": "grass_top", "side": "grass_top"}, "carried_textures": {"up": "grass_carried_top", "side": "grass_carried_top"}},
        "cake": {"textures": "deepslate"}, "seaLantern": {"textures": "deepslate"}})");
    Model m = Resolve(pack, "apple");
    assert(m.kind == Model::Flat && m.top == "textures/items/apple");
    assert(Resolve(pack, "cooked_beef").top == "textures/items/beef_cooked");
    assert(Resolve(pack, "water_bucket").top == "textures/items/bucket_water");
    assert(Resolve(pack, "cake").kind == Model::Flat);   // item icon wins over the block
    m = Resolve(pack, "deepslate");
    assert(m.kind == Model::Cube && m.top == "textures/blocks/deepslate/deepslate" && m.left == m.top && m.boxes.size() == 1 && m.boxes[0].z1 == 1.0f);
    m = Resolve(pack, "furnace");
    // The game shows a block's south on the right (a furnace's and a chest's front) and its west on the left.
    assert(m.kind == Model::Cube && m.top == "textures/blocks/furnace_top" && m.left == "textures/blocks/furnace_side" && m.right == "textures/blocks/furnace_front_off");
    assert(Resolve(pack, "smooth_stone_slab").boxes[0].z1 == 0.5f);
    m = Resolve(pack, "torch");
    assert(m.kind == Model::Flat && m.top == "textures/blocks/torch_on");
    assert(Resolve(pack, "oak_leaves").tint == 0x48B518);
    assert(Resolve(pack, "grass_block").top == "textures/blocks/grass_carried");
    assert(Resolve(pack, "sea_lantern").kind == Model::Cube);   // blocks.json still says "seaLantern"
    // The grass block's side: a mask texture with an overlay colour; the colour goes where the alpha is, the rest stays.
    {
        PackData grass;
        grass.terrainTextures = ParseJson(R"({"grass_carried": {"textures": {"path": "textures/blocks/grass_side", "overlay_color": "#79c05a"}},
            "grass_carried_top": {"textures": "textures/blocks/grass_carried"}})");
        grass.blocks = ParseJson(R"({"grass": {"carried_textures": {"side": "grass_carried", "up": "grass_carried_top"}}})");
        const Model g = Resolve(grass, "grass_block");
        assert(g.left == "textures/blocks/grass_side" && g.overlay.at(g.left) == 0x0179C05Au && !g.overlay.count(g.top));
        Image side;
        side.w = 2; side.h = 1; side.bgra = {0xFFB2B2B2u, 0x00795539u};   // grey grass (mask on), dirt (mask off)
        Overlay(side, g.overlay.at(g.left));
        assert(side.bgra[0] == 0xFF54863Eu && side.bgra[1] == 0xFF795539u);
    }
    // Tipped arrows come named by their texture (ShulkerChannel.h ItemIconId): that texture file, not the shared key.
    {
        PackData arrows;
        arrows.itemTextures = ParseJson(R"({"arrow": {"textures": "textures/items/arrow"},
            "tipped_arrow": {"textures": ["textures/items/tipped_arrow", "textures/items/tipped_arrow_swift"]}})");
        assert(Resolve(arrows, "arrow").top == "textures/items/arrow");
        assert(Resolve(arrows, "tipped_arrow").top == "textures/items/tipped_arrow");
        const Model poison = Resolve(arrows, "tipped_arrow_poison");
        assert(poison.kind == Model::Flat && poison.top == "textures/items/tipped_arrow_poison");
    }
    m = Resolve(pack, "netherite_ingot");   // unknown to the lists: texture named like the id
    assert(m.kind == Model::Flat && m.top == "textures/items/netherite_ingot" && m.left == "textures/blocks/netherite_ingot");

    // Cube: opaque red top, green left, blue right -> each face shows up where it should, corners stay clear.
    Image red, green, blue;
    red.w = red.h = green.w = green.h = blue.w = blue.h = 2;
    red.bgra.assign(4, 0xFFFF0000u); green.bgra.assign(4, 0xFF00FF00u); blue.bgra.assign(4, 0xFF0000FFu);
    const Image cube = RenderCube(red, green, blue, 32, 1.0f);
    assert(cube.w == 32 && cube.h == 32);
    const auto at = [&](int x, int y) { return cube.bgra[static_cast<size_t>(y) * 32 + x]; };
    assert(at(0, 0) == 0 && at(31, 0) == 0 && at(0, 31) == 0 && at(31, 31) == 0);
    assert(at(16, 8) == 0xFFFF0000u);                         // top face, full brightness
    assert(at(9, 20) == 0xFF00BA00u);                         // left face, 0.73 (measured on a real inventory)
    assert(at(23, 20) == 0xFF000080u);                        // right face, 0.5
    // Its size there: an edge is 10 of the slot's 16 pixels, so 28.3 x 31.5 of 32 pixels in the slot's middle.
    {
        const Image big = RenderCube(red, green, blue, 160, 1.0f);
        int x0 = 160, x1 = 0, y0 = 160, y1 = 0;
        for (int y = 0; y < 160; ++y) for (int x = 0; x < 160; ++x)
            if (big.bgra[static_cast<size_t>(y) * 160 + x] >> 24 > 128) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
        assert(std::abs(x1 - x0 + 1 - 141) <= 1 && std::abs(y1 - y0 + 1 - 157) <= 1 && std::abs(x0 + x1 - 159) <= 1 && std::abs(y0 + y1 - 159) <= 1);
    }
    // The top's picture lies as in the world: its left edge is the west, along the lower left side of the diamond.
    {
        Image rows; rows.w = rows.h = 2;   // left column red, right column white; the lower row darker
        rows.bgra = {0xFFFF0000u, 0xFFFFFFFFu, 0xFF800000u, 0xFF808080u};
        const Image up = RenderCube(rows, green, blue, 64, 1.0f);
        const auto px = [&](int x, int y) { return up.bgra[static_cast<size_t>(y) * 64 + x]; };
        assert(px(18, 15) == 0xFFFF0000u && px(32, 8) == 0xFFFFFFFFu && px(32, 22) == 0xFF800000u && px(46, 15) == 0xFF808080u);
    }
    const Image slab = RenderCube(red, green, blue, 32, 0.5f);
    assert(slab.bgra[static_cast<size_t>(4) * 32 + 16] == 0 && (slab.bgra[static_cast<size_t>(16) * 32 + 16] >> 24) == 0xFF);

    // Buttons: the inventory shows a small box (6 x 4 x 4 of 16, floating in the middle), not the planks' whole block
    // (author 2026-11-29: buttons in the Shulker Preview were drawn as their material's block).
    {
        PackData b;
        b.terrainTextures = ParseJson(R"({"planks": {"textures": "textures/blocks/planks_oak"}})");
        b.blocks = ParseJson(R"({"wooden_button": {"textures": "planks"}, "stone_button": {"textures": "planks"}})");
        const Model wb = Resolve(b, "wooden_button");
        assert(wb.kind == Model::Cube && wb.top == "textures/blocks/planks_oak");
        assert(wb.boxes.size() == 1);
        const Box btn = wb.boxes[0];
        assert(btn.u0 == 5.0f / 16 && btn.u1 == 11.0f / 16 && btn.v0 == 7.0f / 16 && btn.v1 == 9.0f / 16);
        assert(btn.z0 == 6.0f / 16 && btn.z1 == 10.0f / 16);
        assert(Resolve(b, "stone_button").boxes[0].u1 == 11.0f / 16);
        assert(Resolve(pack, "deepslate").boxes[0].u0 == 0.0f && Resolve(pack, "deepslate").boxes[0].z1 == 1.0f);
        const Image button = RenderBox(red, green, blue, 32, btn);
        const auto bt = [&](int x, int y) { return button.bgra[static_cast<size_t>(y) * 32 + x]; };
        assert(bt(16, 8) == 0 && bt(9, 20) == 0 && bt(23, 20) == 0);   // where a whole block's faces would be: clear
        assert(bt(16, 16) != 0);                                        // the box itself, in the middle
        // Stairs, fences, walls, fence gates and trapdoors: the inventory's shapes, several boxes each.
        b.blocks = ParseJson(R"({"oak_stairs": {"textures": "planks"}, "oak_fence": {"textures": "planks"},
            "cobblestone_wall": {"textures": "planks"}, "fence_gate": {"textures": "planks"}, "spruce_fence_gate": {"textures": "planks"},
            "trapdoor": {"textures": "planks"}, "nether_brick_fence": {"textures": "planks"}})");
        assert(Resolve(b, "oak_stairs").boxes.size() == 2 && Resolve(b, "oak_fence").boxes.size() == 4);
        assert(Resolve(b, "nether_brick_fence").boxes.size() == 4 && Resolve(b, "cobblestone_wall").boxes.size() == 3);
        assert(Resolve(b, "fence_gate").boxes.size() == 8 && Resolve(b, "spruce_fence_gate").boxes.size() == 8);
        assert(Resolve(b, "trapdoor").boxes.size() == 1 && Resolve(b, "trapdoor").boxes[0].z1 == 3.0f / 16);
        assert(Resolve(pack, "deepslate").boxes.size() == 1);
        const auto opaque = [](const Image& i) { size_t n = 0; for (uint32_t p : i.bgra) n += (p >> 24) != 0; return n; };
        const Image stairs = RenderBoxes(red, green, blue, 32, Resolve(b, "oak_stairs").boxes);
        const Image fence = RenderBoxes(red, green, blue, 32, Resolve(b, "oak_fence").boxes);
        assert(opaque(stairs) < opaque(cube) && opaque(stairs) > opaque(slab));
        assert(opaque(fence) > 0 && opaque(fence) < opaque(stairs));
        // The stairs' low step is in front (south, on the right): nothing at the block's right corner's top, the whole height on the left.
        assert(stairs.bgra[static_cast<size_t>(10) * 32 + 28] == 0 && stairs.bgra[static_cast<size_t>(10) * 32 + 3] != 0);
        assert(stairs.bgra[static_cast<size_t>(4) * 32 + 16] == 0xFFFF0000u && cube.bgra[static_cast<size_t>(4) * 32 + 16] == 0xFFFF0000u);   // the back part's top, as high as a block
        assert(RenderBoxes(red, green, blue, 32, {Box{}}).bgra == cube.bgra);
        // The heavy core (the mace's): an 8x8x8 box on the floor whose faces use their own corners of the texture
        // (top: the top-left quarter; sides: the bottom half), author 2026-11-29: it looked broken.
        b.blocks = ParseJson(R"({"heavy_core": {"textures": "planks"}})");
        const Model core = Resolve(b, "heavy_core");
        assert(core.kind == Model::Cube && core.boxes.size() == 1);
        const Box hc = core.boxes[0];
        assert(std::abs(hc.u1 - hc.u0 - 0.775f) < 0.001f && std::abs(hc.z1 - hc.z0 - 0.775f) < 0.001f);   // drawn larger than in the world
        Image quarters; quarters.w = quarters.h = 2;   // top-left red, top-right white, bottom-left green, bottom-right blue
        quarters.bgra = {0xFFFF0000u, 0xFFFFFFFFu, 0xFF00FF00u, 0xFF0000FFu};
        const Image coreImage = RenderBox(quarters, quarters, quarters, 32, hc);
        const auto ct = [&](int x, int y) { return coreImage.bgra[static_cast<size_t>(y) * 32 + x]; };
        assert(ct(16, 10) == 0xFFFF0000u);   // top: the top-left quarter
        assert(ct(10, 20) == 0xFF00BA00u);   // both sides: the bottom-left quarter
        assert(ct(22, 20) == 0xFF008000u);   // (the right one showed a see-through part: a hole in the author's picture, 2026-12-23)
        assert(ct(16, 2) == 0);              // nothing where a whole block's top would be
        // A whole block and a slab through RenderBox are the same pictures as before.
        assert(RenderBox(red, green, blue, 32, Box{}).bgra == cube.bgra);
        assert(RenderBox(red, green, blue, 32, Box{0, 1, 0, 1, 0, 0.5f}).bgra == slab.bgra);
    }
    // Author 2026-12-23 ("Shulker Preview has quite a lot of bugs"): what was found by laying our pictures beside the real ones.
    {
        PackData b;
        b.itemTextures = ParseJson(R"({"item_frame": {"textures": "textures/items/item_frame"}, "sign_oak_hanging": {"textures": "textures/items/oak_hanging_sign"},
            "sign_darkoak_hanging": {"textures": "textures/items/dark_oak_hanging_sign"}})");
        b.terrainTextures = ParseJson(R"({"p": {"textures": "textures/blocks/p"}, "q": {"textures": "textures/blocks/q"}, "bamboo_carried": {"textures": "textures/items/bamboo"},
            "leaves": {"textures": "textures/blocks/leaves_oak"}, "leaves_carried": {"textures": "textures/blocks/leaves_oak_carried"},
            "tendril": {"textures": "textures/blocks/sculk_sensor_tendril_active"}, "pot": {"textures": "textures/blocks/crimson_roots_pot"}, "roots": {"textures": "textures/blocks/crimson_roots"}})");
        b.blocks = ParseJson(R"({"bamboo": {"textures": "p", "carried_textures": "bamboo_carried"}, "oak_leaves": {"textures": "leaves", "carried_textures": "leaves_carried"},
            "sculk_sensor": {"textures": {"up": "p", "side": "q"}, "carried_textures": {"up": "tendril", "side": "tendril"}}, "frame": {"textures": "p"},
            "oak_hanging_sign": {"textures": "p"}, "dark_oak_hanging_sign": {"textures": "p"}, "crimson_roots": {"textures": {"up": "roots", "north": "roots", "south": "pot"}},
            "chain_command_block": {"textures": "p"}, "dried_kelp_block": {"textures": "p"}, "dripstone_block": {"textures": "p"}, "dirt_with_roots": {"textures": "p"},
            "mangrove_roots": {"textures": "p"}, "muddy_mangrove_roots": {"textures": "p"}, "pointed_dripstone": {"textures": "p"}, "glowstone": {"textures": "p"},
            "pale_oak_leaves": {"textures": "leaves"}, "enchanting_table": {"textures": "p"}, "red_shulker_box": {"textures": "p"}, "glass_pane": {"textures": {"side": "p", "east": "q"}}})");
        // An item picture carried instead of faces is shown flat (bamboo, a bell, candles, sea pickles were blocks made of it).
        const Model bamboo = Resolve(b, "bamboo");
        assert(bamboo.kind == Model::Flat && bamboo.top == "textures/items/bamboo");
        // The carried leaves are green already; tinted once more they were nearly black.
        assert(Resolve(b, "oak_leaves").top == "textures/blocks/leaves_oak_carried" && Resolve(b, "oak_leaves").tint == 0);
        assert(Resolve(b, "pale_oak_leaves").tint == 0);
        // A sculk sensor's carried pictures are only its tendrils.
        assert(Resolve(b, "sculk_sensor").top == "textures/blocks/p" && Resolve(b, "sculk_sensor").left == "textures/blocks/q" && Resolve(b, "sculk_sensor").boxes[0].z1 == 0.5f);
        // Item pictures under another name.
        assert(Resolve(b, "frame").top == "textures/items/item_frame" && Resolve(b, "frame").kind == Model::Flat);
        assert(Resolve(b, "oak_hanging_sign").top == "textures/items/oak_hanging_sign" && Resolve(b, "dark_oak_hanging_sign").top == "textures/items/dark_oak_hanging_sign");
        assert(Resolve(b, "crimson_roots").top == "textures/blocks/crimson_roots");
        // Whole blocks whose name holds a plant's or a chain's.
        for (const char* id : {"chain_command_block", "dried_kelp_block", "dripstone_block", "dirt_with_roots", "mangrove_roots", "muddy_mangrove_roots"})
            assert(Resolve(b, id).kind == Model::Cube);
        assert(Resolve(b, "pointed_dripstone").kind == Model::Flat);
        // Blocks that shine have no darker sides; an enchanting table is 12 of 16 high.
        assert(Resolve(b, "glowstone").shade.west == 1 && Resolve(b, "glowstone").shade.south == 1 && Resolve(b, "dirt_with_roots").shade.south == 0.5f);
        assert(Resolve(b, "enchanting_table").boxes[0].z1 == 0.75f);
        // A pane is a thin plate with its own picture on the edges.
        const Model pane = Resolve(b, "glass_pane");
        assert(pane.kind == Model::Cube && pane.left == "textures/blocks/p" && pane.right == "textures/blocks/q" && pane.boxes[0].v1 - pane.boxes[0].v0 < 0.16f);

        // A shulker box is drawn from its mob's sheet: the lid (rows 16-28) over the bottom (rows 44-52).
        Image sheet; sheet.w = sheet.h = 64;
        sheet.bgra.assign(64 * 64, 0);
        const auto paint = [&](int x0, int y0, int x1, int y1, uint32_t c) { for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) sheet.bgra[y * 64 + x] = c; };
        paint(16, 0, 32, 16, 0xFFFF0000u); paint(0, 16, 32, 28, 0xFF00FF00u); paint(0, 44, 32, 52, 0xFF0000FFu);
        const Model box = Resolve(b, "red_shulker_box");
        const auto files = [&](const std::string& path, bool) -> const Image* {
            return path == "textures/entity/shulker/shulker_red" ? &sheet : path == "textures/blocks/p" ? &red : nullptr;
        };
        const Image drawn = Picture(box, "red_shulker_box", 32, files);
        const auto dt = [&](int x, int y) { return drawn.bgra[static_cast<size_t>(y) * 32 + x]; };
        assert(dt(16, 8) == 0xFFFF0000u && dt(9, 16) == 0xFF00BA00u && dt(9, 26) == 0xFF0000BAu && dt(23, 16) == 0xFF008000u && dt(23, 26) == 0xFF000080u);
        assert(Picture(Resolve(b, "bamboo"), "bamboo", 32, files).bgra.empty());   // no such picture in any pack

        // Seen through a half see-through side: what lies behind it (a beacon in its glass, a slime block's core).
        Image veil; veil.w = veil.h = 1; veil.bgra = {0x80800000u};   // premultiplied half red
        Box core; core.u0 = core.v0 = core.z0 = 0.2f; core.u1 = core.v1 = core.z1 = 0.8f;
        core.top.texture = core.left.texture = core.right.texture = "inner";
        const Image both = RenderBoxes(veil, veil, veil, 32, {core, Box{}}, [&](const std::string&) { return &blue; });
        const uint32_t seen = both.bgra[static_cast<size_t>(11) * 32 + 16];
        assert(seen >> 24 == 0xFF && ((seen >> 16) & 0xFF) == 0x80 && (seen & 0xFF) > 0x70);
        // A fence's bars are painted over its posts, as the game does.
        const std::vector<Box> fence = Shape("oak_fence");
        assert(fence.size() == 4 && !fence[0].over && fence[2].over && fence[3].over);
    }

    Image strip; strip.w = 2; strip.h = 4; strip.bgra = {1, 2, 3, 4, 5, 6, 7, 8};
    const Image frame = FirstFrame(strip);
    assert(frame.w == 2 && frame.h == 2 && frame.bgra.size() == 4 && frame.bgra[3] == 4);
    // Icon file names for ids whose key in item_texture.json differs (arrays and old names).
    {
        auto has = [](const std::string& id, const std::string& name) {
            const auto n = ItemFileNames(id);
            return std::find(n.begin(), n.end(), name) != n.end();
        };
        assert(has("golden_sword", "gold_sword") && has("wooden_pickaxe", "wood_pickaxe"));
        assert(has("dark_oak_boat", "boat_darkoak") && has("acacia_chest_boat", "acacia_chest_boat"));
        assert(has("oak_sign", "sign") && has("spruce_sign", "sign_spruce") && has("music_disc_cat", "record_cat"));
        assert(has("beef", "beef_raw") && has("bow", "bow_standby") && has("water_bucket", "bucket_water"));
        assert(has("red_bundle", "bundle_red") && has("red_harness", "harness/harness_red") && has("wheat_seeds", "seeds_wheat"));
        assert(has("pig_spawn_egg", "spawn_egg/spawn_egg_pig") && has("light_gray_dye", "dye_powder_silver"));
    }
    // Armour and tools share a key with an array of pictures in the item list ("helmet": leather, chainmail, iron, ...). A
    // texture pack may name other files there: the picture is the one at the same place of the array the pack gives.
    {
        const char* const vanilla = R"("helmet": {"textures": ["textures/items/leather_helmet", "textures/items/iron_helmet", "textures/items/diamond_helmet"]},
            "diamond": {"textures": "textures/items/diamond"}})";
        PackData plain, packed;
        plain.itemTextures = ParseJson(std::string("{") + vanilla);
        packed.itemTextures = ParseJson(std::string(R"({"helmet": {"textures": ["textures/my/a", {"path": "textures/my/b"}, "textures/my/c"]},
            "diamond": {"textures": "textures/my/gem"}, )") + vanilla);   // the pack's list first, as Cache merges them
        const auto first = [](const PackData& data, const char* id) {
            const Model model = Resolve(data, id);
            assert(model.kind == Model::Flat);
            return model.top;
        };
        assert(first(plain, "diamond_helmet") == "textures/items/diamond_helmet" && first(plain, "diamond") == "textures/items/diamond");
        assert(first(packed, "diamond_helmet") == "textures/my/c" && first(packed, "iron_helmet") == "textures/my/b");
        assert(first(packed, "diamond") == "textures/my/gem");
        const Model model = Resolve(packed, "diamond_helmet");   // and the file's own name when the pack's is missing
        assert(std::find(model.more.begin(), model.more.end(), "textures/items/diamond_helmet") != model.more.end());
        packed.itemTextures = ParseJson(std::string(R"({"helmet": {"textures": ["textures/my/a"]}, )") + vanilla);   // a shorter array
        assert(first(packed, "diamond_helmet") == "textures/items/diamond_helmet");
    }
    // The shield's "picture" is the sheet its model is painted from: its front plate (12 x 22 at 1, 1 of 64) is cut out.
    {
        Image sheet; sheet.w = sheet.h = 128;
        sheet.bgra.assign(128 * 128, 0xFFFFFFFFu);
        for (int y = 2; y < 46; ++y) for (int x = 2; x < 26; ++x) sheet.bgra[y * 128 + x] = 0xFF000000u | (x * 256 + y);
        const Image plate = ShieldFront(sheet);
        assert(plate.w == 44 && plate.h == 44);
        assert(plate.bgra[9] == 0 && plate.bgra[10] == (0xFF000000u | (2 * 256 + 2)));
        assert(plate.bgra[43 * 44 + 33] == (0xFF000000u | (25 * 256 + 45)) && plate.bgra[43 * 44 + 34] == 0);
        Image icon; icon.w = icon.h = 16; icon.bgra.assign(256, 5);
        assert(ShieldFront(icon).bgra == icon.bgra);   // a pack with a real item picture keeps it
    }
    // Each pack folder is listed once (60 packs x 2 names a picture were asked of Windows one by one, 2026-12-24).
    {
        const fs::path top = fs::temp_directory_path() / "originx_slot_icons_test";
        fs::remove_all(top);
        fs::create_directories(top / "one/textures/blocks/deepslate");
        fs::create_directories(top / "two/textures/blocks");
        const auto put = [](const fs::path& file) { std::ofstream(file) << "x"; };
        put(top / "one/textures/blocks/stone.png");
        put(top / "one/textures/blocks/deepslate/deepslate.tga");
        put(top / "two/textures/blocks/Dirt.PNG");
        PackFiles files;
        assert(files.Has(top / "one", L"textures/blocks/stone.png") && !files.Has(top / "two", L"textures/blocks/stone.png"));
        assert(files.Has(top / "one", L"textures/blocks/deepslate/deepslate.tga") && !files.Has(top / "one", L"textures/blocks/deepslate/deepslate.png"));
        assert(files.Has(top / "two", L"textures/blocks/dirt.png"));         // Windows does not tell capitals apart
        assert(!files.Has(top / "two", L"textures/items/apple.png") && !files.Has(top / "gone", L"textures/items/apple.png"));
        assert(files.Listed() == 5);
        put(top / "two/textures/blocks/stone.png");
        assert(!files.Has(top / "two", L"textures/blocks/stone.png") && files.Listed() == 5);   // not listed again
        files.Clear();
        assert(files.Has(top / "two", L"textures/blocks/stone.png"));
        fs::remove_all(top);
    }
    // Leather armour is coloured by the HUD, an empty armour slot is no item: neither is an inventory picture.
    assert(DrawnFlat("leather_helmet") && DrawnFlat("leather_boots") && DrawnFlat("empty_armor_slot_helmet"));
    assert(!DrawnFlat("leather") && !DrawnFlat("leather_horse_armor") && !DrawnFlat("diamond_helmet"));
    std::cout << "slot icons ok\n";
    return 0;
}
