#pragma once
#include <windows.h>
#include <winver.h>
#include "launcher/VersionId.h"
#include <cstdint>
#include <string>
#include <vector>

// Best effort: a protected/unreadable executable leaves the current version unknown.
// Resolve version.dll dynamically so this does not add a HUD linker dependency.
inline std::string RunningGameVersion(uint32_t pid)
{
    if (!pid) return {};
    std::vector<wchar_t> executable(32768);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return {};
    DWORD length = static_cast<DWORD>(executable.size());
    const bool found = QueryFullProcessImageNameW(process, 0, executable.data(), &length) != FALSE;
    CloseHandle(process);
    if (!found) return {};
    HMODULE module = LoadLibraryExW(L"version.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) return {};
    struct Library { HMODULE module; ~Library() { FreeLibrary(module); } } library{module};
    using Size = DWORD(WINAPI*)(LPCWSTR, LPDWORD);
    using Read = BOOL(WINAPI*)(LPCWSTR, DWORD, DWORD, LPVOID);
    using Query = BOOL(WINAPI*)(LPCVOID, LPCWSTR, LPVOID*, PUINT);
    const auto sizeOf = reinterpret_cast<Size>(reinterpret_cast<void*>(GetProcAddress(module, "GetFileVersionInfoSizeW")));
    const auto read = reinterpret_cast<Read>(reinterpret_cast<void*>(GetProcAddress(module, "GetFileVersionInfoW")));
    const auto query = reinterpret_cast<Query>(reinterpret_cast<void*>(GetProcAddress(module, "VerQueryValueW")));
    if (!sizeOf || !read || !query) return {};
    DWORD ignored = 0;
    const DWORD size = sizeOf(executable.data(), &ignored);
    if (!size || size > 4u * 1024 * 1024) return {};
    std::vector<unsigned char> bytes(size);
    VS_FIXEDFILEINFO* version = nullptr;
    UINT versionSize = 0;
    if (!read(executable.data(), 0, size, bytes.data()) ||
        !query(bytes.data(), L"\\", reinterpret_cast<LPVOID*>(&version), &versionSize) ||
        !version || versionSize < sizeof *version || version->dwSignature != 0xfeef04bd) return {};
    return MyClientLauncher::VersionId(std::to_string(HIWORD(version->dwFileVersionMS)) + "." +
        std::to_string(LOWORD(version->dwFileVersionMS)) + "." + std::to_string(HIWORD(version->dwFileVersionLS)) + "." +
        std::to_string(LOWORD(version->dwFileVersionLS)));
}
