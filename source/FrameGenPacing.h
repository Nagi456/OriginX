#pragma once
// Frame Generation's decisions (test344 rebuild, docs/superpowers/specs/2026-12-24-frame-generation-rebuild-design.md).
// Free of Windows / D3D so tests/framegen.cpp can run it.
//
// Control says whether extra pictures are made: only while the game is really slower than the screen. The rest of the time
// a frame takes exactly the path it takes with Frame Generation off.
// ScreenGate is the screen's clock. While Control is on, a thread of its own shows one picture for each place the screen
// has: a made-up one of that very moment (PictureFor), or the game's own. The game's thread never waits for it.
// AddedFps is the number the FPS HUD adds to the game's FPS. It is worked out from two measured times and stays the same.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
#include "PresentPolicy.h"

namespace MyClientFrameGen {

enum class CaptureResult { Failed, First, Pair };
constexpr CaptureResult CaptureOutcome(bool submitted, bool hasPrevious) {
    if (!submitted) return CaptureResult::Failed;
    return hasPrevious ? CaptureResult::Pair : CaptureResult::First;
}
constexpr double MaxGapMs = 50;        // a longer gap (loading, a hitch): interpolating would show a wrong picture

// The average time between two game frames.
class Pacer {
    double last_ = 0, avg_ = 0, gap_ = 0;   // ms
public:
    void Reset() { *this = {}; }
    void Frame(double nowMs) {   // entry of a game frame's Present
        gap_ = last_ > 0 && nowMs > last_ ? nowMs - last_ : 0;
        last_ = nowMs;
        if (gap_ > 0 && gap_ <= MaxGapMs) avg_ = avg_ <= 0 ? gap_ : avg_ + (gap_ - avg_) * 0.1;
    }
    double AverageMs() const { return avg_; }
    // Whether this game frame may get made-up pictures before it (a previous frame exists and came in time).
    bool CanGenerate() const { return avg_ > 0 && gap_ > 0 && gap_ <= MaxGapMs; }
};

// The pictures the screen really takes per second (0 = unknown: 144).
constexpr double ScreenRate(double displayHz) { return MyClientPresentation::UnderScreenHz(displayHz > 0 ? displayHz : 144.0); }

// The GPU's work that Frame Generation has handed over and that is not done yet (`pending` command lists). Nothing new is made
// while it piles up: test312 went on, its slots ran out and everything waited for the GPU, up to 0.5 s, again and again.
constexpr uint64_t WorkSlots = 16;
constexpr bool MayMake(uint64_t pending) { return pending <= 6; }

// Whether extra pictures are made now. Counts the game's frames in half-second windows: one hitch, a menu that closes or
// a slow second changes nothing (test343 went on for a second or two each time). Game thread only.
class Control {
public:
    enum class Change { None, On, Off, TooHeavy, Stopped };
    static constexpr double WindowMs = 500, SettleMs = 2000, RetryMs = 60000, StopMs = 300, StopsWithinMs = 10000;
    static constexpr int SlowWindows = 4, FastWindows = 8, TrialWindows = 4;
private:
    std::array<double, SlowWindows> recent_{};   // the latest windows' FPS
    double last_ = 0, windowAt_ = 0, before_ = 0, trialSum_ = 0, blockedUntil_ = 0, blockMs_ = RetryMs, stopAt_ = -1e9;
    uint32_t frames_ = 0;
    int slow_ = 0, fast_ = 0, sinceOn_ = 0;
    bool on_ = false;
    void Forget() { last_ = windowAt_ = 0; frames_ = 0; slow_ = fast_ = 0; on_ = false; }
    void Block(double nowMs) {
        on_ = false;
        slow_ = 0;
        blockedUntil_ = nowMs + blockMs_;
        blockMs_ *= 5;
    }
public:
    bool On() const { return on_; }
    double FpsBefore() const { return before_; }   // the game's own FPS before it went on, for the log
    double FpsNow() const { return recent_.back(); }
    // Every game frame. playing: Frame Generation is on, no menu and the game in front. captured: OBS or Discord is hooked
    // into the game; two stops within ten seconds then end it (one is a server move or a pack reload).
    Change Frame(double nowMs, bool playing, double displayHz, bool captured = false) {
        if (!playing) { const bool was = on_; Forget(); return was ? Change::Off : Change::None; }
        Change change = Change::None;
        if (last_ <= 0 || nowMs - last_ > 1000) {   // play starts: chunks and textures still load for a moment
            if (on_) change = Change::Off;
            Forget();
            windowAt_ = nowMs + SettleMs;
        } else if (nowMs - last_ >= StopMs) {   // a stop says nothing about the game's speed: count from here again
            last_ = nowMs;
            windowAt_ = std::max(windowAt_, nowMs);
            frames_ = 0;
            if (!on_ || !captured || nowMs - std::exchange(stopAt_, nowMs) >= StopsWithinMs) return Change::None;
            Block(nowMs);
            return Change::Stopped;
        }
        last_ = nowMs;
        if (nowMs < windowAt_) return change;
        ++frames_;
        if (nowMs - windowAt_ < WindowMs) return change;
        const double fps = frames_ * 1000.0 / (nowMs - windowAt_), screen = ScreenRate(displayHz);
        windowAt_ = nowMs;
        frames_ = 0;
        std::move(recent_.begin() + 1, recent_.end(), recent_.begin());
        recent_.back() = fps;
        if (!on_) {
            slow_ = fps < screen * 0.9 ? slow_ + 1 : 0;
            if (slow_ < SlowWindows || nowMs < blockedUntil_) return change;
            before_ = 0;
            for (const double f : recent_) before_ += f / SlowWindows;
            on_ = true;
            slow_ = fast_ = sinceOn_ = 0;
            trialSum_ = 0;
            return Change::On;
        }
        // The first window after the switch does not count; then the game must not have become a tenth slower.
        if (++sinceOn_ > 1 && sinceOn_ <= 1 + TrialWindows) trialSum_ += fps;
        if (sinceOn_ == 1 + TrialWindows && trialSum_ / TrialWindows < before_ * 0.9) {
            Block(nowMs);
            return Change::TooHeavy;
        }
        fast_ = fps >= screen ? fast_ + 1 : 0;
        if (fast_ < FastWindows) return change;
        on_ = false;
        return Change::Off;
    }
};

// What goes out at `atMs`, while the game frame that arrived at startMs is the newest one and the next is expected
// intervalMs later: the made-up picture of that moment (0 = the previous game frame, 1 = the newest), or the game's own
// when it is nearly there or there is nothing to make one from.
struct Picture { bool real; float phase; };
inline Picture PictureFor(double atMs, double startMs, double intervalMs, bool pair) {
    const double phase = pair && intervalMs > 0 ? std::max(0.0, (atMs - startMs) / intervalMs) : 1.0;
    return phase >= 0.9 ? Picture{true, 1.f} : Picture{false, static_cast<float>(phase)};
}

// The screen's clock, for the game's own Presents and for Frame Generation's.
// Which pictures go to the screen while the game runs uncapped: about one per refresh (no tearing: the screen takes no
// more), also when they come at uneven times. The others are left out, so the game never waits for the screen.
// test342: Windows says 144 Hz, but the author's screen takes 138 a second. test333 let 144 through: the screen's queue
// filled, every Present waited 5 ms and nothing was left out any more, so the game itself was held to 138 FPS (test267
// had done the same). Now a Present that waited puts the next picture a whole period after it, and after three of them
// within 10 s the rate goes 4% under the driver's limit (UnderScreenHz) for 5 minutes.
class ScreenGate {
    static constexpr double WaitShare = 0.3;            // of a refresh period spent in Present = it waited
    static constexpr double WithinMs = 10000, LimitedMs = 5 * 60 * 1000;
    double next_ = 0, limitedUntil_ = 0, waits_[2] = {-1e9, -1e9};   // the two waits before this one
    double hz_ = 0;
    uint32_t waited_ = 0;
    bool room_ = false;
    double Period(double nowMs) const { return 1000.0 / (room_ || Limited(nowMs) ? MyClientPresentation::UnderScreenHz(hz_) : hz_ * 0.995); }
public:
    bool Limited(double nowMs) const { return nowMs < limitedUntil_; }
    // test348, while a capture tool is hooked: under the screen's rate from the start, so a V-Sync Present finds its queue empty.
    void LeaveRoom(bool on) { room_ = on; }
    uint32_t TakeWaited() { return std::exchange(waited_, 0u); }   // Presents that waited, for the log
    // When the screen can take the next picture (in the past: now).
    double Due(double displayHz) {
        const double hz = displayHz > 0 ? displayHz : 144.0;
        if (hz != hz_) { const bool room = room_; *this = {}; room_ = room; hz_ = hz; }
        return next_ - 0.3;
    }
    bool Take(double nowMs, double displayHz) {
        if (nowMs < Due(displayHz)) return false;
        next_ = std::max(next_ + Period(nowMs), nowMs);
        return true;
    }
    // After the Present of a picture Take let through.
    void Shown(double startMs, double endMs) {
        if (hz_ <= 0 || endMs - startMs <= WaitShare * 1000.0 / hz_) return;
        ++waited_;
        if (endMs - waits_[0] < WithinMs) limitedUntil_ = endMs + LimitedMs;
        waits_[0] = std::exchange(waits_[1], endMs);
        next_ = std::max(next_, endMs + Period(endMs));
    }
};

// The GPU time of taking game frames in and of making one picture (half size), measured once per start: medians of twelve,
// so a slow one does not count. Taking in the second of two frames also measures the motion, so the two are kept apart.
class CostSamples {
public:
    enum Kind { First = 0, Second = 1, Made = 2 };
    static constexpr int Wanted = 12;
    void Add(int kind, double ms) {
        if (kind < 0 || kind > 2 || !(ms > 0) || ms > 100 || count_[kind] >= Wanted) return;
        values_[kind][count_[kind]++] = ms;
    }
    bool Ready() const { return count_[First] >= Wanted && count_[Second] >= Wanted && count_[Made] >= Wanted; }
    double MadeMs() const { return Median(Made); }
    // The average of the two, as test343 measured it: the sizes the author chose from were worked out with that.
    double CaptureMs() const { return (Median(First) + Median(Second)) / 2; }
private:
    std::array<std::array<double, Wanted>, 3> values_{};
    int count_[3] = {};
    double Median(int kind) const {
        auto v = values_[kind];
        std::nth_element(v.begin(), v.begin() + Wanted / 2, v.end());
        return v[Wanted / 2];
    }
};

// Those two times as kept between starts (%LOCALAPPDATA%\MyClient\framegen.txt), for one graphics chip and picture size.
struct SavedCost {
    uint32_t vendor = 0, device = 0;
    uint64_t pixels = 0;
    double madeMs = 0, captureMs = 0;
    bool Known() const { return pixels > 0 && madeMs > 0 && madeMs <= 100 && captureMs > 0 && captureMs <= 100; }
};
inline std::string WriteCost(const SavedCost& c) {   // whole nanoseconds: no decimal point, whatever the locale
    char text[128];
    std::snprintf(text, sizeof text, "1 %u %u %llu %lld %lld\n", c.vendor, c.device, static_cast<unsigned long long>(c.pixels),
                  std::llround(c.madeMs * 1e6), std::llround(c.captureMs * 1e6));
    return text;
}
inline SavedCost ReadCost(const std::string& text) {
    unsigned version = 0, vendor = 0, device = 0;
    unsigned long long pixels = 0;
    long long made = 0, capture = 0;
    if (std::sscanf(text.c_str(), "%u %u %u %llu %lld %lld", &version, &vendor, &device, &pixels, &made, &capture) != 6 || version != 1) return {};
    const SavedCost c{vendor, device, pixels, made / 1e6, capture / 1e6};
    return c.Known() ? c : SavedCost{};
}

// What Frame Generation could add per second on this PC with a tenth of the GPU's time (author 2026-12-24, "A"): the
// screen's rate of game frames is taken in, the rest makes pictures. It does not depend on the game's FPS, so the FPS HUD
// shows the game's own FPS plus this: right at once, and never lower because the game got faster. 0 = not measured.
inline double AddedFps(double displayHz, const SavedCost& cost, uint64_t pixels) {
    if (!cost.Known() || pixels == 0) return 0;
    const double scale = static_cast<double>(pixels) / static_cast<double>(cost.pixels);
    return std::max(0.0, (100.0 - ScreenRate(displayHz) * cost.captureMs * scale) / (cost.madeMs * scale));
}

// Frames per second over about one second, for any event (here: every present, made-up frames included).
class Counter {
    double start_ = 0;
    uint32_t count_ = 0;
    float value_ = 0;
public:
    void Event(double nowMs) {
        if (start_ <= 0 || nowMs < start_ || nowMs - start_ > 2000) { start_ = nowMs; count_ = 0; return; }
        ++count_;
        if (nowMs - start_ >= 1000) { value_ = static_cast<float>(count_ * 1000.0 / (nowMs - start_)); start_ = nowMs; count_ = 0; }
    }
    float Value(double nowMs) const { return start_ > 0 && nowMs - start_ <= 2000 ? value_ : 0.f; }
};
}  // namespace MyClientFrameGen
