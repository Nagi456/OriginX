#pragma once
// Reads the colour areas a screen of ours lets the game paint (gradient_renderer) out of its JSON and works out how dark they
// are together at a point of the screen. For tests/home_look.cpp and tests/pause_look.cpp.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace GradientLook {

struct Coat { double from[4], to[4]; double x0, y0, x1, y1; bool across; };

inline std::vector<Coat> Read(const std::string& json, const std::string& control)
{
    std::vector<Coat> out;
    size_t at = json.find(control), end = at == std::string::npos ? at : json.find("] }", json.find("\"controls\"", at));
    // The control's end: the first line that only closes it.
    end = at == std::string::npos ? 0 : json.find("\n      ] } }", at);
    if (end == std::string::npos) end = json.size();
    while (at != std::string::npos && (at = json.find("\"renderer\": \"gradient_renderer\"", at)) != std::string::npos && at < end) {
        const std::string one = json.substr(at, json.find('}', at) - at);
        Coat c{};
        const auto numbers = [&](const char* key, double (&v)[4]) {
            const size_t k = one.find(key);
            return k != std::string::npos && std::sscanf(one.c_str() + one.find('[', k), "[ %lf, %lf, %lf, %lf ]", v, v + 1, v + 2, v + 3) == 4;
        };
        int w = 0, h = 0;
        const size_t size = one.find("\"size\": ");
        if (!numbers("\"color1\"", c.from) || !numbers("\"color2\"", c.to) || size == std::string::npos
            || std::sscanf(one.c_str() + size, "\"size\": [ \"%d%%\", \"%d%%\" ]", &w, &h) != 2) return {};
        const bool right = one.find("\"anchor_from\": \"right_middle\"") != std::string::npos, bottom = one.find("\"anchor_from\": \"bottom_middle\"") != std::string::npos;
        const bool left = one.find("\"anchor_from\": \"left_middle\"") != std::string::npos, top = one.find("\"anchor_from\": \"top_middle\"") != std::string::npos;
        if ((w != 100 && !left && !right) || (h != 100 && !top && !bottom)) return {};
        c.x0 = right ? 1 - w / 100.0 : 0; c.x1 = c.x0 + w / 100.0;
        c.y0 = bottom ? 1 - h / 100.0 : 0; c.y1 = c.y0 + h / 100.0;
        c.across = one.find("\"gradient_direction\": \"horizontal\"") != std::string::npos;
        out.push_back(c);
        ++at;
    }
    return out;
}

inline double Alpha(const std::vector<Coat>& coats, double x, double y)
{
    double clear = 1;
    for (const auto& c : coats) {
        if (x < c.x0 || x > c.x1 || y < c.y0 || y > c.y1) continue;
        const double t = c.across ? (x - c.x0) / (c.x1 - c.x0) : (y - c.y0) / (c.y1 - c.y0);
        clear *= 1 - (c.from[3] + (c.to[3] - c.from[3]) * t);
    }
    return 1 - clear;
}

// Both ends of the area are this colour, so it stays the same hue where it fades.
inline bool Indigo(const Coat& c, unsigned rgb)
{
    for (int i = 0; i < 3; ++i) {
        const double want = (rgb >> (16 - 8 * i) & 255) / 255.0;
        if (std::fabs(c.from[i] - want) > 0.002 || std::fabs(c.to[i] - want) > 0.002) return false;
    }
    return true;
}

}
