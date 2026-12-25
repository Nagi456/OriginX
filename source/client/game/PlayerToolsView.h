#pragma once
// The game objects behind the player's tools (PlayerToolsHooks.h), read with no SDK header. The offsets are the same in
// every supported version unless there is one per version; tests/layout_check_tools.h checks each against the pinned SDK of the version being built.
#include "ActorRead.h"

#include <cstddef>
#include <cstdint>
#include <memory>

namespace MyClientGame::ToolsView {

// MoveInputComponent: MoveInputState the game uses, then the raw one its key handlers write, then the rest.
struct MoveInputState {
    std::uint32_t keys;
    float stick[2];   // x sideways, y forward
    std::uint8_t look[4];
};
struct MoveInput {
    MoveInputState used, raw;
    std::byte rest[68];
};
static_assert(sizeof(MoveInputState) == 16 && sizeof(MoveInput) == 100);

// The start of MobEffectInstance.
struct MobEffect {
    std::uint32_t id;
    std::int32_t ticks;   // -1 = no end
    std::byte other[24];
    std::int32_t level;
};
static_assert(offsetof(MobEffect, level) == 32);

// LevelRendererCamera::mCurrentDistanceFog (colour, start, end, type) and mFogWasUnderwaterLastCheck (then under lava,
// under powder snow: three bools); read off setupFog's own code in all six versions (2026-12-22).
inline constexpr std::size_t FogDistance[] = {0x42C, 0x42C, 0x424, 0x424, 0x42C};
inline constexpr std::size_t FogUnderwater[] = {0x4D8, 0x4D8, 0x4D0, 0x4D0, 0x4D8};
struct Fog { float color[4], start, end; };

inline constexpr std::size_t DollTime = 0x10;          // HudPlayerRenderer::mRenderTime: drawn while above 0
inline constexpr std::size_t ControlPosition = 0x10;   // UIControl::mCachedPosition
inline constexpr std::size_t ControlFlags = 0x18;      // bit 0: the cached position is out of date
inline constexpr std::size_t ControlSize = 0x48, ControlParent = 0x88;
struct Point { float x, y; };

template <class T>
T& At(void* object, std::size_t offset) { return *reinterpret_cast<T*>(static_cast<std::byte*>(object) + offset); }

// The size of the outermost control: the whole screen in the game's screen units.
inline Point ScreenSize(void* control)
{
    std::shared_ptr<void> hold;
    void* at = control;
    for (int i = 0; i < 64; ++i) {
        auto parent = At<std::weak_ptr<void>>(at, ControlParent).lock();
        if (!parent) break;
        hold = std::move(parent);
        at = hold.get();
    }
    return At<Point>(at, ControlSize);
}

inline constexpr std::size_t FloatOptionValue = 24;    // FloatOption::mValue

struct StatusFlags { std::uint64_t bits[3]; };   // ActorDataFlagComponent: ActorFlags as a bit set
inline constexpr unsigned GlidingFlag = 32;      // ActorFlags::Gliding (an elytra)
inline bool Gliding(const StatusFlags& flags) { return (flags.bits[0] >> GlidingFlag & 1) != 0; }

struct Ability { std::uint8_t type; std::byte pad[3]; std::uint8_t on; std::byte rest[7]; };
struct Abilities { std::byte permissions[24]; Ability layers[6][20]; };   // AbilitiesComponent
inline constexpr int FlyingAbility = 9;
// The topmost layer that says so decides (LayeredAbilities::getBool); the game's own cache, layer 0, last.
inline bool Flying(const Abilities& abilities)
{
    for (const int layer : {5, 4, 3, 2, 1, 0})
        if (const Ability& a = abilities.layers[layer][FlyingAbility]; a.type == 2) return a.on != 0;
    return false;
}

struct HeadTurn { float now, before; };   // ActorHeadRotationComponent

}  // namespace MyClientGame::ToolsView

template <>
struct entt::type_hash<MyClientGame::ToolsView::HeadTurn> {
    [[nodiscard]] static constexpr id_type value() noexcept { return entt::hashed_string::value("ActorHeadRotationComponent"); }
    [[nodiscard]] constexpr operator id_type() const noexcept { return value(); }
};
template <>
struct entt::type_hash<MyClientGame::ToolsView::MoveInput> {
    [[nodiscard]] static constexpr id_type value() noexcept { return entt::hashed_string::value("MoveInputComponent"); }
    [[nodiscard]] constexpr operator id_type() const noexcept { return value(); }
};
template <>
struct entt::type_hash<MyClientGame::ToolsView::StatusFlags> {
    [[nodiscard]] static constexpr id_type value() noexcept { return entt::hashed_string::value("ActorDataFlagComponent"); }
    [[nodiscard]] constexpr operator id_type() const noexcept { return value(); }
};
template <>
struct entt::type_hash<MyClientGame::ToolsView::Abilities> {
    [[nodiscard]] static constexpr id_type value() noexcept { return entt::hashed_string::value("AbilitiesComponent"); }
    [[nodiscard]] constexpr operator id_type() const noexcept { return value(); }
};
