#pragma once
// Schematic: which part of it is built next and where each part is drawn. The schematic is cut into 16 x 16 x 16 sections,
// one mesh each. Its own cells run from its lowest corner; a mirror turns the finished vertices round (so stairs and
// doors are mirrored too), and moving it only moves the meshes. Nothing of the game: tests/schematic.cpp.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace MyClientSchematic::Plan {
constexpr int kSide = 16;
enum class Mirror : std::uint32_t { None, X, Z };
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
// A section's vertices count from its own lowest corner. Mirrored ones are negated on that axis (MirrorVertex) and
// drawn from the section's other side. The offset is from the schematic's place.
inline Cell DrawOffset(const Box3& b, Mirror m, int sx, int sz)
{
    return {m == Mirror::X ? sx - b.x0 : b.x0, b.y0, m == Mirror::Z ? sz - b.z0 : b.z0};
}
inline void MirrorVertex(float& x, float& z, Mirror m)
{
    if (m == Mirror::X) x = -x;
    if (m == Mirror::Z) z = -z;
}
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
inline Bounds BoundsOf(const Grid& g, int i, Cell origin, Mirror m)
{
    const Box3 b = g.BoxOf(i);
    const float x0 = float(m == Mirror::X ? g.sx - b.x1 : b.x0), x1 = float(m == Mirror::X ? g.sx - b.x0 : b.x1);
    const float z0 = float(m == Mirror::Z ? g.sz - b.z1 : b.z0), z1 = float(m == Mirror::Z ? g.sz - b.z0 : b.z1);
    return {{origin.x + x0, origin.y + float(b.y0), origin.z + z0}, {origin.x + x1, origin.y + float(b.y1), origin.z + z1}};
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
inline int NextToBuild(const Grid& g, const std::vector<char>& built, Cell origin, Mirror m, const float eye[3], float reach)
{
    int best = -1;
    float nearest = reach;
    for (int i = 0; i < g.Count(); ++i) {
        if (built[static_cast<std::size_t>(i)]) continue;
        const float d = DistanceTo(BoundsOf(g, i, origin, m), eye);
        if (d < nearest) { nearest = d; best = i; }
    }
    return best;
}
// The built section farthest from the eye (it gives way when there is no room left), -1 when none is built.
inline int FarthestBuilt(const Grid& g, const std::vector<char>& built, Cell origin, Mirror m, const float eye[3])
{
    int best = -1;
    float farthest = -1;
    for (int i = 0; i < g.Count(); ++i) {
        if (!built[static_cast<std::size_t>(i)]) continue;
        const float d = DistanceTo(BoundsOf(g, i, origin, m), eye);
        if (d > farthest) { farthest = d; best = i; }
    }
    return best;
}
// See-through things are drawn from the farthest to the nearest.
inline std::vector<int> FarToNear(const Grid& g, Cell origin, Mirror m, const float eye[3])
{
    std::vector<int> order(static_cast<std::size_t>(g.Count()));
    std::vector<float> d(order.size());
    for (std::size_t i = 0; i < order.size(); ++i) {
        order[i] = static_cast<int>(i);
        const Bounds b = BoundsOf(g, static_cast<int>(i), origin, m);
        for (int a = 0; a < 3; ++a) { const float t = (b.lo[a] + b.hi[a]) / 2 - eye[a]; d[i] += t * t; }
    }
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return d[static_cast<std::size_t>(a)] > d[static_cast<std::size_t>(b)]; });
    return order;
}
// How much farther than its place the sample is drawn: a real block there hides it. The unseen drawing before it, which only
// leaves the nearest surface's depth, goes a little farther still: at the same depth the game drops the coloured one.
constexpr float kBehind = 1.001f, kBehindUnseen = 1.003f;
// The yellow and red cubes lie a little nearer than the block they are about.
constexpr float kBefore = 0.9985f;
// Some part of the section is in front of the camera.
inline bool InView(const Grid& g, int i, Cell origin, Mirror m, const float eye[3], const float forward[3])
{
    const Bounds b = BoundsOf(g, i, origin, m);
    float ahead = 0;
    for (int a = 0; a < 3; ++a) ahead += forward[a] * ((forward[a] > 0 ? b.hi[a] : b.lo[a]) - eye[a]);
    return ahead > 0;
}

// "Only my layer": the schematic's layer the feet are in, -1 when they are above or below it. A jump is not a new layer:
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
