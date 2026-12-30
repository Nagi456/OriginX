#pragma once
// Command Hotkeys: ready-made commands that only need a key (author, 2026-12-26: keys that change the game mode, the
// difficulty and the like). Each goes out the way a typed line does, so the game or the server decides whether you may.
#include <string_view>

namespace QuickCommands {
struct Command {
    const char* id;          // its name in the settings file: never change or reuse one
    const wchar_t* group;    // the heading it stands under
    const wchar_t* label;
    const wchar_t* line;
};
inline constexpr Command kAll[] = {
    {"survival", L"Game mode", L"Survival", L"/gamemode survival"},
    {"creative", L"Game mode", L"Creative", L"/gamemode creative"},
    {"adventure", L"Game mode", L"Adventure", L"/gamemode adventure"},
    {"spectator", L"Game mode", L"Spectator", L"/gamemode spectator"},
    {"peaceful", L"Difficulty", L"Peaceful", L"/difficulty peaceful"},
    {"easy", L"Difficulty", L"Easy", L"/difficulty easy"},
    {"normal", L"Difficulty", L"Normal", L"/difficulty normal"},
    {"hard", L"Difficulty", L"Hard", L"/difficulty hard"},
    {"day", L"Time", L"Day", L"/time set day"},
    {"night", L"Time", L"Night", L"/time set night"},
    {"clear", L"Weather", L"Clear", L"/weather clear"},
    {"rain", L"Weather", L"Rain", L"/weather rain"},
    {"thunder", L"Weather", L"Thunder", L"/weather thunder"},
};
inline constexpr int kCount = static_cast<int>(sizeof(kAll) / sizeof(kAll[0]));

inline constexpr int IndexOf(std::string_view id)
{
    for (int i = 0; i < kCount; i++)
        if (id == kAll[i].id) return i;
    return -1;
}
} // namespace QuickCommands
