#pragma once
// test348 (temporary, instead of test342's record): did the whole screen stand still while the game was away, or only the game?
// Windows counts the screen's refreshes and the pictures of the desktop it has drawn (DwmGetCompositionTimingInfo). The
// watchdog thread notes both every 0.1 s; a stop's log line gets the steps around it. Pure code: tests/screen_watch.cpp.
#include <cstdint>
#include <cstdio>
#include <string>

namespace MyClientScreenWatch {

class Watch {
    struct Note { double ms; uint64_t refreshes, pictures; };
    static constexpr int kKept = 32;   // 3 s
    Note notes_[kKept]{};
    int count_ = 0;                    // ever added
    const Note& At(int n) const { return notes_[n % kKept]; }
public:
    void Add(double ms, uint64_t refreshes, uint64_t pictures) { notes_[count_++ % kKept] = {ms, refreshes, pictures}; }
    // The steps from the last note before `from` (the game's last Present) to the first one after `to`.
    std::string Text(double from, double to) const
    {
        const int oldest = count_ > kKept ? count_ - kKept : 0;
        int first = -1;
        for (int n = oldest; n < count_ && At(n).ms <= from; ++n) first = n;
        if (first < 0 || first + 1 >= count_) return " Screen (test348): no numbers.";
        std::string refreshes, pictures;
        const auto step = [](uint64_t before, uint64_t now) { return now < before ? std::string(" ?") : " " + std::to_string(now - before); };
        for (int n = first + 1, steps = 0; n < count_ && steps < 12; ++n, ++steps) {
            refreshes += step(At(n - 1).refreshes, At(n).refreshes);
            pictures += step(At(n - 1).pictures, At(n).pictures);
            if (At(n).ms >= to) break;
        }
        char start[40];
        std::snprintf(start, sizeof start, "%.0f", At(first).ms - from);
        return " Screen (test348): from " + std::string(start) + " ms, refreshes" + refreshes + ", desktop drawn" + pictures + ".";
    }
};
}  // namespace MyClientScreenWatch
