#pragma once
// Diagnostics (2026-12-09: with test222 the author still saw the toast bar stutter on the Modules page). While a
// toast bar moves with the menu open, every overlay paint is counted by kind with how long it took; when the bar is
// gone, one line says how many whole frames were drawn in between and why (logs\hud-toast.log).
#include <algorithm>
#include <cstdio>
#include <string>

namespace ToastPaintStats {

enum class Kind {
    ToastOnly,     // only the toasts' rows drawn again
    FullAsked,     // a whole frame asked for: input, a module switched
    FullRefused,   // toast-only asked for, but the conditions for it did not hold
    FullOther,     // the loop's timed or state frame, a sliding switch, or another repaint
};

struct Stats {
    int count[4]{};
    double totalMs[4]{}, maxMs[4]{};
    double firstStart = -1, lastEnd = -1, longestGap = 0;
    std::string firstRefusal;

    // One paint, from start to end (ms). Returns the line to log when a watched stretch has just ended, else "".
    std::string Note(bool watching, Kind kind, double start, double end, const std::string& refusal)
    {
        if (watching)
        {
            const int k = static_cast<int>(kind);
            const double ms = end - start;
            count[k]++;
            totalMs[k] += ms;
            maxMs[k] = std::max(maxMs[k], ms);
            if (firstStart < 0) firstStart = start;
            if (lastEnd >= 0) longestGap = std::max(longestGap, start - lastEnd);
            lastEnd = end;
            if (kind == Kind::FullRefused && firstRefusal.empty()) firstRefusal = refusal;
            return {};
        }
        if (firstStart < 0) return {};
        auto part = [this](const char* name, Kind kind) {
            const int k = static_cast<int>(kind);
            char text[128];
            std::snprintf(text, sizeof text, "%s %d (avg %.1f, max %.1f ms", name, count[k], count[k] ? totalMs[k] / count[k] : 0.0, maxMs[k]);
            return std::string(text);
        };
        char tail[96];
        std::snprintf(tail, sizeof tail, "; longest gap %.1f ms, over %.0f ms", longestGap, lastEnd - firstStart);
        const std::string line = "Toast frames with the menu open: " + part("toast-only", Kind::ToastOnly) + "), " +
                                 part("full asked", Kind::FullAsked) + "), " + part("full refused", Kind::FullRefused) +
                                 (firstRefusal.empty() ? std::string(")") : "; first: " + firstRefusal + ")") + ", " +
                                 part("full other", Kind::FullOther) + ")" + tail;
        *this = Stats{};
        return line;
    }
};

}   // namespace ToastPaintStats
