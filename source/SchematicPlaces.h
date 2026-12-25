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
    int x = 0, y = 0, z = 0, mirror = 0;
    bool operator==(const Place& o) const { return x == o.x && y == o.y && z == o.z && mirror == o.mirror; }
};
class Places {
    std::vector<std::pair<std::string, Place>> list_;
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
    std::string Text() const
    {
        std::ostringstream out;
        for (const auto& [name, p] : list_) out << p.x << ' ' << p.y << ' ' << p.z << ' ' << p.mirror << ' ' << name << '\n';
        return out.str();
    }
    void Read(const std::string& text)
    {
        list_.clear();
        std::istringstream in(text);
        for (std::string line; std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            std::istringstream row(line);
            Place p;
            if (!(row >> p.x >> p.y >> p.z >> p.mirror) || p.mirror < 0 || p.mirror > 2 || row.get() != ' ') continue;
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
