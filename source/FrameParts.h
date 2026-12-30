#pragma once
// test366 (temporary, remove once the crowded lobby is lighter): what the game's own thread does in a frame. In The Hive's lobby
// a frame takes 2.5 ms of it, in a match 1.2 (author's log 6d4d3505), and the time goes with the number of players around.
// client/FrameSampler.cpp takes the thread's stack about 2000 times in three seconds; the shares are added up here.
// Pure: tests/frame_parts.cpp.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

namespace MyClientFrameParts {

enum class Take { None, Heavy, Light };

// When to look: while playing in front, up to three times in a heavy place and once in a light one to compare with.
class Plan {
public:
    static constexpr double kHeavyMs = 2.0, kLightMs = 1.5;   // the game's own time a frame
    static constexpr int kHeavyTimes = 3, kLightTimes = 1;
    static constexpr uint64_t kApartMs = 60000;

    Take Next(bool playing, double frameMs, uint64_t nowMs) {
        if (!playing || frameMs <= 0) return Take::None;
        if (frameMs >= kHeavyMs) return heavy_.Due(kHeavyTimes, nowMs) ? Take::Heavy : Take::None;
        if (frameMs <= kLightMs) return light_.Due(kLightTimes, nowMs) ? Take::Light : Take::None;
        return Take::None;
    }

private:
    struct Kind {
        int times = 0;
        uint64_t last = 0;
        bool Due(int most, uint64_t now) {
            if (times >= most || (times && now - last < kApartMs)) return false;
            ++times;
            last = now;
            return true;
        }
    };
    Kind heavy_, light_;
};

// The stack is copied while the thread is stopped and walked after it runs again. Whatever points into the copied piece
// [low, high] must point into the copy, `delta` further on.
inline void Rebase(uint64_t* values, int count, uint64_t low, uint64_t high, uint64_t delta) {
    for (int i = 0; i < count; ++i)
        if (values[i] >= low && values[i] <= high) values[i] += delta;
}

// The samples as a tree of functions below the frame function `root`.
class Tree {
public:
    explicit Tree(uint64_t root) { nodes_.emplace_back().function = root; }

    // Functions of one stack, the innermost first.
    void Add(const uint64_t* functions, int count) {
        if (count <= 0) { ++unread_; return; }
        int at = count - 1;
        while (at >= 0 && functions[at] != nodes_[0].function) --at;   // the outermost one
        if (at < 0) { ++outside_; return; }
        int node = 0;
        ++nodes_[0].count;
        std::vector<uint64_t> seen;
        for (int i = at - 1; i >= 0; --i) {
            node = Child(node, functions[i]);
            ++nodes_[static_cast<size_t>(node)].count;
            if (std::find(seen.begin(), seen.end(), functions[i]) == seen.end()) {
                seen.push_back(functions[i]);
                ++anywhere_[functions[i]];
            }
        }
        ++nodes_[static_cast<size_t>(node)].itself;
        ++itself_[functions[0]];
    }
    unsigned Samples() const { return nodes_[0].count; }
    unsigned Outside() const { return outside_; }   // not in the frame function: waiting, or between two frames
    unsigned Unread() const { return unread_; }

    // The tree from the biggest part down, one line a function, functions that only ever call the next one in one line.
    template <class Name>
    std::vector<std::string> Lines(Name name, double least, size_t most) const {
        std::vector<std::string> out;
        if (Samples()) Line(0, 0, name, least, most, out);
        return out;
    }
    template <class Name> std::string Busiest(Name name, size_t most) const { return Top(itself_, name, most); }
    template <class Name> std::string Anywhere(Name name, size_t most) const { return Top(anywhere_, name, most); }

private:
    struct Node {
        uint64_t function = 0;
        unsigned count = 0, itself = 0;
        std::vector<int> children;
    };
    int Child(int parent, uint64_t function) {
        for (const int c : nodes_[static_cast<size_t>(parent)].children)
            if (nodes_[static_cast<size_t>(c)].function == function) return c;
        const int made = static_cast<int>(nodes_.size());
        nodes_.emplace_back().function = function;
        nodes_[static_cast<size_t>(parent)].children.push_back(made);
        return made;
    }
    double Share(unsigned count) const { return Samples() ? 100.0 * count / Samples() : 0; }
    template <class Name>
    void Line(int index, int depth, Name name, double least, size_t most, std::vector<std::string>& out) const {
        if (out.size() >= most) return;
        const Node* n = &nodes_[static_cast<size_t>(index)];
        char part[48];
        std::snprintf(part, sizeof part, "%.1f%% ", Share(n->count));
        std::string line = std::string(static_cast<size_t>(depth), ' ') + part + name(n->function);
        while (depth && !n->itself && n->children.size() == 1 && nodes_[static_cast<size_t>(n->children[0])].count == n->count) {
            n = &nodes_[static_cast<size_t>(n->children[0])];
            line += " > " + name(n->function);
        }
        if (Share(n->itself) >= 100 * least) {
            std::snprintf(part, sizeof part, " (itself %.1f%%)", Share(n->itself));
            line += part;
        }
        out.push_back(std::move(line));
        std::vector<int> order = n->children;
        std::stable_sort(order.begin(), order.end(), [this](int a, int b) {
            return nodes_[static_cast<size_t>(a)].count > nodes_[static_cast<size_t>(b)].count;
        });
        for (const int c : order) {
            if (Share(nodes_[static_cast<size_t>(c)].count) < 100 * least) break;
            Line(c, depth + 1, name, least, most, out);
        }
    }
    template <class Name>
    std::string Top(const std::unordered_map<uint64_t, unsigned>& counts, Name name, size_t most) const {
        std::vector<std::pair<uint64_t, unsigned>> all(counts.begin(), counts.end());
        std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.second != b.second ? a.second > b.second : a.first < b.first; });
        std::string out;
        char part[32];
        for (size_t i = 0; i < all.size() && i < most; ++i) {
            std::snprintf(part, sizeof part, " %.1f%%", Share(all[i].second));
            out += (i ? ", " : "") + name(all[i].first) + part;
        }
        return out;
    }

    std::vector<Node> nodes_;
    std::unordered_map<uint64_t, unsigned> itself_, anywhere_;
    unsigned outside_ = 0, unread_ = 0;
};

}  // namespace MyClientFrameParts
