#pragma once
// Waypoints for the minimap and world map (design 2026-12-02-map-features-design.md §2): the list, its file
// (maps\<world>\waypoints.txt, one tab-separated line each), the death point and the Nether coordinates, and where a
// waypoint lands on screen. Shown only in your own world and on Realms (the caller checks). Tested by tests/waypoints.cpp.
#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace MyClientWaypoints {

inline constexpr int kMaxWaypoints = 100, kMaxName = 24, kColors = 8;
inline constexpr double kReach = 3.0;
// Red (the death point's), orange, yellow, green, cyan, blue, purple, white.
inline constexpr uint32_t kColorRgb[kColors] = {0xF03C41, 0xFF9A3C, 0xFFE14B, 0x5AD25A, 0x46D2E6, 0x508CFF, 0xB46EFF, 0xFFFFFF};

struct Waypoint {
    std::string name;
    int color = 0;
    int x = 0, y = 0, z = 0;
    int dim = 0;
    bool shown = true;
    bool death = false;
};

// Tabs and line breaks become spaces, ends trimmed, at most kMaxName characters (UTF-8 kept whole).
inline std::string CleanName(std::string name)
{
    for (char& c : name) if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    const size_t a = name.find_first_not_of(' ');
    if (a == std::string::npos) return {};
    name = name.substr(a, name.find_last_not_of(' ') - a + 1);
    size_t at = 0;
    for (int count = 0; at < name.size(); ++count) {
        if (count == kMaxName) { name.resize(at); break; }
        ++at;
        while (at < name.size() && (static_cast<unsigned char>(name[at]) & 0xC0) == 0x80) ++at;
    }
    return name;
}

// Adds a waypoint with a cleaned name; false when the name is empty or the list is full.
inline bool Add(std::vector<Waypoint>& list, Waypoint w)
{
    w.name = CleanName(w.name);
    if (w.name.empty() || static_cast<int>(list.size()) >= kMaxWaypoints) return false;
    if (w.color < 0 || w.color >= kColors) w.color = 0;
    list.push_back(std::move(w));
    return true;
}

// name, colour, x, y, z, dimension, shown, death
inline std::string Serialize(const std::vector<Waypoint>& list)
{
    std::string out;
    for (const auto& w : list)
        out += CleanName(w.name) + '\t' + std::to_string(w.color) + '\t' + std::to_string(w.x) + '\t' + std::to_string(w.y) + '\t' +
               std::to_string(w.z) + '\t' + std::to_string(w.dim) + '\t' + (w.shown ? "1" : "0") + '\t' + (w.death ? "1" : "0") + '\n';
    return out;
}

inline std::vector<Waypoint> Parse(std::string_view text, int* skipped)
{
    std::vector<Waypoint> out;
    int bad = 0;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string_view::npos) end = text.size();
        std::string line(text.substr(start, end - start));
        start = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::vector<std::string> parts;
        std::stringstream ss(line);
        std::string part;
        while (std::getline(ss, part, '\t')) parts.push_back(part);
        Waypoint w;
        bool ok = parts.size() == 8;
        if (ok) {
            try {
                w.name = parts[0];
                w.color = std::stoi(parts[1]);
                w.x = std::stoi(parts[2]); w.y = std::stoi(parts[3]); w.z = std::stoi(parts[4]);
                w.dim = std::stoi(parts[5]);
                w.shown = parts[6] != "0";
                w.death = parts[7] == "1";
            } catch (...) { ok = false; }
        }
        if (!ok || !Add(out, w)) ++bad;
    }
    if (skipped) *skipped = bad;
    return out;
}

// Known health went from above 0 to 0 (an unknown reading keeps the last known one).
struct DeathTracker {
    int last = -1;
    bool Update(bool known, int health)
    {
        if (!known) return false;
        const bool died = last > 0 && health <= 0;
        last = health;
        return died;
    }
};

inline bool Reached(const Waypoint& w, double x, double y, double z)
{
    const double dx = x - w.x, dy = y - w.y, dz = z - w.z;
    return dx * dx + dy * dy + dz * dz <= kReach * kReach;
}

inline int FloorDiv8(int v) { return v >= 0 ? v / 8 : -((-v + 7) / 8); }
// The matching place in the other dimension: Overworld (0) -> Nether /8, Nether (1) -> Overworld x8.
inline std::pair<int, int> Convert(int x, int z, int fromDim)
{
    if (fromDim == 1) return {x * 8, z * 8};
    return {FloorDiv8(x), FloorDiv8(z)};
}

// The game's camera (eye, yaw/pitch in degrees, vertical FOV): yaw 0 looks along +Z, yaw 90 along -X, positive pitch
// looks down. Same projection as Chunk Border's CamProjector.
struct Camera { double x, y, z, yaw, pitch, fov; };
inline bool ToScreen(const Camera& c, double px, double py, double pz, int width, int height, double& sx, double& sy)
{
    const double rad = 3.14159265358979323846 / 180.0, yaw = c.yaw * rad, pitch = c.pitch * rad;
    const double fx = -std::sin(yaw) * std::cos(pitch), fy = -std::sin(pitch), fz = std::cos(yaw) * std::cos(pitch);
    const double rx = -std::cos(yaw), ry = 0.0, rz = -std::sin(yaw);
    const double ux = ry * fz - rz * fy, uy = rz * fx - rx * fz, uz = rx * fy - ry * fx;
    const double dx = px - c.x, dy = py - c.y, dz = pz - c.z;
    const double cx = dx * rx + dy * ry + dz * rz, cy = dx * ux + dy * uy + dz * uz, cz = dx * fx + dy * fy + dz * fz;
    if (cz < 0.1 || !(c.fov > 1 && c.fov < 179)) return false;
    const double focal = (height / 2.0) / std::tan(c.fov * rad / 2.0);
    sx = width / 2.0 + cx / cz * focal;
    sy = height / 2.0 - cy / cz * focal;
    return sx >= 0 && sx <= width && sy >= 0 && sy <= height;
}

} // namespace MyClientWaypoints
