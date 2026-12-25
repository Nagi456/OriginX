// client/game/ItemName.h: finding Item::mFullName by its own hash (26.70.3 moved the field).
#include "../client/game/ItemName.h"

#include <cassert>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

using namespace MyClientGame::ItemName;

namespace {
// Writes a fake MSVC HashedString (hash, string, last match) at `at`.
void PutHashed(std::vector<std::byte>& item, size_t at, const std::string& text, const char* heap, bool rightHash = true)
{
    const std::uint64_t hash = rightHash ? Hash(text) : Hash(text) + 1;
    std::memcpy(item.data() + at, &hash, 8);
    if (heap) std::memcpy(item.data() + at + kTextAt, &heap, sizeof heap);
    else std::memcpy(item.data() + at + kTextAt, text.data(), text.size());
    const std::uint64_t size = text.size(), capacity = heap ? 31 : 15;
    std::memcpy(item.data() + at + kSizeAt, &size, 8);
    std::memcpy(item.data() + at + kCapacityAt, &capacity, 8);
}
// Readable: the fake item and the heap texts, nothing else (like VirtualQuery in the game).
std::vector<std::pair<const std::byte*, size_t>> mapped;
bool Readable(const std::byte* p, size_t n)
{
    for (auto [at, size] : mapped)
        if (p >= at && p + n <= at + size) return true;
    return false;
}
auto everything = [](const std::byte* p, size_t n) { return Readable(p, n); };
template <class T> void Map(const T& block) { mapped.emplace_back(reinterpret_cast<const std::byte*>(block.data()), block.size()); }
}

int main()
{
    // The game's hash: multiply, then xor (not FNV-1a).
    assert(Hash("") == 0);
    assert(Hash("a") == (0xCBF29CE484222325ull * 0x100000001B3ull ^ 'a'));

    assert(LooksLikeId("minecraft:stone"));
    assert(!LooksLikeId("minecraft"));
    assert(!LooksLikeId(":stone"));
    assert(!LooksLikeId("minecraft:"));
    assert(!LooksLikeId("mine craft:x"));

    // 26.62: at the table's offset, short text kept inline.
    {
        std::vector<std::byte> item(0x200);
        Map(item);
        PutHashed(item, 0x120, "minecraft:stone", nullptr);
        assert(FindOffset(item.data(), 0x120, 0xE0, 0x1C0, everything) == 0x120);
        assert(TextAt(item.data() + 0x120, everything) == "minecraft:stone");
    }
    // 26.70: moved; the table's offset holds other bytes (here a namespace string without a hash), the name is
    // further on and on the heap.
    {
        static const std::string heap = "minecraft:diamond_helmet";
        std::vector<std::byte> item(0x200);
        Map(item); Map(heap);
        PutHashed(item, 0x120, "minecraft", nullptr);   // no colon: not an id
        PutHashed(item, 0xF8, "diamond_helmet", nullptr); // raw name id: hashed, but no namespace
        PutHashed(item, 0x138, heap, heap.c_str());
        assert(FindOffset(item.data(), 0x120, 0xE0, 0x1C0, everything) == 0x138);
        assert(TextAt(item.data() + 0x138, everything) == heap);
    }
    // A wrong hash, an unreadable heap pointer, or nothing at all: no name, never a guess.
    {
        std::vector<std::byte> item(0x200);
        Map(item);
        PutHashed(item, 0x120, "minecraft:stone", nullptr, false);
        assert(FindOffset(item.data(), 0x120, 0xE0, 0x1C0, everything) == -1);
        static const std::string heap = "minecraft:iron_boots_long";
        Map(heap);
        PutHashed(item, 0x150, heap, heap.c_str());
        const std::byte* text = reinterpret_cast<const std::byte*>(heap.c_str());
        auto notHeap = [text](const std::byte* p, size_t n) { return p != text && Readable(p, n); };
        assert(FindOffset(item.data(), 0x120, 0xE0, 0x1C0, notHeap) == -1);
        assert(FindOffset(item.data(), 0x120, 0xE0, 0x1C0, everything) == 0x150);
    }
    {
        std::vector<std::byte> item(0x200, std::byte{0xFF});   // garbage sizes and a non-canonical "pointer"
        Map(item);
        assert(FindOffset(item.data(), 0x120, 0xE0, 0x1C0, everything) == -1);
    }
    // A plain std::string (BlockType::mDescriptionId, "tile.stone"): printable text of a sane size, else nothing.
    {
        std::vector<std::byte> type(0x40);
        Map(type);
        PutHashed(type, 0, "tile.stone", nullptr);   // the string part starts at +8
        assert(StringAt(type.data() + kTextAt, everything) == "tile.stone");
        const std::uint64_t huge = 1u << 20;
        std::memcpy(type.data() + kSizeAt, &huge, 8);
        assert(StringAt(type.data() + kTextAt, everything).empty());
        std::vector<std::byte> junk(0x40, std::byte{0x01});   // size and capacity garbage
        Map(junk);
        assert(StringAt(junk.data(), everything).empty());
    }
    // A block tag (HashedString, no namespace needed): kept when the hash matches; the id check is TextAt's only.
    {
        std::vector<std::byte> tag(0x40);
        Map(tag);
        PutHashed(tag, 0, "stone", nullptr);
        assert(HashedAt(tag.data(), everything) == "stone");
        assert(TextAt(tag.data(), everything).empty());
        PutHashed(tag, 0, "stone", nullptr, false);
        assert(HashedAt(tag.data(), everything).empty());
    }
    // BlockType's full name: 26.62 keeps it at mNameInfo (0x90) + mFullName (0x50); found the same way as an item's.
    {
        std::vector<std::byte> type(0x200);
        Map(type);
        PutHashed(type, 0x8, "tile.stone", nullptr);
        PutHashed(type, 0xE0, "minecraft:stone", nullptr);
        assert(FindOffset(type.data(), 0xE0, 0x40, 0x200 - kHashedSize, everything) == 0xE0);
    }
    std::puts("item_name ok");
}
