#pragma once
// MyClient's own function hooks (2026-11-05, step 1 of leaving LeviLamina on 26.51).
//
// MYCLIENT_TYPE_INSTANCE_HOOK / MYCLIENT_INSTANCE_HOOK / MYCLIENT_STATIC_HOOK / MYCLIENT_AUTO_TYPE_INSTANCE_HOOK are
// retain their existing arguments and origin() calls. MinHook installs the detours.
#include "GameHook.h"

#include <atomic>
#include <chrono>
#include <cstring>
#include <string>
#include <utility>

namespace MyClientHook {
// Puts a jump to detour at target. *original gets the way back to the game's code (a trampoline) before the
// jump is written, so a call that arrives at once already has it. 0 = hooked; otherwise a MinHook status (> 0)
// or -1 (no target / no detour). Thread-safe; the game's other threads are paused while the bytes change.
int Install(void* target, void* detour, void** original);
// Restore a diagnostic target while keeping its trampoline valid for in-flight calls.
bool DisableDiagnostic(void* target);
// Whether the address is inside the game's executable image.
bool InGameImage(const void* address);
// How many hooks were put in, and the text of the last failure, for the log.
unsigned Installed();
const char* LastError(); // thread-owned snapshot, valid until this thread calls LastError again
// Diagnostics (2026-11-11, the FPS regression): a hook named in %LOCALAPPDATA%\MyClient\disabled-hooks.txt (one
// struct name per line, # comments) is not put in at all (hook() returns -2, as if its target were missing), so
// its cost can be measured by starting the game with and without it. Every hook that is put in counts the calls
// that reach its origin(); CallReport() lists the busiest since the last report, per second.
bool Disabled(const char* name);
void Track(const char* name, std::atomic<std::uint64_t>* calls, std::atomic<std::uint64_t>* ns = nullptr);
std::string CallReport(double seconds, std::size_t top = 15);
// test305 (diagnostics, remove once the server slowdown is found): each detour's own time, i.e. the time inside the
// detour minus the time inside the game's function it calls through origin(). TimeReport() lists the hooks that
// took the most since the last report, as ms per second and calls per second.
std::string TimeReport(double seconds, std::size_t top = 12);
inline thread_local std::uint64_t originNs = 0;   // time spent in origin() on this thread, ever
inline std::uint64_t NowNs() noexcept
{
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}
struct OriginClock
{
    std::uint64_t start = NowNs();
    ~OriginClock() { originNs += NowNs() - start; }
};
struct DetourClock
{
    std::atomic<std::uint64_t>* total;
    std::uint64_t start = NowNs();
    std::uint64_t originAtStart = originNs;
    explicit DetourClock(std::atomic<std::uint64_t>* t) noexcept : total(t) {}
    ~DetourClock()
    {
        const std::uint64_t all = NowNs() - start, inside = originNs - originAtStart;
        if (all > inside) total->fetch_add(all - inside, std::memory_order_relaxed);
    }
};
std::string DisabledReport();

template <class Fn>
void* ToPointer(Fn fn)
{
    // A member function pointer's first word is the code address (the rest, when there is a rest, is a
    // this-adjustment, zero for the hook structs which derive from one class only).
    void* address = nullptr;
    static_assert(sizeof(Fn) >= sizeof(void*));
    std::memcpy(&address, &fn, sizeof(address));
    return address;
}
// A hook's `this` comes from the game. C++ lets the compiler treat `this` as never null, so a plain `if (!this)` is
// removed at /O2 (clang: -Wundefined-bool-conversion, found 2026-11-30). Read through a volatile copy, which the
// compiler cannot see through, the check stays in the DLL.
inline bool Present(const void* self) noexcept { const void* volatile copy = self; return copy != nullptr; }
inline void* Resolve(uintptr_t address) { return reinterpret_cast<void*>(address); }
inline void* Resolve(void* address) { return address; }
inline void* Resolve(MyClientGame::Symbol symbol) { return symbol.Resolve(); }

struct Empty {};

template <class Hook>
struct AutoInstall
{
    AutoInstall() noexcept { if (++Hook::_AutoHookCount == 1) Hook::hook(); }
};
} // namespace MyClientHook

// test305: first statement of a detour body; times the detour (see DetourClock).
#define MYCLIENT_HOOK_TIME ::MyClientHook::DetourClock _detourClock(&_OwnNs)

// MSVC-style preprocessors pass __VA_ARGS__ on as one argument unless it is expanded again (as LL_VA_EXPAND does)
#define MYCLIENT_VA_EXPAND(...) __VA_ARGS__

#define MYCLIENT_HOOK_IMPL(REGISTER, FUNC_PTR, STATIC, CALL, DEF_TYPE, TYPE, IDENTIFIER, RET_TYPE, ...)               \
    struct DEF_TYPE : public TYPE {                                                                                    \
        [[maybe_unused]] inline static ::std::atomic_uint _AutoHookCount{};                                                            \
        alignas(64) inline static ::std::atomic<::std::uint64_t> _Calls{};  /* own cache line: hot hooks */            \
        inline static ::std::atomic<::std::uint64_t> _OwnNs{};  /* test305: own time */                                \
                                                                                                                       \
    private:                                                                                                           \
        using _OriginFuncType = RET_TYPE FUNC_PTR(__VA_ARGS__);                                                        \
        inline static void*           _HookTarget{};                                                                   \
        inline static _OriginFuncType _OriginalFunc{};                                                                 \
                                                                                                                       \
    public:                                                                                                            \
        template <class... Args>                                                                                       \
        STATIC RET_TYPE origin(Args&&... params) {                                                                     \
            _Calls.fetch_add(1, ::std::memory_order_relaxed);                                                          \
            ::MyClientHook::OriginClock _clock;                                                                        \
            return CALL(::std::forward<Args>(params)...);                                                              \
        }                                                                                                              \
        STATIC RET_TYPE detour(__VA_ARGS__);                                                                           \
        static int hook(bool = true) {                                                                                 \
            if (::MyClientHook::Disabled(#DEF_TYPE)) return -2;                                                        \
            if (!_HookTarget) _HookTarget = ::MyClientHook::Resolve(IDENTIFIER);                                       \
            if (!_HookTarget) return -1;                                                                               \
            const int result = ::MyClientHook::Install(_HookTarget, ::MyClientHook::ToPointer(&DEF_TYPE::detour),     \
                                                       reinterpret_cast<void**>(&_OriginalFunc));                      \
            if (result == 0) ::MyClientHook::Track(#DEF_TYPE, &_Calls, &_OwnNs);                                                \
            return result;                                                                                             \
        }                                                                                                              \
    };                                                                                                                 \
    REGISTER;                                                                                                          \
    RET_TYPE DEF_TYPE::detour(__VA_ARGS__)

#define MYCLIENT_TYPE_INSTANCE_HOOK(DEF_TYPE, PRIORITY, TYPE, IDENTIFIER, RET_TYPE, ...)                               \
    MYCLIENT_VA_EXPAND(MYCLIENT_HOOK_IMPL(, (TYPE::*), , (this->*_OriginalFunc), DEF_TYPE, TYPE, IDENTIFIER, RET_TYPE, __VA_ARGS__))
#define MYCLIENT_INSTANCE_HOOK(DEF_TYPE, PRIORITY, IDENTIFIER, RET_TYPE, ...)                                          \
    MYCLIENT_VA_EXPAND(MYCLIENT_HOOK_IMPL(, (::MyClientHook::Empty::*), , (this->*_OriginalFunc), DEF_TYPE, ::MyClientHook::Empty,      \
                       IDENTIFIER, RET_TYPE, __VA_ARGS__))
#define MYCLIENT_STATIC_HOOK(DEF_TYPE, PRIORITY, IDENTIFIER, RET_TYPE, ...)                                            \
    MYCLIENT_VA_EXPAND(MYCLIENT_HOOK_IMPL(, (*), static, _OriginalFunc, DEF_TYPE, ::MyClientHook::Empty, IDENTIFIER, RET_TYPE,         \
                       __VA_ARGS__))
#define MYCLIENT_AUTO_TYPE_INSTANCE_HOOK(DEF_TYPE, PRIORITY, TYPE, IDENTIFIER, RET_TYPE, ...)                          \
    MYCLIENT_VA_EXPAND(MYCLIENT_HOOK_IMPL(inline ::MyClientHook::AutoInstall<DEF_TYPE> DEF_TYPE##AutoRegister, (TYPE::*), ,             \
                       (this->*_OriginalFunc), DEF_TYPE, TYPE, IDENTIFIER, RET_TYPE, __VA_ARGS__))
