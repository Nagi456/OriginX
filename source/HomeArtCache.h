#pragma once
// The home screen's still layers made ahead of time, and the clock of its opening animation.
//
// 2026-12-09 author report: the first G of a session showed the game's dark pause screen for a moment. Building the
// layers (HomeArt::BuildLayers + BuildPlates) takes ~0.1 s at 1080p, and the first menu frame waited for it while the
// pause screen the menu's focus change opens was already on screen. The HUD now asks for them (Prepare) while the
// menu is closed; a worker thread makes them and the first open only picks them up.
#include "HomeArt.h"

#include <atomic>
#include <cstdint>
#include <thread>
#include <utility>

namespace HomeArt {

// Same window, scale, centre and accent: the same veil, beacon and beam (the hovered button aside).
inline bool SameBase(const Params& a, const Params& b)
{
    return a.w == b.w && a.h == b.h && a.s == b.s && a.cx == b.cx && a.cy == b.cy && a.accent == b.accent;
}

class LayerCache
{
public:
    LayerCache() = default;
    LayerCache(const LayerCache&) = delete;
    LayerCache& operator=(const LayerCache&) = delete;
    ~LayerCache()
    {
        if (worker_.joinable()) worker_.join();
    }

    // Starts making the layers for `p` (buttons with nothing hovered) on a worker thread, unless they are already
    // made or being made. While a worker for another window is still running nothing starts; the next call tries.
    void Prepare(const Params& p)
    {
        if (haveCurrent_ && SameBase(currentKey_, p)) return;
        if (haveReady_ && SameBase(readyKey_, p)) return;
        if (worker_.joinable())
        {
            if (!done_.load()) return;
            worker_.join();
        }
        readyKey_ = p;
        readyKey_.hover = -1;
        haveReady_ = true;
        done_.store(false);
        worker_ = std::thread([this, key = readyKey_]() {
            Layers made;
            BuildLayers(made, key);
            BuildPlates(made, key);
            ready_ = std::move(made);
            done_.store(true);
        });
    }

    // The layers for `p`, its hovered button included. Takes the worker's when they are for this window (waiting
    // for it if it is still at work, never longer than making them again), else makes them now. `changed`: they are
    // not the ones the last call returned (the caller redraws every column).
    Layers& Get(const Params& p, bool& changed)
    {
        changed = false;
        if (haveReady_ && SameBase(readyKey_, p))
        {
            if (worker_.joinable()) worker_.join();
            current_ = std::move(ready_);
            ready_ = Layers{};
            currentKey_ = readyKey_;
            haveCurrent_ = true;
            haveReady_ = false;
            changed = true;
        }
        if (!haveCurrent_ || !SameBase(currentKey_, p))
        {
            BuildLayers(current_, p);
            currentKey_ = p;
            currentKey_.hover = -2;   // the buttons are made below
            haveCurrent_ = true;
            changed = true;
        }
        if (currentKey_.hover != p.hover || current_.plates.size() != current_.under.size())
        {
            BuildPlates(current_, p);
            currentKey_.hover = p.hover;
            changed = true;
        }
        return current_;
    }

private:
    Layers current_, ready_;          // current_: the main thread's; ready_: the worker's until joined
    Params currentKey_{}, readyKey_{};
    bool haveCurrent_ = false, haveReady_ = false;
    std::thread worker_;
    std::atomic<bool> done_{true};
};

// Seconds since the home screen's animation started. It starts again after Restart() (each G open) or when the
// home screen was not drawn for over 300 ms (back to it from another page). `first`: this call started it.
struct AnimClock
{
    uint64_t start = 0, last = 0;
    bool restart = true;

    void Restart() { restart = true; }

    float Seconds(uint64_t now, bool& first)
    {
        first = restart || now - last > 300;
        if (first) start = now;
        restart = false;
        last = now;
        return (now - start) / 1000.0f;
    }
};

}  // namespace HomeArt
