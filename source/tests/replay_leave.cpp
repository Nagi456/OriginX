// 2026-12-30 author report: after leaving the replay its bar stayed on the screen.
#undef NDEBUG
#include "../ReplayLeave.h"
#include <cassert>
#include <cstdio>
int main()
{
    ReplayLeave r;
    // active, showing the recording, jumping back, in a world, surely out of a world, on the title screen, time
    assert(!r.Left(true, false, false, true, false, false, 0));       // joining from another world: that one does not count
    assert(!r.Left(true, false, false, false, true, true, 500));
    assert(!r.Left(true, false, false, false, true, true, 60000));    // still joining
    assert(!r.Left(true, true, false, true, false, false, 61000));    // in the replay
    assert(!r.Left(true, true, false, false, false, false, 90000));   // the DLL does not know: nothing is concluded
    assert(!r.Left(true, true, false, false, true, false, 100000));
    assert(!r.Left(true, true, false, false, true, false, 102900));
    assert(r.Left(true, true, false, false, true, false, 103000));    // out for three seconds
    assert(!r.Left(false, false, false, false, true, false, 103010)); // stopped: starts over
    assert(!r.Left(true, true, false, false, true, true, 110000));    // the next one, not in it yet
    assert(!r.Left(true, true, false, true, false, false, 111000));
    assert(!r.Left(true, true, false, false, true, false, 112000));   // a short change of dimension
    assert(!r.Left(true, true, false, true, false, false, 114000));
    assert(!r.Left(true, true, false, false, true, true, 115000));    // on the title screen: sooner
    assert(r.Left(true, true, false, false, true, true, 115700));
    ReplayLeave j;
    assert(!j.Left(true, true, false, true, false, false, 0));
    assert(!j.Left(true, false, true, false, true, true, 1000));      // a jump back connects again on its own
    assert(!j.Left(true, true, true, false, true, true, 9000));
    assert(!j.Left(true, true, false, false, true, false, 9100));     // the world is still coming
    assert(!j.Left(true, true, false, false, true, false, 30000));
    assert(!j.Left(true, true, false, true, false, false, 31000));
    std::puts("replay leave ok");
}
