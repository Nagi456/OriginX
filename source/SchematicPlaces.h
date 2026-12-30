#pragma once
// Schematic: where each file stands, kept over worlds and restarts (%LOCALAPPDATA%\MyClient\schematic-places.txt, one
// "x y z mirror name" line each, the last used at the end). Nothing of Windows: tests/schematic.cpp.
#include <algorithm>
#include <cwctype>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace MyClientSchematic {
struct Place {
    int x = 0, y = 0, z = 0, mirror = 0;   // the lowest corner; 0 none, 1 X, 2 Z
    int rotation = 0;                      // quarters, clockwise seen from above
    int layer = 0;                         // 0 all, -1 the one at your feet, 1.. from the lowest
    bool operator==(const Place& o) const
    {
        return x == o.x && y == o.y && z == o.z && mirror == o.mirror && rotation == o.rotation && layer == o.layer;
    }
};
// The file: "#3 x y z mirror rotation layer name", the last used at the end, then "+ name" for each open one, in the order
// they were opened. Before test357 a line was "x y z mirror name".
class Places {
    std::vector<std::pair<std::string, Place>> list_;
    std::vector<std::string> open_;
public:
    static constexpr std::size_t Max = 200;
    std::size_t Size() const { return list_.size(); }
    std::string Last() const { return list_.empty() ? std::string() : list_.back().first; }   // the last used
    const Place* Get(const std::string& name) const
    {
        for (const auto& [key, place] : list_) if (key == name) return &place;
        return nullptr;
    }
    void Set(const std::string& name, const Place& place)
    {
        list_.erase(std::remove_if(list_.begin(), list_.end(), [&](const auto& e) { return e.first == name; }), list_.end());
        list_.emplace_back(name, place);
        if (list_.size() > Max) list_.erase(list_.begin(), list_.end() - static_cast<long>(Max));
    }
    const std::vector<std::string>& Open() const { return open_; }
    bool IsOpen(const std::string& name) const { return std::find(open_.begin(), open_.end(), name) != open_.end(); }
    void SetOpen(const std::string& name, bool open)
    {
        if (open == IsOpen(name)) return;
        if (open) open_.push_back(name);
        else open_.erase(std::find(open_.begin(), open_.end(), name));
    }
    // The open one after (step 1) or before (-1) `name`, round; `name` itself when it is the only one.
    std::string NextOpen(const std::string& name, int step) const
    {
        if (open_.empty()) return name;
        const auto at = std::find(open_.begin(), open_.end(), name);
        if (at == open_.end()) return open_.front();
        const long n = static_cast<long>(open_.size());
        return open_[static_cast<std::size_t>((at - open_.begin() + step + n) % n)];
    }
    std::string Text() const
    {
        std::ostringstream out;
        for (const auto& [name, p] : list_)
            out << "#3 " << p.x << ' ' << p.y << ' ' << p.z << ' ' << p.mirror << ' ' << p.rotation << ' ' << p.layer << ' ' << name << '\n';
        for (const std::string& name : open_) out << "+ " << name << '\n';
        return out.str();
    }
    void Read(const std::string& text)
    {
        list_.clear();
        open_.clear();
        std::istringstream in(text);
        for (std::string line; std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("+ ", 0) == 0) { if (line.size() > 2) SetOpen(line.substr(2), true); continue; }
            const bool now = line.rfind("#3 ", 0) == 0;
            std::istringstream row(now ? line.substr(3) : line);
            Place p;
            if (!(row >> p.x >> p.y >> p.z >> p.mirror) || p.mirror < 0 || p.mirror > 2) continue;
            if (now && (!(row >> p.rotation >> p.layer) || p.rotation < 0 || p.rotation > 3 || p.layer < -1)) continue;
            if (row.get() != ' ') continue;
            std::string name;
            std::getline(row, name);
            if (!name.empty()) Set(name, p);
        }
    }
};

// A whole number as typed; anything else leaves `out` as it was.
inline bool Number(const std::wstring& typed, int& out)
{
    std::size_t a = 0, b = typed.size();
    while (a < b && std::iswspace(static_cast<wint_t>(typed[a]))) ++a;
    while (b > a && std::iswspace(static_cast<wint_t>(typed[b - 1]))) --b;
    const bool minus = a < b && typed[a] == L'-';
    if (minus) ++a;
    if (a == b || b - a > 9) return false;
    int v = 0;
    for (; a < b; ++a) {
        if (typed[a] < L'0' || typed[a] > L'9') return false;
        v = v * 10 + (typed[a] - L'0');
    }
    out = minus ? -v : v;
    return true;
}
}  // namespace MyClientSchematic
