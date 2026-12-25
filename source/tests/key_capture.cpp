// KeyCapture.h: what a pressed key does while a keybind row waits for one ("Press a key...").
// 2026-12-09 (author): Esc should clear the keybind instead of cancelling.
#include "../KeyCapture.h"
#include <cassert>
#include <cstdio>

int main()
{
    using KeyCapture::Result;
    const int Esc = 0x1B, Delete = 0x2E, Back = 0x08, G = 'G', F = 'F';

    // Esc, Delete and Backspace clear a module's key ...
    assert(Result(Esc, false, true) == 0);
    assert(Result(Delete, false, false) == 0);
    assert(Result(Back, false, false) == 0);
    // ... and put the menu key back to G (the menu could not be opened without one).
    assert(Result(Esc, true, true) == G);
    assert(Result(Delete, true, false) == G);

    // Another key is stored; a module may not take a reserved key (the menu key), the menu key may.
    assert(Result(F, false, false) == F);
    assert(Result(G, false, true) == -1);
    assert(Result(F, true, false) == F);

    std::puts("key_capture: ok");
    return 0;
}
