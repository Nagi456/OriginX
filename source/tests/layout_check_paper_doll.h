#pragma once

#include "../client/game/PaperDoll.h"
#include "mc/client/gui/controls/renderers/IPaperDollUpdateContext.h"
#include "mc/client/gui/controls/renderers/PaperDollRenderer.h"
#include "mc/world/actor/animation/AnimationComponent.h"

namespace PaperDollLayoutCheck {
namespace Layout = MyClientGame::Doll::Layout;
inline constexpr auto build = MyClientGame::ClientLayout::HeaderIndex;

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
#endif

static_assert(sizeof(PaperDollRenderer) == Layout::RendererSize[build]);
static_assert(offsetof(PaperDollRenderer, mUseSelectedSkin) == Layout::SelectedSkin[build]);
static_assert(offsetof(PaperDollRenderer, mUseSkinByName) == Layout::SkinByName[build]);
static_assert(offsetof(PaperDollRenderer, mSkinName) == Layout::SkinName[build]);
static_assert(sizeof(PaperDollRenderer::mSkinName) == sizeof(std::string));
static_assert(offsetof(PaperDollRenderer, mWaitForSkinInitialize) == Layout::WaitForSkin[build]);
static_assert(offsetof(PaperDollRenderer, mMarkLocalPlayerAsDirty) == Layout::MarkPlayerDirty[build]);
static_assert(offsetof(PaperDollRenderer, mAnimationComponent) == Layout::Animation[build]);
static_assert(std::is_same_v<decltype(PaperDollRenderer::mAnimationComponent), std::shared_ptr<AnimationComponent>>);
static_assert(offsetof(PaperDollRenderer, mPaperDollSkinIdx) == Layout::SkinIndex[build]);
static_assert(sizeof(PaperDollRenderer::mPaperDollSkinIdx) == sizeof(int));
static_assert(offsetof(PaperDollRenderer, mSkinLastUpdated) == Layout::SkinLastUpdated[build]);
static_assert(sizeof(PaperDollRenderer::mSkinLastUpdated) == sizeof(std::chrono::steady_clock::time_point));
static_assert(offsetof(PaperDollRenderer, mRemoveSkin) == Layout::RemoveSkin[build]);
static_assert(sizeof(PaperDollRenderer::mRemoveSkin) == 64);   // brstd::move_only_function: table pointer, then the target

template <class Renderer>
constexpr unsigned UuidOffset()
{
    if constexpr (requires { &Renderer::mUseUUID; }) return offsetof(Renderer, mUseUUID);
    return Layout::Absent;
}
static_assert(UuidOffset<PaperDollRenderer>() == Layout::UseUuid[build]);

#ifdef __clang__
#pragma clang diagnostic pop
#endif

void ProbeSlots(IPaperDollUpdateContext& context, AnimationComponent& animation)
{
    context.markLocalPlayerAsDirty();
    animation.setDirty();
}

template<class Context>
void ProbeReadiness(Context& context)
{
    if constexpr (requires { context.isRequiredPlayerAnimationLoaded(); })
        (void)context.isRequiredPlayerAnimationLoaded();
}

void ProbeReadiness(IPaperDollUpdateContext& context)
{
    ProbeReadiness<IPaperDollUpdateContext>(context);
}
}
