#pragma once
// Replay editor timeline (2026-12-01, docs/superpowers/specs/2026-12-01-replay-editor-timeline-design.md): the
// recording on layer 1 as clips that Split cuts and Delete removes, the parts an export joins, the zoomable view, and
// the <recording>.edit.json file. Plain C++17, tested by tests/replay_edit.cpp.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>
#include "ReplayExport.h"

namespace MyClientReplayEdit {

constexpr uint64_t MinClipMs = 100;   // Split refuses a piece shorter than this

// recording milliseconds (from < to), speed in percent, and the Look: FOV in degrees (0 = the game's), time of day in
// game ticks (-1 = as recorded), hide the game's HUD
struct Clip { uint64_t from = 0, to = 0; int speedPct = 100; int fov = 0; int timeOfDay = -1; bool hideHud = false; };

constexpr int kSpeeds[] = {25, 50, 100, 200, 400};
inline bool SpeedChoice(int pct) { for (int s : kSpeeds) if (s == pct) return true; return false; }
constexpr int kFovs[] = {0, 30, 50, 70, 90, 110};
inline bool FovChoice(int fov) { for (int f : kFovs) if (f == fov) return true; return false; }
constexpr int kTimes[] = {-1, 1000, 6000, 12000, 18000};   // recorded, morning, noon, sunset, night
inline bool TimeChoice(int t) { for (int x : kTimes) if (x == t) return true; return false; }

// An Effect item (layer 3): colour 0 normal / 1 black and white / 2 sepia, brightness -40..40, saturation 0..200 and
// vignette 0..100 in percent.
struct Effect { uint64_t from = 0, to = 0; int color = 0, brightness = 0, saturation = 100, vignette = 0; };
constexpr int kBrightness[] = {-40, -20, 0, 20, 40};
constexpr int kSaturation[] = {0, 50, 100, 150, 200};
constexpr int kVignette[] = {0, 50, 100};
template <size_t N> bool OneOf(const int (&list)[N], int v) { for (int x : list) if (x == v) return true; return false; }
constexpr uint64_t NewEffectMs = 5000;

struct Timeline {
    uint64_t lengthMs = 0;
    std::vector<Clip> clips;   // in time order, never overlapping
    std::vector<Effect> effects;   // in the order added; the first one under a time counts
    int EffectAt(uint64_t t) const {
        for (size_t i = 0; i < effects.size(); ++i) if (t >= effects[i].from && t < effects[i].to) return static_cast<int>(i);
        return -1;
    }
    // A new effect from t for 5 s (or to the end); -1 when under MinClipMs would be left.
    int AddEffect(uint64_t t) {
        if (t >= lengthMs || lengthMs - t < MinClipMs) return -1;
        effects.push_back(Effect{t, std::min(lengthMs, t + NewEffectMs)});
        return static_cast<int>(effects.size()) - 1;
    }
    bool RemoveEffect(int i) {
        if (i < 0 || i >= static_cast<int>(effects.size())) return false;
        effects.erase(effects.begin() + i);
        return true;
    }

    static Timeline Whole(uint64_t length) {
        Timeline t; t.lengthMs = length;
        if (length) t.clips.push_back({0, length});
        return t;
    }
    // The clip at recording time t (-1 in a gap).
    int ClipAt(uint64_t t) const {
        for (size_t i = 0; i < clips.size(); ++i) if (t >= clips[i].from && t < clips[i].to) return static_cast<int>(i);
        return -1;
    }
    // Cuts the clip under t in two; false on a gap or when a piece would be shorter than MinClipMs.
    bool Split(uint64_t t) {
        const int i = ClipAt(t);
        if (i < 0) return false;
        const Clip c = clips[i];
        if (t - c.from < MinClipMs || c.to - t < MinClipMs) return false;
        clips[i].to = t;
        Clip after = c; after.from = t;
        clips.insert(clips.begin() + i + 1, after);
        return true;
    }
    bool Remove(int i) {
        if (i < 0 || i >= static_cast<int>(clips.size())) return false;
        clips.erase(clips.begin() + i);
        return true;
    }
    // The video's length: each clip's time divided by its speed.
    uint64_t VideoMs() const {
        double n = 0; for (const auto& c : clips) n += static_cast<double>(c.to - c.from) * 100.0 / c.speedPct;
        return static_cast<uint64_t>(n + 0.5);
    }
    uint64_t KeptMs() const { uint64_t n = 0; for (const auto& c : clips) n += c.to - c.from; return n; }
    // Where playing should go from t: t itself inside a clip, else the next clip's start (lengthMs when none is left).
    uint64_t NextPlayable(uint64_t t) const {
        for (const auto& c : clips) { if (t < c.from) return c.from; if (t < c.to) return t; }
        return lengthMs;
    }
    // Keeps only sane clips (sorted, inside the length, at least 1 ms, not overlapping).
    void Clean() {
        std::vector<Clip> out;
        std::sort(clips.begin(), clips.end(), [](const Clip& a, const Clip& b) { return a.from < b.from; });
        for (Clip c : clips) {
            c.to = std::min(c.to, lengthMs);
            if (!out.empty()) c.from = std::max(c.from, out.back().to);
            if (!SpeedChoice(c.speedPct)) c.speedPct = 100;
            if (!FovChoice(c.fov)) c.fov = 0;
            if (!TimeChoice(c.timeOfDay)) c.timeOfDay = -1;
            if (c.to > c.from) out.push_back(c);
        }
        clips = std::move(out);
        std::vector<Effect> fx;
        for (Effect e : effects) {
            e.to = std::min(e.to, lengthMs);
            if (e.color < 0 || e.color > 2) e.color = 0;
            if (!OneOf(kBrightness, e.brightness)) e.brightness = 0;
            if (!OneOf(kSaturation, e.saturation)) e.saturation = 100;
            if (!OneOf(kVignette, e.vignette)) e.vignette = 0;
            if (e.to > e.from) fx.push_back(e);
        }
        effects = std::move(fx);
    }
};

// The export over the kept clips: one Plan per clip, frames numbered on through all of them.
struct JoinedPlan {
    std::vector<MyClientReplayExport::Plan> parts;
    static JoinedPlan From(const Timeline& t, int fps) {
        JoinedPlan j;
        for (const auto& c : t.clips) { MyClientReplayExport::Plan p{c.from, c.to, fps, c.speedPct / 100.0}; if (p.FrameCount()) j.parts.push_back(p); }
        return j;
    }
    uint32_t Total() const { uint32_t n = 0; for (const auto& p : parts) n += p.FrameCount(); return n; }
    // Which part frame n is in and its number inside it; false past the end.
    bool Locate(uint32_t frame, size_t& part, uint32_t& inPart) const {
        for (size_t i = 0; i < parts.size(); ++i) {
            const uint32_t n = parts[i].FrameCount();
            if (frame < n) { part = i; inPart = frame; return true; }
            frame -= n;
        }
        return false;
    }
};

// The timeline's visible window: spanMs of recording time from fromMs across `width` pixels starting at `left`.
struct View {
    uint64_t fromMs = 0, spanMs = 0;
    int left = 0, width = 1;
    int X(uint64_t t) const {
        if (!spanMs) return left;
        return left + static_cast<int>((static_cast<double>(t) - static_cast<double>(fromMs)) / spanMs * width);
    }
    uint64_t T(int x, uint64_t length) const {
        const double t = static_cast<double>(fromMs) + static_cast<double>(x - left) / std::max(1, width) * spanMs;
        return static_cast<uint64_t>(std::clamp(t, 0.0, static_cast<double>(length)));
    }
    // zoom 0 shows everything, 1 shows 10 s; the window keeps `anchorMs` where it is on screen.
    static View Zoomed(double zoom, uint64_t anchorMs, int anchorX, uint64_t length, int left, int width) {
        View v; v.left = left; v.width = std::max(1, width);
        if (!length) return v;
        const double full = static_cast<double>(length), shortest = std::min(full, 10000.0);
        zoom = std::clamp(zoom, 0.0, 1.0);
        v.spanMs = static_cast<uint64_t>(std::llround(full * std::pow(shortest / full, zoom)));
        const double before = static_cast<double>(anchorX - left) / v.width * v.spanMs;
        const double from = std::clamp(static_cast<double>(anchorMs) - before, 0.0, full - v.spanMs);
        v.fromMs = static_cast<uint64_t>(std::llround(from));
        return v;
    }
};

// <recording>.edit.json: {"version":1,"length":N,"clips":[[from,to,speed,fov,time,hide],...]} (missing values: the defaults)
inline std::filesystem::path EditPath(const std::filesystem::path& recording) {
    std::filesystem::path p = recording; p += ".edit.json"; return p;
}
inline std::string Serialize(const Timeline& t) {
    std::string s = "{\"version\":1,\"length\":" + std::to_string(t.lengthMs) + ",\"clips\":[";
    for (size_t i = 0; i < t.clips.size(); ++i)
        s += (i ? "," : "") + std::string("[") + std::to_string(t.clips[i].from) + "," + std::to_string(t.clips[i].to) + "," + std::to_string(t.clips[i].speedPct) + "," +
             std::to_string(t.clips[i].fov) + "," + std::to_string(t.clips[i].timeOfDay) + "," + (t.clips[i].hideHud ? "1" : "0") + "]";
    s += "],\"effects\":[";
    for (size_t i = 0; i < t.effects.size(); ++i) {
        const Effect& e = t.effects[i];
        s += (i ? "," : "") + std::string("[") + std::to_string(e.from) + "," + std::to_string(e.to) + "," + std::to_string(e.color) + "," +
             std::to_string(e.brightness) + "," + std::to_string(e.saturation) + "," + std::to_string(e.vignette) + "]";
    }
    return s + "]}\n";
}
// False on anything not written by Serialize (the caller then starts from the whole recording).
inline bool Parse(const std::string& text, uint64_t length, Timeline& out) {
    const size_t c = text.find("\"clips\"");
    if (text.find("\"version\":1") == std::string::npos || c == std::string::npos) return false;
    Timeline t; t.lengthMs = length;
    size_t at = text.find('[', c);
    if (at == std::string::npos) return false;
    ++at;
    while (true) {
        const size_t open = text.find('[', at), close = text.find(']', at);
        if (close == std::string::npos) return false;
        if (open == std::string::npos || close < open) break;   // the list's own ']'
        unsigned long long a = 0, b = 0;
        int speed = 100, fov = 0, time = -1, hide = 0;
        const int n = std::sscanf(text.c_str() + open, "[%llu,%llu,%d,%d,%d,%d", &a, &b, &speed, &fov, &time, &hide);
        if (n < 2) return false;
        if (n < 3) speed = 100;
        if (n < 4) fov = 0;
        if (n < 5) time = -1;
        if (n < 6) hide = 0;
        t.clips.push_back({a, b, speed, fov, time, hide == 1});
        at = text.find(']', open) + 1;
    }
    // effects (optional): the same list shape
    const size_t f = text.find("\"effects\"");
    if (f != std::string::npos && (at = text.find('[', f)) != std::string::npos) {
        ++at;
        while (true) {
            const size_t open = text.find('[', at), close = text.find(']', at);
            if (close == std::string::npos) return false;
            if (open == std::string::npos || close < open) break;
            unsigned long long a = 0, b = 0;
            int color = 0, bright = 0, sat = 100, vig = 0;
            if (std::sscanf(text.c_str() + open, "[%llu,%llu,%d,%d,%d,%d", &a, &b, &color, &bright, &sat, &vig) != 6) return false;
            t.effects.push_back({a, b, color, bright, sat, vig});
            at = text.find(']', open) + 1;
        }
    }
    t.Clean();
    out = std::move(t);
    return true;
}
inline bool Load(const std::filesystem::path& recording, uint64_t length, Timeline& out) {
    std::ifstream in(EditPath(recording), std::ios::binary);
    if (!in) return false;
    std::stringstream ss; ss << in.rdbuf();
    return Parse(ss.str(), length, out);
}
inline bool Save(const std::filesystem::path& recording, const Timeline& t) {
    const std::filesystem::path path = EditPath(recording), temp = path.string() + ".tmp";
    { std::ofstream out(temp, std::ios::binary | std::ios::trunc); if (!out) return false; out << Serialize(t); if (!out) return false; }
    std::error_code ec;
    std::filesystem::rename(temp, path, ec);
    return !ec;
}

} // namespace MyClientReplayEdit
