#include "Profile.h"
#include "OwnHook.h"
#include "GameState.h"
#include "Log.h"
#include "PartyAdapter.h"
#include "PartyChannel.h"
#include "FeatureAdapter.h"
#include "AutoRq.h"
#include "ChatChannel.h"
#include "GameSymbols.h"
#include "MapChannel.h"
#include "game/PartyNetwork.h"
#include <atomic>
#include <mutex>
#include <optional>

namespace {
using namespace MyClientGame::PartyNetwork;
std::atomic<bool> active{false};
std::mutex mutex;
MyClientParty::Channel channel;
MyClientChat::CompletionRetry chatCompletion;
MyClientChat::Channel chatChannel;   // Command Hotkeys (HUD -> DLL)
MyClientParty::Inbox inbox;   // invites and what to send for them
bool hooked = false;
PacketFactory createPacket = nullptr;
ConnectionDtor destroyConnection = nullptr;
uint64_t lastNoInviteLog = 0;
MyClientParty::Status state = MyClientParty::Status::Waiting;
uint64_t stateAt = 0;
uint32_t sent = 0;
uint64_t lastUnknownLog = 0;
void SetState(MyClientParty::Status status, uint64_t now) { state = status; stateAt = now; }
std::string Hive(void* client) {
    const ConnectionSnapshot connection(client, destroyConnection);
    if (!connection) return {};
    const auto& host = connection.Url();
    if (MyClientParty::HiveDomain(host)) return MyClientParty::HostName(host);
    const auto& ip = connection.Ip();
    return MyClientParty::HiveDomain(ip) ? MyClientParty::HostName(ip) : std::string{};
}
// The HUD's settings. While the HUD is writing them, the ones read last (their time is checked by whoever uses them).
MyClientParty::Config ReadConfig() {
    static MyClientParty::Config config{};
    if (!channel.Data()) config = {};
    else if (channel.Lock()) {
        config = {};
        if (MyClientParty::Valid(*channel.Data(), GetCurrentProcessId())) config = channel.Data()->config;
        else channel.Reset(GetCurrentProcessId());
        channel.Unlock();
    }
    return config;
}
void Publish() {
    if (!channel.Data() || !channel.Lock()) return;
    channel.Data()->at = GetTickCount64();
    channel.Data()->status = state; channel.Data()->sent = sent;
    channel.Unlock();
}
// A line about a party that was not read as an invite: the log gets its shape (PartyData.h), never its contents.
void NoteUnread(const std::string& message, const char* why, uint64_t now) {
    if (lastUnknownLog && now - lastUnknownLog < 30000) return;
    lastUnknownLog = now;
    MyClientLog::Get().info("Hive party: a line was not read as an invite ({}): {}", why, MyClientParty::Shape(message));
}
// The same for a line of another kind (another packet type, translated by the game, or written by a player).
void NoteSkipped(unsigned type, bool localized, bool authored, const std::string& message) {
    if (authored || !MyClientParty::LooksLikeInvite(message)) return;
    std::lock_guard guard(mutex);
    NoteUnread(message, localized ? "translated by the game" : type == 0 || type == 6 ? "another kind of line" : "another packet type", GetTickCount64());
}
// Auto RQ team modes: the last "<Colour> Team has been eliminated!" server message (time and the colour
// code of the team name). Written on the network thread, read by TickAutoRq on the game thread.
std::atomic<uint64_t> eliminatedAt{0};
std::atomic<char> eliminatedColor{0};
std::atomic<char> ownTeamColor{0};   // last colour seen on your own name tag while alive
// Server (not player) lines only. Each elimination line is logged with the colours compared, so a
// mismatch in the field can be diagnosed; player chat is never logged.
std::atomic<uint64_t> gameOverAt{0};   // last "... is the WINNER!" line (the game ended, whoever won)
std::atomic<uint64_t> partyOutAt{0};   // last "All members of your party are now spectating" line
std::mutex rqMutex;
MyClientAutoRq::Requeue requeue;       // rqMutex
// The server's answer to our "/connection": true = keep it out of the chat (it has addresses in it: never logged).
bool TakeConnectionLine(const void* packet) {
    const auto body = ReadText(packet);
    if (!body.message || body.authored) return false;
    std::string code;
    {
        std::lock_guard guard(rqMutex);
        const std::string before = requeue.Seen();
        if (!requeue.Line(*body.message, GetTickCount64())) return false;
        if (requeue.Seen() != before) code = requeue.Seen();
    }
    if (!code.empty()) MyClientLog::Get().info("Auto RQ: this game is {}", code);
    return true;
}
void NoteElimination(const std::string& message) {
    if (MyClientAutoRq::PartyAllSpectating(message)) {
        partyOutAt.store(GetTickCount64());
        MyClientLog::Get().info("Auto RQ: your whole party is spectating");
        return;
    }
    if (MyClientAutoRq::GameOver(message)) {
        gameOverAt.store(GetTickCount64());
        MyClientLog::Get().info("Auto RQ: game over (\"{}\")", MyClientAutoRq::Decode(message).text);
        return;
    }
    const auto e = MyClientAutoRq::TeamEliminated(message);
    if (!e.found) return;
    eliminatedColor.store(e.color);
    eliminatedAt.store(GetTickCount64());
    const char own = ownTeamColor.load();
    MyClientLog::Get().info(
        "Auto RQ: \"{}\" (team colour {}, your colour {}{})", e.text,
        e.color ? std::string(1, e.color) : std::string("none"), own ? std::string(1, own) : std::string("unknown"),
        e.color && e.color == own ? ", your team" : "");
}
void Receive(void* client, const void* packet) {
    if (!active.load()) return;
    const auto body = ReadText(packet);
    if (!body.message) return;
    const std::string& message = *body.message;
    try {
        // Auto RQ team modes look at every server line before the invite filters below.
        if (body.kind == TextKind::MessageAndParams || !body.authored) NoteElimination(message);
    } catch (...) {}
    if (body.kind == TextKind::MessageAndParams) {
        NoteSkipped(body.type, true, false, message);
        return;
    }
    const unsigned type = body.type;
    if (body.localize || body.authored || (type != 0 && type != 6)) {
        NoteSkipped(type, body.localize, body.authored, message);
        return;
    }
    const auto tag = MyClientParty::Invite(message, type, false, false);
    const bool hive = !tag.empty() || (MyClientParty::PartyLine(message) && !Hive(client).empty());
    std::lock_guard guard(mutex);
    if (!active.load()) return;
    const auto now = GetTickCount64();
    if (!tag.empty()) {
        inbox.Invited(tag, now);   // whether it is accepted (and that this is The Hive) is decided on the game tick
        return;
    }
    if (MyClientParty::NoInviteReply(message, type, false)) {
        if (inbox.NoInvite(now))
            MyClientLog::Get().info("Hive party: the server had no invite under the inviter's name; trying once without a name");
        else if (!lastNoInviteLog || now - lastNoInviteLog >= 30000) {
            lastNoInviteLog = now;
            MyClientLog::Get().info("Hive party: a no-invite reply came with no recent accept");
        }
        return;
    }
    if (MyClientParty::TooFastReply(message, type, false)) {
        if (inbox.TooFast(now)) MyClientLog::Get().info("Hive party: Hive said the accept came too quickly; it is sent again in {} ms", MyClientParty::RetryDelayMs);
        return;
    }
    const bool joined = MyClientParty::LooksLikeJoined(message);
    if (joined && inbox.Joined(now)) { MyClientLog::Get().info("Hive party: joined ({})", MyClientParty::Shape(message)); return; }
    if (!hive || (!joined && !MyClientParty::LooksLikeInvite(message)) || !MyClientParty::Active(ReadConfig(), now)) return;
    if (!joined) SetState(MyClientParty::Status::UnknownFormat, now);
    NoteUnread(message, "unknown words", now);
}
// Pinned SDK virtual handle signature; symbol resolution is checked on enable.
MYCLIENT_STATIC_HOOK(TextHook, MyClientHook::Priority::Normal,
    MyClientGame::Target("?handle@ClientNetworkHandler@@UEAAXAEBVNetworkIdentifier@@AEBVTextPacket@@@Z"),
    void, void* handler, const void* source, const void* packet)
{
    try {
        if (packet && active.load() && TakeConnectionLine(packet)) return;
    } catch (...) {}
    origin(handler, source, packet);
    try {
        MyClientProfile::Scope prof(MyClientProfile::Chat);
        if (handler && packet)
            if (auto* client = At<void*>(handler, HandlerClient)) Receive(client, packet);
    } catch (...) { /* Preserve vanilla chat handling. */ }
}
}
namespace MyClientGame {
bool CanReadConnection() { return destroyConnection != nullptr; }
uint32_t MapConnectionLocality() {
    if (!destroyConnection) return 0;
    auto client = MyClientGame::Client();
    if (!client) return 0;
    const ConnectionSnapshot connection(client, destroyConnection);
    if (!connection) return 0; // Absence is not proof of a local world.
    std::string host = connection.Ip();
    if (host.empty()) host = connection.Url();
    return MyClientMap::ConnectionLocality(true,true,connection.Type(),host);
}

std::string ConnectionHost()
{
    if (!destroyConnection) return {};
    const auto client = MyClientGame::Client();
    if (!client) return {};
    const ConnectionSnapshot connection(client, destroyConnection);
    if (!connection) return {};
    std::string host = connection.Url();
    if (host.empty()) host = connection.Ip();
    return host;
}

bool CurrentServer(std::string& host, uint32_t& port, uint32_t& transport)
{
    // A snapshot can only be released through the game destructor resolved by EnableParty().
    if (!destroyConnection) return false;
    const auto client = MyClientGame::Client();
    if (!client) return false;
    const ConnectionSnapshot connection(client, destroyConnection);
    if (!connection) return false;
    host = connection.Ip();
    if (host.empty()) host = connection.Url();
    port = static_cast<uint32_t>(connection.Port());
    transport = connection.Transport();
    return !host.empty() && port != 0;
}

bool EnableParty() {
    if (!createPacket) createPacket = MyClientGame::ResolveFunction<PacketFactory>("?createPacket@MinecraftPackets@@SA?AV?$shared_ptr@VPacket@@@std@@W4MinecraftPacketIds@@@Z");
    if (!destroyConnection) destroyConnection = MyClientGame::ResolveFunction<ConnectionDtor>("??1GameConnectionInfo@Social@@QEAA@XZ");
    if (!createPacket || !destroyConnection) return false;
    (void)TextHook::_AutoHookCount;
    if (!hooked) { if (TextHook::hook() != 0) return false; hooked = true; }
    if (!chatChannel.IsOpen() && !chatChannel.Open(GetCurrentProcessId(), true))
        MyClientLog::Get().warn("Command Hotkeys unavailable: shared memory could not be created (Windows error {}).", GetLastError());
    std::lock_guard guard(mutex);
    if (!channel.Open(GetCurrentProcessId(), true)) return false;
    inbox.Reset(); sent = 0;
    SetState(MyClientParty::Status::Waiting, 0); active.store(true); return true;
}
// No world for a moment (a loading screen, a move between two of Hive's servers): only what the menu says changes.
// An invite that arrived just before stays (InviteLifeMs); up to test367 it was wiped here.
void ClearParty() {
    std::lock_guard guard(mutex);
    SetState(MyClientParty::Status::Waiting, 0);
    Publish();
}
void DisableParty() {
    active.store(false); ClearParty();
    std::lock_guard guard(mutex); inbox.Reset(); channel.Close();
    chatChannel.Close();
}
// Command Hotkeys: the HUD's line for the chat. '/...' goes to the server as a command (like Auto RQ),
// anything else as a chat message from the local player. Game thread, once per tick.
void TickChatHotkeys() {
    const DWORD pid = GetCurrentProcessId();
    chatCompletion.Tick(
      [&](std::string& line, uint32_t& serial) { return chatChannel.TakePending(pid, line, serial); },
      [&](std::string line) {
    MyClientChat::Result result = MyClientChat::Result::Failed;
    line = MyClientChat::Clean(line);
    try {
        const auto client = MyClientGame::Client();
        auto* local = GetLocalPlayer(client);
        auto* sender = local && createPacket && !line.empty() ? GetPacketSender(client) : nullptr;
        if (line.empty()) result = MyClientChat::Result::Empty;
        else if (!CanSend(sender)) result = MyClientChat::Result::NoPlayer;
        else if (MyClientChat::IsCommand(line)) {
            auto packet = createPacket(PacketId::CommandRequest);
            if (packet) {
                WriteCommand(*packet, line);
                Send(sender, *packet);
                result = MyClientChat::Result::Sent;
            }
        } else {
            auto packet = createPacket(PacketId::Text);
            if (packet && WriteText(*packet, GetPlayerXuid(local), At<std::string>(local, PlayerName[ClientLayout::VersionIndex]), line)) {
                Send(sender, *packet);
                result = MyClientChat::Result::Sent;
            }
        }
    } catch (...) { result = MyClientChat::Result::Failed; }
    MyClientLog::Get().info("Command Hotkeys: {} \"{}\" ({})",
        MyClientChat::IsCommand(line) ? "command" : "chat", line,
        result == MyClientChat::Result::Sent ? "sent" : result == MyClientChat::Result::NoPlayer ? "not in a world" :
        result == MyClientChat::Result::Empty ? "empty" : "failed");
    return result;
      }, [&](uint32_t serial, MyClientChat::Result result) { return chatChannel.Finish(pid, serial, result); });
}
// Auto RQ (AutoRq.h, Requeue): when you are out or the game is over on The Hive, "/q <GAME>" once. The game is the picked one,
// or with Auto the one being played: the server is asked for its name then, and its answer stays out of the chat.
void TickAutoRq() {
    using MyClientAutoRq::Requeue;
    static void* lastClient = nullptr;
    static uint64_t teamHandled = 0, gameOverHandled = 0, partyOutHandled = 0;
    const auto forget = [] {
        { std::lock_guard guard(rqMutex); requeue.Reset(); }
        teamHandled = eliminatedAt.load(); gameOverHandled = gameOverAt.load(); partyOutHandled = partyOutAt.load();
    };
    try {
        const auto client = MyClientGame::Client();
        auto* player = GetLocalPlayer(client);
        if (!player || !createPacket) { std::lock_guard guard(rqMutex); requeue.Reset(); lastClient = nullptr; return; }
        const uint32_t mode = MyClientGame::AutoRqMode();
        if (client != lastClient) { lastClient = client; forget(); ownTeamColor.store(0); }
        if (mode == 0) { forget(); return; }
        const auto now = GetTickCount64();
        // Actor::isSpectator is not exported by LeviLamina; resolve it like createPacket (absent -> alive check only).
        using SpectatorFn = bool (*)(const void*);
        static const auto isSpectator = MyClientGame::ResolveFunction<SpectatorFn>(MyClientGame::Symbols::IsSpectator);
        const bool dead = !PlayerAlive(player) || (isSpectator && isSpectator(player));
        if (!dead) {
            // Remember the team colour while alive: a spectator's tag may be recoloured.
            const char color = MyClientGame::LocalTeamColor();
            if (color && color != ownTeamColor.load()) {
                ownTeamColor.store(color);
                MyClientLog::Get().info("Auto RQ: your team colour is {}", std::string(1, color));
            }
        }
        // Each line counts once, and only while it is recent.
        const auto fresh = [now](const std::atomic<uint64_t>& at, uint64_t& handled) {
            const uint64_t t = at.load();
            const bool news = t != 0 && t != handled && now - t <= Requeue::kEventMs;
            handled = t;
            return news;
        };
        auto event = Requeue::Event::None;
        const char own = ownTeamColor.load();
        if (fresh(eliminatedAt, teamHandled) && own && eliminatedColor.load() == own) event = Requeue::Event::TeamOut;
        if (fresh(partyOutAt, partyOutHandled)) event = Requeue::Event::PartyOut;
        if (fresh(gameOverAt, gameOverHandled)) event = Requeue::Event::Over;
        std::string text;
        Requeue::Act act;
        {
            std::lock_guard guard(rqMutex);
            act = requeue.Tick(MyClientAutoRq::Code(mode), {dead, event}, now, text);
        }
        if (act == Requeue::Act::None) return;
        if (Hive(client).empty()) return;                      // Hive only
        auto packet = createPacket(PacketId::CommandRequest);
        auto* sender = packet ? GetPacketSender(client) : nullptr;
        if (!CanSend(sender)) return;
        WriteCommand(*packet, text);
        Send(sender, *packet);
        MyClientLog::Get().info("Auto RQ: sent {}", text);
    } catch (...) {}
}
void TickParty() {
    if (!active.load()) return;
    const auto client = MyClientGame::Client();
    const bool hive = GetLocalPlayer(client) && !Hive(client).empty();
    std::optional<MyClientParty::Inbox::Send> request;
    {
        std::lock_guard guard(mutex);
        if (!active.load()) return;
        const auto now = GetTickCount64();
        const auto config = ReadConfig();
        request = inbox.Tick(config, hive, now);
        switch (inbox.Dropped()) {
        case MyClientParty::Drop::NotListed: MyClientLog::Get().info("Hive party: an invite came from someone who is not on the list; ignored"); break;
        case MyClientParty::Drop::Off: MyClientLog::Get().info("Hive party: an invite came while Party Auto Accept was off or its list empty; ignored"); break;
        case MyClientParty::Drop::Late: MyClientLog::Get().info("Hive party: an invite could not be answered in time ({})", !hive ? "this is not The Hive" : "no settings from the HUD, or the game would not send"); break;
        case MyClientParty::Drop::None: break;
        }
        if (!MyClientParty::Active(config, now)) SetState(MyClientParty::Status::Disabled, now);
        else if (!hive) SetState(MyClientParty::Status::OtherServer, now);
        else if (state == MyClientParty::Status::Waiting || state == MyClientParty::Status::Disabled || state == MyClientParty::Status::OtherServer)
            SetState(MyClientParty::Status::Ready, now);
        else state = MyClientParty::ShownStatus(state, stateAt, now);
        Publish();
    }
    if (!request) return;
    // Send only on the game tick, outside our mutex to allow game callbacks.
    bool success = false;
    try {
        auto packet = createPacket(PacketId::CommandRequest);
        auto* sender = packet ? GetPacketSender(client) : nullptr;
        if (CanSend(sender)) {
            WriteCommand(*packet, request->command);
            Send(sender, *packet); success = true;
        }
    } catch (...) { success = false; }
    std::lock_guard guard(mutex);
    if (!active.load()) return;
    const auto now = GetTickCount64();
    inbox.Sent(*request, success, now);
    if (success) {
        ++sent;
        MyClientLog::Get().info("Hive party: accept sent{}{}", request->any ? " without a name" : "", request->resends ? " again" : "");
    }
    SetState(success ? MyClientParty::Status::Sent : MyClientParty::Status::Failed, now);
    Publish();
}
}
