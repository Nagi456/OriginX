#pragma once
#include "PresentPolicy.h"

namespace MyClientPresentation {
// test348: whether pictures go to Windows as with V-Sync on while OBS or Discord is hooked into the game (ToScreen).
// That must never cap the game (author: an FPS limit is no cure). test273 did it at every refresh and held the game to
// 140-162 FPS; ScreenGate now sends fewer pictures than the screen takes, so it should not, and this watches that it does not.
// While the game makes no more than about the screen's rate, one second without it is tried. The game being clearly
// faster then, twice in a row, means it was held: V-Sync presents stay off until the game is started again.
class CaptureVsync {
    static constexpr double WindowMs = 1000, SettleMs = 300, GapMs = 250, AgainMs = 30000;
    static constexpr double Near = 1.15;    // up to this times the screen's rate the game may be held
    static constexpr double Faster = 1.15;  // the game without it, against the game with it
    bool on_ = true, gaveUp_ = false;
    double from_ = -1, last_ = -1, quietUntil_ = 0, held_ = 0, free_ = 0;
    int frames_ = 0, rises_ = 0;
    void Restart(double at) { from_ = at; frames_ = 0; }
public:
    bool On() const { return on_; }
    bool GaveUp() const { return gaveUp_; }
    double HeldFps() const { return held_; }
    double FreeFps() const { return free_; }
    // Every game frame while uncapped with a capture tool hooked. True once, when it gives up.
    bool Frame(double nowMs, double displayHz) {
        if (gaveUp_) return false;
        const bool gap = last_ < 0 || nowMs - last_ > GapMs;   // a loading screen or a stop says nothing about the FPS
        last_ = nowMs;
        if (gap) { Restart(nowMs); return false; }
        if (nowMs < from_) return false;                       // just switched: let it settle
        ++frames_;
        const double span = nowMs - from_;
        if (span < WindowMs) return false;
        const double fps = frames_ * 1000.0 / span;
        Restart(nowMs);
        if (on_) {
            if (nowMs < quietUntil_) return false;
            if (fps > Near * (displayHz > 0 ? displayHz : 144.0)) { rises_ = 0; return false; }
            held_ = fps;
            on_ = false;
        } else {
            free_ = fps;
            if (fps > Faster * held_) {
                if (++rises_ >= 2) return gaveUp_ = true;      // on_ stays false
            } else {
                rises_ = 0;
                quietUntil_ = nowMs + AgainMs;                 // the game is slow by itself
            }
            on_ = true;
        }
        Restart(nowMs + SettleMs);
        return false;
    }
};
}
