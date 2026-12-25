#pragma once
#include <cmath>
#include <cstdint>
namespace HudSession {
inline long Project(float normalized, long clientExtent) {
    return std::lround(normalized * clientExtent);
}
struct Identity {
    uint32_t pid = 0;
    bool Observe(uint32_t next) {
        const bool changed = pid != 0 && pid != next;
        pid = next;
        return changed;
    }
};
}
