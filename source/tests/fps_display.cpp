#include "FpsDisplay.h"
#include "FeatureData.h"
#include <cassert>
#include <iostream>
int main() {
    using MyClientFpsDisplay::Shown;
    using namespace MyClientFeatures;
    // test344 (author 2026-12-24, "A"): FG on shows the game's own FPS plus what FG could add on this PC (the DLL's
    // number, fixed while the game runs), so it is right at once and never climbs. "Real FPS" (moderators) shows
    // what is really there.
    assert(Shown(400, 450, 0, true, FrameGenRunning, false) == 850);
    assert(Shown(138, 450, 0, true, FrameGenRunning, false) == 588);
    assert(Shown(400, 450, 0, true, FrameGenPaused, false) == 850);        // a menu does not change it
    assert(Shown(400, 450, 0, true, FrameGenRunning, true) == 400);        // no extra pictures now: the game's own
    assert(Shown(90, 450, 138, true, FrameGenRunning, true) == 138);       // filling up to the display
    assert(Shown(90, 450, 138, true, FrameGenPaused, true) == 90);
    assert(Shown(400, 450, 0, false, FrameGenRunning, false) == 400);      // FG switched off in the HUD
    assert(Shown(300, 0, 0, true, FrameGenRunning, false) == 300);         // nothing measured yet
    assert(Shown(300, 450, 0, true, FrameGenOff, false) == 300);
    assert(Shown(300, 450, 0, true, FrameGenUnavailable, false) == 300);
    assert(Shown(141.6f, 0, 0, false, FrameGenOff, false) == 142);
    std::cout << "fps display tests passed\n";
}
