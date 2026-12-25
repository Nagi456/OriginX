#pragma once

#include "ClientInstance.h"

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
}
