#pragma once
#include "../client/game/HitResultView.h"
#include "mc/world/phys/HitResult.h"

namespace HitLayoutCheck {
using namespace MyClientGame::HitResultView;
constexpr auto build = MyClientGame::ClientLayout::HeaderIndex;
static_assert(offsetof(HitResult, mType) == TypeOffset[build]);
static_assert(offsetof(HitResult, mFacing) == FacingOffset[build]);
static_assert(offsetof(HitResult, mBlock) == BlockOffset[build]);
static_assert(sizeof(HitResult::mType) == sizeof(int));
static_assert(static_cast<int>(HitResultType::Tile) == 0 && static_cast<int>(HitResultType::Entity) == 1);
static_assert(offsetof(HitResult, mEntity) == EntityOffset[build] && offsetof(WeakStorageEntity, mEntity) == 16 && sizeof(EntityId) == sizeof(unsigned));
}
