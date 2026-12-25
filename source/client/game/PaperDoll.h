#pragma once

#include "ClientInstance.h"

#include <chrono>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

class AnimationComponent;
class IPaperDollUpdateContext;
class PaperDollRenderer;

namespace MyClientGame::Doll {
namespace Layout {
inline constexpr unsigned Absent = ~0u;
#define MYCLIENT_DOLL_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_DOLL_LAYOUT
}

template <class T>
const T& Read(const PaperDollRenderer& renderer, const unsigned (&offsets)[5])
{
    const auto* bytes = reinterpret_cast<const std::byte*>(&renderer);
    return *reinterpret_cast<const T*>(bytes + offsets[ClientLayout::VersionIndex]);
}

inline bool UsesSelectedSkin(const PaperDollRenderer& renderer)
{
    return Read<bool>(renderer, Layout::SelectedSkin);
}

inline bool UsesSkinByName(const PaperDollRenderer& renderer)
{
    return Read<bool>(renderer, Layout::SkinByName);
}

inline int UuidMode(const PaperDollRenderer& renderer)
{
    if constexpr (Layout::UseUuid[ClientLayout::VersionIndex] != Layout::Absent)
        return Read<bool>(renderer, Layout::UseUuid) ? 1 : 0;
    return -1;
}

inline const std::string& RenderKey(const PaperDollRenderer& renderer)
{
    return Read<std::string>(renderer, Layout::SkinName);
}

inline bool WaitingForSkin(const PaperDollRenderer& renderer)
{
    return Read<bool>(renderer, Layout::WaitForSkin);
}

inline bool NeedsLocalPlayerDirty(const PaperDollRenderer& renderer)
{
    return Read<bool>(renderer, Layout::MarkPlayerDirty);
}

inline const std::shared_ptr<AnimationComponent>& Animation(const PaperDollRenderer& renderer)
{
    return Read<std::shared_ptr<AnimationComponent>>(renderer, Layout::Animation);
}

template <class T>
T& Write(PaperDollRenderer& renderer, const unsigned (&offsets)[5])
{
    return *reinterpret_cast<T*>(reinterpret_cast<std::byte*>(&renderer) + offsets[ClientLayout::VersionIndex]);
}
inline void SetRenderKey(PaperDollRenderer& renderer, const std::string& key) { Write<std::string>(renderer, Layout::SkinName) = key; }
inline void SetWaitingForSkin(PaperDollRenderer& renderer, bool waiting) { Write<bool>(renderer, Layout::WaitForSkin) = waiting; }
inline void ClearLocalPlayerDirty(PaperDollRenderer& renderer) { Write<bool>(renderer, Layout::MarkPlayerDirty) = false; }
// _update skips createOrUpdateSkin while the pack index and the timestamp are unchanged: both made "never built".
inline void ForgetBuiltSkin(PaperDollRenderer& renderer)
{
    Write<int>(renderer, Layout::SkinIndex) = (-2147483647 - 1);
    Write<std::chrono::steady_clock::time_point>(renderer, Layout::SkinLastUpdated) = std::chrono::steady_clock::time_point::min();
}
// mRemoveSkin (brstd::move_only_function<void(std::string_view) const>): a pointer to its table first, the call third.
// false when it holds nothing.
inline bool RemoveSkin(PaperDollRenderer& renderer, std::string_view key)
{
    auto& function = Write<const void* const*>(renderer, Layout::RemoveSkin);
    if (!function) return false;
    using Invoke = void (*)(const void* storage, std::string_view&& key);
    reinterpret_cast<Invoke>(const_cast<void*>(function[2]))(&function, std::move(key));
    return true;
}

inline void MarkLocalPlayerDirty(IPaperDollUpdateContext& context)
{
    ClientLayout::Call<void>(context, Layout::ContextMarkDirtySlot);
}

inline bool AnimationsReady(const IPaperDollUpdateContext& context)
{
    if constexpr (Layout::ContextAnimationReadySlot[ClientLayout::VersionIndex] != Layout::Absent)
        return ClientLayout::Call<bool>(context, Layout::ContextAnimationReadySlot);
    return true;
}

inline void MarkAnimationDirty(AnimationComponent& animation)
{
    ClientLayout::Call<void>(animation, Layout::AnimationSetDirtySlot);
}
}
