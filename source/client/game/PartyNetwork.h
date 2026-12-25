#pragma once
#include "VtableProbe.h"

#include "ClientInstance.h"

#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

class Packet;
class LocalPlayer;
class Player;
class PacketSender;

namespace MyClientGame::PartyNetwork {

#define MYCLIENT_PARTY_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_PARTY_LAYOUT

// Offsets common to the four supported SDK layouts. Verified against the native
// 26.51 text handler (0x1306A90) and packet factories (0x16B1D60, 0x16B7520).
inline constexpr auto HandlerClient = HandlerClientByVersion[ClientLayout::VersionIndex];
inline constexpr auto ConnectionType = ConnectionTypeByVersion[ClientLayout::VersionIndex];
inline constexpr auto ConnectionTransport = ConnectionTransportByVersion[ClientLayout::VersionIndex];
inline constexpr auto ConnectionIp = ConnectionIpByVersion[ClientLayout::VersionIndex];
inline constexpr auto ConnectionUrl = ConnectionUrlByVersion[ClientLayout::VersionIndex];
inline constexpr auto ConnectionPort = ConnectionPortByVersion[ClientLayout::VersionIndex];
inline constexpr auto TextLocalize = TextLocalizeByVersion[ClientLayout::VersionIndex];
inline constexpr auto TextXuid = TextXuidByVersion[ClientLayout::VersionIndex];
inline constexpr auto TextPlatform = TextPlatformByVersion[ClientLayout::VersionIndex];
inline constexpr auto TextFiltered = TextFilteredByVersion[ClientLayout::VersionIndex];
inline constexpr auto TextBody = TextBodyByVersion[ClientLayout::VersionIndex];
inline constexpr auto TextBodyTag = TextBodyTagByVersion[ClientLayout::VersionIndex];
inline constexpr auto BodyFirstString = BodyFirstStringByVersion[ClientLayout::VersionIndex];
inline constexpr auto BodySecondMember = BodySecondMemberByVersion[ClientLayout::VersionIndex];
inline constexpr auto CommandText = CommandTextByVersion[ClientLayout::VersionIndex];
inline constexpr auto CommandOrigin = CommandOriginByVersion[ClientLayout::VersionIndex];
inline constexpr auto CommandUuid = CommandUuidByVersion[ClientLayout::VersionIndex];
inline constexpr auto CommandRequestId = CommandRequestIdByVersion[ClientLayout::VersionIndex];
inline constexpr auto CommandPlayerId = CommandPlayerIdByVersion[ClientLayout::VersionIndex];
inline constexpr auto CommandVersionField = CommandVersionFieldByVersion[ClientLayout::VersionIndex];
inline constexpr auto CommandInternal = CommandInternalByVersion[ClientLayout::VersionIndex];
inline constexpr auto SenderInitialized = SenderInitializedByVersion[ClientLayout::VersionIndex];
inline constexpr auto SenderSendToServer = SenderSendToServerByVersion[ClientLayout::VersionIndex];

enum class PacketId : int { Text = 9, CommandRequest = 77 };
enum class TextKind : std::uint8_t { MessageOnly, AuthorAndMessage, MessageAndParams, Empty = 0xff };
inline constexpr std::uint8_t ChatType = 1;
inline constexpr std::uint8_t PlayerOrigin = 0;
using PacketFactory = std::shared_ptr<Packet> (*)(PacketId);
using ConnectionDtor = void (*)(void*);

template <class T>
const T& At(const void* object, std::size_t offset)
{
    return *reinterpret_cast<const T*>(static_cast<const std::byte*>(object) + offset);
}

template <class T>
T& At(void* object, std::size_t offset)
{
    return *reinterpret_cast<T*>(static_cast<std::byte*>(object) + offset);
}

// Player::mName, the player's shown name.
inline const std::string& NameOf(const Player& player)
{
    return At<std::string>(&player, PlayerName[ClientLayout::VersionIndex]);
}

inline LocalPlayer* GetLocalPlayer(const void* client)
{
    if (!client) return nullptr;
    const auto table = At<void* const*>(client, 0);
    const auto get = reinterpret_cast<LocalPlayer* (*)(const void*)>(MyClientGame::SlotEntry(const_cast<void* const*>(table), ClientLayout::LocalPlayer[ClientLayout::VersionIndex]));
    return get(client);
}

inline PacketSender* GetPacketSender(void* client)
{
    if (!client) return nullptr;
    const auto table = At<void* const*>(client, 0);
    const auto get = reinterpret_cast<PacketSender* (*)(void*)>(MyClientGame::SlotEntry(const_cast<void* const*>(table), ClientLayout::PacketSender[ClientLayout::VersionIndex]));
    return get(client);
}

inline bool CanSend(const PacketSender* sender)
{
    if (!sender) return false;
    const auto table = At<void* const*>(sender, 0);
    return reinterpret_cast<bool (*)(const PacketSender*)>(MyClientGame::SlotEntry(const_cast<void* const*>(table), SenderInitialized))(sender);
}

inline void Send(PacketSender* sender, Packet& packet)
{
    const auto table = At<void* const*>(sender, 0);
    reinterpret_cast<void (*)(PacketSender*, Packet&)>(MyClientGame::SlotEntry(const_cast<void* const*>(table), SenderSendToServer))(sender, packet);
}

inline bool PlayerAlive(const LocalPlayer* player)
{
    return ClientLayout::Call<bool>(*player, PlayerIsAlive);
}

inline std::string GetPlayerXuid(const LocalPlayer* player)
{
    return ClientLayout::Call<std::string>(*player, PlayerXuid);
}

class ConnectionSnapshot {
    static constexpr std::size_t Size = ConnectionSize[ClientLayout::VersionIndex];
    alignas(void*) std::byte storage[Size + sizeof(void*)]{};
    ConnectionDtor destroy;

public:
    ConnectionSnapshot(void* client, ConnectionDtor destroy) : destroy(destroy)
    {
        const auto table = At<void* const*>(client, 0);
        const auto get = reinterpret_cast<void* (*)(void*, void*)>(MyClientGame::SlotEntry(const_cast<void* const*>(table), ClientLayout::GameConnectionInfo[ClientLayout::VersionIndex]));
        get(client, storage);
    }
    ~ConnectionSnapshot() { if (*this) destroy(storage); }
    ConnectionSnapshot(const ConnectionSnapshot&) = delete;
    ConnectionSnapshot& operator=(const ConnectionSnapshot&) = delete;

    // MSVC optional places the engagement flag after its aligned value. The
    // game's destructor handles all of the contained strings and game state.
    explicit operator bool() const { return storage[Size] == std::byte{1}; }
    std::int16_t Type() const { return At<std::int16_t>(storage, ConnectionType); }
    std::uint32_t Transport() const { return At<std::uint32_t>(storage, ConnectionTransport); }
    const std::string& Ip() const { return At<std::string>(storage, ConnectionIp); }
    const std::string& Url() const { return At<std::string>(storage, ConnectionUrl); }
    int Port() const { return At<int>(storage, ConnectionPort); }
};

struct TextMessage {
    TextKind kind = TextKind::Empty;
    std::uint8_t type = 0;
    bool localize = false;
    bool authored = false;
    const std::string* message = nullptr;
};

inline TextMessage ReadText(const void* packet)
{
    const auto kind = static_cast<TextKind>(At<std::uint8_t>(packet, TextBodyTag));
    if (kind != TextKind::MessageOnly && kind != TextKind::MessageAndParams) return {};
    return {kind, At<std::uint8_t>(packet, TextBody), At<bool>(packet, TextLocalize),
            !At<std::string>(packet, TextXuid).empty() || !At<std::string>(packet, TextPlatform).empty(),
            &At<std::string>(packet, TextBody + BodyFirstString)};
}

inline bool WriteText(Packet& packet, const std::string& xuid, std::string author, std::string message)
{
    static_assert(std::is_nothrow_move_constructible_v<std::string>);
    auto& tag = At<std::uint8_t>(&packet, TextBodyTag);
    const auto kind = static_cast<TextKind>(tag);
    if (kind != TextKind::MessageOnly && kind != TextKind::AuthorAndMessage &&
        kind != TextKind::MessageAndParams && kind != TextKind::Empty) return false;
    At<bool>(&packet, TextLocalize) = false;
    At<std::string>(&packet, TextXuid) = xuid;
    At<std::string>(&packet, TextPlatform).clear();
    At<std::optional<std::string>>(&packet, TextFiltered).reset();

    // Replace the game's active variant alternative using its native field
    // positions. The two strings are prepared before the old fields are destroyed.
    auto* body = reinterpret_cast<std::byte*>(&packet) + TextBody;
    auto* first = reinterpret_cast<std::string*>(body + BodyFirstString);
    auto* second = reinterpret_cast<std::string*>(body + BodySecondMember);
    if (kind != TextKind::Empty) std::destroy_at(first);
    if (kind == TextKind::AuthorAndMessage) std::destroy_at(second);
    if (kind == TextKind::MessageAndParams)
        std::destroy_at(reinterpret_cast<std::vector<std::string>*>(body + BodySecondMember));
    tag = static_cast<std::uint8_t>(TextKind::Empty);
    At<std::uint8_t>(body, 0) = ChatType;
    std::construct_at(first, std::move(author));
    std::construct_at(second, std::move(message));
    tag = static_cast<std::uint8_t>(TextKind::AuthorAndMessage);
    return true;
}

inline void WriteCommand(Packet& packet, std::string command)
{
    thread_local std::mt19937_64 random{std::random_device{}() ^ (static_cast<std::uint64_t>(std::random_device{}()) << 32)};
    const std::uint64_t uuid[]{random(), random()};
    At<std::string>(&packet, CommandText) = command;
    At<std::uint8_t>(&packet, CommandOrigin) = PlayerOrigin;
    std::memcpy(reinterpret_cast<std::byte*>(&packet) + CommandUuid, uuid, sizeof(uuid));
    At<std::string>(&packet, CommandRequestId).clear();
    At<std::int64_t>(&packet, CommandPlayerId) = 0;
    At<int>(&packet, CommandVersionField) = static_cast<int>(CommandVersion[ClientLayout::VersionIndex]);
    At<bool>(&packet, CommandInternal) = false;
}

}
