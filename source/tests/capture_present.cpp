// test348: V-Sync presents while OBS records must never cap the game.
#include "../CapturePresent.h"
#include "../FrameGenPacing.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
using namespace MyClientPresentation;

struct Result { double fps, onShare; bool gaveUp; double gaveUpAt; int switches; };
// A game that alone makes `alone(t)` FPS. holds: V-Sync presents keep it at heldAt.
template <class Alone> Result Play(CaptureVsync& v, Alone alone, bool holds, double heldAt, double seconds, double hz = 144) {
    double t = 0, on = 0, gaveUpAt = -1; int frames = 0, switches = 0; bool was = v.On();
    unsigned seed = 7;
    while (t < seconds * 1000) {
        seed = seed * 1664525u + 1013904223u;
        double fps = alone(t);
        if (holds && v.On()) fps = std::min(fps, heldAt);
        const double ms = 1000 / fps * (0.8 + 0.4 * (seed >> 8) / 16777216.0);
        t += ms; ++frames; if (v.On()) on += ms;
        if (v.Frame(t, hz)) { assert(gaveUpAt < 0); gaveUpAt = t; }
        if (v.On() != was) { was = v.On(); ++switches; }
    }
    return {frames / seconds, on / t, v.GaveUp(), gaveUpAt, switches};
}

int main() {
    {   // held to the screen's rate, as in test273 (140-162 FPS): off within a few seconds, and it stays off
        for (const double at : {72.0, 132.0, 138.0, 162.0}) {
            CaptureVsync v;
            const auto r = Play(v, [](double) { return 450.0; }, true, at, 60);
            assert(r.gaveUp && r.gaveUpAt < 8000 && !v.On());
            assert(r.fps > 400);
            assert(v.HeldFps() < at * 1.1 && v.FreeFps() > 400);
        }
    }
    {   // not held: never switched off, whatever the FPS above the screen's rate
        CaptureVsync v;
        const auto r = Play(v, [](double) { return 300.0; }, false, 0, 300);
        assert(!r.gaveUp && r.switches == 0 && r.onShare == 1);
    }
    {   // a game slower than the screen by itself: short looks only, never given up
        CaptureVsync v;
        const auto r = Play(v, [](double) { return 110.0; }, false, 0, 600);
        assert(!r.gaveUp && r.onShare > 0.94);
    }
    {   // one lucky look (the scene got lighter just then) is not enough
        CaptureVsync v;
        const auto r = Play(v, [](double t) { return t < 1700 ? 130.0 : 260.0; }, false, 0, 120);
        assert(!r.gaveUp && r.onShare > 0.97);
    }
    {   // held only later, after a slow start
        CaptureVsync v;
        const auto r = Play(v, [](double t) { return t < 60000 ? 100.0 : 400.0; }, true, 138, 180);
        assert(r.gaveUp && r.gaveUpAt > 60000 && r.gaveUpAt < 100000);
    }
    {   // loading screens and half-second stops are left out of the count
        CaptureVsync v;
        double t = 0;
        for (int i = 0; i < 4000; ++i) { t += i % 100 == 99 ? 500 : 1000.0 / 400; assert(!v.Frame(t, 144)); }
        assert(v.On());
    }
    {   // the gate leaves room from the first picture while a capture tool is hooked, and the full rate after it is gone
        MyClientFrameGen::ScreenGate gate;
        const auto count = [&](double from) { int n = 0; for (double t = from; t < from + 10000; t += 2.5) n += gate.Take(t, 144); return n / 10.0; };
        gate.LeaveRoom(true);
        const double room = count(1000);
        assert(room > 129 && room <= UnderScreenHz(144) + 1);
        gate.LeaveRoom(false);
        assert(count(20000) > 141);
        gate.LeaveRoom(true);
        gate.Take(40000, 60);   // another display: still leaves room
        double n = 0; for (double t = 40001; t < 50000; t += 2.5) n += gate.Take(t, 60);
        assert(n / 10 < UnderScreenHz(60) + 1 && n / 10 > 54);
    }
    std::puts("capture_present tests passed");
}
