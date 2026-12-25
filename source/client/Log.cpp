// MyClient's own log: see Log.h.
#include "Log.h"
#include "LogBanner.h"
#include "ReleaseTag.h"
#include "../LogPrivacy.h"

#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>

#ifndef MYCLIENT_GAME_VERSION
#define MYCLIENT_GAME_VERSION "unknown"
#endif

namespace {
std::mutex mutex;
FILE* file = nullptr;
bool opened = false;
bool debugLines = false;   // %LOCALAPPDATA%\MyClient\log-debug.txt exists
std::wstring path;

const char* Name(MyClientLog::Level level)
{
    switch (level)
    {
    case MyClientLog::Level::Warn: return "WARN";
    case MyClientLog::Level::Error: return "ERROR";
    case MyClientLog::Level::Debug: return "DEBUG";
    default: return "INFO";
    }
}

// One line in the own file; the caller holds the lock and has opened the file.
void Line(MyClientLog::Level level, std::string_view text)
{
    if (!file) return;
    SYSTEMTIME now{};
    GetLocalTime(&now);
    // "[OriginX]" names the writer, the way LeviLamina's own log tags its lines (written here, not through it).
    std::fprintf(file, "%04u-%02u-%02u %02u:%02u:%02u.%03u %s [OriginX] %.*s\r\n", now.wYear, now.wMonth, now.wDay, now.wHour,
                 now.wMinute, now.wSecond, now.wMilliseconds, Name(level), static_cast<int>(text.size()), text.data());
    std::fflush(file);   // a crash or a closed game keeps every line written so far
}

void Open()
{
    opened = true;
    wchar_t local[MAX_PATH]{};
    const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    if (!size || size >= MAX_PATH) return;
    std::error_code error;
    debugLines = std::filesystem::is_regular_file(std::filesystem::path(local) / L"MyClient" / L"log-debug.txt", error);
    const std::filesystem::path folder = std::filesystem::path(local) / L"MyClient" / L"logs";
    std::filesystem::create_directories(folder, error);
    const std::wstring name = L"originx-" + std::filesystem::path(MYCLIENT_GAME_VERSION).wstring();
    const std::filesystem::path current = folder / (name + L".log");
    std::filesystem::rename(current, folder / (name + L".previous.log"), error);   // the last run's, if any
    file = _wfopen(current.c_str(), L"wb");
    if (!file) return;
    path = current.wstring();
    // the big letters first, each an ordinary INFO line, as LeviLamina opens the game's log
    for (const std::string& line : MyClientLog::BannerLines(MyClientRelease::Tag(), MYCLIENT_GAME_VERSION))
        Line(MyClientLog::Level::Info, line);
}
} // namespace

namespace MyClientLog {
void Write(Level level, std::string_view text)
{
    try
    {
        const std::string clean = LogPrivacy::Redact(text);
        text = clean;
        {
            std::lock_guard lock(mutex);
            if (!opened) Open();
            if (level == Level::Debug && !debugLines) return;
            Line(level, text);
        }
    }
    catch (...) {}
}

const wchar_t* FilePath()
{
    std::lock_guard lock(mutex);
    return path.c_str();
}
} // namespace MyClientLog
