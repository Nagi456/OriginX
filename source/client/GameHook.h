#pragma once
#include <cstdint>

namespace MyClientGame {
std::uintptr_t RvaFallback(const char* symbol);

struct Symbol {
    const char* name;

    // The RVA resolver checks the known address first, then searches by its signature.
    void* Resolve() const { return reinterpret_cast<void*>(RvaFallback(name)); }
};
}

namespace MyClientHook {
enum class Priority { Low, Normal, High };
}
