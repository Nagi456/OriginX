#pragma once
// Best-effort unhandled-exception dump. No game objects, logger locks or symbol lookup in the filter.
// This DLL is process-lifetime (no unload entry point). Other handlers may replace this filter;
// fail-fast / process termination and a damaged process can prevent a dump.
#include <windows.h>
#include <dbghelp.h>
#include <cwchar>
#include <cstdio>
#include <cstring>
#include <atomic>
#include "CrashAccess.h"

namespace MyClientCrash {
using DumpFn = BOOL (WINAPI*)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE,
                             PMINIDUMP_EXCEPTION_INFORMATION, PMINIDUMP_USER_STREAM_INFORMATION,
                             PMINIDUMP_CALLBACK_INFORMATION);
inline DumpFn writeDump = nullptr;
inline LPTOP_LEVEL_EXCEPTION_FILTER previous = nullptr;
inline wchar_t folder[MAX_PATH]{};
inline volatile LONG writing = 0, attempts = 0, fatalAttempts = 0;
inline std::atomic<bool> reloadActive{false};
inline PVOID vectoredHandler = nullptr;
// Labels must be string literals (valid for the process lifetime).
static_assert(std::atomic<const char*>::is_always_lock_free);
inline std::atomic<const char*> reloadStage{"idle"};
inline void Stage(const char* label) { reloadStage.store(label, std::memory_order_relaxed); }

inline void Capture(EXCEPTION_POINTERS* exception, const char* kind)
{
    if (kind && exception && exception->ExceptionRecord && writeDump &&
        InterlockedCompareExchange(&writing, 1, 0) == 0) {
        const bool fatal = kind[0] == 'u';
        const LONG slot = InterlockedIncrement(fatal ? &fatalAttempts : &attempts);
        const LONG attempt = fatal ? slot + 4 : slot;
        if (slot > (fatal ? 1 : 4)) { InterlockedExchange(&writing, 0); return; }
        SYSTEMTIME time{};
        GetSystemTime(&time);
        wchar_t path[MAX_PATH + 100]{};
        std::swprintf(path, sizeof(path) / sizeof(*path),
                      L"%ls\\crash-%04u%02u%02u-%02u%02u%02u-%03u-p%lu-t%lu-a%ld.dmp", folder,
                      time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond,
                      time.wMilliseconds, GetCurrentProcessId(), GetCurrentThreadId(), attempt);
        HANDLE file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            MINIDUMP_EXCEPTION_INFORMATION info{GetCurrentThreadId(), exception, FALSE};
            // Normal dump: exception, module list and thread stacks; no full memory/heap dump.
            const BOOL ok = writeDump(GetCurrentProcess(), GetCurrentProcessId(), file, MiniDumpNormal,
                                      &info, nullptr, nullptr);
            const DWORD error = ok ? ERROR_SUCCESS : GetLastError();
            FlushFileBuffers(file);
            CloseHandle(file);
            // Keep a small independent result file even when the normal logger is the crashing thread.
            wchar_t resultPath[MAX_PATH + 110]{};
            std::swprintf(resultPath, sizeof(resultPath) / sizeof(*resultPath), L"%ls.txt", path);
            HANDLE result = CreateFileW(resultPath, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW,
                                        FILE_ATTRIBUTE_NORMAL, nullptr);
            if (result != INVALID_HANDLE_VALUE) {
                char line[380]{};
                const int size = std::snprintf(line, sizeof(line),
                    "kind=%s minidump_ok=%d win32_error=%lu exception=0x%08lx address=%p thread=%lu last_reload_stage=%s\r\n",
                    kind, int(ok != FALSE), error, exception->ExceptionRecord->ExceptionCode,
                    exception->ExceptionRecord->ExceptionAddress, GetCurrentThreadId(),
                    reloadStage.load(std::memory_order_relaxed));
                DWORD written = 0;
                if (size > 0 && size < int(sizeof(line))) WriteFile(result, line, DWORD(size), &written, nullptr);
                FlushFileBuffers(result);
                CloseHandle(result);
            }
        }
        InterlockedExchange(&writing, 0);
    }
}
// Heap corruption (0xC0000374) is raised before the process is torn down. The heap is broken then, so this
// writes a small text file with no heap use: the call stack (RtlCaptureStackBackTrace) and every word on the
// stack that points into a loaded module, each as "module+offset". Matched against the map file by hand.
inline volatile LONG heapAttempts = 0;
inline int ModuleOffset(void* address, char* out, int room)
{
    HMODULE module = nullptr;
    if (!address || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                        static_cast<LPCWSTR>(address), &module) || !module)
        return 0;
    wchar_t wide[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(module, wide, MAX_PATH);
    const wchar_t* name = wide;
    for (DWORD i = 0; i < length; i++) if (wide[i] == L'\\' || wide[i] == L'/') name = wide + i + 1;
    char narrow[80]{};
    int n = 0;
    for (; name[n] && n < 79; n++) narrow[n] = name[n] < 128 ? char(name[n]) : '?';
    const unsigned long long offset = reinterpret_cast<ULONG_PTR>(address) - reinterpret_cast<ULONG_PTR>(module);
    return std::snprintf(out, size_t(room), "%s+0x%llx", narrow, offset);
}
inline void WriteStackText(EXCEPTION_POINTERS* exception, const wchar_t* prefix, const char* title)
{
    SYSTEMTIME time{};
    GetSystemTime(&time);
    wchar_t path[MAX_PATH + 100]{};
    std::swprintf(path, sizeof(path) / sizeof(*path),
                  L"%ls\\%ls-%04u%02u%02u-%02u%02u%02u-%03u-t%lu.txt", folder, prefix, time.wYear, time.wMonth,
                  time.wDay, time.wHour, time.wMinute, time.wSecond, time.wMilliseconds, GetCurrentThreadId());
    HANDLE file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    char line[256]{};
    DWORD written = 0;
    auto put = [&](int size) {
        if (size > 0 && size < int(sizeof(line))) WriteFile(file, line, DWORD(size), &written, nullptr);
    };
    char at[128]{};
    if (ModuleOffset(exception->ExceptionRecord->ExceptionAddress, at, sizeof(at)) <= 0)
        std::snprintf(at, sizeof(at), "%p", exception->ExceptionRecord->ExceptionAddress);
    put(std::snprintf(line, sizeof(line), "%s 0x%08lx at %s thread=%lu last_reload_stage=%s\r\n", title,
                      exception->ExceptionRecord->ExceptionCode, at, GetCurrentThreadId(),
                      reloadStage.load(std::memory_order_relaxed)));
    if (exception->ExceptionRecord->NumberParameters >= 2)
        put(std::snprintf(line, sizeof(line), "access %s address 0x%llx\r\n",
                          AccessMode(exception->ExceptionRecord->ExceptionInformation[0]),
                          static_cast<unsigned long long>(exception->ExceptionRecord->ExceptionInformation[1])));
#if defined(_M_X64)
    if (exception->ContextRecord) {
        const CONTEXT& c = *exception->ContextRecord;
        put(std::snprintf(line, sizeof(line), "rcx=0x%llx rdx=0x%llx r8=0x%llx rsp=0x%llx\r\n",
                          c.Rcx, c.Rdx, c.R8, c.Rsp));
    }
#endif
    void* frames[62]{};
    const USHORT count = RtlCaptureStackBackTrace(0, 62, frames, nullptr);
    for (USHORT i = 0; i < count; i++) {
        char where[128]{};
        if (ModuleOffset(frames[i], where, sizeof(where)) <= 0) std::snprintf(where, sizeof(where), "%p", frames[i]);
        put(std::snprintf(line, sizeof(line), "frame %02u %s\r\n", unsigned(i), where));
    }
    // Frames can stop early when unwinding fails; the raw stack words still show the callers.
    ULONG_PTR low = 0, high = 0;
    GetCurrentThreadStackLimits(&low, &high);
    ULONG_PTR start = reinterpret_cast<ULONG_PTR>(&line);
#if defined(_M_X64)
    // Scan from the faulting frame's stack, so the callers of the crashing function are listed first.
    if (exception->ContextRecord && exception->ContextRecord->Rsp > start && exception->ContextRecord->Rsp < high)
        start = exception->ContextRecord->Rsp;
#endif
    const ULONG_PTR end = high && high - start < 0x20000 ? high : start + 0x20000;
    int shown = 0;
    for (ULONG_PTR p = start & ~ULONG_PTR(7); p + 8 <= end && shown < 120; p += 8) {
        void* value = *reinterpret_cast<void**>(p);
        char where[128]{};
        if (ModuleOffset(value, where, sizeof(where)) <= 0) continue;
        if (!std::strncmp(where, "MyClientData", 12) || !std::strncmp(where, "Minecraft", 9)) {
            put(std::snprintf(line, sizeof(line), "stack +0x%llx %s\r\n",
                              static_cast<unsigned long long>(p - start), where));
            shown++;
        }
    }
    FlushFileBuffers(file);
    CloseHandle(file);
}
inline void WriteHeapStack(EXCEPTION_POINTERS* exception)
{
    if (InterlockedIncrement(&heapAttempts) > 2) return;
    WriteStackText(exception, L"heap", "heap corruption");
}
// An access violation inside OriginX or the C runtime (memcpy and friends, called with a pointer read from a
// moved game field) can end the process before the unhandled filter runs. Write the stack text on first chance.
inline volatile LONG avAttempts = 0;
inline bool InModule(void* address, const char* prefix, size_t length)
{
    char where[128]{};
    return ModuleOffset(address, where, sizeof(where)) > 0 && !_strnicmp(where, prefix, length);
}
inline LONG WINAPI ObserveReload(EXCEPTION_POINTERS* exception)
{
    if (exception && exception->ExceptionRecord && exception->ExceptionRecord->ExceptionCode == 0xC0000374L)
        WriteHeapStack(exception);
    if (exception && exception->ExceptionRecord &&
        exception->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
        void* at = exception->ExceptionRecord->ExceptionAddress;
        if ((InModule(at, "VCRUNTIME140", 12) || InModule(at, "MyClientData", 12)) &&
            InterlockedIncrement(&avAttempts) <= 3)
            WriteStackText(exception, L"av", "access violation");
    }
    // VEH is FIRST chance even with First=0. These dumps are candidates, not proof of a fatal exception.
    if (reloadActive.load(std::memory_order_relaxed) && exception && exception->ExceptionRecord &&
        exception->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION)
        Capture(exception, "first-chance-reload-av");
    return EXCEPTION_CONTINUE_SEARCH;
}
inline LONG WINAPI Filter(EXCEPTION_POINTERS* exception)
{
    Capture(exception, "unhandled");
    // Observe only. Do not recover, swallow the exception or bypass an existing crash handler.
    return previous && previous != &Filter ? previous(exception) : EXCEPTION_CONTINUE_SEARCH;
}

inline bool Install()
{
    if (writeDump) return true;
    wchar_t local[MAX_PATH]{};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    if (!length || length >= MAX_PATH || length + 20 >= MAX_PATH) return false;
    wchar_t base[MAX_PATH]{};
    std::swprintf(base, MAX_PATH, L"%ls\\MyClient", local);
    if (!CreateDirectoryW(base, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    std::swprintf(folder, MAX_PATH, L"%ls\\logs", base);
    if (!CreateDirectoryW(folder, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    // Preload outside the exception handler. Keep this module for the process lifetime.
    HMODULE library = LoadLibraryExW(L"dbghelp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!library) return false;
    writeDump = reinterpret_cast<DumpFn>(GetProcAddress(library, "MiniDumpWriteDump"));
    if (!writeDump) { FreeLibrary(library); return false; }
    previous = SetUnhandledExceptionFilter(&Filter);
    vectoredHandler = AddVectoredExceptionHandler(0, &ObserveReload);
    return true;
}
} // namespace MyClientCrash
