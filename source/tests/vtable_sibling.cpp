// g++ -std=c++17 -Wall -Wextra -Werror -I. tests/vtable_sibling.cpp -o /tmp/vtable-sibling
// With no arguments: the unit checks. With IMAGE BASE TEXT_BEGIN TEXT_END RDATA_BEGIN RDATA_END TARGET (hex RVAs, BASE
// the address the image's pointers were made for): prints the override's RVA (0 when none or several).
#include "client/VtableSibling.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

int main(int argc, char** argv)
{
    using MyClientGame::SiblingOverride;
    if (argc == 8) {
        std::ifstream in(argv[1], std::ios::binary);
        std::vector<char> image((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        auto hex = [](const char* s) { return static_cast<uintptr_t>(std::strtoull(s, nullptr, 16)); };
        const uintptr_t base = hex(argv[2]), rdataBegin = hex(argv[5]), rdataEnd = hex(argv[6]);
        if (rdataEnd > image.size()) return 2;
        const uintptr_t found = SiblingOverride(reinterpret_cast<const unsigned char*>(image.data()) + rdataBegin,
                                                rdataEnd - rdataBegin, base + hex(argv[3]), base + hex(argv[4]), base + hex(argv[7]));
        std::printf("0x%llX\n", static_cast<unsigned long long>(found ? found - base : 0));
        return 0;
    }
    const uintptr_t text = 0x1000, textEnd = 0x9000;
    auto run = [&](std::vector<uint64_t> words, uint64_t target) {
        return SiblingOverride(reinterpret_cast<const unsigned char*>(words.data()), words.size() * 8, text, textEnd, target);
    };
    // base vtable [.., a, b, c, create] and a derived one [.., a, b, c, override]
    CHECK(run({0, 0x1100, 0x1200, 0x1300, 0x2000, 0, 0x1100, 0x1200, 0x1300, 0x3000, 0}, 0x2000) == 0x3000);
    // the derived one first in memory
    CHECK(run({0x1100, 0x1200, 0x1300, 0x3000, 0x1100, 0x1200, 0x1300, 0x2000}, 0x2000) == 0x3000);
    // no derived class: nothing
    CHECK(run({0, 0x1100, 0x1200, 0x1300, 0x2000, 0}, 0x2000) == 0);
    // two different overrides: not sure which, nothing
    CHECK(run({0x1100, 0x1200, 0x1300, 0x2000, 0x1100, 0x1200, 0x1300, 0x3000, 0x1100, 0x1200, 0x1300, 0x4000}, 0x2000) == 0);
    // the same override in two places (two copies of one vtable) is still one answer
    CHECK(run({0x1100, 0x1200, 0x1300, 0x2000, 0x1100, 0x1200, 0x1300, 0x3000, 0x1100, 0x1200, 0x1300, 0x3000}, 0x2000) == 0x3000);
    // what follows must be code; the three before the target must be code too
    CHECK(run({0x1100, 0x1200, 0x1300, 0x2000, 0x1100, 0x1200, 0x1300, 0x77}, 0x2000) == 0);
    CHECK(run({0x11, 0x1200, 0x1300, 0x2000, 0x11, 0x1200, 0x1300, 0x3000}, 0x2000) == 0);
    // the target not there at all, or too near the start to have three before it
    CHECK(run({0x1100, 0x1200, 0x1300, 0x1400}, 0x2000) == 0);
    CHECK(run({0x1300, 0x2000, 0x1300, 0x3000}, 0x2000) == 0);
    // a size that is not a whole number of words: the tail is ignored
    {
        std::vector<uint64_t> words{0x1100, 0x1200, 0x1300, 0x2000, 0x1100, 0x1200, 0x1300, 0x3000};
        CHECK(SiblingOverride(reinterpret_cast<const unsigned char*>(words.data()), words.size() * 8 - 3, text, textEnd, 0x2000) == 0);
        CHECK(SiblingOverride(reinterpret_cast<const unsigned char*>(words.data()), words.size() * 8, text, textEnd, 0x2000) == 0x3000);
    }
    if (failures) return 1;
    std::printf("PASS: vtable sibling\n");
    return 0;
}
