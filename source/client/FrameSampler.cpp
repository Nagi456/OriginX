// See FrameSampler.h. The game's thread is stopped only while its registers and its stack are copied, about 20 microseconds,
// without a lock or an allocation in between; the copy is walked with the game's unwind data after the thread runs again.
// The walk is guarded (SEH): a stack that cannot be read is counted and left out.
#include "FrameSampler.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>

#include <windows.h>

namespace MyClientFrameParts {
namespace {
constexpr int kMostFrames = 128;
constexpr size_t kCopyBytes = 256 * 1024;
constexpr double kSeconds = 3.0;

double Ms()
{
    static const double toMs = [] { LARGE_INTEGER f{}; QueryPerformanceFrequency(&f); return 1000.0 / static_cast<double>(f.QuadPart); }();
    LARGE_INTEGER c{};
    QueryPerformanceCounter(&c);
    return static_cast<double>(c.QuadPart) * toMs;
}

// A big function has several entries; all but the first point to the one before.
uint64_t FunctionStart(uint64_t base, const RUNTIME_FUNCTION* entry)
{
    for (int i = 0; i < 32; ++i) {
        const auto* info = reinterpret_cast<const uint8_t*>(base + entry->UnwindData);
        if (!((info[0] >> 3) & UNW_FLAG_CHAININFO)) break;
        entry = reinterpret_cast<const RUNTIME_FUNCTION*>(info + 4 + ((info[2] + 1) & ~1) * 2);
    }
    return base + entry->BeginAddress;
}

struct Copy { uint64_t low = 0, high = 0, delta = 0; };   // the piece of the stack, and how far its copy is from it

int WalkUnguarded(CONTEXT& c, const Copy& copy, uint64_t* out)
{
    int n = 0;
    for (int steps = 0; steps < 2 * kMostFrames && n < kMostFrames && c.Rip; ++steps) {
        uint64_t values[] = {c.Rsp, c.Rbp, c.Rbx, c.Rsi, c.Rdi, c.R12, c.R13, c.R14, c.R15};
        Rebase(values, 9, copy.low, copy.high, copy.delta);
        c.Rsp = values[0]; c.Rbp = values[1]; c.Rbx = values[2]; c.Rsi = values[3]; c.Rdi = values[4];
        c.R12 = values[5]; c.R13 = values[6]; c.R14 = values[7]; c.R15 = values[8];
        DWORD64 base = 0;
        const PRUNTIME_FUNCTION entry = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
        if (entry) out[n++] = FunctionStart(base, entry);   // a leaf without an entry, or a hook's trampoline: its caller stands for it
        const uint64_t rsp = c.Rsp;
        if (rsp < copy.low + copy.delta || rsp + 8 > copy.high + copy.delta) break;
        if (entry) {
            PVOID handlerData = nullptr;
            DWORD64 establisher = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, entry, &c, &handlerData, &establisher, nullptr);
        } else {
            c.Rip = *reinterpret_cast<const DWORD64*>(rsp);
            c.Rsp += 8;
        }
        if (c.Rsp <= rsp) break;
    }
    return n;
}
int Walk(CONTEXT& c, const Copy& copy, uint64_t* out)
{
    int n = 0;
    __try { n = WalkUnguarded(c, copy, out); }
    __except (EXCEPTION_EXECUTE_HANDLER) { n = 0; }
    return n;
}

// The thread's own block (TEB), whose first fields are the bounds of its stack.
const NT_TIB* BlockOf(HANDLE thread)
{
    struct BasicInformation { LONG exitStatus; void* teb; void* process; void* id; ULONG_PTR affinity; LONG priority, basePriority; } info{};
    using Query = LONG(NTAPI*)(HANDLE, int, void*, ULONG, ULONG*);
    const auto query = reinterpret_cast<Query>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread"));
    if (!query || query(thread, 0 /* ThreadBasicInformation */, &info, sizeof info, nullptr) < 0) return nullptr;
    return static_cast<const NT_TIB*>(info.teb);
}

// Registers and the upper part of the stack, taken while the thread stands still. Nothing in between may wait for the thread:
// no allocation, no lock. A read that faults leaves the sample out; the thread always runs again.
bool Capture(HANDLE thread, const NT_TIB* block, uint8_t* to, CONTEXT& c, Copy& copy)
{
    if (SuspendThread(thread) == static_cast<DWORD>(-1)) return false;
    __try {
        if (GetThreadContext(thread, &c)) {
            const uint64_t low = reinterpret_cast<uint64_t>(block->StackLimit), high = reinterpret_cast<uint64_t>(block->StackBase);
            if (c.Rsp >= low && c.Rsp < high) {
                const size_t bytes = high - c.Rsp < kCopyBytes - 16 ? static_cast<size_t>(high - c.Rsp) : kCopyBytes - 16;
                const size_t shift = c.Rsp & 15;   // the copy keeps the stack's alignment
                std::memcpy(to + shift, reinterpret_cast<const void*>(c.Rsp), bytes);
                copy.delta = reinterpret_cast<uint64_t>(to + shift) - c.Rsp;
                copy.high = c.Rsp + bytes;
                copy.low = c.Rsp;
            }
        }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { copy.low = 0; }
    ResumeThread(thread);
    return true;
}

std::string Name(uint64_t address)
{
    HMODULE module = nullptr;
    char text[MAX_PATH + 40];
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(address), &module) || !module) {
        std::snprintf(text, sizeof text, "0x%llX", static_cast<unsigned long long>(address));
        return text;
    }
    char path[MAX_PATH] = "";
    if (module != GetModuleHandleW(nullptr)) GetModuleFileNameA(module, path, MAX_PATH);
    const char* name = std::strrchr(path, '\\');
    std::snprintf(text, sizeof text, "%s+0x%llX", name ? name + 1 : path, static_cast<unsigned long long>(address - reinterpret_cast<uint64_t>(module)));
    return text;   // the game itself has no name in front
}
}  // namespace

void Look(Take kind, double frameMs, uint32_t threadId, const void* frameFunction, void (*log)(const std::string&))
{
    if (kind == Take::None || !threadId || !frameFunction || !log) return;
    const HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, threadId);
    if (!thread) return;
    const NT_TIB* const block = BlockOf(thread);
    if (!block) { CloseHandle(thread); return; }
    const HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
    const auto stack = std::make_unique<uint8_t[]>(kCopyBytes + 16);
    auto* const to = reinterpret_cast<uint8_t*>((reinterpret_cast<uint64_t>(stack.get()) + 15) & ~uint64_t{15});
    const int priority = GetThreadPriority(GetCurrentThread());
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);   // the thread must not wait for this one longer than it has to
    Tree tree(reinterpret_cast<uint64_t>(frameFunction));
    double stopped = 0, longest = 0;
    int stops = 0;
    const double start = Ms();
    for (int i = 0; Ms() - start < kSeconds * 1000; ++i) {
        LARGE_INTEGER due{};
        due.QuadPart = -(10000 + (i * 7 % 11) * 700);   // 1.0-1.7 ms, not in step with the frames (100 ns units)
        if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, 20);
        else Sleep(1);
        alignas(16) CONTEXT c{};
        c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
        Copy copy;
        const double before = Ms();
        if (!Capture(thread, block, to, c, copy)) break;
        const double took = Ms() - before;
        stopped += took;
        longest = std::max(longest, took);
        ++stops;
        uint64_t functions[kMostFrames];
        tree.Add(functions, copy.low ? Walk(c, copy, functions) : 0);
    }
    SetThreadPriority(GetCurrentThread(), priority);
    if (timer) CloseHandle(timer);
    CloseHandle(thread);
    char head[240];
    std::snprintf(head, sizeof head, "Frame parts (test366): a %s place, %.2f ms of the game's thread a frame; %u samples in the frame, %u outside, %u not read; "
                  "stopped %d times, %.3f ms each, longest %.2f ms.", kind == Take::Heavy ? "heavy" : "light", frameMs, tree.Samples(), tree.Outside(),
                  tree.Unread(), stops, stops ? stopped / stops : 0, longest);
    log(head);
    for (const auto& line : tree.Lines(Name, 0.015, 70)) log("Frame part: " + line);
    log("Frame parts, itself: " + tree.Busiest(Name, 24));
    log("Frame parts, anywhere: " + tree.Anywhere(Name, 60));
}
}  // namespace MyClientFrameParts
