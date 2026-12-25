#pragma once

#include "ClientInstance.h"
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

class Actor;
class HitResult;
class Level;
class Scoreboard;

namespace MyClientGame::LevelRead {
#define MYCLIENT_LEVEL_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_LEVEL_LAYOUT

// Level::getPlayerList: the game's std::unordered_map<mce::UUID, PlayerListEntry>, read (looked up and walked, never
// changed) as a map of the same shape (unit 5c of leaving LeviLamina; tests/layout_check_level.h checks the sizes):
// the key is mce::UUID's two numbers, the value an entry-sized box, and the hash is the SDK's std::hash<mce::UUID>.
struct ListUuid {
    std::uint64_t a = 0, b = 0;
    friend bool operator==(const ListUuid&, const ListUuid&) = default;
};
struct ListUuidHash {
    std::size_t operator()(const ListUuid& id) const noexcept { return id.a ^ (522133279 * id.b); }
};
struct ListEntry {   // PlayerListEntry
    alignas(8) std::byte raw[PlayerListEntrySize[ClientLayout::VersionIndex]];
};
using PlayerListMap = std::unordered_map<ListUuid, ListEntry, ListUuidHash>;

template<class Entry>
const std::string& Name(const Entry& entry)
{
    return *reinterpret_cast<const std::string*>(reinterpret_cast<const unsigned char*>(&entry) +
                                                PlayerListName[ClientLayout::VersionIndex]);
}

template<class Entry>
const std::string& Xuid(const Entry& entry)
{
    return *reinterpret_cast<const std::string*>(reinterpret_cast<const unsigned char*>(&entry) +
                                                PlayerListXuid[ClientLayout::VersionIndex]);
}

inline const ListUuid& Uuid(const ListEntry& entry)
{
    return *reinterpret_cast<const ListUuid*>(entry.raw + PlayerListUuid[ClientLayout::VersionIndex]);
}

inline const PlayerListMap& PlayerList(const Level& level)
{
    return ClientLayout::Call<const PlayerListMap&>(level, PlayerListSlot);
}

inline ::Scoreboard& Scoreboard(Level& level)
{
    return ClientLayout::Call<::Scoreboard&>(level, ScoreboardSlot);
}

inline ::HitResult& HitResult(Level& level)
{
    return ClientLayout::Call<::HitResult&>(level, HitResultSlot);
}

template<class Level>
int Time(const Level& level)
{
    return ClientLayout::Call<int>(level, TimeSlot);
}

template<class Level>
std::vector<Actor*> RuntimeActors(const Level& level)
{
    return ClientLayout::Call<std::vector<Actor*>>(level, RuntimeActorsSlot);
}
}
