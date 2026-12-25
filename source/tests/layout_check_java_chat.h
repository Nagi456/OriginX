#pragma once

#include "../client/game/JavaChatGui.h"

#include "mc/client/game/ClientInstance.h"
#include "mc/client/gui/GuiData.h"
#include "mc/client/gui/GuiMessage.h"
#include "mc/client/gui/TitleMessage.h"
#include "mc/deps/core/utility/NonOwnerPointer.h"

#include <type_traits>
#include <utility>
#include <vector>

namespace MyClientJavaChatLayoutCheck {
using namespace MyClientGame::JavaChatGui;
inline constexpr auto build = MyClientGame::ClientLayout::HeaderIndex;

static_assert(Messages[build] == offsetof(GuiData, mGuiMessages));
static_assert(MessageSize[build] == sizeof(GuiMessage));
static_assert(FullString[build] == offsetof(GuiMessage, mFullString));
static_assert(FilteredFullString[build] == offsetof(GuiMessage, mFilteredFullString));
static_assert(sizeof(std::vector<GuiMessage>) == 3 * sizeof(void*));
static_assert(TitleMessageField[build] == offsetof(GuiData, mTitleMessage));
static_assert(TipText[build] == offsetof(GuiData, mTipMessage));
static_assert(PopupText[build] == offsetof(GuiData, mLastPopupText));
static_assert(TitleText[build] == offsetof(::TitleMessage, mTitle));
static_assert(SubtitleText[build] == offsetof(::TitleMessage, mSubtitle));
static_assert(ActionBarText[build] == offsetof(::TitleMessage, mActionBarMessage));
static_assert(sizeof(GuiData::mTipMessage) == sizeof(std::string) && sizeof(GuiData::mLastPopupText) == sizeof(std::string));
static_assert(sizeof(::TitleMessage::mTitle) == sizeof(std::string) && sizeof(::TitleMessage::mSubtitle) == sizeof(std::string) &&
              sizeof(::TitleMessage::mActionBarMessage) == sizeof(std::string));

using NativeOwner = Bedrock::NonOwnerPointer<GuiData>;
using NativeReturn = decltype(std::declval<ClientInstance&>().getGuiData());
static_assert(sizeof(GuiHandle) == sizeof(NativeReturn));
static_assert(alignof(GuiHandle) == alignof(NativeReturn));
static_assert(sizeof(GuiHandle) == sizeof(NativeOwner));
static_assert(offsetof(GuiHandle, control) == offsetof(NativeOwner, mControlBlock));
static_assert(offsetof(GuiHandle, data) == offsetof(NativeOwner, mPointer));
static_assert(!std::is_trivially_destructible_v<GuiHandle> &&
              !std::is_trivially_destructible_v<NativeReturn>);
}
