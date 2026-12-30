// The mouse for the replay bar with the free camera (author, 2026-12-30: "ここクリックできるようにしたい").
#undef NDEBUG
#include "../ReplayMouse.h"
#include <cassert>
#include <cstdio>
int main()
{
    using ReplayMouse::Latch;
    {   // a short press of Alt: the cursor comes at once and stays; the next one takes it away again
        Latch m;
        assert(!m.Tick(true, false, 1000));
        assert(m.Tick(true, true, 1010) && m.Tick(true, true, 1100) && m.Tick(true, false, 1120) && m.Tick(true, false, 9000));
        assert(m.Tick(true, true, 9010) && !m.Tick(true, false, 9100) && !m.Tick(true, false, 9200));
    }
    {   // held, as before: only while it is held
        Latch m;
        m.Tick(true, false, 1000);
        assert(m.Tick(true, true, 1010) && m.Tick(true, true, 3000) && !m.Tick(true, false, 3010));
    }
    {   // Alt+Tab, or anything that takes the game away meanwhile: not a press of our own
        Latch m;
        m.Tick(true, false, 1000);
        assert(m.Tick(true, true, 1010) && !m.Tick(false, true, 1050) && !m.Tick(false, false, 1100) && !m.Tick(true, false, 1200));
        // Alt still down on the way back: waits for a new press
        assert(!m.Tick(false, true, 2000) && !m.Tick(true, true, 2010) && !m.Tick(true, false, 2100));
    }
    {   // it survives a moment without the bar (rewinding, the menu); a click beside the bar or a key for the game ends it
        Latch m;
        m.Tick(true, false, 1000); m.Tick(true, true, 1010); assert(m.Tick(true, false, 1100));
        assert(!m.Tick(false, false, 1200) && m.Tick(true, false, 5000));
        m.Release();
        assert(!m.Tick(true, false, 5100));
        m.Tick(true, true, 6000); m.Tick(true, false, 6100); m.Release();
        assert(!m.Tick(true, false, 6200));
        // let go of while Alt is down: that press is used up
        m.Tick(true, true, 7000); m.Release(); assert(!m.Tick(true, true, 7010) && !m.Tick(true, false, 7050));
    }
    // the place on the progress line
    assert(ReplayMouse::TrackMs(100, 100, 300, 40000) == 0 && ReplayMouse::TrackMs(200, 100, 300, 40000) == 20000);
    assert(ReplayMouse::TrackMs(-50, 100, 300, 40000) == 0 && ReplayMouse::TrackMs(999, 100, 300, 40000) == 40000);
    assert(ReplayMouse::TrackMs(200, 300, 300, 40000) == 0 && ReplayMouse::TrackMs(200, 100, 300, 0) == 0);
    std::puts("replay mouse ok");
}
