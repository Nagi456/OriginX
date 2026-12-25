#pragma once
// Schematic: reading a .mcstructure (what a Structure Block exports: little-endian NBT). Shared by the HUD (the file
// list's size and block count) and the DLL (the blocks it draws). Nothing of Windows or of the game: tests/schematic.cpp.
//   size                                      [x, y, z]
//   structure.block_indices[0]                a palette number per cell, -1 = nothing; z runs fastest, then y, then x
//                                             (format_version 1: a list of ints; 2, what 26.51 writes: an int array)
//   structure.palette.default.block_palette   [{name, states, version}]
// Layer 1 (water in blocks), entities and block entities (chest contents, sign text) are skipped.
// A file that is damaged or too big is refused as a whole.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace MyClientSchematic {

constexpr std::size_t MaxFile = 16u << 20, MaxCells = 1'000'000, MaxPalette = 4096;
constexpr int MaxSide = 256, MaxDepth = 64;

struct State {
    enum Kind : std::uint8_t { Byte, Int, String };
    std::string name;
    Kind kind = Byte;
    std::int32_t number = 0;
    std::string text;
};
struct PaletteBlock {
    std::string name;
    std::vector<State> states;
    std::int32_t version = 0;
    bool Nothing() const { return name == "minecraft:air" || name == "minecraft:structure_void" || name == "air"; }
};
struct Structure_ {
    int sx = 0, sy = 0, sz = 0;
    std::vector<std::int16_t> cells;
    std::vector<PaletteBlock> palette;
    std::size_t IndexOf(int x, int y, int z) const { return (static_cast<std::size_t>(x) * sy + y) * sz + z; }
    // The palette number at a cell; -1 outside or where the file says "nothing".
    int At(int x, int y, int z) const
    {
        if (x < 0 || y < 0 || z < 0 || x >= sx || y >= sy || z >= sz) return -1;
        return cells[IndexOf(x, y, z)];
    }
    std::size_t Blocks() const
    {
        std::size_t n = 0;
        for (const std::int16_t c : cells) n += c >= 0 && !palette[static_cast<std::size_t>(c)].Nothing();
        return n;
    }
};

enum class Error : std::uint32_t { None, NotAStructure, Broken, TooBig, NoFile };
inline const char* ErrorText(Error e)
{
    switch (e) {
    case Error::NotAStructure: return "Not a .mcstructure file";
    case Error::Broken: return "The file is damaged";
    case Error::TooBig: return "Too big (16 MB, 256 a side, 1,000,000 cells at most)";
    case Error::NoFile: return "The file cannot be read";
    default: return "";
    }
}

namespace Detail {
enum : std::uint8_t { TEnd, TByte, TShort, TInt, TLong, TFloat, TDouble, TBytes, TString, TList, TCompound, TInts };

struct Reader {
    const std::uint8_t* at;
    const std::uint8_t* end;
    bool ok = true;
    std::size_t Left() const { return static_cast<std::size_t>(end - at); }
    bool Need(std::size_t n)
    {
        if (ok && Left() >= n) return true;
        ok = false;
        return false;
    }
    std::uint8_t U8() { return Need(1) ? *at++ : 0; }
    std::uint16_t U16()
    {
        if (!Need(2)) return 0;
        const auto v = static_cast<std::uint16_t>(at[0] | at[1] << 8);
        at += 2;
        return v;
    }
    std::int32_t I32()
    {
        if (!Need(4)) return 0;
        const std::uint32_t v = at[0] | static_cast<std::uint32_t>(at[1]) << 8 | static_cast<std::uint32_t>(at[2]) << 16 |
                                static_cast<std::uint32_t>(at[3]) << 24;
        at += 4;
        return static_cast<std::int32_t>(v);
    }
    std::string_view Str()
    {
        const std::size_t n = U16();
        if (!Need(n)) return {};
        const std::string_view s(reinterpret_cast<const char*>(at), n);
        at += n;
        return s;
    }
    void Skip(std::size_t n) { if (Need(n)) at += n; }
    // A list's head: its element type and how many. A list longer than the file could hold is damaged.
    std::uint8_t List(std::size_t& count)
    {
        const std::uint8_t type = U8();
        const std::int32_t n = I32();
        count = 0;
        if (n < 0 || type > TInts || (type == TEnd && n > 0) || static_cast<std::size_t>(n > 0 ? n : 0) > Left()) { ok = false; return TEnd; }
        count = static_cast<std::size_t>(n);
        return type;
    }
    void SkipValue(std::uint8_t type, int depth)
    {
        if (!ok || depth > MaxDepth) { ok = false; return; }
        switch (type) {
        case TByte: Skip(1); break;
        case TShort: Skip(2); break;
        case TInt: case TFloat: Skip(4); break;
        case TLong: case TDouble: Skip(8); break;
        case TString: Str(); break;
        case TBytes: case TInts: {
            const std::int32_t n = I32();
            if (n < 0) { ok = false; return; }
            Skip(static_cast<std::size_t>(n) * (type == TInts ? 4 : 1));
            break;
        }
        case TList: {
            std::size_t n = 0;
            const std::uint8_t of = List(n);
            for (std::size_t i = 0; i < n && ok; ++i) SkipValue(of, depth + 1);
            break;
        }
        case TCompound:
            for (std::uint8_t t = U8(); ok && t != TEnd; t = U8()) { Str(); SkipValue(t, depth + 1); }
            break;
        default: ok = false;
        }
    }
    // Every named tag of a compound: `take(name, type)` returns whether it read the value itself.
    template <class Take>
    void Compound(int depth, Take&& take)
    {
        if (depth > MaxDepth) { ok = false; return; }
        for (std::uint8_t t = U8(); ok && t != TEnd; t = U8()) {
            const std::string_view name = Str();
            if (!ok) return;
            if (!take(name, t)) SkipValue(t, depth + 1);
        }
    }
};

inline void ReadStates(Reader& r, PaletteBlock& block, int depth)
{
    r.Compound(depth, [&](std::string_view name, std::uint8_t type) {
        State s;
        s.name = name;
        if (type == TByte) { s.kind = State::Byte; s.number = static_cast<std::int8_t>(r.U8()); }
        else if (type == TInt) { s.kind = State::Int; s.number = r.I32(); }
        else if (type == TString) { s.kind = State::String; s.text = r.Str(); }
        else return false;
        if (r.ok) block.states.push_back(std::move(s));
        return true;
    });
}
}  // namespace Detail

inline Error Parse(const std::uint8_t* data, std::size_t size, Structure_& out)
{
    using namespace Detail;
    out = {};
    if (size > MaxFile) return Error::TooBig;
    if (!data || size < 4 || data[0] != TCompound) return Error::NotAStructure;
    Reader r{data + 1, data + size};
    r.Str();   // the root's name (empty)
    if (!r.ok) return Error::NotAStructure;

    Structure_ s;
    bool haveSize = false, haveCells = false, havePalette = false, tooBig = false;
    std::vector<std::int32_t> cells;
    const auto readPalette = [&](std::string_view name, std::uint8_t type) {
        if (name != "block_palette" || type != TList || havePalette) return false;
        std::size_t n = 0;
        const std::uint8_t of = r.List(n);
        if (!r.ok) return true;
        if (n && of != TCompound) { r.ok = false; return true; }
        if (n > MaxPalette) { tooBig = true; r.ok = false; return true; }
        s.palette.resize(n);
        for (PaletteBlock& block : s.palette) {
            if (!r.ok) break;
            r.Compound(5, [&](std::string_view key, std::uint8_t t) {
                if (key == "name" && t == TString) { block.name = r.Str(); return true; }
                if (key == "states" && t == TCompound) { ReadStates(r, block, 6); return true; }
                if (key == "version" && t == TInt) { block.version = r.I32(); return true; }
                return false;
            });
            if (block.name.empty()) r.ok = false;
        }
        havePalette = r.ok;
        return true;
    };
    r.Compound(0, [&](std::string_view name, std::uint8_t type) {
        if (name == "size" && type == TList && !haveSize) {
            std::size_t n = 0;
            const std::uint8_t of = r.List(n);
            if (!r.ok) return true;
            if (of != TInt || n != 3) { r.ok = false; return true; }
            s.sx = r.I32(); s.sy = r.I32(); s.sz = r.I32();
            haveSize = r.ok;
            return true;
        }
        if (name != "structure" || type != TCompound) return false;
        r.Compound(1, [&](std::string_view key, std::uint8_t t) {
            if (key == "block_indices" && t == TList && !haveCells) {
                std::size_t layers = 0;
                const std::uint8_t of = r.List(layers);
                if (!r.ok) return true;
                if ((of != TList && of != TInts) || layers == 0) { r.ok = false; return true; }
                for (std::size_t layer = 0; layer < layers && r.ok; ++layer) {
                    if (layer) { r.SkipValue(of, 3); continue; }
                    std::size_t n = 0;
                    if (of == TInts) {
                        const std::int32_t count = r.I32();
                        if (count < 0) r.ok = false;
                        else n = static_cast<std::size_t>(count);
                    } else {
                        const std::uint8_t cell = r.List(n);
                        if (n && cell != TInt) r.ok = false;
                    }
                    if (!r.ok) break;
                    if (n > MaxCells) { tooBig = true; r.ok = false; break; }
                    if (!r.Need(n * 4)) break;
                    cells.resize(n);
                    for (std::int32_t& c : cells) c = r.I32();
                }
                haveCells = r.ok;
                return true;
            }
            if (key != "palette" || t != TCompound) return false;
            r.Compound(2, [&](std::string_view which, std::uint8_t k) {
                if (which != "default" || k != TCompound) return false;
                r.Compound(3, readPalette);
                return true;
            });
            return true;
        });
        return true;
    });
    if (tooBig) return Error::TooBig;
    if (!r.ok) return Error::Broken;
    if (!haveSize || !haveCells || !havePalette) return Error::NotAStructure;
    if (s.sx <= 0 || s.sy <= 0 || s.sz <= 0) return Error::Broken;
    if (s.sx > MaxSide || s.sy > MaxSide || s.sz > MaxSide || static_cast<std::size_t>(s.sx) * s.sy * s.sz > MaxCells) return Error::TooBig;
    if (cells.size() != static_cast<std::size_t>(s.sx) * s.sy * s.sz) return Error::Broken;
    s.cells.resize(cells.size());
    for (std::size_t i = 0; i < cells.size(); ++i) {
        if (cells[i] < -1 || cells[i] >= static_cast<std::int32_t>(s.palette.size())) return Error::Broken;
        s.cells[i] = static_cast<std::int16_t>(cells[i]);
    }
    out = std::move(s);
    return Error::None;
}

}  // namespace MyClientSchematic
