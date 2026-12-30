#pragma once
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <vector>

// The cape on the Closet's turning player (SkinModel.h: units are skin pixels, y up from the feet, the player faces +z).
// A 10 x 16 x 1 box hanging from the shoulders behind the back, swung out a little at the bottom like in the game.
// In the cape's own space the hinge is (0, 0, 0): x -5..5, y -16..0, z -1..0, the outside at z = -1.
namespace CapeModel {
inline constexpr float HingeY = 24, HingeZ = -2.4f;
inline constexpr float SwingCos = 0.98480775f, SwingSin = 0.17364818f;   // 10 degrees; fixed, a ray asks for every pixel
inline constexpr float Low[3] = {-5, -16, -1}, High[3] = {5, 0, 0};

inline void TurnIn(const float p[3], float out[3])   // player's directions -> the cape's
{
    constexpr float c = SwingCos, s = SwingSin;
    out[0] = p[0]; out[1] = p[1] * c + p[2] * s; out[2] = -p[1] * s + p[2] * c;
}
inline void TurnOut(const float p[3], float out[3])
{
    constexpr float c = SwingCos, s = SwingSin;
    out[0] = p[0]; out[1] = p[1] * c - p[2] * s; out[2] = p[1] * s + p[2] * c;
}
inline void ToCape(const float p[3], float out[3]) { const float q[3] = {p[0], p[1] - HingeY, p[2] - HingeZ}; TurnIn(q, out); }
inline void FromCape(const float p[3], float out[3]) { TurnOut(p, out); out[1] += HingeY; out[2] += HingeZ; }

struct Hit { float t; int axis, sign; float x, y, z; };   // the point in the cape's own space

// Where a ray (player space) meets the cape.
inline bool Trace(const float origin[3], const float dir[3], Hit& hit)
{
    float o[3], d[3];
    ToCape(origin, o); TurnIn(dir, d);
    float nearT = -1e9f, farT = 1e9f;
    int axis = 0, sign = 1;
    for (int a = 0; a < 3; ++a) {
        if (std::fabs(d[a]) < 1e-6f) { if (o[a] < Low[a] || o[a] > High[a]) return false; continue; }
        float t1 = (Low[a] - o[a]) / d[a], t2 = (High[a] - o[a]) / d[a];
        int s = -1;
        if (t1 > t2) { std::swap(t1, t2); s = 1; }
        if (t1 > nearT) { nearT = t1; axis = a; sign = s; }
        farT = std::min(farT, t2);
    }
    if (nearT > farT) return false;
    hit = {nearT, axis, sign, o[0] + d[0] * nearT, o[1] + d[1] * nearT, o[2] + d[2] * nearT};
    return true;
}

// The spot of the cape's picture there, in classic pixels (64 x 32): the outside at 1..11, the inside at 12..22, the thin
// edges between them, the top and bottom above.
inline void Spot(const Hit& h, float& u, float& v)
{
    const auto in = [](float t, float size) { return std::clamp(t, 0.f, size - 0.001f); };
    const float across = in(5 - h.x, 10), down = in(-h.y, 16), deep = in(-h.z, 1);
    if (h.axis == 2 && h.sign < 0) { u = 1 + across; v = 1 + down; }
    else if (h.axis == 2)          { u = 12 + in(h.x + 5, 10); v = 1 + down; }
    else if (h.axis == 0)          { u = h.sign > 0 ? deep : 11 + in(1 + h.z, 1); v = 1 + down; }
    else                           { u = (h.sign > 0 ? 1 : 11) + across; v = deep; }
}

// 0x00RRGGBB there of a w x h RGBA cape picture (64 x 32 or a multiple); false where it is see-through.
inline bool Texel(const std::vector<uint8_t>& rgba, uint32_t w, uint32_t h, const Hit& hit, uint32_t& rgb)
{
    if (w < 64 || h * 2 != w || rgba.size() < static_cast<size_t>(w) * h * 4) return false;
    float u = 0, v = 0;
    Spot(hit, u, v);
    const float f = w / 64.f;
    const uint32_t px = static_cast<uint32_t>(u * f), py = static_cast<uint32_t>(v * f);
    if (px >= w || py >= h) return false;
    const uint8_t* p = &rgba[(static_cast<size_t>(py) * w + px) * 4];
    if (p[3] < 128) return false;
    rgb = (static_cast<uint32_t>(p[0]) << 16) | (static_cast<uint32_t>(p[1]) << 8) | p[2];
    return true;
}
}  // namespace CapeModel
