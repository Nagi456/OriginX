// SchematicFile.h (reading a .mcstructure), SchematicList.h (the folder), SchematicChannel.h (HUD <-> DLL) and client/SchemPlan.h (what is built and
// where it is drawn). Nothing of the game or of Windows here.
#include "../SchematicFile.h"
#include "../SchematicChannel.h"
#include "../SchematicPlaces.h"
#include "../SchematicKeys.h"
#include "../SchematicList.h"
#include "../client/SchemPlan.h"
#undef NDEBUG
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <set>
#include <string>
#include <vector>
using namespace MyClientSchematic;

// ---- a little NBT writer (little endian, as Structure Blocks write) ----
struct Out {
    std::vector<uint8_t> b;
    void U8(int v) { b.push_back((uint8_t)v); }
    void U16(int v) { U8(v & 255); U8(v >> 8 & 255); }
    void I32(int32_t v) { for (int i = 0; i < 4; i++) U8((int)((uint32_t)v >> (8 * i) & 255)); }
    void Str(const std::string& s) { U16((int)s.size()); b.insert(b.end(), s.begin(), s.end()); }
    void Tag(int type, const std::string& name) { U8(type); Str(name); }
    void End() { U8(0); }
};
struct Entry { std::string name; std::function<void(Out&)> states; };
// format 1: two lists of ints. format 2 (26.51 writes it): int arrays, the second one only where there is water in blocks.
static void Structure(Out& o, int sx, int sy, int sz, const std::vector<int>& cells, const std::vector<Entry>& palette, int format = 1, bool water = true)
{
    o.Tag(10, "");
    o.Tag(3, "format_version"); o.I32(format);
    o.Tag(9, "size"); o.U8(3); o.I32(3); o.I32(sx); o.I32(sy); o.I32(sz);
    o.Tag(10, "structure");
    o.Tag(9, "block_indices"); o.U8(format >= 2 ? 11 : 9); o.I32(water ? 2 : 1);
    if (format < 2) o.U8(3);
    o.I32((int)cells.size()); for (int c : cells) o.I32(c);
    if (water) {
        if (format < 2) o.U8(3);
        o.I32((int)cells.size()); for (size_t i = 0; i < cells.size(); i++) o.I32(-1);
    }
    o.Tag(9, "entities"); o.U8(10); o.I32(1); o.Tag(8, "identifier"); o.Str("minecraft:pig"); o.End();
    o.Tag(10, "palette"); o.Tag(10, "default");
    o.Tag(9, "block_palette"); o.U8(10); o.I32((int)palette.size());
    for (const auto& e : palette) {
        o.Tag(8, "name"); o.Str(e.name);
        o.Tag(10, "states"); if (e.states) e.states(o); o.End();
        o.Tag(3, "version"); o.I32(18168865);
        o.End();
    }
    o.Tag(10, "block_position_data"); o.End();
    o.End(); o.End();   // default, palette
    o.End();            // structure
    o.Tag(9, "structure_world_origin"); o.U8(3); o.I32(3); o.I32(1); o.I32(2); o.I32(3);
    o.End();
}
static Error Read(const std::vector<uint8_t>& b, Structure_& s) { return Parse(b.data(), b.size(), s); }

static void Parsing()
{
    Out o;
    const std::vector<Entry> palette{{"minecraft:air", nullptr}, {"minecraft:stone", nullptr},
        {"minecraft:oak_stairs", [](Out& x) { x.Tag(1, "upside_down_bit"); x.U8(1); x.Tag(3, "weirdo_direction"); x.I32(2); }},
        {"minecraft:oak_log", [](Out& x) { x.Tag(8, "pillar_axis"); x.Str("x"); }}};
    //                    x0:y0z0 z1  y1z0 z1  y2z0 z1   x1...
    Structure(o, 2, 3, 2, {1, 2, 0, -1, 3, 0, 1, 1, 0, 0, 0, 2}, palette);
    Structure_ s;
    assert(Read(o.b, s) == Error::None);
    assert(s.sx == 2 && s.sy == 3 && s.sz == 2 && s.palette.size() == 4);
    assert(s.At(0, 0, 0) == 1 && s.At(0, 0, 1) == 2 && s.At(0, 1, 0) == 0 && s.At(0, 1, 1) == -1 && s.At(0, 2, 0) == 3);
    assert(s.At(1, 0, 0) == 1 && s.At(1, 2, 1) == 2);
    assert(s.At(-1, 0, 0) == -1 && s.At(2, 0, 0) == -1 && s.At(0, 3, 0) == -1 && s.At(0, 0, 2) == -1);
    assert(s.Blocks() == 6);                                          // neither air nor "nothing"
    const auto& stairs = s.palette[2];
    assert(stairs.name == "minecraft:oak_stairs" && stairs.version == 18168865 && stairs.states.size() == 2);
    assert(stairs.states[0].name == "upside_down_bit" && stairs.states[0].kind == State::Byte && stairs.states[0].number == 1);
    assert(stairs.states[1].name == "weirdo_direction" && stairs.states[1].kind == State::Int && stairs.states[1].number == 2);
    assert(s.palette[3].states[0].kind == State::String && s.palette[3].states[0].text == "x");
    assert(s.palette[0].Nothing() && !s.palette[1].Nothing());

    // Every shorter file is refused, and never read past its end.
    for (size_t n = 0; n < o.b.size(); n++) {
        std::vector<uint8_t> cut(o.b.begin(), o.b.begin() + (long)n);
        cut.shrink_to_fit();
        Structure_ t;
        const Error e = Read(cut, t);
        assert(e != Error::None && t.cells.empty() && t.palette.empty());
    }
    // Any single damaged byte: refused or read, but never a cell outside the palette.
    for (size_t i = 0; i < o.b.size(); i++)
        for (int v : {0, 1, 127, 128, 255}) {
            auto bad = o.b;
            bad[i] = (uint8_t)v;
            Structure_ t;
            if (Read(bad, t) != Error::None) continue;
            assert((size_t)t.sx * t.sy * t.sz == t.cells.size());
            for (int c : t.cells) assert(c >= -1 && c < (int)t.palette.size());
        }
    assert(Read({}, s) == Error::NotAStructure);
    const std::string text = "PK\x03\x04 this is a zip, not a structure";
    assert(Parse((const uint8_t*)text.data(), text.size(), s) == Error::NotAStructure);
}

// What 26.51's Structure Block exports (its own code: format_version 2, int arrays); the author's first real file was refused.
static void Format2()
{
    const std::vector<Entry> palette{{"minecraft:air", nullptr}, {"minecraft:stone", nullptr}, {"minecraft:glass", nullptr}};
    const std::vector<int> cells{1, 2, 0, -1, 2, 0, 1, 1, 0, 0, 0, 2};
    Structure_ old;
    { Out o; Structure(o, 2, 3, 2, cells, palette); assert(Read(o.b, old) == Error::None); }
    for (bool water : {false, true}) {
        Out o;
        Structure(o, 2, 3, 2, cells, palette, 2, water);
        Structure_ s;
        assert(Read(o.b, s) == Error::None);
        assert(s.sx == 2 && s.sy == 3 && s.sz == 2 && s.cells == old.cells && s.palette.size() == 3 && s.palette[2].name == "minecraft:glass");
        for (size_t n = 0; n < o.b.size(); n++) {
            std::vector<uint8_t> cut(o.b.begin(), o.b.begin() + (long)n);
            cut.shrink_to_fit();
            Structure_ t;
            assert(Read(cut, t) != Error::None && t.cells.empty());
        }
        for (size_t i = 0; i < o.b.size(); i++)
            for (int v : {0, 1, 127, 128, 255}) {
                auto bad = o.b;
                bad[i] = (uint8_t)v;
                Structure_ t;
                if (Read(bad, t) != Error::None) continue;
                assert((size_t)t.sx * t.sy * t.sz == t.cells.size());
                for (int c : t.cells) assert(c >= -1 && c < (int)t.palette.size());
            }
    }
    Structure_ s;
    { Out o; Structure(o, 1, 1, 1, {3}, palette, 2); assert(Read(o.b, s) == Error::Broken); }      // cell outside the palette
    { Out o; Structure(o, 2, 1, 1, {0}, palette, 2); assert(Read(o.b, s) == Error::Broken); }      // fewer cells than its size
    { Out o; Structure(o, 256, 64, 64, std::vector<int>(256 * 64 * 64, 1), palette, 2, false); assert(Read(o.b, s) == Error::TooBig); }
    for (int count : {-1, 0x7FFFFFFF}) {   // an array that says it is longer than the file, or less than nothing
        Out o;
        o.Tag(10, ""); o.Tag(10, "structure"); o.Tag(9, "block_indices"); o.U8(11); o.I32(1); o.I32(count);
        assert(Read(o.b, s) != Error::None);
    }
}

static void Limits()
{
    Structure_ s;
    const std::vector<Entry> one{{"minecraft:stone", nullptr}};
    { Out o; Structure(o, 257, 1, 1, std::vector<int>(257, 0), one); assert(Read(o.b, s) == Error::TooBig); }
    { Out o; Structure(o, 256, 64, 64, {}, one); assert(Read(o.b, s) == Error::TooBig); }     // 1,048,576 cells
    { Out o; Structure(o, 0, 1, 1, {}, one); assert(Read(o.b, s) == Error::Broken); }
    { Out o; Structure(o, 1, 1, 1, {1}, one); assert(Read(o.b, s) == Error::Broken); }        // cell outside the palette
    { Out o; Structure(o, 1, 1, 1, {-2}, one); assert(Read(o.b, s) == Error::Broken); }
    { Out o; Structure(o, 2, 1, 1, {0}, one); assert(Read(o.b, s) == Error::Broken); }        // fewer cells than its size
    { Out o; Structure(o, 1, 1, 1, {0}, std::vector<Entry>(4097, one[0])); assert(Read(o.b, s) == Error::TooBig); }
    // A list that says it is two thousand million long, in a file of a few bytes.
    { Out o; o.Tag(10, ""); o.Tag(9, "size"); o.U8(3); o.I32(0x7FFFFFFF); assert(Read(o.b, s) == Error::Broken); }
    { Out o; o.Tag(10, ""); o.Tag(9, "x"); o.U8(0); o.I32(0x7FFFFFFF); o.End(); assert(Read(o.b, s) != Error::None); }   // of "nothing" tags: no endless loop
    { Out o; o.Tag(10, ""); o.Tag(9, "x"); o.U8(9); o.I32(-5); o.End(); assert(Read(o.b, s) != Error::None); }
    // A million lists in lists.
    { Out o; o.Tag(10, ""); o.Tag(9, "x"); for (int i = 0; i < 1000000; i++) { o.U8(9); o.I32(1); } assert(Read(o.b, s) == Error::Broken); }
    { std::vector<uint8_t> big(MaxFile + 1, 10); assert(Read(big, s) == Error::TooBig); }
    // A real NBT file that is something else.
    { Out o; o.Tag(10, ""); o.Tag(3, "level"); o.I32(3); o.End(); assert(Read(o.b, s) == Error::NotAStructure); }
    for (Error e : {Error::NotAStructure, Error::Broken, Error::TooBig, Error::NoFile}) assert(ErrorText(e)[0]);
}

static Structure_ Box(int sx, int sy, int sz, int fill = 0)
{
    Structure_ s;
    s.sx = sx; s.sy = sy; s.sz = sz;
    s.cells.assign((size_t)sx * sy * sz, (int16_t)fill);
    s.palette.resize(1);
    s.palette[0].name = "minecraft:stone";
    return s;
}

// ---- what is built, and where it goes ----
static void Sections()
{
    using namespace Plan;
    const Structure_ s = Box(40, 17, 16);
    const Grid grid(s.sx, s.sy, s.sz);
    assert(grid.nx == 3 && grid.ny == 2 && grid.nz == 1 && grid.Count() == 6);
    // Every cell is in exactly one section.
    std::set<int> seen;
    for (int i = 0; i < grid.Count(); i++) {
        const Box3 b = grid.BoxOf(i);
        assert(b.x0 % 16 == 0 && b.y0 % 16 == 0 && b.z0 % 16 == 0 && b.x1 <= 40 && b.y1 <= 17 && b.z1 <= 16);
        for (int x = b.x0; x < b.x1; x++) for (int y = b.y0; y < b.y1; y++) for (int z = b.z0; z < b.z1; z++)
            assert(seen.insert((x * 17 + y) * 16 + z).second);
    }
    assert(seen.size() == 40u * 17 * 16);
}

static void Mirrors()
{
    using namespace Plan;
    // A mirrored cell stays inside the schematic's own box; twice is where it was.
    for (Mirror m : {Mirror::None, Mirror::X, Mirror::Z})
        for (int x = 0; x < 5; x++) for (int z = 0; z < 3; z++) {
            const Cell c = MirrorCell({x, 7, z}, m, 5, 3), back = MirrorCell(c, m, 5, 3);
            assert(c.x >= 0 && c.x < 5 && c.z >= 0 && c.z < 3 && c.y == 7 && back.x == x && back.z == z);
        }
    assert(MirrorCell({0, 0, 1}, Mirror::X, 5, 3).x == 4 && MirrorCell({0, 0, 1}, Mirror::Z, 5, 3).z == 1);

    // A section's vertices are kept from its own corner; mirrored ones run backwards from the other side. Whatever the
    // mirror, a cell's cube must land on MirrorCell's place.
    const int sx = 21, sz = 18;
    const Grid grid(sx, 1, sz);
    for (Mirror m : {Mirror::None, Mirror::X, Mirror::Z})
        for (int i = 0; i < grid.Count(); i++) {
            const Box3 b = grid.BoxOf(i);
            const Cell at = DrawOffset(b, m, sx, sz);
            for (int x = b.x0; x < b.x1; x++) for (int z = b.z0; z < b.z1; z++) {
                Vertex v[2] = {{(float)(x - b.x0), 0, (float)(z - b.z0)}, {(float)(x - b.x0 + 1), 1, (float)(z - b.z0 + 1)}};
                for (auto& p : v) MirrorVertex(p.x, p.z, m);
                const float lowX = std::min(v[0].x, v[1].x) + at.x, lowZ = std::min(v[0].z, v[1].z) + at.z;
                const Cell want = MirrorCell({x, 0, z}, m, sx, sz);
                assert(lowX == want.x && lowZ == want.z);
            }
        }
    // A mirrored face is turned round again, or it would be seen from behind only.
    int quad[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    TurnQuads(quad, 8);
    const int turned[8] = {3, 2, 1, 0, 7, 6, 5, 4};
    for (int i = 0; i < 8; i++) assert(quad[i] == turned[i]);
}

// Turned by quarters, clockwise seen from above, after the mirror; the lowest corner stays where the schematic was put.
static void Turns()
{
    using namespace Plan;
    const Turn once{Mirror::None, 1};
    assert(Turn().Plain() && Turn(Mirror::None, 4).Plain() && !once.Plain() && !Turn(Mirror::X).Plain());
    // 5 wide (x), 3 deep (z): its north side (z 0) looks east after a quarter.
    assert(SizeOf(once, 5, 3).x == 3 && SizeOf(once, 5, 3).z == 5 && SizeOf(Turn(Mirror::X, 2), 5, 3).x == 5);
    const Cell north = TurnCell({1, 7, 0}, once, 5, 3);
    assert(north.x == 2 && north.y == 7 && north.z == 1);
    for (Mirror m : {Mirror::None, Mirror::X, Mirror::Z})
        for (int q = 0; q < 4; ++q) {
            const Turn t{m, q};
            const Cell size = SizeOf(t, 40, 21);
            std::vector<char> hit(static_cast<std::size_t>(40 * 21), 0);
            const Grid grid(40, 18, 21);
            for (int i = 0; i < grid.Count(); ++i) {
                const Box3 b = grid.BoxOf(i);
                const Cell off = DrawOffset(b, t, 40, 21), low = LowOf(grid, i, t);
                assert(100 + low.x == BoundsOf(grid, i, {100, 0, 200}, t).lo[0] && low.y == b.y0 && 200 + low.z == BoundsOf(grid, i, {100, 0, 200}, t).lo[2]);
                const Bounds all = BoundsOf(grid, i, {100, 0, 200}, t);
                for (int x = b.x0; x < b.x1; ++x)
                    for (int z = b.z0; z < b.z1; ++z) {
                        // Where the cell's cube is drawn, and where its block is looked for in the world, are one place.
                        const Cell c = TurnCell({x, b.y0, z}, t, 40, 21);
                        assert(c.x >= 0 && c.x < size.x && c.z >= 0 && c.z < size.z);
                        if (!b.y0) assert(!hit[static_cast<std::size_t>(c.x * size.z + c.z)]++);
                        float lx = float(x - b.x0), lz = float(z - b.z0), hx = lx + 1, hz = lz + 1;
                        TurnVertex(lx, lz, t);
                        TurnVertex(hx, hz, t);
                        assert(std::min(lx, hx) + float(off.x) == float(c.x) && std::min(lz, hz) + float(off.z) == float(c.z));
                        assert(100 + c.x >= all.lo[0] && 101 + c.x <= all.hi[0] && 200 + c.z >= all.lo[2] && 201 + c.z <= all.hi[2]);
                    }
            }
        }
}

// Which layers show: all, the one at the feet, or a chosen one; with or without what is under it.
static void LayerChoice()
{
    using namespace Plan;
    assert(LayersOf(LayerAll, false, -1, 20).Has(0) && LayersOf(LayerAll, true, -1, 20).Has(19));
    const Layers one = LayersOf(5, false, -1, 20), under = LayersOf(5, true, -1, 20);   // 5: the fifth from the ground
    assert(one.Has(4) && !one.Has(3) && !one.Has(5) && under.Has(4) && under.Has(0) && !under.Has(5));
    assert(LayersOf(LayerFeet, false, 7, 20).Has(7) && !LayersOf(LayerFeet, false, 7, 20).Has(6) && LayersOf(LayerFeet, true, 7, 20).Has(6));
    assert(!LayersOf(LayerFeet, true, -1, 20).Has(0));          // above or below the schematic: none
    assert(LayersOf(50, false, -1, 20).Has(19));                // another file, not so high: its top layer
    // Only the parts whose layers change are made again: also those that touch one (a face shows or hides there).
    const Box3 low{0, 0, 0, 16, 16, 16}, high{0, 16, 0, 16, 32, 16};
    assert(Touched(low, one, LayersOf(6, false, -1, 40)) && !Touched(high, one, LayersOf(6, false, -1, 40)));
    assert(Touched(high, LayersOf(15, true, -1, 40), LayersOf(16, true, -1, 40)) && !Touched(low, LayersOf(30, true, -1, 40), LayersOf(31, true, -1, 40)));
    assert(!Touched(low, one, one));
    // The arrow keys go round: all, then from the ground up, then all again.
    assert(NextLayer(LayerAll, 1, -1, 3) == 1 && NextLayer(1, 1, -1, 3) == 2 && NextLayer(3, 1, -1, 3) == LayerAll);
    assert(NextLayer(LayerAll, -1, -1, 3) == 3 && NextLayer(1, -1, -1, 3) == LayerAll && NextLayer(9, -1, -1, 3) == 2);
    assert(NextLayer(LayerFeet, 1, 1, 3) == 3 && NextLayer(LayerFeet, -1, 1, 3) == 1);     // from the one at the feet
    assert(NextLayer(LayerFeet, 1, -1, 3) == 1 && NextLayer(LayerAll, 1, -1, 0) == LayerAll);
}

static void Order()
{
    using namespace Plan;
    // Nearest first when building; only what is near enough; farthest first when drawing.
    const Grid grid(64, 16, 16);
    const Cell origin{100, 60, 200};
    std::vector<char> built(4, 0);
    const float eye[3] = {100 + 60, 62, 208};
    assert(NextToBuild(grid, built, origin, Mirror::None, eye, 200) == 3);
    built[3] = 1;
    assert(NextToBuild(grid, built, origin, Mirror::None, eye, 200) == 2);
    built.assign(4, 0);
    assert(NextToBuild(grid, built, origin, Mirror::X, eye, 200) == 0);   // mirrored: the first one stands there
    const float far[3] = {5000, 62, 208};
    assert(NextToBuild(grid, built, origin, Mirror::None, far, 200) == -1);
    built.assign(4, 1);
    assert(NextToBuild(grid, built, origin, Mirror::None, eye, 200) == -1);
    const auto order = FarToNear(grid, origin, Mirror::None, eye);
    assert(order.size() == 4 && order.front() == 0 && order.back() == 3);
    // The most distant built one makes room for a nearer one, not for one just as far.
    built = {1, 1, 0, 0};
    assert(FarthestBuilt(grid, built, origin, Mirror::None, eye) == 0);
    // Behind the camera: not drawn, unless the camera stands in it.
    const float ahead[3] = {1, 0, 0}, back[3] = {-1, 0, 0}, west[3] = {0, 62, 208}, inside[3] = {110, 62, 208};
    assert(InView(grid, 0, origin, Mirror::None, west, ahead) && !InView(grid, 0, origin, Mirror::None, west, back));
    assert(InView(grid, 0, origin, Mirror::None, inside, back) && InView(grid, 0, origin, Mirror::None, inside, ahead));
}

static void Layers()
{
    using namespace Plan;
    LayerFollow f;
    assert(f.Next(70, 60, 20, 1000) == 10);          // feet at 70, the schematic from 60: its layer 10
    assert(f.Next(71, 60, 20, 1100) == 10);          // a jump is not a new layer
    assert(f.Next(70, 60, 20, 1300) == 10);
    assert(f.Next(71, 60, 20, 1400) == 10);
    assert(f.Next(71, 60, 20, 1700) == 11);          // stood there for a while: it is
    assert(f.Next(71, 65, 20, 1710) == 6);           // the schematic was moved: at once
    assert(f.Next(10, 65, 20, 5000) == 6 && f.Next(10, 65, 20, 5400) == -1);   // under it: no layer
    assert(f.Next(200, 65, 20, 6000) == -1 && f.Next(200, 65, 20, 6400) == -1);
}

static void Channel()
{
    Request r{};
    r.load = 3; r.x = -115; r.y = -60; r.z = 38; r.mirror = 1; r.rotation = 1; r.layer = 5; r.below = 1; r.opacity = 60;
    assert(SetPath(r, L"C:\\Users\\a\\schematics\\\u57CE.mcstructure"));
    assert(std::u16string(r.path) == u"C:\\Users\\a\\schematics\\\u57CE.mcstructure");
    assert(!SetPath(r, std::wstring(600, L'a')) && r.path[0] == 0);
    Shared s{};
    assert(!Valid(s, 7));
    Reset(s, 7);
    assert(Valid(s, 7) && !Valid(s, 8));
    s.version++;
    assert(!Valid(s, 7));
    // What the HUD sends is brought into range before the game uses it.
    r.mirror = 99; r.rotation = 7; r.layer = -9; r.opacity = 5000; r.x = 2000000000; r.y = -2000000000;
    static_assert((std::size_t)MaxKinds == (std::size_t)MaxPalette);
    // the right blocks by palette number, only for the load they are about
    Reset(s, 7);
    SetPlaced(s, 3, {5, 0, 2});
    assert(PlacedOf(s, 3).size() == MaxKinds && PlacedOf(s, 3)[0] == 5 && PlacedOf(s, 3)[2] == 2 && PlacedOf(s, 3)[3] == 0);
    assert(PlacedOf(s, 4).empty() && PlacedOf(s, 0).empty());
    SetPlaced(s, 4, std::vector<std::uint32_t>(MaxKinds + 9, 1));
    assert(PlacedOf(s, 4)[MaxKinds - 1] == 1 && PlacedOf(s, 3).empty());
    // what the player carries
    assert(HeldOf(s).empty());
    SetHeld(s, {{"stone", 74}, {"oak_slab", 3}, {std::string(80, 'x'), 1}});
    assert(HeldOf(s).size() == 2 && HeldOf(s).at("stone") == 74 && HeldOf(s).at("oak_slab") == 3);   // a name too long is left out
    std::map<std::string, std::uint32_t> many;
    for (int i = 0; i < 400; ++i) many["item" + std::to_string(i)] = 1;
    SetHeld(s, many);
    assert(HeldOf(s).size() == MaxHeld);
    s.heldCount = 100000;
    assert(HeldOf(s).empty());   // not a sane number
    const Request c = Clean(r);
    assert(c.mirror == 0 && c.rotation == 3 && c.layer == 0 && c.below == 1 && c.opacity == 100 && c.x == 30000000 && c.y == -4096 && c.z == 38 && c.load == 3);
    assert(!Fresh(0, 100, 1000) && Fresh(100, 200, 1000) && !Fresh(100, 1200, 1000) && !Fresh(300, 200, 1000));
}

static void Remembered()
{
    // Each schematic keeps its own place.
    Places p;
    p.Set("castle.mcstructure", {-115, 64, 38, 0});
    p.Set(u8"sub/\u57CE.mcstructure", {1, 2, 3, 2});
    p.Set("castle.mcstructure", {5, 70, 6, 1});
    Places q;
    q.Read(p.Text());
    assert(q.Get("castle.mcstructure") && *q.Get("castle.mcstructure") == (Place{5, 70, 6, 1}));
    assert(q.Get(u8"sub/\u57CE.mcstructure") && q.Get(u8"sub/\u57CE.mcstructure")->mirror == 2 && !q.Get("other"));
    // Rubbish lines are left out; the newest are kept when there are many.
    q.Read("1 2 3 0 a\nx y z\n\n1 2\n9 9 9 7 bad mirror\n4 5 6 1 b c.mcstructure\r\n");
    assert(q.Size() == 2 && q.Get("a") && *q.Get("b c.mcstructure") == (Place{4, 5, 6, 1}));
    for (int i = 0; i < 500; i++) q.Set("f" + std::to_string(i), {i, 0, 0, 0});
    assert(q.Size() == Places::Max && q.Get("f499") && !q.Get("a"));
    // What is typed into X / Y / Z.
    int v = 7;
    assert(Number(L"-115", v) && v == -115);
    assert(Number(L" 38 ", v) && v == 38);
    for (const wchar_t* bad : {L"", L"-", L"12a", L"99999999999", L"1.5"}) assert(!Number(bad, v) && v == 38);
}

// A cube as the item path gives it: six quads, corners at 0 and 1, a texture spot and a colour per face.
Plan::Shape Cube()
{
    static const float q[6][4][3] = {
        {{0, 0, 0}, {0, 0, 1}, {0, 1, 1}, {0, 1, 0}}, {{1, 0, 0}, {1, 1, 0}, {1, 1, 1}, {1, 0, 1}},
        {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}}, {{0, 1, 0}, {0, 1, 1}, {1, 1, 1}, {1, 1, 0}},
        {{0, 0, 0}, {0, 1, 0}, {1, 1, 0}, {1, 0, 0}}, {{0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}}};
    Plan::Shape s;
    for (int f = 0; f < 6; ++f)
        for (int v = 0; v < 4; ++v) {
            s.at.push_back({q[f][v][0], q[f][v][1], q[f][v][2]});
            s.uv.push_back({float(f * 10 + v), float(f)});
            s.colour.push_back(0xFF000000u + unsigned(f));
        }
    return s;
}
void Faces()
{
    const auto cube = Cube();
    for (int f = 0; f < 6; ++f) assert(Plan::FacingOf(&cube.at[std::size_t(f) * 4], {0, 0, 0}) == f);
    const Plan::Vertex cross[4] = {{0, 0, 0}, {1, 0, 1}, {1, 1, 1}, {0, 1, 0}};
    assert(Plan::FacingOf(cross, {0, 0, 0}) == -1);

    // The block's side stands at cell (3, 4, 5), its corners in another order: each corner takes the dress's own spot.
    Plan::Vertex at[8] = {{4, 5, 5}, {4, 5, 6}, {4, 4, 6}, {4, 4, 5}, {3, 4.5f, 5}, {4, 4.5f, 5}, {4, 4.5f, 6}, {3, 4.5f, 6}};
    Plan::Uv uv[8] = {};
    std::uint32_t colour[8] = {1, 1, 1, 1, 7, 7, 7, 7};
    Plan::Redress(at, uv, colour, 8, {3, 4, 5}, cube);
    assert(uv[0].x == 11 && uv[1].x == 12 && uv[2].x == 13 && uv[3].x == 10 && colour[0] == 0xFF000001u);
    assert(uv[4].x == 0 && colour[4] == 7);   // a face inside the block is left alone

    // A cube at a cell, without the faces that touch another cube.
    std::vector<Plan::Vertex> out;
    std::vector<std::uint32_t> colours;
    Plan::AddCube(cube, {2, 0, 1}, [](int f) { return f == 0 || f == 3; }, [&](const Plan::Vertex& v, Plan::Uv, std::uint32_t c, int) {
        out.push_back(v);
        colours.push_back(c);
    });
    assert(out.size() == 16 && out[0].x == 3 && out[0].z == 1 && colours[0] == 0xFF000001u && colours[4] == 0xFF000002u);
    // The cell a face looks at.
    const auto n = Plan::NextTo({2, 0, 1}, 0), u = Plan::NextTo({2, 0, 1}, 3), s = Plan::NextTo({2, 0, 1}, 5);
    assert(n.x == 1 && n.y == 0 && u.y == 1 && u.x == 2 && s.z == 2);
}

// The arrow on a yellow block: on the four sides along its way, a mark on the side it points to.
void Arrows()
{
    using namespace Plan;
    const Shape cube = Cube();
    const auto normalOf = [](const Vertex* q) {   // which side the face is seen from
        const float a[3] = {q[1].x - q[0].x, q[1].y - q[0].y, q[1].z - q[0].z}, b[3] = {q[2].x - q[0].x, q[2].y - q[0].y, q[2].z - q[0].z};
        return std::array<float, 3>{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    };
    for (const bool both : {false, true})
        for (int dir = 0; dir < 6; ++dir) {
            std::vector<Vertex> out;
            std::vector<int> on;
            AddArrow(cube, {3, 4, 5}, dir, both, [](int) { return false; }, [&](const Vertex& v, int facing) { out.push_back(v); on.push_back(facing); });
            assert(out.size() % 4 == 0 && out.size() == (both ? 4u * 3 * 4 : 4u * 2 * 4 + 4));
            float most = -9, least = 9;
            for (std::size_t q = 0; q < out.size(); q += 4) {
                const auto n = normalOf(&out[q]);
                const int f = on[q];
                std::size_t c = 0;   // the cube's own face there, for the way it turns
                while (FacingOf(cube.at.data() + c, Cell{0, 0, 0}) != f) c += 4;
                const auto want = normalOf(&cube.at[c]);
                assert(n[f / 2] * want[f / 2] > 0);
                assert(both ? f / 2 != dir / 2 : f != (dir ^ 1));   // nothing on the back
                for (std::size_t i = q; i < q + 4; ++i) {
                    const float at[3] = {out[i].x - 3, out[i].y - 4, out[i].z - 5};
                    for (int a = 0; a < 3; ++a) {
                        if (a == f / 2) { assert(std::fabs(at[a] - float(f % 2)) < 0.001f); continue; }
                        assert(at[a] > 0.05f && at[a] < 0.95f);
                        if (a == dir / 2) { const float along = (at[a] - 0.5f) * (dir % 2 ? 1.f : -1.f); most = std::max(most, along); least = std::min(least, along); }
                    }
                }
            }
            assert(most > 0.3f && least < -0.3f);
            // The tip is narrow and in front: at the far end along `dir` there is only the middle.
            for (const Vertex& v : out) {
                const float at[3] = {v.x - 3, v.y - 4, v.z - 5};
                if ((at[dir / 2] - 0.5f) * (dir % 2 ? 1.f : -1.f) < most - 0.001f || at[dir / 2] < 0.01f || at[dir / 2] > 0.99f) continue;
                for (int a = 0; a < 3; ++a) if (a != dir / 2 && at[a] > 0.01f && at[a] < 0.99f) assert(std::fabs(at[a] - 0.5f) < 0.001f);
            }
        }
    int faces = 0;
    AddArrow(cube, {0, 0, 0}, 1, false, [](int facing) { return facing == 3; }, [&](const Vertex&, int facing) { assert(facing != 3); ++faces; });
    assert(faces == 3 * 8 + 4);   // a side another yellow block stands on has none
}

void LastUsed()
{
    Places p;
    assert(p.Last().empty());
    p.Set("a.mcstructure", {1, 2, 3, 0});
    p.Set("b.mcstructure", {4, 5, 6, 1});
    p.Set("a.mcstructure", {7, 8, 9, 2});
    assert(p.Last() == "a.mcstructure");
    Places again;
    again.Read(p.Text());
    assert(again.Last() == "a.mcstructure" && again.Size() == 2);
}

// Several can be open at once, one of them shows; each keeps its turn and its layer too (test357).
void Opened()
{
    Places p;
    p.Set("a b.mcstructure", Place{1, -60, 3, 2, 3, 7});
    p.Set("b.mcstructure", Place{4, 5, 6, 0, 0, -1});
    assert(p.Open().empty() && p.NextOpen("b.mcstructure", 1) == "b.mcstructure");
    p.SetOpen("a b.mcstructure", true);
    p.SetOpen("b.mcstructure", true);
    p.SetOpen("farms/c.mcstructure", true);
    p.SetOpen("b.mcstructure", true);   // it keeps its place among them
    assert(p.IsOpen("b.mcstructure") && !p.IsOpen("d") && p.Open().size() == 3);
    p.Set("a b.mcstructure", Place{1, -60, 3, 2, 3, 8});   // used again: the round stays the same
    Places q;
    q.Read(p.Text());
    assert(q.Open() == p.Open() && *q.Get("a b.mcstructure") == (Place{1, -60, 3, 2, 3, 8}) && q.Get("b.mcstructure")->layer == -1 && q.Last() == "a b.mcstructure");
    assert(q.NextOpen("a b.mcstructure", 1) == "b.mcstructure" && q.NextOpen("a b.mcstructure", -1) == "farms/c.mcstructure" &&
           q.NextOpen("farms/c.mcstructure", 1) == "a b.mcstructure" && q.NextOpen("not open", 1) == "a b.mcstructure");
    q.SetOpen("b.mcstructure", false);
    assert(!q.IsOpen("b.mcstructure") && q.Get("b.mcstructure") && q.NextOpen("a b.mcstructure", 1) == "farms/c.mcstructure");
    // Files of older versions, and lines that make no sense.
    q.Read("5 70 6 1 old name.mcstructure\n#3 1 2 3 0 9 0 x\n#3 1 2 3 0 1\n#3 1 2 3 0 1 -5 y\n+ \n+ old name.mcstructure\n");
    assert(q.Size() == 1 && *q.Get("old name.mcstructure") == (Place{5, 70, 6, 1, 0, 0}) && q.Open().size() == 1);
}

// The arrow keys (test357): the four everyday ones at once, all of them after F10.
void ArrowKeys()
{
    using namespace Keys;
    Pad pad;
    const auto at = [&](Down d, std::uint64_t now) { const auto p = pad.Poll(d, now); return p ? static_cast<int>(p->control) * 10 + p->step : -999; };
    const auto is = [](Control c, int step) { return static_cast<int>(c) * 10 + step; };
    const Down none{}, up{true}, down{false, true}, left{false, false, true}, right{false, false, false, true}, more{false, false, false, false, true};
    assert(at(none, 0) == -999 && at(up, 100) == is(Control::Layer, 1) && at(up, 200) == -999);     // held: not at once again
    assert(at(up, 560) == is(Control::Layer, 1) && at(up, 600) == -999 && at(up, 650) == is(Control::Layer, 1));   // ...but after a while, again and again
    assert(at(none, 660) == -999 && at(down, 670) == is(Control::Layer, -1) && at(none, 680) == -999);
    assert(at(left, 700) == is(Control::Show, 1) && at(left, 5000) == -999 && at(none, 5010) == -999);   // a switch does not flicker
    assert(at(right, 5100) == is(Control::Opacity, 1) && at(none, 5110) == -999 && !pad.more);
    // F10: left and right choose, up and down do it. F10 again: back.
    assert(at(more, 6000) == -999 && pad.more && at(more, 9000) == -999 && pad.more && at(none, 9010) == -999);
    assert(pad.chosen == Control::Layer && at(right, 9100) == -999 && pad.chosen == Control::Below && at(none, 9110) == -999);
    assert(at(up, 9200) == is(Control::Below, 1) && at(up, 12000) == -999 && at(none, 12010) == -999);
    assert(at(left, 12100) == -999 && at(none, 12110) == -999 && at(left, 12200) == -999 && pad.chosen == Control::Materials && at(none, 12210) == -999);   // round
    pad.chosen = Control::MoveX;
    assert(at(down, 12300) == is(Control::MoveX, -1) && at(down, 12800) == is(Control::MoveX, -1) && at(none, 12810) == -999);
    assert(at(more, 13000) == -999 && !pad.more && at(none, 13010) == -999 && at(down, 13100) == is(Control::Layer, -1));
    // A key held while the game was not listening (the menu, the chat) does nothing when it listens again.
    pad.Quiet(up);
    assert(at(up, 20000) == -999 && at(up, 30000) == -999 && at(none, 30010) == -999 && at(up, 30020) == is(Control::Layer, 1));
    // How see-through: tens, round.
    assert(NextOpacity(60, 1) == 70 && NextOpacity(100, 1) == 10 && NextOpacity(10, -1) == 100 && NextOpacity(65, 1) == 70 && NextOpacity(65, -1) == 60);
}

void Folder()
{
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / ("schematic-list-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root / "farms" / "iron");
    fs::create_directories(root / "Base.mcstructure");   // a folder with that ending is still a folder
    for (const char* name : {"b tower.mcstructure", "Alpha.MCSTRUCTURE", "note.txt", "farms/one.mcstructure"}) std::ofstream(root / name) << "1234";

    const auto top = ListFolder(root);
    assert(top.size() == 4);
    assert(top[0].folder && top[0].name == L"Base.mcstructure" && top[1].folder && top[1].name == L"farms");   // folders first, by name
    assert(!top[2].folder && top[2].name == L"Alpha" && top[2].file == L"Alpha.MCSTRUCTURE");
    assert(top[3].name == L"b tower" && top[3].file == L"b tower.mcstructure");
    assert(ListFolder(root / "farms").size() == 2);
    assert(ListFolder(root / "gone").empty());

    assert(Matching(top, L"").size() == 4);
    const auto found = Matching(top, L"  TOW ");
    assert(found.size() == 1 && found[0].name == L"b tower");
    assert(Matching(top, L"zzz").empty());
    fs::remove_all(root);

    // The folder shown and a file in it, as one name ("farms/iron/one.mcstructure"): what its place is kept under.
    assert(Join({}, L"a.mcstructure") == L"a.mcstructure");
    assert(Join({L"farms", L"iron"}, L"a.mcstructure") == L"farms/iron/a.mcstructure");
    assert(FolderOf(L"farms/iron/a.mcstructure") == (std::vector<std::wstring>{L"farms", L"iron"}));
    assert(FolderOf(L"a.mcstructure").empty());
    assert(LeafOf(L"farms/a.mcstructure") == L"a.mcstructure" && LeafOf(L"a") == L"a");
    assert(Inside(L"farms/a.mcstructure") && !Inside(L"../a.mcstructure") && !Inside(L"farms/../../a") && !Inside(L"/a") && !Inside(L"C:/a") && !Inside(L""));

    assert(Commas(0) == L"0" && Commas(999) == L"999" && Commas(1000) == L"1,000" && Commas(1234567) == L"1,234,567");
}

void Loading()
{
    // A number for each Load: never 0, never the last one, and not the one a HUD started later begins with.
    assert(NextLoad(0, 0) != 0);
    assert(NextLoad(NextLoad(0, 5000), 5000) != NextLoad(0, 5000));
    assert(NextLoad(0, 5000) != NextLoad(0, 90000));
    std::uint32_t last = 0;
    for (int i = 0; i < 1000; ++i) { const std::uint32_t next = NextLoad(last, 123); assert(next != 0 && next != last); last = next; }

    // How far the box is from the player's feet: 0 inside it, else the longest side of the way there.
    const Place at{10, 60, 20, 0};
    assert(BlocksAway(at, 5, 4, 3, 12, 61, 21) == 0);
    assert(BlocksAway(at, 5, 4, 3, 14, 63, 22) == 0);
    assert(BlocksAway(at, 5, 4, 3, 15, 61, 21) == 1);
    assert(BlocksAway(at, 5, 4, 3, 0, 61, 21) == 10);
    assert(BlocksAway(at, 5, 4, 3, 12, 0, 222) == 200);
}

// The thin box round the whole schematic: 12 bars of six faces, each as the game's own cube turns its faces.
void Frame()
{
    const auto cube = Cube();
    std::vector<Plan::Vertex> out;
    Plan::AddFrame(cube, 9, 7, 11, 0.05f, [&](const Plan::Vertex& v, int facing) { assert(facing >= 0 && facing < 6); out.push_back(v); });
    assert(out.size() == 12 * 24);
    float lo[3] = {9, 9, 9}, hi[3] = {0, 0, 0};
    for (const auto& v : out) {
        const float at[3] = {v.x, v.y, v.z};
        const int size[3] = {9, 7, 11};
        int edges = 0;
        for (int a = 0; a < 3; ++a) {
            lo[a] = std::min(lo[a], at[a]); hi[a] = std::max(hi[a], at[a]);
            edges += std::fabs(at[a]) <= 0.0501f || std::fabs(at[a] - float(size[a])) <= 0.0501f;
        }
        assert(edges >= 2);   // every corner of a bar lies on one of the box's edges
    }
    for (int a = 0; a < 3; ++a) assert(std::fabs(lo[a] + 0.05f) < 1e-5f);
    assert(std::fabs(hi[0] - 9.05f) < 1e-5f && std::fabs(hi[1] - 7.05f) < 1e-5f && std::fabs(hi[2] - 11.05f) < 1e-5f);
    std::set<std::vector<float>> bars;
    for (std::size_t b = 0; b < 12; ++b) {
        float middle[3] = {};
        for (std::size_t i = 0; i < 24; ++i) { const auto& v = out[b * 24 + i]; middle[0] += v.x / 24; middle[1] += v.y / 24; middle[2] += v.z / 24; }
        bars.insert({std::round(middle[0] * 10), std::round(middle[1] * 10), std::round(middle[2] * 10)});
    }
    assert(bars.size() == 12);
}

// The sample goes through the depth test twice: unseen first (its nearest surface's depth), then in colour. The author's
// screenshot of 2026-12-24 had the thin box, cut off by blocks that could not be seen: both went to the same depth, and a
// picture as far away as what is there already is thrown away.
static void TestBothPassesShow()
{
    const auto depth = [](float blocks, bool reversed) {      // what a 32-bit depth buffer keeps; near plane 0.025 blocks
        const float z = 0.025f / blocks;
        return reversed ? z : 1.f - z;
    };
    for (const bool reversed : {false, true})
        for (float d = 0.3f; d <= 128.f; d *= 1.07f) {
            const auto nearer = [&](float a, float b) { return reversed ? depth(a, true) > depth(b, true) : depth(a, false) < depth(b, false); };
            assert(nearer(d * Plan::kBehind, d * Plan::kBehindUnseen));          // the colour comes through its own depth
            assert(nearer(d, d * Plan::kBehind));                                // a real block in the same place hides it
            assert(nearer(d * Plan::kBehindUnseen, (d + 0.5f) * Plan::kBehind)); // the sample's inside stays hidden
        }
}

int main()
{
    TestBothPassesShow();
    Faces(); Frame();
    Parsing();
    Format2(); Limits(); Sections(); Mirrors(); Turns(); LayerChoice(); Order(); Layers(); Channel(); Arrows(); Remembered(); LastUsed(); Opened(); ArrowKeys(); Folder(); Loading();
    std::puts("PASS schematic");
}
