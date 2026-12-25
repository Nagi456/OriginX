#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <string_view>
#include <vector>

namespace MyClientFpsBenchmark {

inline constexpr unsigned FormatVersion = 1;
inline constexpr std::string_view MetricDescription =
    "Game-side rendering interval; does not measure GPU execution time or display time.";
inline constexpr std::string_view LowDescription =
    "FPS equivalent of the mean of the slowest ceil(N * fraction) frame intervals.";

enum class State { Unknown, No, Yes };
enum class Context { Unknown, World, Menu, Pause, Loading, OutsideWorld };

struct Conditions {
    State fgOff = State::Unknown;
    State uncapped = State::Unknown;
    State vsyncOff = State::Unknown;
};

inline State Both(State a, State b) noexcept
{
    if (a == State::No || b == State::No) return State::No;
    if (a == State::Unknown || b == State::Unknown) return State::Unknown;
    return State::Yes;
}

// Single producer. Start and Summarize belong outside the draw path; transfer
// the finished run only after the producer has stopped writing it.
struct Run {
    std::vector<int64_t> stamps;
    Context startContext = Context::Unknown;
    Context previousContext = Context::Unknown;
    bool contextChanged = false;
    State worldOnly = State::Unknown;
    State comparable = State::Unknown;
    bool finished = true;
    bool full = false;
    int64_t frequency = 0;
    int64_t duration = 0;

    void Start(int64_t ticksPerSecond, int64_t durationTicks, Context context, Conditions conditions,
               std::size_t capacity = 120000)
    {
        stamps.clear();
        stamps.reserve(capacity);
        limit = capacity;
        frequency = ticksPerSecond;
        duration = durationTicks;
        startContext = previousContext = context;
        contextChanged = full = false;
        worldOnly = comparable = State::Yes;
        Observe(context, conditions);
        finished = frequency <= 0 || duration <= 0 || !capacity;
    }

    // Returns true when the caller should stop sampling this run.
    bool Note(int64_t now, Context context, Conditions conditions) noexcept
    {
        if (finished) return true;
        Observe(context, conditions);
        if (!stamps.empty()) {
            if (now - stamps.front() > duration) return finished = true;
            if (now <= stamps.back()) return false;
        }
        stamps.push_back(now); // Start reserved at least limit entries.
        full = stamps.size() == limit;
        finished = full || now - stamps.front() >= duration;
        return finished;
    }

private:
    std::size_t limit = 0;

    void Observe(Context context, Conditions conditions) noexcept
    {
        contextChanged |= previousContext != context;
        previousContext = context;
        const auto world = context == Context::Unknown ? State::Unknown :
                           context == Context::World ? State::Yes : State::No;
        worldOnly = Both(worldOnly, world);
        comparable = Both(comparable, Both(world, Both(conditions.fgOff, Both(conditions.uncapped, conditions.vsyncOff))));
    }
};

struct Stats {
    std::size_t count = 0;
    double averageFps = 0, low1Fps = 0, low01Fps = 0, minFps = 0, maxFps = 0;
    double medianMs = 0, p99Ms = 0;
};

inline Stats Summarize(const Run& run)
{
    Stats out;
    if (run.stamps.size() < 2 || run.frequency <= 0) return out;
    std::vector<double> sorted;
    sorted.reserve(run.stamps.size() - 1);
    for (std::size_t i = 1; i < run.stamps.size(); ++i)
        sorted.push_back((run.stamps[i] - run.stamps[i - 1]) * (1000.0 / run.frequency));
    std::sort(sorted.begin(), sorted.end());
    const auto n = sorted.size();
    const auto fps = [&](auto first, auto last) {
        return 1000.0 * (last - first) / std::accumulate(first, last, 0.0);
    };
    const auto slow = [&](std::size_t divisor) {
        const auto count = (n - 1) / divisor + 1;
        return fps(sorted.end() - count, sorted.end());
    };
    out.count = n;
    out.averageFps = fps(sorted.begin(), sorted.end());
    out.low1Fps = slow(100);
    out.low01Fps = slow(1000);
    out.minFps = 1000.0 / sorted.back();
    out.maxFps = 1000.0 / sorted.front();
    out.medianMs = (sorted[(n - 1) / 2] + sorted[n / 2]) / 2;
    out.p99Ms = sorted[n - (n / 100) - 1]; // nearest rank
    return out;
}

} // namespace MyClientFpsBenchmark
