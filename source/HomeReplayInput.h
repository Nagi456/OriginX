#pragma once
// The home screen's Replays button and the mouse. The mouse hook's thread (MouseHookThread.h) tells of presses, the drawing loop
// says where the button is and takes the clicks: a click shorter than a pass of that loop (16 ms) is not lost.
#include <atomic>
#include <cstdint>

struct HomeReplayInput {
    // The hook's thread.
    void Event(bool pressed, bool inside) {
        if (pressed) down_ = inside;
        else if (down_.exchange(false) && inside) pending_ = true;
    }
    // The drawing loop.
    bool Take() { return pending_.exchange(false); }
    bool Waiting() const { return pending_; }
    void Reset() { down_ = false; pending_ = false; }

    // How near the button the hook is wanted: a fast hand crosses less than this in a pass of the loop.
    static constexpr long kNear = 150;
    void Place(long left, long top, long right, long bottom) {
        const auto part = [](long v) { return static_cast<uint64_t>(static_cast<uint16_t>(static_cast<int16_t>(v < -32768 ? -32768 : v > 32767 ? 32767 : v))); };
        place_ = part(left) | part(top) << 16 | part(right) << 32 | part(bottom) << 48;   // in one piece: never half of an old place
    }
    bool Inside(long x, long y) const { return Within(x, y, 0); }
    bool Near(long x, long y) const { return Within(x, y, kNear); }

private:
    bool Within(long x, long y, long around) const {
        const uint64_t place = place_;
        const auto part = [&](int at) { return static_cast<long>(static_cast<int16_t>(static_cast<uint16_t>(place >> at))); };
        const long left = part(0), top = part(16), right = part(32), bottom = part(48);
        return left < right && top < bottom && x >= left - around && x < right + around && y >= top - around && y < bottom + around;
    }
    std::atomic<bool> down_{false}, pending_{false};
    std::atomic<uint64_t> place_{0};
};
