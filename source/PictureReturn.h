#pragma once
// test361: is the swap chain's next picture back from Windows? A swap chain has a few pictures that go round: before one is
// drawn into again, dxgi.dll puts a Wait for it into the game's GPU queue, and everything the game draws afterwards stands
// behind that Wait. With OBS Windows gave it back about 60 ms late at every minute change, and the game stood still that long
// (docs/obs-stops.md). The game draws into copies, so it need not wait: OriginX looks first, leaves the picture out while the
// next one is not back, and the game goes on.
// dxgi.dll waits for a value that is one higher with each picture; the gate is only used after it was right many times in a
// row, and never holds a picture for good. Pure rules, no D3D: tests/picture_return.cpp. Not thread-safe: Compositor.cpp locks.
#include <cstdint>

namespace MyClientPictureReturn {

// Which of the game's frames look first. Above the screen's rate (`uncapped`), and behind another window, where OriginX holds the
// game to the screen's rate itself (test366: the stops of ~480 ms were still there). Not in front at the screen's rate: with
// V-Sync the next picture is always still on its way, and that is what holds the game. Frame Generation's presenter looks itself.
constexpr bool LooksFirst(bool uncapped, bool behindAnotherWindow, bool generating) {
    return uncapped || (behindAnotherWindow && !generating);
}

struct Hold {
    int frames = 0;        // game frames left out while Windows kept the picture; 0 = nothing was held
    double ms = 0;
    bool gaveUp = false;   // it never came: sent out as before
};

class Gate {
public:
    static constexpr int kTrust = 16;            // right values in a row
    static constexpr double kMostMs = 1000;
    static constexpr int kMostGiveUps = 3;       // on one swap chain

    // dxgi.dll put a Wait for the picture into the queue (more than once for one picture, with the same value).
    void Waited(uint64_t value) {
        if (seen_ ? value != value_ : !(known_ && value == next_)) right_ = 0;
        else if (!seen_) ++right_;
        seen_ = true;
        value_ = value;
    }
    void Presented() {
        known_ = seen_;
        if (!seen_) right_ = 0;
        next_ = value_ + 1;
        holding_ = {};
        seen_ = false;
    }
    bool Trusted() const { return known_ && right_ >= kTrust && gaveUp_ < kMostGiveUps; }
    uint64_t Next() const { return next_; }
    // May the next picture be drawn into now? `reached` is the fence's value.
    bool Free(uint64_t reached, double now) {
        if (!Trusted()) { holding_ = {}; return true; }
        if (reached >= next_) { End(now, false); return true; }
        if (!holding_.frames) since_ = now;
        else if (now - since_ >= kMostMs) {
            ++gaveUp_;
            right_ = 0;
            End(now, true);
            return true;
        }
        ++holding_.frames;
        return false;
    }
    double Held(double now) const { return holding_.frames ? now - since_ : 0; }
    // The hold that just ended, once.
    Hold TakeHold() { const Hold h = done_; done_ = {}; return h; }

private:
    void End(double now, bool gaveUp) {
        if (!holding_.frames) return;
        done_ = {holding_.frames, now - since_, gaveUp};
        holding_ = {};
    }
    bool seen_ = false, known_ = false;   // a wait since the last Present; the last Present's value is known
    uint64_t value_ = 0, next_ = 0;
    int right_ = 0, gaveUp_ = 0;
    double since_ = 0;
    Hold holding_, done_;
};

}  // namespace MyClientPictureReturn
