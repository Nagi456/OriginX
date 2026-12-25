#pragma once
// Unit 4d-3 of leaving LeviLamina: the replay packets and join, Nick, Full Bright's light builders, Render Distance's
// setting, armor and the title version text -- the own types and table rows they use against the pinned SDK of this
// version (client/game/ScreenBinding.h, PeerTypes.h, GameOptions.h, RenderFields.h's LightDataPtr, Inventory.h's
// MaxDamage). tools/build_client.py checks the slots this file's probe puts in the vtable dump.
#include "../client/ClientSlots.h"
#include "../client/game/GameOptions.h"
#include "../client/game/Inventory.h"
#include "../client/game/PeerTypes.h"
#include "../client/game/RenderFields.h"
#include "../client/game/ScreenBinding.h"

#include "mc/client/game/IClientInstance.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/client/renderer/ptexture/BaseLightData.h"
#include "mc/deps/core/string/StringHash.h"
#include "mc/network/Compressibility.h"
#include "mc/network/NetworkPeer.h"
#include "mc/options/option_types/IntOption.h"
#include "mc/options/option_types/Option.h"
#include "mc/options/option_types/OptionID.h"
#include "mc/platform/brstd/move_only_function.h"
#include "mc/world/item/Item.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"   // offsetof on the game's classes
namespace LateLayoutCheck {
namespace Options = MyClientGame::GameOptions;
namespace Ui = MyClientGame::Ui;
namespace Peer = MyClientGame::Peer;
constexpr auto build = MyClientGame::ClientLayout::HeaderIndex;
template <class Own, class Game>
constexpr bool SameShape = sizeof(Own) == sizeof(Game) && alignof(Own) == alignof(Game);
// Passed the same way: by value in a register only when both are trivially copyable (otherwise by address, and the
// function called destroys it).
template <class Own, class Game>
constexpr bool SamePassing = SameShape<Own, Game> && std::is_trivially_copyable_v<Own> == std::is_trivially_copyable_v<Game> &&
                             std::is_trivially_destructible_v<Own> == std::is_trivially_destructible_v<Game> &&
                             std::is_trivially_copy_constructible_v<Own> == std::is_trivially_copy_constructible_v<Game> &&
                             std::is_trivially_move_constructible_v<Own> == std::is_trivially_move_constructible_v<Game>;

// ---- Title version text (ScreenController::bindString) ----
static_assert(SameShape<Ui::StringHash, StringHash>);
// The game's hash() is not constexpr: its one field is read with bit_cast.
static_assert(Ui::StringHash("#version").hash == std::bit_cast<std::uint32_t>(StringHash(std::string_view("#version"))));
static_assert(Ui::StringHash("\xC3\xA9").hash == std::bit_cast<std::uint32_t>(StringHash(std::string_view("\xC3\xA9"))));   // chars above 127
static_assert(SamePassing<Ui::MoveOnlyFunction<std::string() const>, brstd::move_only_function<std::string() const>>);
static_assert(SamePassing<Ui::MoveOnlyFunction<bool() const>, brstd::move_only_function<bool() const>>);
static_assert(sizeof(Ui::MoveOnlyFunction<bool() const>::Storage) == 64 &&
              offsetof(Ui::MoveOnlyFunction<bool() const>::Storage, target) == sizeof(void*));   // the table, then 56 bytes

// ---- Replay packets ----
static_assert(sizeof(Peer::DataStatus) == sizeof(NetworkPeer::DataStatus) &&
              static_cast<int>(Peer::DataStatus::HasData) == static_cast<int>(NetworkPeer::DataStatus::HasData));
static_assert(std::is_same_v<std::underlying_type_t<Peer::DataStatus>, std::underlying_type_t<NetworkPeer::DataStatus>>);
static_assert(std::is_same_v<std::underlying_type_t<Peer::Reliability>, std::underlying_type_t<NetworkPeer::Reliability>>);
static_assert(std::is_same_v<std::underlying_type_t<Peer::Compressibility>, std::underlying_type_t<Compressibility>>);

// ---- Full Bright: the light builders' result ----
static_assert(SamePassing<MyClientGame::RenderFields::LightDataPtr, std::unique_ptr<BaseLightData>>);

// ---- Render Distance: the setting ----
static_assert(sizeof(OptionID) == sizeof(int) && std::is_same_v<std::underlying_type_t<OptionID>, int>);   // passed as an int
static_assert(offsetof(Option, mImpl) == Options::OptionImpl[build] && sizeof(Option::mImpl) == sizeof(void*));
static_assert(offsetof(Option::Impl, mSaveTag) == Options::ImplSaveTag[build] && sizeof(Option::Impl::mSaveTag) == sizeof(std::string));
static_assert(offsetof(Option::Impl, mLock) == Options::ImplLock[build] && sizeof(Option::Impl::mLock) == sizeof(void*));
static_assert(std::is_base_of_v<Option, IntOption>);   // at offset 0: tools/build_client.py
static_assert(offsetof(IntOption, VALUE_MAX) == Options::IntMax[build] && sizeof(IntOption::VALUE_MAX) == sizeof(int));
static_assert(offsetof(IntOption, VALUE_MIN) == Options::IntMin[build] && sizeof(IntOption::VALUE_MIN) == sizeof(int));
static_assert(offsetof(IntOption, mValue) == Options::IntValue[build] && sizeof(IntOption::mValue) == sizeof(int));
static_assert(offsetof(IntOption, mClampToRange) == Options::IntClamp[build] && sizeof(IntOption::mClampToRange) == sizeof(bool));
static_assert(offsetof(IntOption, mPossibleValues) == Options::IntChoices[build] &&
              sizeof(IntOption::mPossibleValues) == sizeof(std::vector<int>));

// For the vtable dump (tools/build_client.py checks each slot).
void ProbeLateSlots(IClientInstance& client, IOptionRegistry& options, Option& option, const Item& item)
{
    client.requestLeaveGame(true, false);
    (void)options.getIfValid(OptionID{});
    options.loadOptionsFromString(std::string{});
    option.load(std::string{});
    std::map<std::string, std::string> lines;
    option.load(lines);
    (void)item.getMaxDamage();
}
}  // namespace LateLayoutCheck
#pragma clang diagnostic pop
