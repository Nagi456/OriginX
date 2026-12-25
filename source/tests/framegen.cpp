#include "FrameGenPacing.h"
#include "FeatureData.h"
#include "PresentPolicy.h"
#include <cassert>
#include <cstddef>
#include <cmath>
#include <iostream>
#include <vector>
using namespace MyClientFrameGen;
using namespace MyClientFeatures;

// A screen for ScreenGate: Windows' queue (Present waits while three pictures are in it), or a driver that lets no
// Present return sooner than a period after the one before.
struct TestScreen {
    double period;
    bool limiter;
    double clock = 0, last = -1e9;
    int queued = 0;
    TestScreen(double hz, bool limits) : period(1000.0 / hz), limiter(limits) {}
    void Run(double now) { while (clock + period <= now) { clock += period; if (queued) --queued; } }
    double Present(double now) {   // when it returns
        if (limiter) return last = std::max(now, last + period);
        Run(now);
        while (queued >= 3) { now = clock + period; Run(now); }
        ++queued;
        return now;
    }
};
struct GateRun { double gameFps, shownPerSecond, waitedPerSecond; };
// A game whose frame takes about frameMs outside Present, for `seconds`; the last 20 s count.
GateRun RunGate(TestScreen& screen, double saysHz, double frameMs, double seconds, double presentMs) {
    ScreenGate gate;
    uint32_t seed = 1;
    double t = 0;
    int frames = 0, shown = 0, waited = 0;
    const double from = (seconds - 20) * 1000;
    while (t < seconds * 1000) {
        seed = seed * 1664525u + 1013904223u;
        t += frameMs * (0.8 + 0.4 * (seed >> 8) / 16777216.0);
        const bool counts = t >= from;
        frames += counts;
        if (!gate.Take(t, saysHz)) continue;
        const double back = screen.Present(t);
        const double end = back + presentMs;
        gate.Shown(t, end);
        shown += counts;
        waited += counts && back - t > 1;
        t = end;
    }
    return {frames / 20.0, shown / 20.0, waited / 20.0};
}
// test344: the number the FPS HUD adds to the game's own FPS: what a tenth of the GPU's time could add on this PC.
static void TestNumber() {
    const double made = 0.13, capture = 0.30;   // ms, the author's PC at 1920x1080 (test338 log)
    const SavedCost cost{0x10DE, 0x28A1, 1920ull * 1080, made, capture};
    const double added = AddedFps(144, cost, 1920ull * 1080);
    // The sizes the author chose (A, 2026-12-24): 138 -> about 590, 400 -> about 850, 600 -> about 1050.
    assert(std::abs(138 + added - 590) < 30 && std::abs(400 + added - 850) < 30 && std::abs(600 + added - 1050) < 30);
    assert(AddedFps(144, SavedCost{}, 1920ull * 1080) == 0);          // not measured yet: nothing is added
    assert(AddedFps(144, cost, 0) == 0);
    // Four times the pixels cost four times as much; a PC that cannot even take the pictures in adds nothing.
    assert(AddedFps(144, cost, 3840ull * 2160) == 0 || AddedFps(144, cost, 3840ull * 2160) < added / 4);
    assert(AddedFps(144, SavedCost{1, 1, 100, 1.5, 3.0}, 100) == 0);
    assert(AddedFps(60, cost, 1920ull * 1080) > added);               // fewer pictures to take in
    assert(std::abs(AddedFps(0, cost, 1920ull * 1080) - added) < 1e-9);   // display unknown: 144

    // One slow measurement does not move the result, and it is taken once.
    CostSamples samples;
    assert(!samples.Ready());
    for (int i = 0; i < CostSamples::Wanted; i++) {
        samples.Add(CostSamples::First, i == 3 ? 9.0 : 0.22);
        samples.Add(CostSamples::Second, i == 5 ? 0.01 : 0.38);
        assert(!samples.Ready());
        samples.Add(CostSamples::Made, i == 0 ? 5.0 : 0.13);
    }
    assert(samples.Ready());
    assert(std::abs(samples.MadeMs() - 0.13) < 1e-9 && std::abs(samples.CaptureMs() - 0.30) < 1e-9);
    for (int i = 0; i < 20; i++) samples.Add(CostSamples::Made, 40);          // no more are taken
    samples.Add(3, 1); samples.Add(-1, 1);
    assert(std::abs(samples.MadeMs() - 0.13) < 1e-9);
    CostSamples odd;
    for (int i = 0; i < 50; i++) for (int k = 0; k < 3; k++) { odd.Add(k, 0); odd.Add(k, -1); odd.Add(k, 5000); }
    assert(!odd.Ready());

    // The file keeps it for the next start; anything odd reads as "not measured".
    const auto read = ReadCost(WriteCost(cost));
    assert(read.vendor == cost.vendor && read.device == cost.device && read.pixels == cost.pixels);
    assert(std::abs(read.madeMs - made) < 1e-5 && std::abs(read.captureMs - capture) < 1e-5);
    for (const char* bad : {"", "x", "1 2 3", "1 4318 10401 2073600 0 300000", "1 4318 10401 2073600 130000 -5", "1 4318 10401 0 130000 300000",
                            "2 4318 10401 2073600 130000 300000", "1 4318 10401 2073600 999999999999 300000"})
        assert(!ReadCost(bad).Known());
}

// Plays `fps(t)` for `ms` and returns how often Frame Generation went on or off.
struct Player {
    Control control;
    bool captured = false;                   // OBS or Discord is hooked into the game
    double t = 1000;
    int changes = 0;
    template <class Fps> void Vary(double ms, Fps fps, bool playing = true, double hz = 144) {
        for (const double end = t + ms; t < end;) {
            t += 1000.0 / fps(t);
            const bool before = control.On();
            control.Frame(t, playing, hz, captured);
            changes += control.On() != before;
        }
    }
    void Play(double ms, double fps, bool playing = true, double hz = 144) { Vary(ms, [fps](double) { return fps; }, playing, hz); }
};
// test344: when extra pictures are made. test343 went on for a second or two after menus and hitches.
static void TestControl() {
    {   // Fast enough: never, also with a menu closed every 10 s and a slow first frame after it (test338's burst).
        Player p;
        for (int i = 0; i < 12; i++) {
            p.Vary(10000, [](double t) { return 250 + 350 * (0.5 + 0.5 * std::sin(t / 700)); });
            p.Play(1500, 60, false);
            p.t += 45;                       // the slow frame when the menu closes
        }
        assert(p.changes == 0 && !p.control.On());
        p.t += 500; p.Play(3000, 300);       // one long stop
        assert(p.changes == 0);
        for (int i = 0; i < 20; i++) { p.t += 120; p.Play(700, 160); }   // a hitch every 0.8 s
        assert(p.changes == 0);
    }
    {   // Really slow: on after two seconds of it, stays on, off again once the game keeps up by itself.
        Player p;
        p.Play(5000, 300);
        p.Play(1700, 60); assert(!p.control.On());
        p.Play(1000, 60); assert(p.control.On() && p.changes == 1);
        p.Vary(60000, [](double t) { return 60 + 25 * std::sin(t / 300); });
        assert(p.control.On() && p.changes == 1);
        p.Play(60000, 125); assert(p.control.On());          // under what the screen takes: still helps
        p.Play(2000, 300); assert(p.control.On());
        p.Play(3000, 300); assert(!p.control.On() && p.changes == 2);
    }
    {   // Close to the screen's rate: stays off (138 FPS is what V-Sync gives on the author's 144 Hz screen).
        Player p;
        p.Play(60000, 138); assert(p.changes == 0);
        p.Play(60000, 125); assert(p.changes == 0);
        Player sixty;
        sixty.Play(30000, 59, true, 60); assert(sixty.changes == 0);
        sixty.Play(5000, 40, true, 60); assert(sixty.control.On());
    }
    {   // A menu or loading stops it at once; two seconds of play count for nothing after it.
        Player p;
        p.Play(6000, 60); assert(p.control.On());
        p.control.Frame(p.t += 16, false, 144); assert(!p.control.On());
        p.Play(3900, 60); assert(!p.control.On());
        p.Play(600, 60); assert(p.control.On());
    }
    {   // OBS or Discord capturing changes nothing by itself (39 + 76 windows of 10 s in the author's logs).
        Player p;
        p.captured = true;
        p.Play(60000, 300); assert(p.changes == 0);
        p.Play(6000, 60); assert(p.control.On() && p.changes == 1);
        p.Play(60000, 60); assert(p.control.On() && p.changes == 1);
        // One stop is a server move or a pack reload. Two within ten seconds, as in test312: off, and not again for a minute.
        p.t += 480; p.Play(15000, 60); assert(p.control.On() && p.changes == 1);
        p.t += 480; p.Play(700, 60); assert(p.control.On());
        p.t += 480; assert(p.control.Frame(p.t, true, 144, true) == Control::Change::Stopped && !p.control.On());
        p.Play(55000, 60); assert(!p.control.On());
        p.Play(8000, 60); assert(p.control.On());
        Player clean;                                        // a stop in the middle of a window does not bend the FPS
        clean.Play(6300, 60);
        clean.t += 480; clean.Play(560, 60);
        assert(std::abs(clean.control.FpsNow() - 60) < 3);
        Player alone;                                        // no capture tool: stops are the game's own
        alone.Play(6000, 60);
        for (int i = 0; i < 5; i++) { alone.t += 480; alone.Play(700, 60); }
        assert(alone.control.On() && alone.changes == 1);
    }
    {   // It makes the game itself a tenth slower: off, and not again for a minute, then five.
        Player p;
        int starts = 0;
        const auto play = [&](double ms) {
            for (const double end = p.t + ms; p.t < end;) {
                p.t += 1000.0 / (p.control.On() ? 50 : 60);
                const auto change = p.control.Frame(p.t, true, 144);
                starts += change == Control::Change::On;
                assert(change != Control::Change::Off);
            }
        };
        play(8000); assert(starts == 1 && !p.control.On());
        play(50000); assert(starts == 1);
        play(20000); assert(starts == 2 && !p.control.On());
        play(280000); assert(starts == 2);
        play(40000); assert(starts == 3);
        Player light;                                        // 5% is fine
        light.Play(5000, 60); assert(light.control.On());
        light.Play(60000, 57); assert(light.control.On() && light.changes == 1);
    }
}

// test344: the presenter. The screen's clock decides when a picture goes out; the picture shows the moment it goes out at.
static void TestGpuBehind() {
    // The GPU still has Frame Generation's earlier lists to do: no new picture is made (test312 went on, all of the
    // generator's slots were taken and the game waited for one, up to 0.5 s).
    assert(MayMake(0) && MayMake(1) && MayMake(4));
    uint64_t pending = 0;
    for (int i = 0; i < 200; i++) if (MayMake(pending)) pending++;   // the GPU does nothing at all meanwhile
    assert(pending + 8 <= WorkSlots);                        // four game frames more (taken in and shown) still find a slot
}
static void TestPresenter() {
    assert(PictureFor(100, 100, 16, true).phase == 0 && !PictureFor(100, 100, 16, true).real);
    assert(std::abs(PictureFor(108, 100, 16, true).phase - 0.5f) < 1e-6);
    assert(PictureFor(115, 100, 16, true).real && PictureFor(200, 100, 16, true).real);   // nearly there, or the next game frame is late
    assert(PictureFor(100, 100, 16, false).real && PictureFor(105, 100, 0, true).real);   // nothing to make a picture from
    assert(PictureFor(99, 100, 16, true).phase == 0);
    for (const double fps : {25.0, 40.0, 60.0, 75.0, 90.0, 115.0}) {
        ScreenGate gate;
        TestScreen screen(138.24, false);                    // says 144 Hz and takes 138 (the author's)
        int waits = 0, late = 0;
        const double interval = 1000 / fps, makeMs = 0.5;
        std::vector<double> at, moment;                      // when each picture went out, and the game time it shows
        double free = 0;                                     // the presenter is busy until then
        uint32_t real = 0;
        for (int i = 1; i < fps * 20; i++) {
            const double start = 1000 + i * interval, next = start + interval;
            for (;;) {
                const double now = std::max(start, free), due = std::max(now, gate.Due(144));
                if (due >= next) break;                      // the game's next frame is here first: its job takes the place
                assert(gate.Take(due, 144));
                const auto picture = PictureFor(due, start, interval, true);
                at.push_back(due);
                moment.push_back(start - interval + (picture.real ? 1 : picture.phase) * interval);
                const double sent = due + makeMs, back = screen.Present(sent) + 0.2;
                gate.Shown(sent, back);
                waits += back - sent > 1;
                late += back - sent > 1 && sent > 3000;
                free = back;
                if (picture.real) { real++; break; }
            }
        }
        const double shown = (at.size() - 1) * 1000.0 / (at.back() - at.front());
        assert(shown > 125 && shown < 138.3);                // the screen's rate, whatever the game's; never more
        double worst = 0;
        for (size_t i = 200; i < at.size(); i++) worst = std::max(worst, std::abs((moment[i] - moment[i - 1]) - (at[i] - at[i - 1])));
        assert(worst <= interval * 0.21);                    // the motion moves on as far as the clock did
        assert(real > 0);
        assert(waits <= 20 && late == 0);                    // it learns the screen's rate once, then its queue never fills
    }
}

int main() {
    assert(CaptureOutcome(false, true) == CaptureResult::Failed);
    assert(CaptureOutcome(true, false) == CaptureResult::First);
    assert(CaptureOutcome(true, true) == CaptureResult::Pair);
    // Optimization ON uncaps whenever the chain allows tearing, also with the game's V-Sync ON: with V-Sync OFF the
    // game stalls with OBS's game capture (vanilla too), with V-Sync ON it does not, but stayed at 144 FPS
    // (author 2026-12-15). Optimization OFF keeps the game's own rate; unsupported/exclusive chains never tear.
    assert(MyClientPresentation::AllowNativeTearing(true, true));
    assert(!MyClientPresentation::AllowNativeTearing(true, false));
    assert(!MyClientPresentation::AllowNativeTearing(false, true));
    // Another app in front (author 2026-12-15: it got heavy while the game ran uncapped behind it): no uncap.
    assert(MyClientPresentation::UncapWanted(true, true));
    assert(!MyClientPresentation::UncapWanted(true, false));
    assert(!MyClientPresentation::UncapWanted(false, true));
    // The OriginX menu over the game is not another app: with it open the game was held to 128 FPS (author 2026-12-24).
    assert(MyClientPresentation::IsOwnWindow(MyClientPresentation::OverlayClass));
    assert(MyClientPresentation::IsOwnWindow(MyClientPresentation::CatcherClass));
    assert(!MyClientPresentation::IsOwnWindow(L"MyClientLauncherWindow"));
    assert(!MyClientPresentation::IsOwnWindow(L"MyClientOverlay2"));
    assert(!MyClientPresentation::IsOwnWindow(L"Chrome_WidgetWin_1"));
    assert(!MyClientPresentation::IsOwnWindow(L""));
    // Proxies go to the game and OriginX only. OBS asked for the back buffer every frame (graphics-hook64, ~500/s)
    // and stalled the game up to 3.6 s while it got a proxy (author 2026-12-15); others get the real buffer.
    assert(MyClientPresentation::HandOutProxy(false, true));
    assert(MyClientPresentation::HandOutProxy(true, false));
    assert(!MyClientPresentation::HandOutProxy(false, false));
    // Proxy path, V-Sync OFF without tearing: the game lost the back-pressure of the real buffers (26.70: 333 FPS
    // with Optimization OFF, vanilla 144), so it is held to the display's refresh with sync interval 1.
    assert(MyClientPresentation::ProxiedSyncInterval(0, 0) == 1);
    assert(MyClientPresentation::ProxiedSyncInterval(0, 0x200) == 0); // uncapped by Optimization
    assert(MyClientPresentation::ProxiedSyncInterval(1, 0) == 1);
    // The presenter thread: a plain game frame (menus, title, the pause screen after switching back) is held to the
    // display's rate unless tearing was allowed; frames with made-up ones around them keep their own pacing.
    assert(MyClientPresentation::ProxiedSyncInterval(2, 0) == 2);
    // Tearing needs sync interval 0, also when the game asked for V-Sync.
    assert(MyClientPresentation::ProxiedSyncInterval(1, 0x200) == 0);
    assert(MyClientPresentation::NativeSyncInterval(1, 0x200) == 0);
    assert(MyClientPresentation::NativeSyncInterval(1, 0) == 1);
    assert(MyClientPresentation::NativeSyncInterval(0, 0) == 0);
    // test255: no tearing flag on the chain any more, yet Optimization ON in front still presents uncapped (sync 0).
    assert(MyClientPresentation::ProxiedSyncInterval(1, 0, true) == 0);
    assert(MyClientPresentation::ProxiedSyncInterval(0, 0, true) == 0);
    assert(MyClientPresentation::ProxiedSyncInterval(1, 0, false) == 1);
    assert(MyClientPresentation::NativeSyncInterval(1, 0, true) == 0);
    assert(MyClientPresentation::NativeSyncInterval(1, 0, false) == 1);
    assert(!MyClientPresentation::AddTearingToChain());
    {   // test348: with a capture tool the pictures go to Windows as with V-Sync on, whatever the game asks. The game's own
        // request with V-Sync off is interval 0 with DXGI_PRESENT_RESTART (0x4).
        const auto is = [](MyClientPresentation::Handover h, uint32_t sync, uint32_t flags) { return h.sync == sync && h.flags == flags; };
        using MyClientPresentation::ToScreen;
        assert(is(ToScreen(0, 0x4, true, true), 1, 0));
        assert(is(ToScreen(0, 0, true, true), 1, 0));
        assert(is(ToScreen(1, 0x4, true, true), 1, 0));      // Optimization OFF: held to the screen already
        assert(is(ToScreen(2, 0, true, true), 2, 0));
        assert(is(ToScreen(0, 0x4, true, false), 0, 0));     // no gate before it: interval 1 would hold the game itself
        assert(is(ToScreen(0, 0x4 | 0x1, true, true), 1, 0x1));   // other flags stay
        assert(is(ToScreen(0, 0x4, false, true), 0, 0x4));   // no capture tool: nothing changes
        assert(is(ToScreen(1, 0, false, false), 1, 0));
    }
    // test256 mailbox: only uncapped (Optimization ON, in front), with proxies, without Frame Generation, and only
    // when the game does not wait on the chain's own frame-latency object.
    {
        using MyClientPresentation::UseMailbox;
        assert(UseMailbox(true, true, false, true));
        assert(!UseMailbox(false, true, false, true));   // Optimization OFF or behind: the game's own sync
        assert(!UseMailbox(true, false, false, true));   // no proxies: the game draws into the real buffers
        assert(!UseMailbox(true, true, true, true));     // Frame Generation has its own presenter
        assert(!UseMailbox(true, true, false, false));   // the game holds the real latency object
        assert(!UseMailbox(true, true, false, true, true));   // test264: OBS's hook expects Present on the game's thread
        assert(UseMailbox(true, true, false, true, false));
    }
    // The three mailbox slots: the game writes one, the newest waits in another, the presenter reads the third.
    {
        MyClientPresentation::MailboxSlots s;
        auto distinct = [&] { return s.write != s.latest && s.write != s.read && s.latest != s.read && s.write < 3 && s.latest < 3 && s.read < 3; };
        assert(distinct() && !s.fresh);
        assert(!s.Take());                       // nothing new yet
        const auto first = s.write;
        assert(!s.Publish());                    // nothing replaced
        assert(distinct() && s.fresh && s.latest == first);
        assert(s.Take() && s.read == first && !s.fresh && distinct());
        assert(!s.Take());                       // the same frame is not shown twice
        const auto second = s.write;
        assert(!s.Publish());
        const auto third = s.write;
        assert(s.Publish());                     // the second frame was never shown: replaced by the third
        assert(s.Take() && s.read == third && s.read != second && distinct());
        for (int i = 0; i < 50; i++) {           // the game never writes the slot the presenter reads
            s.Publish();
            if (i % 3 == 0) s.Take();
            assert(distinct() && s.write != s.read);
        }
    }
    // The game's Present waits until the GPU has finished its previous frame (one frame ahead at most).
    assert(MyClientPresentation::MailboxWaitValue(0) == 0);
    assert(MyClientPresentation::MailboxWaitValue(1) == 0);
    assert(MyClientPresentation::MailboxWaitValue(7) == 6);
    // test257: after a Present on OriginX's present queue the game's queue waits for that present (outside the mailbox,
    // the order of one queue) or, behind the mailbox presenter, for the one two presents back (0 = nothing to wait for).
    {
        MyClientPresentation::PresentSignals signals;
        assert(signals.GameWaits(false) == 0 && signals.GameWaits(true) == 0);
        signals.Push(1);
        assert(signals.GameWaits(false) == 1 && signals.GameWaits(true) == 0);
        signals.Push(2);
        signals.Push(3);
        assert(signals.GameWaits(false) == 3 && signals.GameWaits(true) == 1);
        signals.Push(4);
        assert(signals.GameWaits(true) == 2);
    }
    // Behind another app Windows does not hold a hidden window's presents to V-Sync (400-600 FPS there, author
    // 2026-12-15), so OriginX holds them to the display's rate; in front nothing is held.
    assert(MyClientPresentation::BackgroundWaitMs(true, 0.0, 144) == 0);
    // test342: a little under what the screen takes. The author's 144 Hz screen takes 138.2 (the graphics driver's limit
    // for variable refresh, rate - rate^2/3600); at the full rate its queue was always full behind another app.
    assert(MyClientPresentation::UnderScreenHz(144) < 133 && MyClientPresentation::UnderScreenHz(144) > 131);
    assert(MyClientPresentation::UnderScreenHz(60) > 56 && MyClientPresentation::UnderScreenHz(60) < 59);
    assert(std::fabs(MyClientPresentation::BackgroundWaitMs(false, 2.0, 100) - (1000.0 / MyClientPresentation::UnderScreenHz(100) - 2.0)) < 1e-9);
    assert(MyClientPresentation::BackgroundWaitMs(false, 12.0, 100) == 0);
    assert(std::fabs(MyClientPresentation::BackgroundWaitMs(false, 0.0, 0) - 1000.0 / MyClientPresentation::UnderScreenHz(60)) < 1e-9); // rate unknown: 60
    // Bits 27..31 of command.autoRq, next to the other autoRq fields.
    assert(EncodeFrameGen(1, FrameGenMotion, true) == 0 && FrameGenMultiplierOf(0) == 1 && FrameGenPacingOf(0));
    assert(FrameGenMultiplierOf(EncodeFrameGen(2, FrameGenMotion, true)) == 2);
    assert(FrameGenMultiplierOf(EncodeFrameGen(3, FrameGenBlend, true)) == 3);
    assert(FrameGenMultiplierOf(EncodeFrameGen(9, FrameGenBlend, true)) == 3);
    // x4..x10 come from Shared.frameGenMultiplier; 0 (older HUD) keeps the bits' x2 / x3, and off stays off.
    assert(FrameGenMultiplierOf(EncodeFrameGen(10, FrameGenMotion, true), 10) == 10);
    assert(FrameGenMultiplierOf(EncodeFrameGen(3, FrameGenMotion, true), 0) == 3);
    assert(FrameGenMultiplierOf(EncodeFrameGen(5, FrameGenMotion, true), 11) == 3);
    assert(FrameGenMultiplierOf(0, 7) == 1);
    assert(FrameGenMethodOf(EncodeFrameGen(2, FrameGenCopy, true)) == FrameGenCopy);
    assert(FrameGenMethodOf(EncodeFrameGen(2, 7, true)) == FrameGenMotion);
    assert(!FrameGenPacingOf(EncodeFrameGen(2, FrameGenMotion, false)) && FrameGenPacingOf(EncodeFrameGen(2, FrameGenMotion, true)));
    const uint32_t all = EncodeFrameGen(3, FrameGenCopy, false);
    assert((all & 0x07FFFFFFu) == 0);   // never touches Auto RQ, Render Distance, Left Hand, HUD menu, Shulker
    const uint32_t field = EncodeAutoRqField(6, 12, 3) | LeftHandBit | HudMenuBit | ShulkerHoverBit | all;
    assert(AutoRqModeOf(field) == 6 && RenderChunksOf(field) == 12 && RenderCounterOf(field) == 3);
    assert(LeftHandOf(field) && HudMenuOf(field) && ShulkerHoverOf(field) && FrameGenMultiplierOf(field) == 3);

    // The average interval of the game's frames; a hitch gives no made-up pictures and does not drag the average.
    Pacer p;
    assert(!p.CanGenerate());
    p.Frame(1000);
    assert(!p.CanGenerate());   // no previous frame yet
    for (int i = 1; i <= 50; i++) p.Frame(1000 + i * 5.0);   // 200 FPS
    assert(p.CanGenerate() && std::abs(p.AverageMs() - 5) < 1e-6);
    p.Frame(1250 + 200);
    assert(!p.CanGenerate() && std::abs(p.AverageMs() - 5) < 1e-6);
    p.Frame(1455);
    assert(p.CanGenerate());
    p.Reset(); assert(!p.CanGenerate() && p.AverageMs() == 0);

    // Present counter: about one second per reading.
    Counter c;
    for (int i = 0; i <= 400; i++) c.Event(100 + i * 2.5);
    assert(std::abs(c.Value(1100) - 400) < 1);
    assert(c.Value(5000) == 0);

    static_assert(offsetof(Shared, presentedFps) == 768 && offsetof(Shared, frameGen) == 772);
    // Shared.frameGen: the state stays in the low byte (FrameGenStateOf), the reach above it.
    {
        const uint32_t field = EncodeFrameGenStatus(FrameGenRunning, 3, 144);
        assert(FrameGenStateOf(field) == FrameGenRunning && FrameGenShownOf(field) == 3 && FrameGenRealFpsOf(field) == 144);
        assert(EncodeFrameGenStatus(FrameGenPaused, 0, 0) == FrameGenPaused && FrameGenShownOf(FrameGenUnavailable) == 0);
        assert(FrameGenShownOf(EncodeFrameGenStatus(FrameGenRunning, 999, 1)) == 255);
        assert(FrameGenRealFpsOf(EncodeFrameGenStatus(FrameGenRunning, 1, 99999)) == 65535);
    }
    {   // test333: one picture per refresh on average, also when the pictures do not come at the display's times
        ScreenGate gate;
        int shown = 0;
        for (double t = 1000; t < 2000; t += 5.5) shown += gate.Take(t, 144);       // 182 pictures/s
        assert(shown >= 140 && shown <= 148);
        shown = 0;
        for (double t = 5000; t < 6000; t += 2.5) shown += gate.Take(t, 144);
        assert(shown >= 140 && shown <= 148);
        shown = 0;
        for (double t = 8000; t < 9000; t += 10) shown += gate.Take(t, 144);        // slower than the display: all of them
        assert(shown == 100);
    }
    {   // test342: the author's screen says 144 Hz and takes 138.2 pictures a second. test333's gate let 144 through, so
        // the screen's queue stayed full, every Present waited about 5 ms and the game was held to 138 FPS (test338 log:
        // no frame left out in 639 windows). A game that can do more must run far above the screen's rate again.
        for (const bool limiter : {false, true}) {
            for (const double frameMs : {1.5, 2.5, 4.0}) {
                TestScreen screen(138.24, limiter);
                const auto r = RunGate(screen, 144, frameMs, 30, 0.33);
                const double alone = (1000 - 133 * 0.33) / frameMs;   // its own FPS, less the Presents' own cost
                assert(r.gameFps > (limiter ? 0.85 : 0.97) * alone);
                assert(r.shownPerSecond > 110 && r.shownPerSecond < 138);
                assert(r.waitedPerSecond < (limiter ? 40 : 1));
            }
        }
        for (const unsigned hz : {60u, 165u, 240u, 360u}) {   // the same limit on other screens
            TestScreen screen(hz - hz * hz / 3600.0, false);
            const auto r = RunGate(screen, hz, 1.7, 30, 0.33);
            assert(r.gameFps > 380 && r.waitedPerSecond < 1 && r.shownPerSecond > hz * 0.8);
        }
        // A screen that takes what it says keeps its full rate, also after minutes (143.98 fills the queue one by one).
        TestScreen plain(143.98, false);
        const auto r = RunGate(plain, 144, 2.0, 400, 0.33);
        assert(r.shownPerSecond > 142.5 && r.waitedPerSecond < 0.1 && r.gameFps > 430);
        // Presents that are slow by themselves (a capture tool copies each picture) are no reason to stop showing.
        TestScreen slow(143.98, false);
        const auto s = RunGate(slow, 144, 2.0, 60, 2.4);
        assert(s.shownPerSecond > 95 && s.gameFps > 330);
        // The display changed: start again.
        ScreenGate gate;
        for (double t = 0; t < 300; t += 7) if (gate.Take(t, 144)) gate.Shown(t, t + 5);
        assert(gate.Limited(300));
        gate.Take(301, 60);
        assert(!gate.Limited(301));
        // Five minutes later the full rate is tried again.
        for (double t = 1000; t < 1300; t += 17) if (gate.Take(t, 60)) gate.Shown(t, t + 12);
        assert(gate.Limited(1300) && !gate.Limited(1300 + 5 * 60 * 1000));
    }
    TestNumber();
    TestControl();
    TestGpuBehind();
    TestPresenter();
    std::cout << "framegen tests passed\n";
}
