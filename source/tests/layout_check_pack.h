#pragma once

#include "../client/game/PackRead.h"
#include "mc/resources/PackInstance.h"
#include "mc/resources/ResourcePackStack.h"
#include "mc/resources/ResourcePackManager.h"

namespace PackLayoutCheck {
namespace Layout = MyClientGame::PackRead;
using MyClientGame::ClientLayout::HeaderIndex;
static_assert(offsetof(ResourcePackStack, mStack) == Layout::StackEntries[HeaderIndex]);
static_assert(sizeof(ResourcePackStack) == Layout::StackSize[HeaderIndex]);
static_assert(offsetof(PackInstance, mSubpackIndex) == Layout::SubpackIndex[HeaderIndex]);
static_assert(sizeof(PackInstance) == Layout::PackInstanceSize[HeaderIndex]);
// 26.70 / 26.71 are built with 26.62's headers, whose entry is 8 bytes larger than theirs (Layouts.inc)
static_assert((MyClientGame::ClientLayout::VersionIndex != HeaderIndex || sizeof(Layout::PackEntry) == sizeof(PackInstance)) &&
              alignof(Layout::PackEntry) == alignof(PackInstance));
static_assert(sizeof(ResourcePackStack::mStack) == sizeof(std::vector<Layout::PackEntry>));   // std::vector<PackInstance>
static_assert(offsetof(PackInstance, mPack) == Layout::PackPointer[HeaderIndex] &&
              sizeof(PackInstance::mPack) == sizeof(std::shared_ptr<void>));   // not_null<shared_ptr<ResourcePack>>
static_assert(offsetof(ResourcePackManager, mLevelStack) == Layout::LevelStackOffset[HeaderIndex]);
static_assert(offsetof(ResourcePackManager, mGlobalStack) == Layout::GlobalStackOffset[HeaderIndex]);
static_assert(offsetof(ResourcePackManager, mTreatmentStack) == Layout::TreatmentStackOffset[HeaderIndex]);
static_assert(offsetof(ResourcePackManager, mBaseGameStack) == Layout::BaseGameStackOffset[HeaderIndex]);
static_assert(offsetof(ResourcePackManager, mPendingRestack) == Layout::PendingRestackOffset[HeaderIndex]);
static_assert(offsetof(ResourcePackManager, mUseGlobalPackStack) == Layout::UseGlobalOffset[HeaderIndex]);

template <class Manager>
constexpr unsigned FullStackOffset()
{
    if constexpr (requires { &Manager::mFullStack; }) return offsetof(Manager, mFullStack);
    return Layout::Absent;
}
static_assert(FullStackOffset<ResourcePackManager>() == Layout::FullStackOffset[HeaderIndex]);
}
