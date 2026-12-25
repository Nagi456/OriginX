#pragma once
// Cape HD (docs/superpowers/specs/2026-11-19-cape-hd-render-design.md, option 3): the game registers a skin's cape
// texture only when the cape picture is exactly 64x32, 0x2000 bytes and RGBA8 (26.51.1 rva 0x44855B2):
//   cmp qword [r+F8],2000 / jne skip ; cmp dword [r+D4],40 / jne skip ; cmp dword [r+D8],20 / jne skip ;
//   cmp dword [r+D0],4 / jne skip
// That is why a 128x64 or larger cape was never drawn (r57-test38/39). The three size jumps become 6-byte no-ops;
// the format check stays. Pure byte matching here (tests/cape_size_gate.cpp); the DLL writes the code.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace MyClientCapeGate {
// cmp [reg+disp32], imm at p: 81 or 83 with a mod=10 ModRM. Returns its length (without REX), 0 if not.
inline size_t CmpMem(const uint8_t* p, const uint8_t* end, uint8_t opcode)
{
    const size_t immSize = opcode == 0x81 ? 4 : 1;
    if (static_cast<size_t>(end - p) < 6 + immSize) return 0;
    if (p[0] != opcode || (p[1] & 0xF8) != 0xB8 || (p[1] & 7) == 4) return 0;   // /7, [reg+disp32], no SIB
    return 6 + immSize;
}
inline bool Jne32(const uint8_t* p, const uint8_t* end) { return end - p >= 6 && p[0] == 0x0F && p[1] == 0x85; }
inline const uint8_t* SkipRex(const uint8_t* p, const uint8_t* end) { return p < end && (*p & 0xF0) == 0x40 ? p + 1 : p; }

// Offsets (from begin) of the three size jumps for every match in [begin, end).
inline std::vector<size_t> FindSizeJumps(const uint8_t* begin, const uint8_t* end, std::vector<size_t>* matchStarts = nullptr)
{
    std::vector<size_t> out;
    if (end - begin < 64) return out;
    for (const uint8_t* p = begin + 1; p + 48 < end; ++p) {
        if ((p[-1] & 0xF8) != 0x48) continue;   // REX.W: a qword compare
        size_t n = CmpMem(p, end, 0x81);
        if (!n || p[6] != 0x00 || p[7] != 0x20 || p[8] != 0x00 || p[9] != 0x00) continue;
        const uint8_t* j1 = p + n;
        if (!Jne32(j1, end)) continue;
        const uint8_t* c2 = SkipRex(j1 + 6, end);
        n = CmpMem(c2, end, 0x83);
        if (!n || c2[6] != 0x40) continue;
        const uint8_t* j2 = c2 + n;
        if (!Jne32(j2, end)) continue;
        const uint8_t* c3 = SkipRex(j2 + 6, end);
        n = CmpMem(c3, end, 0x83);
        if (!n || c3[6] != 0x20) continue;
        const uint8_t* j3 = c3 + n;
        if (!Jne32(j3, end)) continue;
        // The three checks read one picture: width and height sit 4 bytes apart.
        int32_t dw, dh;
        std::memcpy(&dw, c2 + 2, 4);
        std::memcpy(&dh, c3 + 2, 4);
        if (dh != dw + 4) continue;
        if (matchStarts) matchStarts->push_back(static_cast<size_t>(p - 1 - begin));
        out.push_back(static_cast<size_t>(j1 - begin));
        out.push_back(static_cast<size_t>(j2 - begin));
        out.push_back(static_cast<size_t>(j3 - begin));
    }
    return out;
}
// The 6-byte no-op written over each jump (nop word [rax+rax+0]).
constexpr uint8_t kNop6[6] = {0x66, 0x0F, 0x1F, 0x44, 0x00, 0x00};
} // namespace MyClientCapeGate
