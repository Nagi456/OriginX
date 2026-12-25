#pragma once
// client/game/PlayerToolsView.h against the pinned SDK of the version being built (compiled only, never linked).
#include "../client/game/GameOptions.h"
#include "../client/game/PlayerToolsView.h"

#include "mc/client/gui/controls/UIControl.h"
#include "mc/client/gui/controls/renderers/HudPlayerRenderer.h"
#include "mc/client/gui/screens/AbstractScreenSetupCleanupStrategy.h"
#include "mc/client/renderer/game/LevelRendererCamera.h"
#include "mc/deps/vanilla_components/ActorDataFlagComponent.h"
#include "mc/entity/components/AbilitiesComponent.h"
#include "mc/entity/components/ActorHeadRotationComponent.h"
#include "mc/entity/components/MoveInputComponent.h"
#include "mc/options/option_types/FloatOption.h"
#include "mc/options/option_types/InputModeBoolOption.h"
#include "mc/world/actor/ActorFlags.h"
#include "mc/world/actor/player/AbilitiesIndex.h"
#include "mc/world/effect/MobEffectInstance.h"

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
namespace ToolsLayoutCheck {
namespace View = MyClientGame::ToolsView;
static_assert(sizeof(MoveInputComponent) == sizeof(View::MoveInput) && alignof(MoveInputComponent) == alignof(View::MoveInput));
static_assert(offsetof(MoveInputComponent, mRawInputState) == offsetof(View::MoveInput, raw));
static_assert(entt::type_hash<MoveInputComponent>::value() == entt::type_hash<View::MoveInput>::value());
static_assert(entt::component_traits<MoveInputComponent, ::EntityId>::in_place_delete ==
              entt::component_traits<View::MoveInput, MyClientGame::ActorLayout::EntityId>::in_place_delete);
static_assert(entt::component_traits<MoveInputComponent, ::EntityId>::page_size ==
              entt::component_traits<View::MoveInput, MyClientGame::ActorLayout::EntityId>::page_size);
template <class Game, class Ours>
constexpr bool SameComponent = sizeof(Game) == sizeof(Ours) && alignof(Game) == alignof(Ours) && entt::type_hash<Game>::value() == entt::type_hash<Ours>::value() &&
    entt::component_traits<Game, ::EntityId>::in_place_delete == entt::component_traits<Ours, MyClientGame::ActorLayout::EntityId>::in_place_delete &&
    entt::component_traits<Game, ::EntityId>::page_size == entt::component_traits<Ours, MyClientGame::ActorLayout::EntityId>::page_size;
static_assert(SameComponent<ActorDataFlagComponent, View::StatusFlags>);
static_assert(SameComponent<ActorHeadRotationComponent, View::HeadTurn> && offsetof(ActorHeadRotationComponent, mYHeadRot) == offsetof(View::HeadTurn, now));
static_assert(static_cast<int>(ActorFlags::Gliding) == View::GlidingFlag);
static_assert(sizeof(AbilitiesComponent) == sizeof(View::Abilities) && entt::type_hash<AbilitiesComponent>::value() == entt::type_hash<View::Abilities>::value());
static_assert(offsetof(LayeredAbilities, mLayers) == offsetof(View::Abilities, layers));
static_assert(sizeof(Ability) == sizeof(View::Ability) && offsetof(Ability, mValue) == offsetof(View::Ability, on) && static_cast<int>(Ability::Type::Bool) == 2);
static_assert(static_cast<int>(AbilitiesIndex::Flying) == View::FlyingAbility);
static_assert(offsetof(MobEffectInstance, mDuration) == offsetof(View::MobEffect, ticks));
static_assert(offsetof(MobEffectInstance, mAmplifier) == offsetof(View::MobEffect, level));
static_assert(offsetof(HudPlayerRenderer, mRenderTime) == View::DollTime);
static_assert(offsetof(UIControl, mCachedPosition) == View::ControlPosition);
static_assert(offsetof(UIControl, mControlCollectionFlag) == View::ControlFlags + 2);   // the bit fields are just before it
static_assert(offsetof(UIControl, mSize) == View::ControlSize);
static_assert(offsetof(UIControl, mParent) == View::ControlParent);
static_assert(offsetof(FloatOption, mValue) == View::FloatOptionValue);
namespace Options = MyClientGame::GameOptions;
static_assert(offsetof(InputModeBoolOption, mValues) == Options::InputModeValues[MyClientGame::ClientLayout::HeaderIndex]);
static_assert(sizeof(InputModeBoolOption::mValues) == sizeof(std::unordered_map<Options::Device, bool>));
static_assert(static_cast<unsigned>(InputMode::Mouse) == static_cast<unsigned>(Options::Device::Mouse) &&
              static_cast<unsigned>(InputMode::Touch) == static_cast<unsigned>(Options::Device::Touch) &&
              static_cast<unsigned>(InputMode::GamePad) == static_cast<unsigned>(Options::Device::GamePad) && sizeof(InputMode) == sizeof(Options::Device));
static_assert(offsetof(LevelRendererCamera, mCurrentDistanceFog) == View::FogDistance[MyClientGame::ClientLayout::HeaderIndex]);
static_assert(offsetof(LevelRendererCamera, mFogWasUnderwaterLastCheck) == View::FogUnderwater[MyClientGame::ClientLayout::HeaderIndex]);
}
#pragma clang diagnostic pop
