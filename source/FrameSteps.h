#pragma once
// Resolution scale (docs/superpowers/specs/2026-12-02-resolution-scale-design.md): what one game frame does, in the order
// the GPU runs it, as short text for the log. Read by a person to find where the world ends and the game's UI begins.
//   |                 a command list starts          T3+z / T3   draws go to view 3, with / without depth
//   V1920x1111        the viewport                   D12/4000    12 draws, 4000 vertices or indices
//   zclear            the depth is cleared           C2 / I4     2 compute runs / 4 indirect draws
//   #2(1920x1111)>rt  texture 2 becomes a target     copy#2>#3p  texture 2 copied to 3 (p = the game's screen)
#include <cstdint>
#include <string>
#include <vector>

namespace MyClientFrameSteps {
struct Step {
    enum Kind { ListKind, TargetKind, ViewportKind, DrawKind, ClearDepthKind, UseKind, CopyKind, ComputeKind, IndirectKind } kind = ListKind;
    uint32_t a = 0, b = 0;        // ids (view, texture) or width / height
    uint64_t count = 0, items = 0;
    uint32_t w = 0, h = 0;
    bool depth = false, screenA = false, screenB = false;
    const char* use = "";
    static Step ListStart() { return {}; }
    static Step Target(uint32_t view, bool depth) { Step s; s.kind = TargetKind; s.a = view; s.depth = depth; return s; }
    static Step Viewport(uint32_t w, uint32_t h) { Step s; s.kind = ViewportKind; s.a = w; s.b = h; return s; }
    static Step Draw(uint64_t items) { Step s; s.kind = DrawKind; s.count = 1; s.items = items; return s; }
    static Step ClearDepth() { Step s; s.kind = ClearDepthKind; return s; }
    static Step Use(uint32_t texture, uint32_t w, uint32_t h, const char* use) { Step s; s.kind = UseKind; s.a = texture; s.w = w; s.h = h; s.use = use; return s; }
    static Step Copy(uint32_t from, uint32_t to) { Step s; s.kind = CopyKind; s.a = from; s.b = to; return s; }
    static Step Compute() { Step s; s.kind = ComputeKind; s.count = 1; return s; }
    static Step Indirect(uint64_t n) { Step s; s.kind = IndirectKind; s.count = n; return s; }
};

inline bool Counted(Step::Kind k) { return k == Step::DrawKind || k == Step::ComputeKind || k == Step::IndirectKind; }

// Adds `s`, leaving out a target / viewport that is already set and joining draws that follow each other.
struct Folder {
    std::vector<Step> out;
    int target = -1, viewport = -1;   // where the last of each is in `out` (-1 = none since the list started)
    void Add(const Step& s) {
        if (s.kind == Step::ListKind) target = viewport = -1;
        if (s.kind == Step::TargetKind) {
            if (target >= 0 && out[target].a == s.a && out[target].depth == s.depth) return;
            target = static_cast<int>(out.size());
        }
        if (s.kind == Step::ViewportKind) {
            if (viewport >= 0 && out[viewport].a == s.a && out[viewport].b == s.b) return;
            viewport = static_cast<int>(out.size());
        }
        if (Counted(s.kind) && !out.empty() && out.back().kind == s.kind) {
            out.back().count += s.count;
            out.back().items += s.items;
            return;
        }
        out.push_back(s);
    }
};

inline std::string Text(const Step& s) {
    const auto n = [](uint64_t v) { return std::to_string(v); };
    switch (s.kind) {
    case Step::ListKind: return "|";
    case Step::TargetKind: return "T" + n(s.a) + (s.depth ? "+z" : "");
    case Step::ViewportKind: return "V" + n(s.a) + "x" + n(s.b);
    case Step::DrawKind: return "D" + n(s.count) + "/" + n(s.items);
    case Step::ClearDepthKind: return "zclear";
    case Step::UseKind: return "#" + n(s.a) + (s.screenA ? "p" : "") + "(" + n(s.w) + "x" + n(s.h) + ")>" + s.use;
    case Step::CopyKind: return "copy#" + n(s.a) + (s.screenA ? "p" : "") + ">#" + n(s.b) + (s.screenB ? "p" : "");
    case Step::ComputeKind: return "C" + n(s.count);
    case Step::IndirectKind: return "I" + n(s.count);
    }
    return "?";
}

inline std::vector<std::string> Describe(const std::vector<Step>& steps, size_t maxLength = 900, size_t maxLines = 12) {
    Folder folded;
    for (const Step& s : steps) folded.Add(s);
    std::vector<std::string> lines;
    std::string line;
    for (size_t i = 0; i < folded.out.size(); i++) {
        const std::string t = Text(folded.out[i]);
        if (!line.empty() && line.size() + 1 + t.size() > maxLength) {
            lines.push_back(line);
            line.clear();
            if (lines.size() == maxLines) {
                lines.push_back("... " + std::to_string(folded.out.size() - i) + " more steps");
                return lines;
            }
        }
        line += (line.empty() ? "" : " ") + t;
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}
}
