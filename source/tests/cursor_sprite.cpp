#include "../CursorSpriteChannel.h"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace MyClientCursorSprite;

int main()
{
    // ---- Write / Reader ----
    std::vector<char> mapping(MappingBytes);
    auto* h = reinterpret_cast<Header*>(mapping.data());
    std::vector<uint32_t> picture(3 * 2), out(size_t(MaxWidth) * MaxHeight);
    for (uint32_t i = 0; i < picture.size(); i++) picture[i] = 50 + i;
    Reader r;
    uint32_t w = 0, ht = 0;
    assert(!r.Take(h, out.data(), w, ht));                              // nothing written yet
    assert(Write(h, picture.data(), 3, 2, 2, 0xABCDu, 1000));
    assert(h->seq.load() == 2 && h->hudAt == 1000 && h->key == 0xABCDu && h->guiPixel == 2);
    assert(r.Take(h, out.data(), w, ht) && w == 3 && ht == 2 && out[0] == 50 && out[5] == 55);
    assert(!r.Take(h, out.data(), w, ht));                              // no new picture
    Touch(h, 1010);                                                     // still shown: only the time moves
    assert(h->hudAt == 1010 && !r.Take(h, out.data(), w, ht));
    picture[5] = 9;
    assert(Write(h, picture.data(), 3, 2, 2, 0xABCDu, 1020));
    assert(r.Take(h, out.data(), w, ht) && out[5] == 9);
    h->seq.fetch_add(1);                                                // the HUD is writing
    assert(!r.Take(h, out.data(), w, ht));
    h->seq.fetch_add(1);
    assert(!Write(h, picture.data(), 0, 2, 2, 1, 1030));                // bad sizes are refused
    assert(!Write(h, picture.data(), MaxWidth + 1, 2, 2, 1, 1030));
    // A size past the mapping is never copied, whatever the header says.
    assert(Write(h, picture.data(), 3, 2, 2, 0xABCDu, 1040));
    h->seq.fetch_add(2);
    h->width = MaxWidth + 1;
    assert(!r.Take(h, out.data(), w, ht));
    h->width = 3; h->height = MaxHeight + 1;
    assert(!r.Take(h, out.data(), w, ht));
    h->height = 2;
    assert(r.Take(h, out.data(), w, ht));
    Hide(h);
    assert(h->hudAt == 0);

    // ---- Place: the HUD picture is 1000x500, the game window and back buffer the same ----
    // 100x40 popup, p = 2 (gap 24): right of and above the cursor, like PopupOrigin.
    Rect a = Place(300, 200, 1000, 500, 1000, 500, 1000, 500, 100, 40, 2);
    assert(a.x0 == 324 && a.y0 == 176 && a.x1 == 424 && a.y1 == 216);
    // near the right edge: on the left of the cursor
    a = Place(950, 200, 1000, 500, 1000, 500, 1000, 500, 100, 40, 2);
    assert(a.x0 == 950 - 24 - 100 && a.x1 == 950 - 24);
    // near the top: kept inside
    a = Place(300, 5, 1000, 500, 1000, 500, 1000, 500, 100, 40, 2);
    assert(a.y0 == 0 && a.y1 == 40);
    // The window is 2000x1000 physical pixels, the HUD picture 1000x500 (125 % ... any stretch), back buffer 2000x1000:
    // cursor (600, 400) in the window is (300, 200) in the picture, the popup is twice as big on the back buffer.
    a = Place(600, 400, 2000, 1000, 1000, 500, 2000, 1000, 100, 40, 2);
    assert(a.x0 == 648 && a.y0 == 352 && a.x1 == 848 && a.y1 == 432);
    // A window size of 0 (minimised) places nothing.
    a = Place(10, 10, 0, 0, 1000, 500, 1000, 500, 100, 40, 2);
    assert(!a.valid);
    assert(Place(300, 200, 1000, 500, 1000, 500, 1000, 500, 100, 40, 2).valid);

    // ---- Key: same bytes, same key; any change, another key; never 0 ----
    const unsigned char x[4] = {1, 2, 3, 4}, y[4] = {1, 2, 3, 5};
    assert(Key(x, 4) == Key(x, 4) && Key(x, 4) != Key(y, 4) && Key(x, 4) != 0 && Key(nullptr, 0) != 0);

    // The DLL's "a new box is hovered" event, per game process (the HUD wakes on it instead of its 16 ms wait).
    assert(WakeEventName(1234) == L"Local\\MyClient.ShulkerWake.v1.1234");
    assert(WakeEventName(1234) != WakeEventName(1235));
    std::puts("cursor_sprite ok");
    return 0;
}
