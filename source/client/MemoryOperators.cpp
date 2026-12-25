// Allocations can cross the game boundary, including STL return values.
#include "GameAllocator.h"
#include <windows.h>
#include <cstdlib>
#include <limits>
#include <new>

namespace {
// Game 1.26.60 and later take malloc / free / _aligned_malloc / _aligned_free from MallocRedirect.dll, the game's
// own allocator (its exe imports them from there; 1.26.45 imports none of it). A string the game made and handed
// back (getTopScreenName's result, a pack stack) is freed in this DLL, and ucrt's free on it broke the heap
// (0xC0000374 on Play, test89 to test92). So when the game has that DLL, this DLL allocates and frees with it too,
// and both sides use one allocator again. It is loaded before this DLL: the launcher's LoadLibraryW thread is the
// process's first thread, which loads the exe's imports first.
struct Crt
{
    void* (*malloc)(size_t) = std::malloc;
    void (*free)(void*) = std::free;
    void* (*alignedMalloc)(size_t, size_t) = _aligned_malloc;
    void (*alignedFree)(void*) = _aligned_free;
    void* (*realloc)(void*, size_t) = std::realloc;
    void* (*alignedRealloc)(void*, size_t, size_t) = _aligned_realloc;
    size_t (*msize)(void*) = _msize;
    bool redirected = false;
    bool complete = true;   // realloc / _msize also from MallocRedirect.dll (MyClient's own code calls neither)
};
template <class T> bool Take(HMODULE module, const char* name, T& slot)
{
    if (auto found = reinterpret_cast<T>(reinterpret_cast<void*>(GetProcAddress(module, name)))) { slot = found; return true; }
    return false;
}
const Crt& GameCrt()
{
    static const Crt crt = [] {
        Crt c;
        HMODULE module = GetModuleHandleW(L"MallocRedirect.dll");
        if (!module) return c;
        Crt r = c;
        if (!Take(module, "malloc", r.malloc) || !Take(module, "free", r.free) ||
            !Take(module, "_aligned_malloc", r.alignedMalloc) || !Take(module, "_aligned_free", r.alignedFree))
            return c;   // all four or none: a block must be freed by the allocator that made it
        const bool hasRealloc = Take(module, "realloc", r.realloc);
        const bool hasAlignedRealloc = Take(module, "_aligned_realloc", r.alignedRealloc);
        const bool hasMsize = Take(module, "_msize", r.msize);
        r.complete = hasRealloc && hasAlignedRealloc && hasMsize;
        if (!r.complete) { r.realloc = c.realloc; r.alignedRealloc = c.alignedRealloc; r.msize = c.msize; }
        r.redirected = true;
        return r;
    }();
    return crt;
}



[[noreturn]] void AllocationFailed(size_t size)
{
    if (size == std::numeric_limits<size_t>::max()) throw std::bad_array_new_length();
    throw std::bad_alloc();
}
}

bool MyClientGame::AllocatorRedirected(bool& complete)
{
    complete = GameCrt().complete;
    return GameCrt().redirected;
}

extern "C" __declspec(dllexport) const int ll_memory_operator_overrided{};

void* operator new(size_t size, const std::nothrow_t&) noexcept
{
    return GameCrt().malloc(size ? size : 1);
}
void* operator new(size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept
{
    return GameCrt().alignedMalloc(size ? size : 1, static_cast<size_t>(alignment));
}
void* operator new(size_t size)
{
    if (auto* block = ::operator new(size, std::nothrow)) return block;
    AllocationFailed(size);
}
void* operator new(size_t size, std::align_val_t alignment)
{
    if (auto* block = ::operator new(size, alignment, std::nothrow)) return block;
    AllocationFailed(size);
}
void* operator new[](size_t size) { return ::operator new(size); }
void* operator new[](size_t size, const std::nothrow_t& tag) noexcept { return ::operator new(size, tag); }
void* operator new[](size_t size, std::align_val_t alignment) { return ::operator new(size, alignment); }
void* operator new[](size_t size, std::align_val_t alignment, const std::nothrow_t& tag) noexcept
{
    return ::operator new(size, alignment, tag);
}

void operator delete(void* block) noexcept { if (block) GameCrt().free(block); }
void operator delete(void* block, std::align_val_t) noexcept { if (block) GameCrt().alignedFree(block); }
void operator delete(void* block, size_t) noexcept { ::operator delete(block); }
void operator delete(void* block, size_t, std::align_val_t alignment) noexcept { ::operator delete(block, alignment); }
void operator delete(void* block, const std::nothrow_t&) noexcept { ::operator delete(block); }
void operator delete(void* block, std::align_val_t alignment, const std::nothrow_t&) noexcept { ::operator delete(block, alignment); }
void operator delete[](void* block) noexcept { ::operator delete(block); }
void operator delete[](void* block, size_t) noexcept { ::operator delete(block); }
void operator delete[](void* block, const std::nothrow_t&) noexcept { ::operator delete(block); }
void operator delete[](void* block, std::align_val_t alignment) noexcept { ::operator delete(block, alignment); }
void operator delete[](void* block, size_t, std::align_val_t alignment) noexcept { ::operator delete(block, alignment); }
void operator delete[](void* block, std::align_val_t alignment, const std::nothrow_t&) noexcept { ::operator delete(block, alignment); }
