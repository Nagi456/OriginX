#pragma once
// Has the game left the replay it was in? Its goodbye does not always reach the replay server, and the bar then stayed on the
// home screen (author, 2026-12-30). So the game's own state counts too: in the replay's world, then out of any world.
#include <cstdint>

class ReplayLeave {
    bool in_ = false;
    uint64_t outSince_ = 0;
    bool out_ = false;
public:
    // `showing`: the recording is played or at its end (not: joining). `outOfWorld`: the DLL says so for sure.
    bool Left(bool active, bool showing, bool rewinding, bool inWorld, bool outOfWorld, bool onTitle, uint64_t now) {
        if (!active || !showing || rewinding) { in_ = out_ = false; return false; }   // a jump back connects again on its own
        if (inWorld) in_ = true;
        if (!in_ || !outOfWorld) { out_ = false; return false; }
        if (!out_) { out_ = true; outSince_ = now; }
        return now - outSince_ >= (onTitle ? 700u : 3000u);   // a change of dimension is shorter
    }
};
