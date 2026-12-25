#pragma once
#include "../client/game/ScoreboardView.h"
#include "mc/world/scores/DisplayObjective.h"
#include "mc/world/scores/Objective.h"
#include "mc/world/scores/IdentityDefinition.h"
#include "mc/world/scores/ScoreboardId.h"
#include <unordered_map>

namespace ScoreboardLayoutCheck {
using namespace MyClientGame::ScoreboardView;
constexpr auto build = MyClientGame::ClientLayout::HeaderIndex;
static_assert(offsetof(DisplayObjective, mObjective) == DisplayObjectiveField[build]);
static_assert(offsetof(Objective, mName) == ObjectiveName[build]);
static_assert(offsetof(Objective, mDisplayName) == ObjectiveDisplayName[build]);
static_assert(sizeof(Objective::mName) == sizeof(std::string));
static_assert(sizeof(Objective::mDisplayName) == sizeof(std::string));
static_assert(offsetof(Objective, mScores) == ObjectiveScores[build]);
static_assert(sizeof(Objective::mScores) == sizeof(ScoreMap));
static_assert(sizeof(std::unordered_map<ScoreboardId, int>) == sizeof(ScoreMap));
static_assert(alignof(std::unordered_map<ScoreboardId, int>) == alignof(ScoreMap));
static_assert(sizeof(ScoreboardId) == sizeof(ScoreKey));
static_assert(offsetof(ScoreboardId, mRawID) == offsetof(ScoreKey, raw));
static_assert(offsetof(ScoreboardId, mIdentityDef) == offsetof(ScoreKey, definition));
static_assert(sizeof(std::pair<const ScoreboardId, int>) == sizeof(std::pair<const ScoreKey, int>));
static_assert(std::is_empty_v<std::hash<ScoreboardId>> && std::is_empty_v<std::equal_to<ScoreboardId>>);
static_assert(offsetof(IdentityDefinition, mPlayerName) == IdentityName[build]);
static_assert(sizeof(IdentityDefinition::mPlayerName) == sizeof(std::string));
static_assert(offsetof(IdentityDefinition, mIdentityType) == IdentityType[build]);
static_assert(sizeof(IdentityDefinition::Type) == 1);
static_assert(static_cast<std::uint8_t>(IdentityDefinition::Type::FakePlayer) == FakePlayerIdentity);
}
