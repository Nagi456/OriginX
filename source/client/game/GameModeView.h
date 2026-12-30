#pragma once

#include "ClientInstance.h"
#include "WorldTypes.h"

class GameMode;
class Player;

namespace MyClientGame::GameModeView {
#define MYCLIENT_GAME_MODE_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_GAME_MODE_LAYOUT

inline Player* PlayerOf(const GameMode& mode)
{
    const auto* bytes = reinterpret_cast<const std::byte*>(&mode);
    return *reinterpret_cast<Player* const*>(bytes + PlayerOffset[ClientLayout::VersionIndex]);
}

// Player::mGameMode; nothing when it is not that player's (then the field is not where it should be).
inline const GameMode* Of(const Player& player)
{
    const auto* mode = *reinterpret_cast<const GameMode* const*>(reinterpret_cast<const std::byte*>(&player) + PlayerGameMode[ClientLayout::VersionIndex]);
    return mode && PlayerOf(*mode) == &player ? mode : nullptr;
}
// The block being mined, and how far: 0 = not at all, 1 = through.
inline const World::BlockPos& MiningAt(const GameMode& mode)
{
    return *reinterpret_cast<const World::BlockPos*>(reinterpret_cast<const std::byte*>(&mode) + MiningPos[ClientLayout::VersionIndex]);
}
inline float Mined(const GameMode& mode)
{
    return *reinterpret_cast<const float*>(reinterpret_cast<const std::byte*>(&mode) + MiningProgress[ClientLayout::VersionIndex]);
}
}
