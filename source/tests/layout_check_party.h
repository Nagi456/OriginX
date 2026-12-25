#pragma once

#include "../client/game/PartyNetwork.h"
#include "mc/client/network/ClientNetworkHandler.h"
#include "mc/network/GameConnectionInfo.h"
#include "mc/network/packet/CommandRequestPacket.h"
#include "mc/network/packet/TextPacket.h"
#include "mc/world/actor/player/Player.h"

namespace PartyLayoutCheck {
using namespace MyClientGame::PartyNetwork;
using MyClientGame::ClientLayout::HeaderIndex;

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"
#endif

static_assert(offsetof(ClientNetworkHandler, mClient) == HandlerClientByVersion[HeaderIndex]);
static_assert(offsetof(Player, mName) == PlayerName[HeaderIndex]);
static_assert(sizeof(Social::GameConnectionInfo) == ConnectionSize[HeaderIndex]);
static_assert(alignof(std::optional<Social::GameConnectionInfo>) == alignof(void*));
static_assert(sizeof(std::optional<Social::GameConnectionInfo>) == ConnectionSize[HeaderIndex] + sizeof(void*));
static_assert(offsetof(Social::GameConnectionInfo, mType) == ConnectionTypeByVersion[HeaderIndex]);
static_assert(offsetof(Social::GameConnectionInfo, mTransportType) == ConnectionTransportByVersion[HeaderIndex]);
static_assert(offsetof(Social::GameConnectionInfo, mHostIpAddress) == ConnectionIpByVersion[HeaderIndex]);
static_assert(offsetof(Social::GameConnectionInfo, mUnresolvedUrl) == ConnectionUrlByVersion[HeaderIndex]);
static_assert(offsetof(Social::GameConnectionInfo, mPort) == ConnectionPortByVersion[HeaderIndex]);

static_assert(sizeof(TextPacket) == TextPacketSize[HeaderIndex]);
static_assert(sizeof(CommandRequestPacket) == CommandPacketSize[HeaderIndex]);
static_assert(offsetof(TextPacket, mLocalize) == TextLocalizeByVersion[HeaderIndex]);
static_assert(offsetof(TextPacket, mXuid) == TextXuidByVersion[HeaderIndex]);
static_assert(offsetof(TextPacket, mPlatformId) == TextPlatformByVersion[HeaderIndex]);
static_assert(offsetof(TextPacket, mFilteredMessage) == TextFilteredByVersion[HeaderIndex]);
static_assert(offsetof(TextPacket, mBody) == TextBodyByVersion[HeaderIndex]);
static_assert(offsetof(TextPacketPayload::MessageOnly, mType) == 0);
static_assert(offsetof(TextPacketPayload::MessageAndParams, mType) == 0);
static_assert(offsetof(TextPacketPayload::AuthorAndMessage, mType) == 0);
static_assert(offsetof(TextPacketPayload::MessageOnly, mMessage) == BodyFirstStringByVersion[HeaderIndex]);
static_assert(offsetof(TextPacketPayload::AuthorAndMessage, mAuthor) == BodyFirstStringByVersion[HeaderIndex]);
static_assert(offsetof(TextPacketPayload::AuthorAndMessage, mMessage) == BodySecondMemberByVersion[HeaderIndex]);
static_assert(offsetof(TextPacketPayload::MessageAndParams, mMessage) == BodyFirstStringByVersion[HeaderIndex]);
static_assert(offsetof(TextPacketPayload::MessageAndParams, mParams) == BodySecondMemberByVersion[HeaderIndex]);
static_assert(sizeof(TextPacketPayload::AuthorAndMessage) == TextBodyTag - TextBody);
using TextVariant = std::remove_reference_t<decltype(std::declval<TextPacket&>().mBody.get())>;
static_assert(sizeof(TextVariant) == TextBodyTag - TextBody + alignof(std::string));
static_assert(std::variant_size_v<TextVariant> == 3);
static_assert(std::is_same_v<std::variant_alternative_t<static_cast<unsigned>(TextKind::MessageOnly), TextVariant>,
                             TextPacketPayload::MessageOnly>);
static_assert(std::is_same_v<std::variant_alternative_t<static_cast<unsigned>(TextKind::AuthorAndMessage), TextVariant>,
                             TextPacketPayload::AuthorAndMessage>);
static_assert(std::is_same_v<std::variant_alternative_t<static_cast<unsigned>(TextKind::MessageAndParams), TextVariant>,
                             TextPacketPayload::MessageAndParams>);
static_assert(static_cast<unsigned>(TextPacketType::Chat) == ChatType);

static_assert(offsetof(CommandRequestPacket, mCommand) == CommandTextByVersion[HeaderIndex]);
static_assert(offsetof(CommandRequestPacket, mOrigin) + offsetof(CommandOriginData, mType) == CommandOriginByVersion[HeaderIndex]);
static_assert(offsetof(CommandRequestPacket, mOrigin) + offsetof(CommandOriginData, mUUID) == CommandUuidByVersion[HeaderIndex]);
static_assert(offsetof(CommandRequestPacket, mOrigin) + offsetof(CommandOriginData, mRequestId) == CommandRequestIdByVersion[HeaderIndex]);
static_assert(offsetof(CommandRequestPacket, mOrigin) + offsetof(CommandOriginData, mPlayerId) == CommandPlayerIdByVersion[HeaderIndex]);
static_assert(offsetof(CommandRequestPacket, mVersion) == CommandVersionFieldByVersion[HeaderIndex]);
static_assert(offsetof(CommandRequestPacket, mInternalSource) == CommandInternalByVersion[HeaderIndex]);
static_assert(std::is_trivially_copyable_v<mce::UUID>);
static_assert(sizeof(mce::UUID) == 2 * sizeof(std::uint64_t));
static_assert(static_cast<unsigned>(CommandOriginType::Player) == PlayerOrigin);
static_assert(static_cast<unsigned>(CurrentCmdVersion::Latest) == CommandVersion[HeaderIndex]);
static_assert(static_cast<int>(MinecraftPacketIds::Text) == static_cast<int>(PacketId::Text));
static_assert(static_cast<int>(MinecraftPacketIds::CommandRequest) == static_cast<int>(PacketId::CommandRequest));

#ifdef __clang__
#pragma clang diagnostic pop
#endif
}
