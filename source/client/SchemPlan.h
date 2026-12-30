#pragma once
// Schematic: which part of it is built next and where each part is drawn. The schematic is cut into 16 x 16 x 16 sections,
// one mesh each. Its own cells run from its lowest corner; a mirror and a turn change the finished vertices (so stairs and
// doors go with them), and moving it only moves the meshes. Nothing of the game: tests/schematic.cpp.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace MyClientSchematic::Plan {
constexpr int kSide = 16;
enum class Mirror : std::uint32_t { None, X, Z };
// How the schematic stands in the world: mirrored first, then turned by quarters, clockwise seen from above (north to east).
struct Turn {
    Mirror mirror = Mirror::None;
    int quarter = 0;
    Turn() = default;
    Turn(Mirror m, int q = 0) : mirror(m), quarter(q & 3) {}
    bool Plain() const { return mirror == Mirror::None && !quarter; }
    bool operator==(const Turn& o) const { return mirror == o.mirror && quarter == o.quarter; }
};
struct Cell { int x, y, z; };
struct Vertex { float x, y, z; };
struct Box3 { int x0, y0, z0, x1, y1, z1; };

struct Grid {
    int sx = 0, sy = 0, sz = 0, nx = 0, ny = 0, nz = 0;
    Grid() = default;
    Grid(int x, int y, int z)
        : sx(x), sy(y), sz(z), nx((x + kSide - 1) / kSide), ny((y + kSide - 1) / kSide), nz((z + kSide - 1) / kSide) {}
    int Count() const { return nx * ny * nz; }
    Box3 BoxOf(int i) const
    {
        const int x = i / (ny * nz), y = i / nz % ny, z = i % nz;
        return {x * kSide, y * kSide, z * kSide, std::min(sx, (x + 1) * kSide), std::min(sy, (y + 1) * kSide), std::min(sz, (z + 1) * kSide)};
    }
};

// Where a cell of the file stands in the mirrored schematic.
inline Cell MirrorCell(Cell c, Mirror m, int sx, int sz)
{
    if (m == Mirror::X) c.x = sx - 1 - c.x;
    if (m == Mirror::Z) c.z = sz - 1 - c.z;
    return c;
}
inline void MirrorVertex(float& x, float& z, Mirror m)
{
    if (m == Mirror::X) x = -x;
    if (m == Mirror::Z) z = -z;
}
// The room the turned schematic takes.
inline Cell SizeOf(Turn t, int sx, int sz) { return t.quarter % 2 ? Cell{sz, 0, sx} : Cell{sx, 0, sz}; }
// Where a cell of the file stands then, from the lowest corner of that room.
inline Cell TurnCell(Cell c, Turn t, int sx, int sz)
{
    c = MirrorCell(c, t.mirror, sx, sz);
    for (int q = 0; q < t.quarter; ++q) {
        c = {sz - 1 - c.z, c.y, c.x};
        std::swap(sx, sz);
    }
    return c;
}
// A section's vertices count from its own lowest corner and are turned about it; the offset, from the schematic's place,
// is where that corner comes to stand.
inline void TurnVertex(float& x, float& z, Turn t)
{
    MirrorVertex(x, z, t.mirror);
    for (int q = 0; q < t.quarter; ++q) { const float was = x; x = -z; z = was; }
}
inline Cell TurnCorner(Cell c, Turn t, int sx, int sz)   // a corner between cells
{
    if (t.mirror == Mirror::X) c.x = sx - c.x;
    if (t.mirror == Mirror::Z) c.z = sz - c.z;
    for (int q = 0; q < t.quarter; ++q) {
        c = {sz - c.z, c.y, c.x};
        std::swap(sx, sz);
    }
    return c;
}
inline Cell DrawOffset(const Box3& b, Turn t, int sx, int sz) { return TurnCorner({b.x0, b.y0, b.z0}, t, sx, sz); }
// The other way round, four by four: a mirrored face would otherwise be seen from behind only.
template <class T>
void TurnQuads(T* v, std::size_t n)
{
    for (std::size_t i = 0; i + 4 <= n; i += 4) { std::swap(v[i], v[i + 3]); std::swap(v[i + 1], v[i + 2]); }
}

// ---- Whole cubes ----
struct Uv { float x, y; };
// A cube's vertices, four a face, from its lowest corner.
struct Shape {
    std::vector<Vertex> at;
    std::vector<Uv> uv;
    std::vector<std::uint32_t> colour;
    std::size_t Size() const { return at.size(); }
};
// Which side of the block at `cell` a face lies on: 0 -X, 1 +X, 2 -Y, 3 +Y, 4 -Z, 5 +Z; -1 = none of them.
template <class V>
int FacingOf(const V* quad, Cell cell)
{
    const float corner[3] = {float(cell.x), float(cell.y), float(cell.z)};
    for (int axis = 0; axis < 3; ++axis)
        for (int side = 0; side < 2; ++side) {
            bool on = true;
            for (int i = 0; i < 4; ++i) {
                const float v = axis == 0 ? quad[i].x : axis == 1 ? quad[i].y : quad[i].z;
                on = on && std::fabs(v - corner[axis] - float(side)) < 0.01f;
            }
            if (on) return axis * 2 + side;
        }
    return -1;
}
inline Cell NextTo(Cell c, int facing)
{
    const int step = facing % 2 ? 1 : -1;
    (facing / 2 == 0 ? c.x : facing / 2 == 1 ? c.y : c.z) += step;
    return c;
}
// The block's outer faces take the pictures and colours of `dress` (grass: its sides in the world carry the green as a
// mask in the picture's alpha, which would make our see-through ones vanish; the picture of the held block is whole).
template <class V, class U>
void Redress(const V* at, U* uv, std::uint32_t* colour, std::size_t n, Cell cell, const Shape& dress)
{
    for (std::size_t q = 0; q + 4 <= n; q += 4) {
        const int facing = FacingOf(at + q, cell);
        if (facing < 0) continue;
        for (std::size_t d = 0; d + 4 <= dress.Size(); d += 4) {
            if (FacingOf(dress.at.data() + d, Cell{0, 0, 0}) != facing) continue;
            for (std::size_t i = q; i < q + 4; ++i)
                for (std::size_t k = d; k < d + 4; ++k) {
                    const float x = at[i].x - float(cell.x) - dress.at[k].x, y = at[i].y - float(cell.y) - dress.at[k].y,
                                z = at[i].z - float(cell.z) - dress.at[k].z;
                    if (x * x + y * y + z * z > 0.01f) continue;
                    uv[i].x = dress.uv[k].x;
                    uv[i].y = dress.uv[k].y;
                    colour[i] = dress.colour[k];
                }
            break;
        }
    }
}
// A cube at `cell`, without the faces `hidden(facing)` names: add(vertex, uv, colour, facing).
template <class Hidden, class Add>
void AddCube(const Shape& cube, Cell cell, Hidden&& hidden, Add&& add)
{
    for (std::size_t q = 0; q + 4 <= cube.Size(); q += 4) {
        const int facing = FacingOf(cube.at.data() + q, Cell{0, 0, 0});
        if (facing >= 0 && hidden(facing)) continue;
        for (std::size_t i = q; i < q + 4; ++i)
            add(Vertex{cube.at[i].x + float(cell.x), cube.at[i].y + float(cell.y), cube.at[i].z + float(cell.z)}, cube.uv[i],
                cube.colour[i], facing);
    }
}

// The arrow on a block at `cell` that should face `dir` (as FacingOf): flat on the four sides along it, and a mark on the
// side it points to; `both`: a head at each end. Not on the sides `hidden(facing)` names. add(vertex, facing), four a piece,
// turned the way the cube's own faces are.
template <class Hidden, class Add>
void AddArrow(const Shape& cube, Cell cell, int dir, bool both, Hidden&& hidden, Add&& add)
{
    struct Along { float forward, side; };   // from the face's middle
    constexpr Along shaft[4] = {{-0.36f, -0.075f}, {0.06f, -0.075f}, {0.06f, 0.075f}, {-0.36f, 0.075f}}, middle[4] = {{-0.1f, -0.075f}, {0.1f, -0.075f}, {0.1f, 0.075f}, {-0.1f, 0.075f}},
                    head[4] = {{0.05f, -0.23f}, {0.38f, 0.f}, {0.05f, 0.23f}, {0.05f, 0.23f}}, mark[4] = {{-0.15f, -0.15f}, {0.15f, -0.15f}, {0.15f, 0.15f}, {-0.15f, 0.15f}};
    const auto part = [](const Vertex& v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; };
    for (std::size_t q = 0; q + 4 <= cube.Size(); q += 4) {
        const int facing = FacingOf(cube.at.data() + q, Cell{0, 0, 0});
        if (facing < 0 || hidden(facing)) continue;
        const bool front = facing / 2 == dir / 2;
        if (front && (both || facing != dir)) continue;
        const Vertex &from = cube.at[q], &u = cube.at[q + 1], &v = cube.at[q + 3];   // the face's two edges from one corner
        const float way = dir % 2 ? 1.f : -1.f;
        const float fu = front ? 1.f : (part(u, dir / 2) - part(from, dir / 2)) * way, fv = front ? 0.f : (part(v, dir / 2) - part(from, dir / 2)) * way;
        const auto quad = [&](const Along* a, float sign) {
            for (int i = 0; i < 4; ++i) {
                const float forward = a[i].forward * sign, side = a[i].side * sign;
                const float s = 0.5f + forward * fu - side * fv, t = 0.5f + forward * fv + side * fu;
                const auto at = [&](float o, float eu, float ev, int c) { return o + s * (eu - o) + t * (ev - o) + float(c); };
                add(Vertex{at(from.x, u.x, v.x, cell.x), at(from.y, u.y, v.y, cell.y), at(from.z, u.z, v.z, cell.z)}, facing);
            }
        };
        if (front) { quad(mark, 1.f); continue; }
        quad(both ? middle : shaft, 1.f);
        quad(head, 1.f);
        if (both) quad(head, -1.f);
    }
}

// The thin box round the whole schematic: a bar along each of its 12 edges, just outside the blocks, each the cube drawn
// long and thin (so its faces turn the way the game's do): add(vertex, facing).
template <class Add>
void AddFrame(const Shape& cube, int sx, int sy, int sz, float thick, Add&& add)
{
    const float size[3] = {float(sx), float(sy), float(sz)};
    for (int along = 0; along < 3; ++along)
        for (int side = 0; side < 4; ++side) {
            float lo[3], hi[3];
            for (int a = 0, bit = 0; a < 3; ++a) {
                if (a == along) { lo[a] = -thick; hi[a] = size[a] + thick; continue; }
                const bool far_ = (side >> bit++ & 1) != 0;
                lo[a] = far_ ? size[a] : -thick;
                hi[a] = lo[a] + thick;
            }
            for (std::size_t q = 0; q + 4 <= cube.Size(); q += 4) {
                const int facing = FacingOf(cube.at.data() + q, Cell{0, 0, 0});
                for (std::size_t i = q; i < q + 4 && facing >= 0; ++i) {
                    const Vertex& v = cube.at[i];
                    add(Vertex{lo[0] + v.x * (hi[0] - lo[0]), lo[1] + v.y * (hi[1] - lo[1]), lo[2] + v.z * (hi[2] - lo[2])}, facing);
                }
            }
        }
}

struct Bounds { float lo[3], hi[3]; };
// The lowest corner a section has where it stands.
inline Cell LowOf(const Grid& g, int i, Turn t)
{
    const Box3 b = g.BoxOf(i);
    const Cell one = TurnCorner({b.x0, b.y0, b.z0}, t, g.sx, g.sz), other = TurnCorner({b.x1, b.y1, b.z1}, t, g.sx, g.sz);
    return {std::min(one.x, other.x), b.y0, std::min(one.z, other.z)};
}
inline Bounds BoundsOf(const Grid& g, int i, Cell origin, Turn t)
{
    const Box3 b = g.BoxOf(i);
    const Cell one = TurnCorner({b.x0, b.y0, b.z0}, t, g.sx, g.sz), other = TurnCorner({b.x1, b.y1, b.z1}, t, g.sx, g.sz);
    const auto low = [](int at, int a, int c) { return float(at) + float(std::min(a, c)); };
    const auto high = [](int at, int a, int c) { return float(at) + float(std::max(a, c)); };
    return {{low(origin.x, one.x, other.x), low(origin.y, one.y, other.y), low(origin.z, one.z, other.z)},
            {high(origin.x, one.x, other.x), high(origin.y, one.y, other.y), high(origin.z, one.z, other.z)}};
}
// How far the eye is from a section (0 inside it).
inline float DistanceTo(const Bounds& b, const float eye[3])
{
    float sum = 0;
    for (int a = 0; a < 3; ++a) {
        const float d = std::max({b.lo[a] - eye[a], 0.f, eye[a] - b.hi[a]});
        sum += d * d;
    }
    return std::sqrt(sum);
}

// The nearest section not built yet, -1 when none is within `reach`.
inline int NextToBuild(const Grid& g, const std::vector<char>& built, Cell origin, Turn t, const float eye[3], float reach)
{
    int best = -1;
    float nearest = reach;
    for (int i = 0; i < g.Count(); ++i) {
        if (built[static_cast<std::size_t>(i)]) continue;
        const float d = DistanceTo(BoundsOf(g, i, origin, t), eye);
        if (d < nearest) { nearest = d; best = i; }
    }
    return best;
}
// The built section farthest from the eye (it gives way when there is no room left), -1 when none is built.
inline int FarthestBuilt(const Grid& g, const std::vector<char>& built, Cell origin, Turn t, const float eye[3])
{
    int best = -1;
    float farthest = -1;
    for (int i = 0; i < g.Count(); ++i) {
        if (!built[static_cast<std::size_t>(i)]) continue;
        const float d = DistanceTo(BoundsOf(g, i, origin, t), eye);
        if (d > farthest) { farthest = d; best = i; }
    }
    return best;
}
// See-through things are drawn from the farthest to the nearest.
inline std::vector<int> FarToNear(const Grid& g, Cell origin, Turn t, const float eye[3])
{
    std::vector<int> order(static_cast<std::size_t>(g.Count()));
    std::vector<float> d(order.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        order[i] = static_cast<int>(i);
        const Bounds b = BoundsOf(g, static_cast<int>(i), origin, t);
        for (int a = 0; a < 3; ++a) { const float away = (b.lo[a] + b.hi[a]) / 2 - eye[a]; d[i] += away * away; }
    }
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return d[static_cast<std::size_t>(a)] > d[static_cast<std::size_t>(b)]; });
    return order;
}
// How much farther than its place the sample is drawn: a real block there hides it. The unseen drawing before it, which only
// leaves the nearest surface's depth, goes a little farther still: at the same depth the game drops the coloured one.
constexpr float kBehind = 1.001f, kBehindUnseen = 1.003f;
// The yellow and red cubes lie a little nearer than the block they are about.
constexpr float kBefore = 0.9985f, kArrowBefore = 0.997f;   // and their arrows a little nearer still
// Some part of the section is in front of the camera.
inline bool InView(const Grid& g, int i, Cell origin, Turn t, const float eye[3], const float forward[3])
{
    const Bounds b = BoundsOf(g, i, origin, t);
    float ahead = 0;
    for (int a = 0; a < 3; ++a) ahead += forward[a] * ((forward[a] > 0 ? b.hi[a] : b.lo[a]) - eye[a]);
    return ahead > 0;
}

// ---- Layers ----
// What is chosen: all of them, the one at the player's feet, or one of them (1 = the lowest).
constexpr int LayerAll = 0, LayerFeet = -1;
struct Layers {
    int from = 0, to = 0x7FFFFFFF;   // both shown; from > to: none
    bool Has(int y) const { return y >= from && y <= to; }
    bool operator==(const Layers& o) const { return from == o.from && to == o.to; }
};
// `feet`: the layer the feet are in, counted from 0; -1 = none. `below`: everything under the chosen one shows too.
inline Layers LayersOf(int chosen, bool below, int feet, int height)
{
    if (chosen == LayerAll) return {};
    const int one = chosen == LayerFeet ? feet : std::min(chosen, height) - 1;
    if (one < 0) return {0, -1};
    return {below ? 0 : one, one};
}
// Does a section look another way now? One layer further than its own cells: what is next to a face hides it.
inline bool Touched(const Box3& b, const Layers& was, const Layers& is)
{
    for (int y = b.y0 - 1; y <= b.y1; ++y)
        if (was.Has(y) != is.Has(y)) return true;
    return false;
}
// The next one up (step 1) or down (-1), round over "all".
inline int NextLayer(int chosen, int step, int feet, int height)
{
    if (height <= 0) return LayerAll;
    const int now = chosen == LayerFeet ? feet + 1 : std::clamp(chosen, 0, height);
    return (now + step + height + 1) % (height + 1);
}

// "My height": the schematic's layer the feet are in, -1 when they are above or below it. A jump is not a new layer:
// it changes once the feet have stayed for a moment.
class LayerFollow {
    static constexpr std::uint64_t StayMs = 250;
    int feet_ = 0, seen_ = 0;
    std::uint64_t since_ = 0;
    bool known_ = false;
public:
    int Next(int feet, int bottom, int height, std::uint64_t now)
    {
        if (!known_) { known_ = true; feet_ = seen_ = feet; since_ = now; }
        if (feet != seen_) { seen_ = feet; since_ = now; }
        if (now - since_ >= StayMs) feet_ = seen_;
        const int layer = feet_ - bottom;
        return layer >= 0 && layer < height ? layer : -1;
    }
};
}  // namespace MyClientSchematic::Plan
