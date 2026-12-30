#pragma once
// A game started with OriginX reads a list of global packs of its own (minecraftpe\originx_packs_<process>.json). The one every
// client reads (global_resource_packs.json) never holds OriginX's packs any more: they were taken out of it when the game closed,
// and stayed whenever that did not happen, so other clients showed OriginX's title and pause screens. The DLL gives the game the
// other file's place where it asks for it (client/PackList.cpp); what the player chooses in the game goes to their list too.
#include "FileReplace.h"
#include "PackLeftovers.h"
#include "TexturePacks.h"
#include <functional>

namespace GameList {
namespace fs = std::filesystem;
inline constexpr std::string_view Prefix = "originx_packs_", Suffix = ".json";

inline fs::path Own(const fs::path& players, uint32_t pid) { return players.parent_path() / (std::string(Prefix) + std::to_string(pid) + std::string(Suffix)); }

inline std::vector<TexturePacks::Entry> WithoutOurs(std::vector<TexturePacks::Entry> list)
{
    list.erase(std::remove_if(list.begin(), list.end(), [](const auto& e) { return Leftovers::IsOurs(e.uuid); }), list.end());
    return list;
}

inline bool Write(const fs::path& players, const std::vector<TexturePacks::Entry>& list)   // the player's list, its first state kept beside it
{
    TexturePacks::State state;
    state.found = true;
    state.globalFile = players;
    std::string error;
    return TexturePacks::WriteStack(state, list, error);
}

// Lists of games that are gone (alive: whether that process runs).
inline void RemoveOld(const fs::path& folder, const std::function<bool(uint32_t)>& alive)
{
    std::error_code ec;
    std::vector<fs::path> old;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (name.size() <= Prefix.size() + Suffix.size() || name.compare(0, Prefix.size(), Prefix) || name.compare(name.size() - Suffix.size(), Suffix.size(), Suffix)) continue;
        const std::string number = name.substr(Prefix.size(), name.size() - Prefix.size() - Suffix.size());
        if (number.size() <= 9 && number.find_first_not_of("0123456789") == std::string::npos && !alive(static_cast<uint32_t>(std::stoul(number)))) old.push_back(it->path());
    }
    for (const auto& file : old) fs::remove(file, ec);
}

// This game's list, made from the player's. OriginX's packs that an older version left in that one are taken out.
inline bool Begin(const fs::path& players, uint32_t pid, const std::function<bool(uint32_t)>& alive)
{
    std::error_code ec;
    if (!pid || !fs::is_directory(players.parent_path(), ec)) return false;
    RemoveOld(players.parent_path(), alive);
    const auto now = TexturePacks::ParseEntries(TexturePacks::ReadFile(players)), kept = WithoutOurs(now);
    if (kept.size() != now.size() && !Write(players, kept)) return false;
    return FileReplace::Write(Own(players, pid), TexturePacks::BuildStack(kept));
}

// The state's list is the game's own from now on, when it has one. true = it was not before.
inline bool Use(TexturePacks::State& state, uint32_t pid)
{
    std::error_code ec;
    if (!pid || !state.found || !state.playersFile.empty()) return false;
    const fs::path own = Own(state.globalFile, pid);
    if (!fs::is_regular_file(own, ec)) return false;
    state.playersFile = state.globalFile;
    state.globalFile = own;
    state.stack = TexturePacks::ParseEntries(TexturePacks::ReadFile(own));
    state.active.clear();
    for (const auto& e : state.stack) state.active.push_back(e.uuid);
    return true;
}

// Carries the player's choice over to their list when it changes (the game's settings, the Textures page). OriginX's packs coming
// and going is no choice, and then a change that another client made to that list stays.
class Follow {
public:
    bool Tick(const fs::path& own, const fs::path& players)
    {
        const auto time = TexturePacks::WriteTime(own);
        if (time == fs::file_time_type::min() || time == seen) return false;
        const std::string text = TexturePacks::ReadFile(own);
        const auto end = text.find_last_not_of(" \t\r\n");
        if (end == std::string::npos || text[end] != ']') return false;   // the game is writing it
        seen = time;
        const auto list = WithoutOurs(TexturePacks::ParseEntries(text));
        const std::string now = TexturePacks::BuildStack(list);
        const bool changed = known && !TexturePacks::SameList(now, chosen);
        known = true;
        chosen = now;
        return changed && Write(players, list);
    }
private:
    fs::file_time_type seen = fs::file_time_type::min();
    std::string chosen;
    bool known = false;
};

}  // namespace GameList
