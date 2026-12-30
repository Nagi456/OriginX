#pragma once

#include "../client/game/GameModeView.h"
#include "mc/world/actor/player/Player.h"
#include "mc/world/gamemode/GameMode.h"

static_assert(offsetof(GameMode, mPlayer) ==
              MyClientGame::GameModeView::PlayerOffset[MyClientGame::ClientLayout::HeaderIndex]);
static_assert(std::is_same_v<decltype(GameMode::mPlayer), Player&>);
static_assert(offsetof(Player, mGameMode) == MyClientGame::GameModeView::PlayerGameMode[MyClientGame::ClientLayout::HeaderIndex]);
static_assert(offsetof(GameMode, mDestroyBlockPos) == MyClientGame::GameModeView::MiningPos[MyClientGame::ClientLayout::HeaderIndex]);
static_assert(offsetof(GameMode, mDestroyProgress) == MyClientGame::GameModeView::MiningProgress[MyClientGame::ClientLayout::HeaderIndex]);
