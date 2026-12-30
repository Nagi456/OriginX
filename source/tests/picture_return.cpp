// PictureReturn.h (test361): is the swap chain's next picture back from Windows, before OriginX draws into it.
#include "../PictureReturn.h"
#include "../FrameGenPacing.h"
#include "../PresentPolicy.h"

#include <algorithm>
#include <cassert>
#include <deque>
#include <iostream>

using namespace MyClientPictureReturn;

namespace {
// One picture as dxgi.dll does it: the wait when the copy goes in, the same one again inside Present, then the Present is over.
void Picture(Gate& g, uint64_t value) { g.Waited(value); g.Waited(value); g.Presented(); }
Gate Trusted(uint64_t last)   // the values up to `last` were seen, the next picture waits for last + 1
{
    Gate g;
    for (uint64_t v = last - Gate::kTrust; v <= last; ++v) Picture(g, v);
    return g;
}

// Windows with three pictures at 144 Hz, one put on the screen each refresh; from `hitchAt` on it does nothing for `hitchMs`.
// A picture is back once the one after it is on the screen. The game makes a frame every 2.8 ms and hands over what ScreenGate
// lets through, as Compositor.cpp does. `stoodMs`: the longest time its queue stood behind a picture that was not back.
struct Result { double stoodMs = 0; int shown = 0, frames = 0; };
Result Play(bool look, double hitchAt, double hitchMs)
{
    constexpr double refresh = 1000.0 / 144, frame = 2.8, end = 4000;
    MyClientFrameGen::ScreenGate screen;
    screen.LeaveRoom(true);
    Gate gate;
    std::deque<uint64_t> waiting;     // handed over, not on the screen yet
    uint64_t sent = 0, onScreen = 0;
    double nextRefresh = refresh, now = 0;
    Result r;
    const auto windowsUntil = [&](double t) {
        for (; nextRefresh <= t; nextRefresh += refresh) {
            if (nextRefresh >= hitchAt && nextRefresh < hitchAt + hitchMs) continue;
            if (!waiting.empty()) { onScreen = waiting.front(); waiting.pop_front(); ++r.shown; }
        }
    };
    while (now < end) {
        now += frame;
        windowsUntil(now);
        ++r.frames;
        const auto back = [&] { return onScreen ? onScreen - 1 : 0; };          // the last picture given back
        const uint64_t needed = sent + 1 > 3 ? sent + 1 - 3 : 0;                // the one drawn into next was number sent + 1 - 3
        if (!(now >= screen.Due(144) && (!look || gate.Free(back(), now)) && screen.Take(now, 144))) continue;
        if (needed) gate.Waited(needed);
        const double before = now;
        while (back() < needed) { now += 0.1; windowsUntil(now); }              // the Wait in the game's queue
        r.stoodMs = std::max(r.stoodMs, now - before);
        waiting.push_back(++sent);
        gate.Presented();
    }
    return r;
}

// The same Windows while the game is behind another window: held a little under the screen's rate (PresentPolicy.h), every
// frame handed over (docs/obs-stops.md, 2026-12-26: 14 stops of ~480 ms in 4.5 minutes there, none in an hour in front).
Result PlayBehind(double hitchAt, double hitchMs)
{
    constexpr double refresh = 1000.0 / 144, end = 4000;
    const double frame = MyClientPresentation::BackgroundWaitMs(false, 0, 144);
    Gate gate;
    std::deque<uint64_t> waiting;
    uint64_t sent = 0, onScreen = 0;
    double nextRefresh = refresh, now = 0;
    Result r;
    const auto windowsUntil = [&](double t) {
        for (; nextRefresh <= t; nextRefresh += refresh) {
            if (nextRefresh >= hitchAt && nextRefresh < hitchAt + hitchMs) continue;
            if (!waiting.empty()) { onScreen = waiting.front(); waiting.pop_front(); ++r.shown; }
        }
    };
    while (now < end) {
        now += frame;
        windowsUntil(now);
        ++r.frames;
        const auto back = [&] { return onScreen ? onScreen - 1 : 0; };
        const uint64_t needed = sent + 1 > 3 ? sent + 1 - 3 : 0;
        if (LooksFirst(false, true, false) && !gate.Free(back(), now)) continue;
        if (needed) gate.Waited(needed);
        const double before = now;
        while (back() < needed) { now += 0.1; windowsUntil(now); }
        r.stoodMs = std::max(r.stoodMs, now - before);
        waiting.push_back(++sent);
        gate.Presented();
    }
    return r;
}
}

int main()
{
    {   // Who looks: above the screen's rate, and behind another window. Not in front at the screen's rate: with V-Sync every
        // picture is out there on the way, and waiting for one is what holds the game. The presenter looks for itself.
        assert(LooksFirst(true, false, false) && LooksFirst(false, true, false));
        assert(!LooksFirst(false, false, false) && !LooksFirst(false, true, true));
    }
    {   // Behind another window the game goes on through the same ~480 ms, and shows as much as before otherwise.
        const Result calm = PlayBehind(1e9, 0), hitch = PlayBehind(2000, 480);
        assert(calm.stoodMs == 0 && calm.shown >= calm.frames - 3);
        assert(hitch.stoodMs == 0 && hitch.frames == calm.frames);
    }
    {   // Until the values were right often enough in a row, every picture goes out as before.
        Gate g;
        assert(!g.Trusted() && g.Free(0, 0));
        for (uint64_t v = 100; v < 100 + Gate::kTrust; ++v) { Picture(g, v); assert(!g.Trusted() && g.Free(0, 0)); }
        Picture(g, 100 + Gate::kTrust);
        assert(g.Trusted() && g.Next() == 101 + Gate::kTrust);
    }
    {   // Windows gave it back (the fence reached the value, or went past it): drawn at once, nothing held.
        Gate g = Trusted(324);
        assert(g.Free(325, 10) && g.Free(326, 11) && !g.Held(11) && !g.TakeHold().frames);
    }
    {   // The minute change: the picture is 56 ms late. The game's pictures are left out and the game goes on; then it goes out.
        Gate g = Trusted(324);
        int leftOut = 0;
        for (double t = 1000; t < 1056; t += 2.5) { assert(!g.Free(324, t)); ++leftOut; }
        assert(g.Held(1055) == 55);
        assert(g.Free(325, 1056));
        const Hold h = g.TakeHold();
        assert(h.frames == leftOut && h.ms == 56 && !h.gaveUp && g.TakeHold().frames == 0);
        Picture(g, 325);
        assert(g.Trusted() && g.Next() == 326 && !g.Free(325, 1063));
    }
    {   // Never for good: after a second the picture goes out as before (the queue waits), and the values must be right again first.
        Gate g = Trusted(324);
        assert(!g.Free(324, 0.5) && !g.Free(324, 0.5 + Gate::kMostMs - 1));
        assert(g.Free(324, 0.5 + Gate::kMostMs));
        const Hold h = g.TakeHold();
        assert(h.gaveUp && h.ms == Gate::kMostMs && !g.Trusted());
        Picture(g, 325);
        assert(g.Free(0, 5000));
    }
    {   // Three times on one swap chain: Windows does not count as thought here, never again until a new one.
        Gate g = Trusted(1000);
        uint64_t v = 1000;
        double t = 0;
        for (int i = 0; i < Gate::kMostGiveUps; ++i) {
            assert(g.Trusted());
            t += 10;
            assert(!g.Free(v, t));
            t += Gate::kMostMs;
            assert(g.Free(v, t));
            for (int n = 0; n <= Gate::kTrust; ++n) Picture(g, ++v);
        }
        assert(!g.Trusted() && g.Free(0, t + 10));
        g = {};
        assert(!g.Trusted());
    }
    {   // A value that is not the next one (a Present passed by unseen): not trusted until they are right in a row again.
        Gate g = Trusted(324);
        Picture(g, 327);
        assert(!g.Trusted() && g.Free(0, 0));
        for (uint64_t v = 328; v < 327 + Gate::kTrust; ++v) { Picture(g, v); assert(!g.Trusted()); }
        Picture(g, 327 + Gate::kTrust);
        assert(g.Trusted());
    }
    {   // Two different values for one picture, or a Present without any wait: the next value is a guess, so not trusted.
        Gate g = Trusted(324);
        g.Waited(325); g.Waited(326); g.Presented();
        assert(!g.Trusted());
        g = Trusted(324);
        g.Presented();
        assert(!g.Trusted() && g.Free(0, 0));
        Picture(g, 326);          // nothing to compare it with
        assert(!g.Trusted());
    }
    {   // The GPU is gone: its fences read as the highest value, so the picture goes to Present, which tells the game.
        Gate g = Trusted(324);
        assert(!g.Free(324, 1) && g.Free(UINT64_MAX, 2));
    }
    {   // The game stops being uncapped while a picture is held and sends it out the usual way: that hold is over, not long.
        Gate g = Trusted(324);
        assert(!g.Free(324, 1));
        Picture(g, 325);
        assert(!g.Held(9000) && g.Free(326, 9000) && !g.TakeHold().frames);
    }
    {   // Trust lost while a picture is held (a resize): the hold ends.
        Gate g = Trusted(324);
        assert(!g.Free(324, 1));
        g = {};
        assert(!g.Held(50) && g.Free(324, 50) && !g.TakeHold().frames);
    }
    {   // The whole way: at a 60 ms hitch the game stood still; now it goes on, and otherwise shows as many pictures as before.
        const Result usual = Play(false, 9000, 0), same = Play(true, 9000, 0);
        assert(usual.stoodMs == 0 && same.stoodMs == 0 && same.shown == usual.shown && same.shown > 4 * 120);
        const Result before = Play(false, 2000, 60), after = Play(true, 2000, 60);
        assert(before.stoodMs > 40 && after.stoodMs == 0 && after.shown >= before.shown - 1 && after.frames > before.frames + 10);
        const Result half = Play(true, 2000, 480);
        assert(Play(false, 2000, 480).stoodMs > 400 && half.stoodMs == 0 && half.frames == same.frames);
    }
    std::cout << "picture_return: ok\n";
}
