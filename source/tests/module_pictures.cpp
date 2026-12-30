// The modules' pictures: size, scaling and putting the game's picture and our pixels together.
#include "ModulePictureLook.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <set>
using namespace ModulePictures;
using ItemIcons::Image;
int main()
{
    // A whole multiple of the items' 16 pixels when the menu's scale is close to one: 48 at 1080p (1.4), 64 at 4K; others stay.
    assert(PixelSize(1.0f) == 32); assert(PixelSize(1.4f) == 48); assert(PixelSize(1.5f) == 48); assert(PixelSize(2.0f) == 64);
    assert(PixelSize(1.6f) == 48); assert(PixelSize(0.93f) == 32); assert(PixelSize(1.25f) == 40); assert(PixelSize(0.7f) == 22);
    assert(PixelSize(0.01f) == 8);

    // Scaling: twice as large = every pixel four times, sharp; half as large = the average; clear pixels do not darken edges.
    Image two; two.w = two.h = 2; two.bgra = {0xFFFF0000, 0xFF00FF00, 0xFF0000FF, 0x00000000};
    const Image big = Scaled(two, 4, 4);
    for (int y = 0; y < 4; ++y) for (int x = 0; x < 4; ++x) assert(big.bgra[y * 4 + x] == two.bgra[(y / 2) * 2 + x / 2]);
    const Image one = Scaled(two, 1, 1);
    assert((one.bgra[0] >> 24) == 191); assert(((one.bgra[0] >> 16) & 0xFF) == 64);   // premultiplied: a quarter of the red
    assert(Scaled(Image{}, 4, 4).bgra.empty());

    // Every picture: 32 rows of 32, only colours of its own, and something to see.
    std::set<std::string> names;
    for (const Picture& p : kPictures) {
        assert(names.insert(p.name).second); assert(p.art || p.layers);
        if (p.art) { assert(std::strlen(p.art) == 32 * 32); }
        for (int l = 0; l < p.layers; ++l) { const Layer& g = kLayers[p.firstLayer + l]; assert(g.size >= 16 && g.size <= 32); }
    }
    assert(names.size() > 50);

    // Ours over the game's: the game's picture shows where we drew nothing.
    const auto find = [](const char* name) -> const Picture& {
        for (const Picture& p : kPictures) if (!std::strcmp(p.name, name)) return p;
        assert(false); return kPictures[0];
    };
    Image red; red.w = red.h = 16; red.bgra.assign(256, 0xFFFF0000);
    const Picture& zoom = find("Zoom"); assert(!zoom.art && zoom.layers == 1);
    const Image shown = Compose(zoom, 32, true, {&red});
    assert(shown.w == 32 && shown.h == 32); for (uint32_t c : shown.bgra) assert(c == 0xFFFF0000);
    const Picture& details = find("BlockDetails");
    const Image badge = Compose(details, 32, true, {&red});
    assert(badge.bgra[0] == 0xFFFF0000); assert(badge.bgra[24 * 32 + 21] != 0xFFFF0000);
    assert(Compose(details, 64, true, {&red}).w == 64);

    // Switched off: paler and darker, never see-through, clear pixels stay clear.
    const Image off = Compose(zoom, 32, false, {&red});
    const uint32_t c = off.bgra[0]; assert((c >> 24) == 0xFF); assert(((c >> 16) & 0xFF) < 0xE0 && ((c >> 16) & 0xFF) > 0x80); assert((c & 0xFF) > 0 && (c & 0xFF) < 0x60);
    const Image doll = Compose(find("PaperDoll"), 32, false, {}); assert(doll.bgra[0] == 0);
    for (uint32_t p : doll.bgra) { const uint32_t a = p >> 24; assert(((p >> 16) & 0xFF) <= a && ((p >> 8) & 0xFF) <= a && (p & 0xFF) <= a); }

    // A layer partly outside the square is cut, not wrapped.
    const Image left = Compose(find("LeftHand"), 32, true, {&red}); assert(left.bgra.size() == 32 * 32);
    std::cout << "PASS: module pictures: sizes, scaling, layers and the switched-off look\n";
}
