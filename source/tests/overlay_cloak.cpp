// When the HUD's window is taken off the screen, and when its picture must be drawn without a WM_PAINT (OverlayCloak.h).
#include "../OverlayCloak.h"
#undef NDEBUG
#include <cassert>
#include <cstdio>
using namespace OverlayCloak;

int main()
{
    assert(Hide(true, false));     // playing: the game draws the HUD
    assert(!Hide(true, true));     // the menu: drawn by the game too, but the window takes the mouse
    assert(!Hide(false, false));   // the HUD editor, "Show in recordings" off, the DLL gone: the window shows the HUD
    assert(!Hide(false, true));
    assert(PaintAnyway(true, true, 7, 7));     // Windows sent no WM_PAINT
    assert(!PaintAnyway(true, true, 7, 8));    // it did
    assert(!PaintAnyway(true, false, 7, 7));   // nothing asked for
    assert(!PaintAnyway(false, true, 7, 7));   // on the screen: Windows decides
    std::puts("overlay_cloak OK");
}
