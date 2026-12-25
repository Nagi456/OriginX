#pragma once
// Replay playback on 26.60+ (2026-12-09, test215): the game joins servers over NetherWebSockets and never sends the
// HUD's RakNet replay server a connection request (TransportLayer: RakNet 0, NetherWebSockets 2 = the default). The
// game registers a toggle "mc-raknet-allowed" with the default false (26.62.1 RVA 0x2641681: mov edx, id;
// xor r8d, r8d; call register). Find finds that default in the game's code by the reference to the toggle's name;
// Patch turns it into true (mov r8b, 1: the same three bytes).
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace MyClientRakNetAllow {
enum class State { NoReference, SeveralReferences, NoRegistration, Default, AlreadyAllowed };
struct Found {
    State state = State::NoReference;
    uint8_t* at = nullptr;   // the default's three bytes (State::Default / AlreadyAllowed)
};

// `name`: the toggle's name ("mc-raknet-allowed\0") in the game's image; [begin, end): its code.
inline Found Find(uint8_t* begin, uint8_t* end, const uint8_t* name)
{
    Found found;
    uint8_t* ref = nullptr;
    int refs = 0;
    for (uint8_t* p = begin; p + 7 <= end; ++p) {
        if (p[0] != 0x0F || p[1] != 0x10 || p[2] != 0x05) continue;   // movups xmm0, [rip+disp32]
        int32_t disp;
        std::memcpy(&disp, p + 3, 4);
        if (p + 7 + disp != name) continue;
        ref = p;
        ++refs;
    }
    if (refs == 0) return found;
    if (refs > 1) { found.state = State::SeveralReferences; return found; }
    // mov edx, imm32 then the default, within the next 64 bytes.
    for (uint8_t* p = ref + 7; p + 8 <= end && p < ref + 7 + 64; ++p) {
        if (p[0] != 0xBA || p[3] != 0 || p[4] != 0) continue;
        uint8_t* d = p + 5;
        if (d[0] == 0x45 && d[1] == 0x31 && d[2] == 0xC0) { found.state = State::Default; found.at = d; return found; }
        if (d[0] == 0x41 && d[1] == 0xB0 && d[2] == 0x01) { found.state = State::AlreadyAllowed; found.at = d; return found; }
    }
    found.state = State::NoRegistration;
    return found;
}

// Writes mov r8b, 1 over xor r8d, r8d (the caller makes the code writable). False unless `f` is a Default.
inline bool Patch(const Found& f)
{
    if (f.state != State::Default || !f.at) return false;
    const uint8_t allowed[3] = {0x41, 0xB0, 0x01};
    std::memcpy(f.at, allowed, 3);
    return true;
}

inline const char* Describe(State s)
{
    switch (s) {
    case State::NoReference: return "no reference to its name";
    case State::SeveralReferences: return "several references to its name";
    case State::NoRegistration: return "its registration was not recognised";
    case State::Default: return "default false";
    case State::AlreadyAllowed: return "already allowed";
    }
    return "?";
}
}  // namespace MyClientRakNetAllow
