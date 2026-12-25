// g++ -std=c++17 -Wall -Wextra -I. tests/cape_size_gate.cpp
#include "client/CapeSizeGate.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>

int main(int argc, char** argv)
{
    using namespace MyClientCapeGate;
    // 26.51.1 bytes at rva 0x44855AE.
    const std::vector<uint8_t> code = {
        0x4C,0x8B,0x78,0x50, 0x49,0x81,0xBF,0xF8,0x00,0x00,0x00,0x00,0x20,0x00,0x00, 0x0F,0x85,0x32,0x03,0x00,0x00,
        0x41,0x83,0xBF,0xD4,0x00,0x00,0x00,0x40, 0x0F,0x85,0x24,0x03,0x00,0x00,
        0x41,0x83,0xBF,0xD8,0x00,0x00,0x00,0x20, 0x0F,0x85,0x16,0x03,0x00,0x00,
        0x41,0x83,0xBF,0xD0,0x00,0x00,0x00,0x04, 0x0F,0x85,0x08,0x03,0x00,0x00};
    std::vector<uint8_t> buf(16, 0xCC);
    buf.insert(buf.end(), code.begin(), code.end());
    buf.insert(buf.end(), 64, 0xCC);
    auto j = FindSizeJumps(buf.data(), buf.data() + buf.size());
    assert(j.size() == 3 && j[0] == 16 + 15 && j[1] == 16 + 29 && j[2] == 16 + 43);
    // A 26.60-style layout (offsets 0x20 lower, other register) still matches.
    auto other = buf;
    other[16 + 7] = 0xD8; other[16 + 24] = 0xB4; other[16 + 38] = 0xB8; other[16 + 6] = 0xBE; other[16 + 23] = 0xBE; other[16 + 37] = 0xBE;
    assert(FindSizeJumps(other.data(), other.data() + other.size()).size() == 3);
    // Height not next to width: no match.
    auto wrong = buf; wrong[16 + 38] = 0xDC;
    assert(FindSizeJumps(wrong.data(), wrong.data() + wrong.size()).empty());
    // Optional: the whole stored game image (argv[1]) has exactly one match.
    if (argc > 1) {
        std::ifstream f(argv[1], std::ios::binary);
        std::vector<uint8_t> img((std::istreambuf_iterator<char>(f)), {});
        std::vector<size_t> starts;
        auto all = FindSizeJumps(img.data() + 0x1000, img.data() + 0x1000 + 0xE5A5C00, &starts);
        std::printf("image matches %zu\n", starts.size());
        for (size_t s : starts) std::printf("  at rva 0x%zX\n", s + 0x1000);
        assert(starts.size() == 1 && starts[0] + 0x1000 == 0x44855B2);
    }
    std::puts("cape_size_gate ok");
}
