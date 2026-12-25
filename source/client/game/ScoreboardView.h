#pragma once

#include "ClientInstance.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>

class DisplayObjective;
class IdentityDefinition;
class Objective;

namespace MyClientGame::ScoreboardView {

#define MYCLIENT_SCORE_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_SCORE_LAYOUT

template<class T, class Object>
const T& Field(const Object& object, const unsigned (&offset)[5])
{
    return *reinterpret_cast<const T*>(reinterpret_cast<const unsigned char*>(&object) +
                                      offset[ClientLayout::VersionIndex]);
}

inline const Objective* DisplayedObjective(const DisplayObjective& display)
{
    return Field<const Objective*>(display, DisplayObjectiveField);
}

inline const std::string& Name(const Objective& objective)
{
    return Field<std::string>(objective, ObjectiveName);
}

inline const std::string& DisplayName(const Objective& objective)
{
    return Field<std::string>(objective, ObjectiveDisplayName);
}

// Objective::mScores, std::unordered_map<ScoreboardId, int>. ScoreboardId is two words (the raw id, then its
// IdentityDefinition); the map's hasher and comparer hold no state, so this map has the game's layout
// (tests/layout_check_scoreboard.h). Only iterated, never changed.
struct ScoreKey {
    std::int64_t raw;
    const IdentityDefinition* definition;
    bool operator==(const ScoreKey&) const = default;
};
struct ScoreKeyHash {
    std::size_t operator()(const ScoreKey& key) const noexcept { return std::hash<std::int64_t>{}(key.raw); }
};
using ScoreMap = std::unordered_map<ScoreKey, int, ScoreKeyHash>;
inline const ScoreMap& Scores(const Objective& objective)
{
    return Field<ScoreMap>(objective, ObjectiveScores);
}

// IdentityDefinition: its name and whether it is a fake player (a sidebar line), not a real player or an entity.
inline constexpr std::uint8_t FakePlayerIdentity = 3;
inline const std::string& IdentityText(const IdentityDefinition& identity)
{
    return Field<std::string>(identity, IdentityName);
}
inline bool IsFakePlayer(const IdentityDefinition& identity)
{
    return Field<std::uint8_t>(identity, IdentityType) == FakePlayerIdentity;
}

}
