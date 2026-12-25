// RakNetAllow.h: finds where the game registers its "mc-raknet-allowed" toggle with the default false.
// 2026-12-09 (test215): 26.60+ joins servers over NetherWebSockets, so the HUD's RakNet replay server is never reached.
#include "../client/RakNetAllow.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace MyClientRakNetAllow;

// Code as 26.62.1 has it (RVA 0x264165b): movups xmm0,[rip+d] (the name), ..., mov edx,0x7c; xor r8d,r8d; call.
static std::vector<uint8_t> Code(int32_t disp, bool allowed)
{
    std::vector<uint8_t> c = {0x90, 0x90,
        0x0F, 0x10, 0x05, 0, 0, 0, 0,               // movups xmm0, [rip+disp]
        0x0F, 0x11, 0x03,                           // movups [rbx], xmm0
        0x66, 0xC7, 0x43, 0x10, 0x64, 0x00,         // mov word [rbx+0x10], 0x64
        0x48, 0x89, 0x7C, 0x24, 0x28,               // mov [rsp+0x28], rdi
        0x4C, 0x89, 0x74, 0x24, 0x20,               // mov [rsp+0x20], r14
        0x4C, 0x8D, 0x4D, 0x70,                     // lea r9, [rbp+0x70]
        0x48, 0x89, 0xF1,                           // mov rcx, rsi
        0xBA, 0x7C, 0x00, 0x00, 0x00};              // mov edx, 0x7c
    if (allowed) c.insert(c.end(), {0x41, 0xB0, 0x01}); else c.insert(c.end(), {0x45, 0x31, 0xC0});
    c.insert(c.end(), {0xE8, 0, 0, 0, 0, 0x90});
    std::memcpy(&c[5], &disp, 4);
    return c;
}

int main()
{
    // The name sits after the code; the movups at index 2 ends at index 9.
    {
        std::vector<uint8_t> image = Code(0, false);
        const size_t name = image.size() + 16;
        image.resize(name);
        const char text[] = "mc-raknet-allowed";
        image.insert(image.end(), text, text + sizeof text);
        const int32_t disp = static_cast<int32_t>(name) - 9;
        std::memcpy(&image[5], &disp, 4);
        const Found f = Find(image.data(), image.data() + image.size(), image.data() + name);
        assert(f.state == State::Default);
        assert(f.at == image.data() + 40);                     // the xor r8d, r8d
        assert(f.at[0] == 0x45 && f.at[1] == 0x31 && f.at[2] == 0xC0);
        assert(Patch(f) && f.at[0] == 0x41 && f.at[1] == 0xB0 && f.at[2] == 0x01);
        assert(Find(image.data(), image.data() + image.size(), image.data() + name).state == State::AlreadyAllowed);
    }
    // No reference to the name, or two of them: nothing to patch.
    {
        std::vector<uint8_t> image(200, 0x90);
        const Found none = Find(image.data(), image.data() + 100, image.data() + 150);
        assert(none.state == State::NoReference && !none.at);
        const std::vector<uint8_t> one = Code(0, false);
        std::vector<uint8_t> two = one;
        two.insert(two.end(), one.begin(), one.end());
        const size_t name = two.size() + 8;
        two.resize(name + 20);
        for (const size_t start : {size_t(0), one.size()}) {   // each movups ends 9 bytes into its block
            const int32_t d = static_cast<int32_t>(name - (start + 9));
            std::memcpy(&two[start + 5], &d, 4);
        }
        assert(Find(two.data(), two.data() + name, two.data() + name).state == State::SeveralReferences);
    }
    // The reference without the expected registration after it.
    {
        std::vector<uint8_t> image = Code(0, false);
        image[35] = 0xB9;   // mov ecx instead of mov edx
        const size_t name = image.size() + 4;
        image.resize(name + 20);
        const int32_t disp = static_cast<int32_t>(name) - 9;
        std::memcpy(&image[5], &disp, 4);
        assert(Find(image.data(), image.data() + name, image.data() + name).state == State::NoRegistration);
    }
    std::puts("raknet allow ok");
}
