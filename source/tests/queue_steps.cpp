// QueueSteps.h (test352): which step of a frame the game's GPU queue stands at while the game stays away.
#include "../QueueSteps.h"

#include <cassert>
#include <iostream>

using namespace MyClientQueueSteps;

int main()
{
    {   // Nothing put in, or everything reached: nothing is open.
        Marks m;
        assert(!m.FirstOpen(0).any);
        const uint64_t a = m.Put(Step::Game, 10);
        assert(m.FirstOpen(0).any && !m.FirstOpen(a).any);
    }
    {   // The oldest mark not reached names the step, how many frames back it is and when it was put in.
        Marks m;
        uint64_t reached = 0;
        for (int frame = 0; frame < 3; ++frame) {
            m.Put(Step::Game, 100 + frame * 7);
            const uint64_t ours = m.Put(Step::Ours, 101 + frame * 7);
            m.Put(Step::Capture, 102 + frame * 7);
            m.Put(Step::Handover, 103 + frame * 7);
            if (frame == 1) reached = ours;   // the second frame's capture never finished
        }
        const Open o = m.FirstOpen(reached);
        assert(o.any && o.step == Step::Capture && o.framesBack == 1 && o.putMs == 109 && o.count == 6);
        assert(Text(o, 420) == "OBS's or Discord's copy, 1 frame(s) back, put in 311 ms before; 6 step(s) open");
    }
    {   // Values keep growing over the ring's size; an old mark that fell out of it is not made up.
        Marks m;
        uint64_t last = 0;
        for (int i = 0; i < 1000; ++i) { const uint64_t v = m.Put(Step::Game, i); assert(v == last + 1); last = v; }
        assert(!m.FirstOpen(last).any && m.FirstOpen(last - 1).putMs == 999 && m.FirstOpen(0).count == Marks::kKept);
    }
    {   // A stop: the first and the last look while the game was away; told once, when it is back; counted by step.
        Marks m;
        m.Put(Step::Game, 0);
        const uint64_t ours = m.Put(Step::Ours, 1);
        m.Put(Step::Handover, 2);
        Stops s;
        s.Look(2, 20, m.FirstOpen(ours));    // too early to be a stop: not kept
        assert(s.Back(2, 25).empty());
        s.Look(2, 102, m.FirstOpen(ours));
        s.Look(2, 402, m.FirstOpen(ours));
        const std::string text = s.Back(2, 480);
        assert(text == "Queue (test352): stood at handing it to Windows (Present), 0 frame(s) back, put in 100 ms before; 1 step(s) open; the same 400 ms after the Present.");
        assert(s.Back(500, 480).empty());    // another stop, nobody looked
        assert(s.Tally() == "Half-second stops so far by step: game 0, Windows giving back 0, OriginX 0, capture 0, Present 1, nothing open 0, not seen 1; short ones (45-200 ms): game 0, Windows giving back 0, OriginX 0, capture 0, Present 0, nothing open 0, not seen 0.");
    }
    {   // The queue went on to another step while the game was still away, and a stop with nothing open.
        Marks m;
        const uint64_t game = m.Put(Step::Game, 0), ours = m.Put(Step::Ours, 1), hand = m.Put(Step::Handover, 2);
        Stops s;
        s.Look(2, 102, m.FirstOpen(game));
        s.Look(2, 302, m.FirstOpen(ours));
        assert(s.Back(2, 450) == "Queue (test352): stood at OriginX's copy and HUD, 0 frame(s) back, put in 101 ms before; 2 step(s) open; 300 ms after the Present: handing it to Windows (Present), 0 frame(s) back, put in 300 ms before; 1 step(s) open.");
        s.Look(900, 960, m.FirstOpen(hand));
        assert(s.Back(900, 62) == "Queue (test352): nothing open 60 ms after the Present (the game waited for something else).");
        assert(s.Tally() == "Half-second stops so far by step: game 0, Windows giving back 0, OriginX 1, capture 0, Present 0, nothing open 0, not seen 0; short ones (45-200 ms): game 0, Windows giving back 0, OriginX 0, capture 0, Present 0, nothing open 1, not seen 0.");
        assert(s.Back(2000, 30).empty() && s.Back(3000, 1500).empty());   // a normal frame; a load: neither is counted
        assert(s.Tally().find("not seen 0; short") != std::string::npos);
    }
    {   // What the test302 log of 23:45:02 showed: DXGI's wait for a picture Windows still holds, before OriginX's copy.
        Marks m;
        const uint64_t game = m.Put(Step::Game, 0);
        m.Put(Step::Return, 1);
        m.Put(Step::Ours, 2);
        m.Put(Step::Handover, 3);
        Stops s;
        s.Look(3, 53, m.FirstOpen(game));
        s.Look(3, 453, m.FirstOpen(game));
        assert(s.Back(3, 480) == "Queue (test352): stood at waiting for Windows to give a picture back, 0 frame(s) back, put in 52 ms before; 3 step(s) open; the same 450 ms after the Present.");
        assert(s.Tally().find("Windows giving back 1, OriginX 0") != std::string::npos);
        s.Look(1000, 3500, m.FirstOpen(game));   // over a second (mostly a load): the line is there, the count is not
        assert(!s.Back(1000, 3600).empty() && s.Tally().find("Windows giving back 1, OriginX 0") != std::string::npos);
    }
    std::cout << "queue_steps: ok\n";
}
