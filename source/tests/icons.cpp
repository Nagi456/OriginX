#include "../ItemIcons.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
// Armor HUD icons: item id -> texture name, and the TGA reader used for the leather textures.
int main(int argc, char** argv)
{
    using namespace ItemIcons;
    assert(TextureName("minecraft:golden_helmet") == "gold_helmet" && TextureName("diamond_chestplate") == "diamond_chestplate");
    assert(TextureName("leather_boots") == "leather_boots" && TextureName("turtle_helmet") == "turtle_helmet");
    // 2x1 uncompressed 32-bit, bottom-up: first stored pixel is the bottom row.
    std::string tga(18, '\0');
    tga[2] = 2; tga[12] = 2; tga[14] = 1; tga[16] = 32;
    tga += std::string("\x10\x20\x30\xFF\x00\x00\x00\x00", 8);
    Image image;
    assert(DecodeTga(tga, image) && image.w == 2 && image.h == 1);
    assert(image.bgra[0] == 0xFF302010u && image.bgra[1] == 0u);
    // RLE: 3 copies of one half-transparent pixel (premultiplied: 0x80 alpha halves the colour).
    std::string rle(18, '\0');
    rle[2] = 10; rle[12] = 3; rle[14] = 1; rle[16] = 32; rle[17] = 0x20;
    rle += std::string("\x82\xFE\xFE\xFE\x80", 5);
    assert(DecodeTga(rle, image) && image.w == 3 && (image.bgra[2] >> 24) == 0x80 && (image.bgra[2] & 0xFF) == 0x7F);
    assert(!DecodeTga(std::string(10, '\0'), image));
    if (argc > 1) {   // optional: a real game TGA
        std::ifstream in(argv[1], std::ios::binary);
        const std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        assert(DecodeTga(data, image) && image.w == 16 && image.h == 16);
    }
    // Enchantment glint: a 2x2 icon (one opaque grey pixel, the rest clear) scaled to 8x8 with the purple sheen.
    Image icon;
    icon.w = icon.h = 2;
    icon.bgra = {0xFF808080u, 0u, 0u, 0u};
    const Image g = Glinted(icon, 8, 0.0f);
    assert(g.w == 8 && g.h == 8 && g.bgra.size() == 64);
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x) {
            const uint32_t px = g.bgra[static_cast<size_t>(y) * 8 + x];
            if (x >= 4 || y >= 4) { assert(px == 0u); continue; }   // clear stays clear: the sheen follows the icon
            const uint32_t b = px & 0xFF, gr = (px >> 8) & 0xFF, r = (px >> 16) & 0xFF;
            assert((px >> 24) == 0xFF && b > 0x80 && r > 0x80 && b >= r && r >= gr);   // purple added, alpha kept
        }
    // The sheen moves with the phase and repeats every 1.0.
    assert(Glinted(icon, 8, 0.25f).bgra != g.bgra && Glinted(icon, 8, 1.0f).bgra == g.bgra);
    std::cout << "icons ok\n";
    return 0;
}
