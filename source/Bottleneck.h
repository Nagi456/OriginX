#pragma once
// test327 (temporary, remove after optimization phase 2): what limits the FPS, logged every 10 s.
// The DLL collects raw numbers cheaply on the game's threads (relaxed atomics) and an OriginX thread turns them into
// two lines with the functions here. Windows-free so it is tested on the host (tests/bottleneck.cpp).
// Design: docs/superpowers/specs/2026-12-21-optimization-phase1-measure-design.md
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace MyClientBottleneck {

inline constexpr double BusyPercent = 90.0;   // "this one limits the FPS" (the spec's own guess, tune in phase 2)

// Game frame times of one 10 s window. A frame of `ms` goes in bin ms / BinMs; 100 ms and longer in the last bin.
struct FrameHistogram {
    static constexpr int Bins = 1000;
    static constexpr double BinMs = 0.1;
    std::atomic<uint32_t> bins[Bins]{};
    std::atomic<uint64_t> longestNs{0};
    struct Snapshot { std::array<uint32_t, Bins> bins{}; uint64_t longestNs = 0; };

    void Note(uint64_t frameNs) {
        const double ms = frameNs / 1e6;
        const int bin = ms >= Bins * BinMs ? Bins - 1 : static_cast<int>(ms / BinMs);
        bins[bin].fetch_add(1, std::memory_order_relaxed);
        uint64_t longest = longestNs.load(std::memory_order_relaxed);
        while (frameNs > longest && !longestNs.compare_exchange_weak(longest, frameNs, std::memory_order_relaxed)) {}
    }
    Snapshot Take() {
        Snapshot out;
        for (int i = 0; i < Bins; i++) out.bins[i] = bins[i].exchange(0, std::memory_order_relaxed);
        out.longestNs = longestNs.exchange(0, std::memory_order_relaxed);
        return out;
    }
};

struct FrameStats { uint32_t frames = 0; double averageFps = 0, low1Fps = 0, longestMs = 0; };

// Each frame counts as its bin's middle, except the last bin: the longest frame (at least 100 ms).
// 1 % low = average FPS of the slowest (n-1)/100+1 frames.
inline FrameStats Summarize(const FrameHistogram::Snapshot& snap) {
    FrameStats out;
    out.longestMs = snap.longestNs / 1e6;
    const double lastMs = std::max(out.longestMs, FrameHistogram::Bins * FrameHistogram::BinMs);
    const auto valueMs = [&](int bin) {
        return bin == FrameHistogram::Bins - 1 ? lastMs : (bin + 0.5) * FrameHistogram::BinMs;
    };
    uint64_t n = 0;
    double sumMs = 0;
    for (int i = 0; i < FrameHistogram::Bins; i++) { n += snap.bins[i]; sumMs += snap.bins[i] * valueMs(i); }
    out.frames = static_cast<uint32_t>(n);
    if (!n || sumMs <= 0) return out;
    out.averageFps = 1000.0 * n / sumMs;
    uint64_t want = (n - 1) / 100 + 1, taken = 0;
    double slowMs = 0;
    for (int i = FrameHistogram::Bins - 1; i >= 0 && taken < want; i--) {
        const uint64_t use = std::min<uint64_t>(snap.bins[i], want - taken);
        taken += use;
        slowMs += use * valueMs(i);
    }
    out.low1Fps = slowMs > 0 ? 1000.0 * taken / slowMs : 0;
    return out;
}

struct ThreadTime { uint32_t id = 0; std::string name; uint64_t cpu100ns = 0; };
struct ThreadUse { uint32_t id = 0; std::string name; double percent = 0; bool frame = false, tick = false; };

// CPU use of each thread since the last sample. Threads not seen last time (or whose counter went back: an id
// reused by a new thread) are skipped, so a new thread never shows its whole life as one window.
inline std::vector<ThreadUse> Deltas(const std::map<uint32_t, uint64_t>& before, const std::vector<ThreadTime>& now,
                                     double seconds, uint32_t frameId, uint32_t tickId) {
    std::vector<ThreadUse> out;
    if (seconds <= 0) return out;
    for (const auto& t : now) {
        const auto it = before.find(t.id);
        if (it == before.end() || t.cpu100ns < it->second) continue;
        ThreadUse use;
        use.id = t.id;
        use.name = t.name;
        use.percent = (t.cpu100ns - it->second) / 1e7 / seconds * 100.0;
        use.frame = frameId && t.id == frameId;
        use.tick = tickId && t.id == tickId;
        out.push_back(use);
    }
    return out;
}

// The busiest `top`, then the frame and tick threads if they were not among them.
inline std::vector<ThreadUse> Pick(std::vector<ThreadUse> all, std::size_t top = 4) {
    std::stable_sort(all.begin(), all.end(), [](const ThreadUse& a, const ThreadUse& b) { return a.percent > b.percent; });
    std::vector<ThreadUse> out(all.begin(), all.begin() + std::min(top, all.size()));
    for (const bool frame : {true, false})
        for (const auto& t : all)
            if ((frame ? t.frame : t.tick) &&
                std::none_of(out.begin(), out.end(), [&](const ThreadUse& o) { return o.id == t.id; }))
                out.push_back(t);
    return out;
}

inline std::string ThreadLabel(const ThreadUse& t) {
    return t.name.empty() ? "#" + std::to_string(t.id) : t.name;
}

inline std::string Verdict(std::optional<double> gpuPercent, const std::vector<ThreadUse>& threads) {
    if (gpuPercent && *gpuPercent >= BusyPercent) return "GPU";
    for (const auto& t : threads)
        if (t.frame && t.percent >= BusyPercent) return "frame thread";
    const ThreadUse* busiest = nullptr;
    for (const auto& t : threads)
        if (!t.frame && t.percent >= BusyPercent && (!busiest || t.percent > busiest->percent)) busiest = &t;
    if (busiest) return ThreadLabel(*busiest) + " thread";
    return "waiting";
}

// Milliseconds per second spent in each part (gameFrame and levelTick include the game's own functions).
struct PerSecond { double gameFrame = 0, ui = 0, levelTick = 0, originxTick = 0, originxPresent = 0; };

inline std::string FormatBottleneck(const std::string& verdict, const FrameStats& frames, std::optional<double> gpu,
                                    const std::vector<ThreadUse>& threads, const PerSecond& per) {
    char part[200];
    std::string out = "Bottleneck (test327, 10 s): " + verdict;
    std::snprintf(part, sizeof part, "; fps %.0f, 1%% low %.0f, longest %.1f ms; ", frames.averageFps, frames.low1Fps, frames.longestMs);
    out += part;
    if (gpu) { std::snprintf(part, sizeof part, "gpu %.0f%%", *gpu); out += part; }
    else out += "gpu unknown";
    out += "; threads";
    for (const auto& t : threads) {
        std::snprintf(part, sizeof part, " %s%s %.0f%%,", ThreadLabel(t).c_str(),
                      t.frame ? "[frame]" : t.tick ? "[tick]" : "", t.percent);
        out += part;
    }
    if (!threads.empty()) out.pop_back();
    std::snprintf(part, sizeof part, "; ms per second: gameFrame %.1f, ui %.1f, levelTick %.1f, originxTick %.1f, originxPresent %.1f",
                  per.gameFrame, per.ui, per.levelTick, per.originxTick, per.originxPresent);
    out += part;
    return out;
}

// OriginX's world tick (MyClientData.cpp Sample) split into parts.
enum TickPart : int { LockWait, Players, Scoreboard, Hitbox, Map, Party, Clock, Skin, Capes, Inventory, Other, TickPartCount };
inline constexpr const char* kTickPartNames[TickPartCount] = {"lockWait", "players", "scoreboard", "hitbox", "map", "party",
                                                              "clock", "skin", "capes", "inventory", "other"};

struct TickParts {
    std::atomic<uint64_t> ns[TickPartCount]{};
    std::atomic<uint64_t> calls{0}, totalNs{0}, longestNs{0}, boxes{0};
    std::atomic<const char*> lockHolder{nullptr};   // who held the lock when a call waited over 1 ms (string literal)
    struct Snapshot { uint64_t ns[TickPartCount]{}; uint64_t calls = 0, totalNs = 0, longestNs = 0, boxes = 0; const char* lockHolder = nullptr; };

    void Add(TickPart part, uint64_t ns_) { ns[part].fetch_add(ns_, std::memory_order_relaxed); }
    void EndCall(uint64_t callNs) {
        calls.fetch_add(1, std::memory_order_relaxed);
        totalNs.fetch_add(callNs, std::memory_order_relaxed);
        uint64_t longest = longestNs.load(std::memory_order_relaxed);
        while (callNs > longest && !longestNs.compare_exchange_weak(longest, callNs, std::memory_order_relaxed)) {}
    }
    Snapshot Take() {
        Snapshot out;
        for (int i = 0; i < TickPartCount; i++) out.ns[i] = ns[i].exchange(0, std::memory_order_relaxed);
        out.calls = calls.exchange(0, std::memory_order_relaxed);
        out.totalNs = totalNs.exchange(0, std::memory_order_relaxed);
        out.longestNs = longestNs.exchange(0, std::memory_order_relaxed);
        out.boxes = boxes.exchange(0, std::memory_order_relaxed);
        out.lockHolder = lockHolder.exchange(nullptr, std::memory_order_relaxed);
        return out;
    }
};

// Totals over the window (not per second), so one slow call stays visible.
inline std::string FormatTickParts(const TickParts::Snapshot& s, double /*seconds*/) {
    char part[160];
    std::snprintf(part, sizeof part, "Tick parts (test327, 10 s): %llu calls, %.1f ms, longest %.1f ms;",
                  static_cast<unsigned long long>(s.calls), s.totalNs / 1e6, s.longestNs / 1e6);
    std::string out = part;
    for (int i = 0; i < TickPartCount; i++) {
        std::snprintf(part, sizeof part, " %s %.1f ms", kTickPartNames[i], s.ns[i] / 1e6);
        out += part;
        if (i == LockWait && s.lockHolder) { out += " (held by "; out += s.lockHolder; out += ")"; }
        if (i == Hitbox) {
            std::snprintf(part, sizeof part, " (%llu boxes)", static_cast<unsigned long long>(s.boxes));
            out += part;
        }
        if (i + 1 < TickPartCount) out += ",";
    }
    return out;
}

// A "GPU Engine" counter instance ("pid_<pid>_luid_..._eng_<n>_engtype_3D") that is this process's 3D engine.
inline bool Own3dEngine(const std::string& instance, uint32_t pid) {
    const std::string own = "pid_" + std::to_string(pid) + "_";
    const std::string tail = "engtype_3D";
    return instance.rfind(own, 0) == 0 && instance.size() >= tail.size() &&
           instance.compare(instance.size() - tail.size(), tail.size(), tail) == 0;
}

inline std::atomic<uint32_t> frameThread{0}, tickThread{0};   // threads running renderCurrentFrame / the world tick
inline std::atomic<const void*> frameFunction{nullptr};   // the game's renderCurrentFrame (test366, FrameSampler.cpp)
inline TickParts tickParts;

}  // namespace MyClientBottleneck
