// The replay bar and the mouse. With the free camera the mouse looks around, so the bar gets it on request: a short
// press of left Alt keeps the cursor until the next one, holding Alt lends it for as long as it is held.
// No Windows here (tests/replay_mouse.cpp).
#pragma once
#include <algorithm>
#include <cstdint>

namespace ReplayMouse
{
class Latch
{
public:
    static constexpr uint64_t kPressMs = 350;   // longer = held

    // Every HUD tick. usable: the bar is on the screen and the game in front. True = the bar has the mouse.
    bool Tick(bool usable, bool alt, uint64_t now)
    {
        if (!usable) { pressed_ = false; used_ = alt; return false; }   // Alt+Tab: that Alt is not for the bar
        if (!alt) used_ = false;
        if (alt && !used_ && !pressed_) { pressed_ = true; since_ = now; }
        else if (!alt && pressed_)
        {
            pressed_ = false;
            on_ = !on_ && now - since_ <= kPressMs;
        }
        return on_ || pressed_;
    }
    // Back to the camera: a click beside the bar, or a key that is for the game.
    void Release() { on_ = false; used_ = used_ || pressed_; pressed_ = false; }

private:
    bool on_ = false, pressed_ = false, used_ = false;
    uint64_t since_ = 0;
};

// The time under x on the progress line from left to right.
inline uint64_t TrackMs(int x, int left, int right, uint64_t lengthMs)
{
    if (right <= left) return 0;
    return static_cast<uint64_t>(static_cast<double>(std::clamp(x, left, right) - left) / (right - left) * static_cast<double>(lengthMs));
}
}
