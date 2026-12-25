#pragma once
#include <cstdint>
namespace MyClientCrash {
inline const char* AccessMode(uintptr_t mode) noexcept {
    return mode == 0 ? "read" : mode == 1 ? "write" : mode == 8 ? "execute" : "unknown";
}
}
