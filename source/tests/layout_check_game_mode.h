#pragma once

#include "../client/game/GameModeView.h"
#include "mc/world/gamemode/GameMode.h"

static_assert(offsetof(GameMode, mPlayer) ==
              MyClientGame::GameModeView::PlayerOffset[MyClientGame::ClientLayout::HeaderIndex]);
static_assert(std::is_same_v<decltype(GameMode::mPlayer), Player&>);
