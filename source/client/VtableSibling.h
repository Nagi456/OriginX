#pragma once
// A derived class's override of a virtual function, found from the base class's vtable (2026-12-07).
//
// Full Bright under Vibrant Visuals: the game has a second light builder whose vtable is the base builder's with
// createBaseLightTextureData replaced (26.51.1 0x692CD30, 26.60.5 0x70FFC70, 26.45.1 0x69F61D0). Its own night vision
// never went through the base function we hook. Searching the exe's read-only data finds it on every build, 26.62.1
// included (no image of that one here): the base function's address sits in the base vtable after three entries;
// another vtable with the same three entries followed by a different function is the override.
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace MyClientGame {
// words: the exe's read-only data (vtables), size in bytes; [textBegin, textEnd): its code. Returns the override, or 0
// when there is none, or more than one different one (then it is not known which is meant).
inline uintptr_t SiblingOverride(const unsigned char* words, size_t size, uintptr_t textBegin, uintptr_t textEnd,
                                 uintptr_t target)
{
    const size_t count = size / 8;
    auto at = [&](size_t i) { uint64_t v; std::memcpy(&v, words + i * 8, 8); return static_cast<uintptr_t>(v); };
    auto code = [&](uintptr_t p) { return p >= textBegin && p < textEnd; };
    uintptr_t found = 0;
    for (size_t i = 3; i < count; ++i) {
        if (at(i) != target) continue;
        const uintptr_t a = at(i - 3), b = at(i - 2), c = at(i - 1);
        if (!code(a) || !code(b) || !code(c)) continue;
        for (size_t k = 3; k < count; ++k) {
            if (at(k - 3) != a || at(k - 2) != b || at(k - 1) != c) continue;
            const uintptr_t next = at(k);
            if (next == target || !code(next)) continue;
            if (found && found != next) return 0;
            found = next;
        }
    }
    return found;
}
} // namespace MyClientGame
