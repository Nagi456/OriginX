// Motion Blur policy (MotionBlur.h).
#include "../MotionBlur.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace MyClientMotionBlur;
static bool Near(double a, double b) { return std::fabs(a - b) < 0.01; }
int main() {
    assert(TauMs(Low) == 8 && TauMs(Normal) == 14 && TauMs(High) == 22 && TauMs(7) == 14);
    assert(Near(BlendFactor(1000.0 / 60, Normal, true), 0.304));
    assert(Near(BlendFactor(1000.0 / 144, Normal, true), 0.609));
    assert(BlendFactor(150, Normal, true) == 0);
    assert(BlendFactor(5, Normal, false) == 0);
    assert(BlendFactor(0, Normal, true) == 0);
    assert(HistoryUsable(1920, 1080, 28, 1920, 1080, 28));
    assert(!HistoryUsable(1920, 1080, 28, 1920, 1111, 28));
    assert(!HistoryUsable(1920, 1080, 87, 1920, 1080, 28));
    assert(!HistoryUsable(0, 0, 0, 1920, 1080, 28));
    assert(Encode(false, 2) == 0 && !On(0));
    assert(On(Encode(true, 2)) && StrengthOf(Encode(true, 2)) == 2);
    assert(StrengthOf(Encode(true, 9)) == 2 && StrengthOf(Encode(true, 0)) == 0);
    // only while playing in a world with no screen open (menus, chat and inventories are not smeared)
    assert(Active(true, true, false, false));
    assert(!Active(false, true, false, false) && !Active(true, false, false, false));
    assert(!Active(true, true, true, false) && !Active(true, true, false, true));
    std::puts("motion blur tests passed");
}
