#pragma once
// Item::mFullName ("minecraft:diamond_helmet") without trusting one fixed offset (2026-12-11).
//
// 26.70.3 moved the field: reading it at 26.62's 0x120 took a std::string from the wrong bytes and crashed in
// SampleArmor (access violation copying the "string"). A HashedString carries its own check: its first 8 bytes are
// the hash of its text. So a candidate offset is used only when the text there is readable, looks like an id
// ("namespace:name") and hashes to the stored value. The layout table's offset is tried first, then the rest of
// the object's front; the first match is kept for the process.
#if defined(_WIN32)
#include <windows.h>
#endif
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace MyClientGame {

// Whether n bytes at p may be read (committed, readable, not a guard page): guards every read of a name whose offset may be wrong.
inline bool ReadableMemory(const std::byte* p, std::size_t n)
{
#if defined(_WIN32)
    while (n)
    {
        MEMORY_BASIC_INFORMATION info{};
        if (!p || !VirtualQuery(p, &info, sizeof info) || info.State != MEM_COMMIT) return false;
        if (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
        if (!(info.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                              PAGE_EXECUTE_WRITECOPY))) return false;
        const auto end = static_cast<const std::byte*>(info.BaseAddress) + info.RegionSize;
        const auto here = static_cast<std::size_t>(end - p);
        if (here >= n) return true;
        p = end;
        n -= here;
    }
    return true;
#else
    return p && n;
#endif
}

} // namespace MyClientGame

namespace MyClientGame::ItemName {

// HashedString::computeHash (multiply, then xor; the char is sign-extended as the game's code does).
constexpr std::uint64_t Hash(std::string_view text)
{
    if (text.empty()) return 0;
    std::uint64_t hash = 0xCBF29CE484222325ull;
    for (char c : text) hash = static_cast<std::uint64_t>(static_cast<std::int64_t>(c)) ^ (0x100000001B3ull * hash);
    return hash;
}

// MSVC std::string: 16-byte buffer or heap pointer, then size, then capacity (heap when capacity >= 16).
inline constexpr std::size_t kTextAt = 8, kSizeAt = 8 + 16, kCapacityAt = 8 + 24, kHashedSize = 8 + 32 + 8;

inline bool LooksLikeId(std::string_view text)
{
    const auto colon = text.find(':');
    if (colon == text.npos || colon == 0 || colon + 1 == text.size()) return false;
    for (unsigned char c : text)
        if (c < 0x21 || c > 0x7E) return false;
    return true;
}

// The text of the MSVC std::string at `s`, empty when it does not look like one: a sane size and capacity, readable
// bytes, printable characters. `readable(p, n)` says whether n bytes at p may be read; it guards the heap text
// pointer, which is whatever the bytes there happen to be at a wrong offset.
template <class Readable>
std::string_view StringAt(const std::byte* s, Readable&& readable)
{
    constexpr std::size_t sizeAt = kSizeAt - kTextAt, capacityAt = kCapacityAt - kTextAt;
    if (!readable(s, capacityAt + 8)) return {};
    std::uint64_t size = 0, capacity = 0;
    std::memcpy(&size, s + sizeAt, 8);
    std::memcpy(&capacity, s + capacityAt, 8);
    if (!size || size > 256 || capacity < 15 || size > capacity) return {};
    const char* text = reinterpret_cast<const char*>(s);
    if (capacity >= 16)
    {
        std::memcpy(&text, s, sizeof text);
        if (!text || !readable(reinterpret_cast<const std::byte*>(text), static_cast<std::size_t>(size))) return {};
    }
    const std::string_view view(text, static_cast<std::size_t>(size));
    for (unsigned char c : view)
        if (c < 0x20 || c > 0x7E) return {};
    return view;
}

// The text of the HashedString at `hashed` when its stored hash matches it, else empty.
template <class Readable>
std::string_view HashedAt(const std::byte* hashed, Readable&& readable)
{
    if (!readable(hashed, 8)) return {};
    std::uint64_t hash = 0;
    std::memcpy(&hash, hashed, 8);
    if (!hash) return {};
    const std::string_view view = StringAt(hashed + kTextAt, readable);
    return !view.empty() && Hash(view) == hash ? view : std::string_view{};
}

// The id text ("namespace:name") of the HashedString at `hashed`, empty when it is not one.
template <class Readable>
std::string_view TextAt(const std::byte* hashed, Readable&& readable)
{
    const std::string_view view = HashedAt(hashed, readable);
    return view.size() >= 3 && LooksLikeId(view) ? view : std::string_view{};
}

// The offset of the full name in `item`: `first` (the layout table's) when it checks out, else the first offset in
// [from, to) in steps of 8 that does. -1 when none does (the caller then shows no name).
template <class Readable>
int FindOffset(const std::byte* item, unsigned first, unsigned from, unsigned to, Readable&& readable)
{
    if (!TextAt(item + first, readable).empty()) return static_cast<int>(first);
    for (unsigned at = from; at < to; at += 8)
        if (at != first && !TextAt(item + at, readable).empty()) return static_cast<int>(at);
    return -1;
}

} // namespace MyClientGame::ItemName
