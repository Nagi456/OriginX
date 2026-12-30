#pragma once
// test352 (temporary, docs/obs-stops.md): in the half-second stops the game's GPU queue stands still. One frame's work goes down
// that queue in steps; a mark (a fence value) after each tells which step it stands at while the game stays away.
// Pure rules, no D3D: tests/queue_steps.cpp. Not thread-safe: Compositor.cpp holds one lock around both.
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>

namespace MyClientQueueSteps {

enum class Step : uint8_t {
    Game,       // everything the game drew, up to its Present
    Return,     // DXGI's own wait on the queue: Windows still holds the picture to draw into next
    Ours,       // OriginX's copy of the game's picture and the HUD
    Capture,    // OBS's or Discord's copy
    Handover    // the Present itself
};
constexpr int kSteps = 5;

inline const char* Name(Step s) {
    switch (s) {
        case Step::Game: return "the game's own drawing";
        case Step::Return: return "waiting for Windows to give a picture back";
        case Step::Ours: return "OriginX's copy and HUD";
        case Step::Capture: return "OBS's or Discord's copy";
        case Step::Handover: return "handing it to Windows (Present)";
    }
    return "?";
}

struct Open {
    bool any = false;
    Step step = Step::Game;
    uint64_t value = 0;
    double putMs = 0;      // when the mark was put into the queue
    int framesBack = 0;    // game frames put in after it
    int count = 0;         // marks not reached, this one included
};

class Marks {
public:
    static constexpr int kKept = 64;
    // The fence value for the queue; it grows by one with each mark.
    uint64_t Put(Step step, double now) {
        const uint64_t value = ++last_;
        ring_[value % kKept] = {value, step, now};
        return value;
    }
    // The oldest mark the GPU has not reached; `reached` is the fence's completed value.
    Open FirstOpen(uint64_t reached) const {
        Open open;
        const uint64_t oldest = last_ >= kKept ? last_ - kKept + 1 : 1;
        for (uint64_t v = reached + 1 > oldest ? reached + 1 : oldest; v <= last_; ++v) {
            const Mark& m = ring_[v % kKept];
            if (!open.any) { open.any = true; open.step = m.step; open.value = v; open.putMs = m.at; }
            else if (m.step == Step::Game) ++open.framesBack;
            ++open.count;
        }
        return open;
    }

private:
    struct Mark { uint64_t value = 0; Step step = Step::Game; double at = 0; };
    std::array<Mark, kKept> ring_{};
    uint64_t last_ = 0;
};

inline std::string Text(const Open& o, double now) {
    if (!o.any) return "nothing open";
    char text[200];
    std::snprintf(text, sizeof text, "%s, %d frame(s) back, put in %.0f ms before; %d step(s) open", Name(o.step), o.framesBack, now - o.putMs, o.count);
    return text;
}

// Looked at from another thread while the game is away; told once when it is back.
class Stops {
public:
    static constexpr double kLookFromMs = 30;       // a normal frame is over by then
    static constexpr double kShortMs = 45, kHalfMs = 200, kLongMs = 1000;   // over a second is mostly a load: told, not counted

    // `exit`: when the game left its last Present.
    void Look(double exit, double now, const Open& open) {
        if (now - exit < kLookFromMs) return;
        if (exit != exit_) { exit_ = exit; looks_ = 0; }
        if (!looks_++) { first_ = open; firstMs_ = now; }
        last_ = open;
        lastMs_ = now;
    }
    // The game is back `gap` ms after `exit`. Empty when it was no stop or nobody looked.
    std::string Back(double exit, double gap) {
        const int looks = exit == exit_ ? looks_ : 0;
        looks_ = 0;
        if (gap < kShortMs) return {};
        if (gap <= kLongMs) ++(gap >= kHalfMs ? half_ : short_)[!looks ? kSteps + 1 : !first_.any ? kSteps : static_cast<int>(first_.step)];
        if (!looks) return {};
        char ms[32];
        std::snprintf(ms, sizeof ms, "%.0f ms", firstMs_ - exit);
        std::string text = first_.any ? "Queue (test352): stood at " + Text(first_, firstMs_)
                                      : "Queue (test352): nothing open " + std::string(ms) + " after the Present (the game waited for something else)";
        if (looks > 1) {
            std::snprintf(ms, sizeof ms, "%.0f ms", lastMs_ - exit);
            const bool same = first_.any == last_.any && first_.value == last_.value;
            text += same ? "; the same " + std::string(ms) + " after the Present" : "; " + std::string(ms) + " after the Present: " + Text(last_, lastMs_);
        }
        return text + ".";
    }
    std::string Tally() const {
        return "Half-second stops so far by step: " + Counts(half_) + "; short ones (45-200 ms): " + Counts(short_) + ".";
    }

private:
    static std::string Counts(const int* c) {
        static constexpr const char* kNames[] = {"game", "Windows giving back", "OriginX", "capture", "Present", "nothing open", "not seen"};
        std::string text;
        for (int i = 0; i < kSteps + 2; ++i) text += (i ? ", " : "") + std::string(kNames[i]) + " " + std::to_string(c[i]);
        return text;
    }
    double exit_ = -1, firstMs_ = 0, lastMs_ = 0;
    int looks_ = 0;
    Open first_, last_;
    int half_[kSteps + 2]{}, short_[kSteps + 2]{};
};

}  // namespace MyClientQueueSteps
