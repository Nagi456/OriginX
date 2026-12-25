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
MyClientParty::Gate gate;
bool hooked = false;
PacketFactory createPacket = nullptr;
ConnectionDtor destroyConnection = nullptr;
struct Pending { std::string tag, host; void* client; uint64_t at; };
std::optional<Pending> pending, retryCandidate, pendingRetry;
constexpr uint64_t RetryWindowMs = 5000;
uint64_t lastNoInviteLog = 0;

void ClearRetry() {
    retryCandidate.reset();
    pendingRetry.reset();
}
std::string currentHost;
MyClientParty::Status state = MyClientParty::Status::Waiting;
uint32_t sent = 0;
uint64_t lastUnknownLog = 0;
std::string Hive(void* client) {
    const ConnectionSnapshot connection(client, destroyConnection);
    if (!connection) return {};
    const auto& host = connection.Url();
    if (MyClientParty::HiveHost(host)) return MyClientParty::HostName(host);
    const auto& ip = connection.Ip();
    return MyClientParty::HiveHost(ip) ? MyClientParty::HostName(ip) : std::string{};
}
MyClientParty::Config ReadConfig() {
    MyClientParty::Config config{};
    if (channel.Data() && channel.Lock()) {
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
// A message that looks party-related but is not read as an invite (wrong packet type, localized
// text, or sent by a player). Logs the packet type only; chat contents are never logged.
void NoteSkipped(unsigned type, bool localized, bool authored, const std::string& message) {
    const auto lower = MyClientParty::Lower(MyClientParty::Clean(message));
    if (lower.find("party") == std::string::npos ||
        (lower.find("invit") == std::string::npos && lower.find("join") == std::string::npos)) return;
    std::lock_guard guard(mutex);
    const auto now = GetTickCount64();
    if (lastUnknownLog && now - lastUnknownLog < 30000) return;
    lastUnknownLog = now;
    MyClientLog::Get().warn(
        "A party-related message was not read as an invite (packet type {}, localized {}, from a player {}). Chat contents are not logged.",
        type, localized, authored);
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
    // r57-test38: an invite arrived (chat line, HiveUtils on, inviter registered) and nothing happened, with no
    // log line at all: every early return below was silent. Each now says why, once per 30 s, for party lines.
    const auto partyLine = [&] {
        const auto l = MyClientParty::Lower(MyClientParty::Clean(message));
        return l.find("party") != std::string::npos;
    };
    const auto why = [&](const char* reason) {
        static ULONGLONG at = 0;
        const auto t = GetTickCount64();
        if (partyLine() && (!at || t - at >= 30000)) { at = t; MyClientLog::Get().info("Hive party: a party line was not acted on ({})", reason); }
    };
    auto host = Hive(client);
    if (host.empty()) { why("the server was not recognised as Hive"); return; }
    auto tag = MyClientParty::Invite(message, type, false, false);
    std::lock_guard guard(mutex);
    if (!active.load()) return;
    const auto now = GetTickCount64();
    if (MyClientParty::NoInviteReply(message, type, body.authored)) {
        if (retryCandidate && retryCandidate->client == client && retryCandidate->host == host &&
            MyClientParty::Fresh(retryCandidate->at, now, RetryWindowMs)) {
            pendingRetry = std::move(retryCandidate);   // `at` stays the named accept's time (RetryState)
            retryCandidate.reset();
            MyClientLog::Get().info("Hive party: the server had no invite under the inviter's name; retrying without a name in {} ms",
                                    MyClientParty::RetryDelayMs - std::min<uint64_t>(MyClientParty::RetryDelayMs, now - pendingRetry->at));
        } else if (!lastNoInviteLog || now - lastNoInviteLog >= 30000) {
            lastNoInviteLog = now;
            MyClientLog::Get().info("Hive party: a no-invite reply came with no recent accept");
        }
        return;
    }
    const auto config = ReadConfig();
    if (!MyClientParty::Active(config, now)) {
        why(!MyClientParty::Fresh(config.at, now) ? "no fresh settings from the HUD" : config.enabled != 1 ? "auto join is off in the settings"
            : !config.count ? "no players registered" : "a registered name is not valid");
        return;
    }
    if (!tag.empty()) {
        if (MyClientParty::Registered(config, tag, now)) {
            MyClientLog::Get().info("Hive party: invite from a registered player; joining");
            pending = Pending{std::move(tag), std::move(host), client, now};
        } else why("the inviter is not in the registered list (names are compared as Hive shows them)");
        return;
    }
    const auto clean = MyClientParty::Clean(message);
    const auto lower = MyClientParty::Lower(clean);
    if ((lower.find("party") != std::string::npos && (lower.find("invit") != std::string::npos || lower.find("join") != std::string::npos)) ||
        (clean.find("パーティ") != std::string::npos && clean.find("招待") != std::string::npos)) {
        state = MyClientParty::Status::UnknownFormat;
        if (!lastUnknownLog || now - lastUnknownLog >= 30000) {
            lastUnknownLog = now;
            MyClientLog::Get().warn("Hive party message format not recognized ({} bytes); ignored. Chat contents are not logged.", clean.size());
        }
        Publish();
    }
}
// Pinned SDK virtual handle signature; symbol resolution is checked on enable.
MYCLIENT_STATIC_HOOK(TextHook, MyClientHook::Priority::Normal,
    MyClientGame::Target("?handle@ClientNetworkHandler@@UEAAXAEBVNetworkIdentifier@@AEBVTextPacket@@@Z"),
    void, void* handler, const void* source, const void* packet)
{ MYCLIENT_HOOK_TIME;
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
    pending.reset(); ClearRetry(); gate.Reset(); currentHost.clear(); sent = 0;
    state = MyClientParty::Status::Waiting; active.store(true); return true;
}
void ClearParty() {
    std::lock_guard guard(mutex);
    pending.reset(); ClearRetry(); gate.Reset(); currentHost.clear();
    state = MyClientParty::Status::Waiting;
    if (channel.Data() && channel.Lock()) { channel.Data()->config = {}; channel.Unlock(); }
    Publish();
}
void DisableParty() {
    active.store(false); ClearParty();
    std::lock_guard guard(mutex); channel.Close();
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
// Auto RQ. Solo modes: the local player went from alive to dead/spectator on Hive -> send "/q <MODE>" once.
// Team modes (Duos, Squads, Mega, Duels 2v2): ignore your own death and wait for Hive's
// "<Colour> Team has been eliminated!" for YOUR team, recognised by your name tag's colour.
void TickAutoRq() {
    static MyClientAutoRq::Gate rqGate;
    static void* lastClient = nullptr;
    static uint64_t teamHandled = 0, gameOverHandled = 0, partyOutHandled = 0, lastFiredAt = 0;
    try {
        const auto client = MyClientGame::Client();
        auto* player = GetLocalPlayer(client);
        if (!player || !createPacket) { rqGate.Reset(); lastClient = nullptr; return; }
        const uint32_t mode = MyClientGame::AutoRqMode();
        if (client != lastClient) { lastClient = client; rqGate.Reset(); teamHandled = eliminatedAt.load(); gameOverHandled = gameOverAt.load(); partyOutHandled = partyOutAt.load(); ownTeamColor.store(0); }
        if (mode == 0) { rqGate.Reset(); teamHandled = eliminatedAt.load(); gameOverHandled = gameOverAt.load(); partyOutHandled = partyOutAt.load(); return; }
        const auto now = GetTickCount64();
        // Actor::isSpectator is not exported by LeviLamina; resolve it like createPacket (absent -> alive check only).
        using SpectatorFn = bool (*)(const void*);
        static const auto isSpectator = MyClientGame::ResolveFunction<SpectatorFn>(MyClientGame::Symbols::IsSpectator);
        const bool dead = !PlayerAlive(player) || (isSpectator && isSpectator(player));
        // The game ended (also when you won): queue the next one in every mode, once per message.
        const uint64_t over = gameOverAt.load();
        const bool gameOver = over != 0 && over != gameOverHandled && now - over <= 10000;
        if (over != gameOverHandled) gameOverHandled = over;
        // Every party member is spectating: your team is out, queue at once in every mode, once per message.
        const uint64_t partyOut = partyOutAt.load();
        const bool partyGone = partyOut != 0 && partyOut != partyOutHandled && now - partyOut <= 10000;
        if (partyOut != partyOutHandled) partyOutHandled = partyOut;
        if (gameOver || partyGone) {
            rqGate.Reset();
        } else if (MyClientAutoRq::TeamMode(mode)) {
            rqGate.Reset();
            if (!dead) {
                // Remember the team colour while alive: a spectator's tag may be recoloured.
                const char color = MyClientGame::LocalTeamColor();
                if (color && color != ownTeamColor.load()) {
                    ownTeamColor.store(color);
                    MyClientLog::Get().info("Auto RQ: your team colour is {}", std::string(1, color));
                }
            }
            const uint64_t at = eliminatedAt.load();
            // One request per message, only while it is recent, never twice within the solo cooldown.
            if (at == 0 || at == teamHandled || now - at > 10000) return;
            teamHandled = at;
            const char own = ownTeamColor.load();
            if (!own || eliminatedColor.load() != own) return;   // another team, or your colour is unknown
        } else {
            if (!rqGate.Update(true, dead, now)) return;
        }
        // Never twice within the cooldown (e.g. your death and the game-over line moments apart).
        if (lastFiredAt && now - lastFiredAt < MyClientAutoRq::Gate::kCooldownMs) return;
        lastFiredAt = now;
        if (Hive(client).empty()) return;                      // Hive only
        auto packet = createPacket(PacketId::CommandRequest);
        auto* sender = packet ? GetPacketSender(client) : nullptr;
        if (!CanSend(sender)) return;
        const std::string text = MyClientAutoRq::Command(mode);
        WriteCommand(*packet, text);
        Send(sender, *packet);
        MyClientLog::Get().info("Auto RQ: sent {}", text);
    } catch (...) {}
}
void TickParty() {
    if (!active.load()) return;
    const auto client = MyClientGame::Client();
    const auto host = GetLocalPlayer(client) ? Hive(client) : std::string{};
    std::optional<Pending> request;
    bool retry = false;
    {
        std::lock_guard guard(mutex);
        if (!active.load()) return;
        const auto now = GetTickCount64();
        const auto config = ReadConfig();
        if (host != currentHost) { currentHost = host; pending.reset(); ClearRetry(); gate.Reset(); state = MyClientParty::Status::Waiting; }
        if (!MyClientParty::Active(config, now)) { pending.reset(); ClearRetry(); state = MyClientParty::Status::Disabled; }
        else if (host.empty()) { pending.reset(); ClearRetry(); state = MyClientParty::Status::OtherServer; }
        else {
            if (state != MyClientParty::Status::UnknownFormat && state != MyClientParty::Status::Sent && state != MyClientParty::Status::Failed)
                state = MyClientParty::Status::Ready;
            if (retryCandidate && (retryCandidate->client != client ||
                                   !MyClientParty::Fresh(retryCandidate->at, now, RetryWindowMs)))
                retryCandidate.reset();
            const auto ready = [&](const std::optional<Pending>& item) {
                return item && item->client == client && item->host == host &&
                       MyClientParty::Fresh(item->at, now, 3000) && MyClientParty::Registered(config, item->tag, now);
            };
            // The accept without a name goes out RetryDelayMs after the named one (Hive's command cooldown).
            const auto retryState = pendingRetry ? MyClientParty::RetryState(pendingRetry->at, now) : MyClientParty::Retry::Expired;
            if (retryState == MyClientParty::Retry::Send) {
                if (pendingRetry->client == client && pendingRetry->host == host && MyClientParty::Registered(config, pendingRetry->tag, now)) {
                    request = std::move(pendingRetry);
                    retry = true;
                }
                pendingRetry.reset();
            }
            else if (retryState == MyClientParty::Retry::Expired) pendingRetry.reset();
            if (!request) {
                if (ready(pending) && gate.Allow(pending->tag, now)) {
                    request = std::move(pending);
                    gate.Sent(request->tag, now);
                }
                pending.reset();
            }
        }
        Publish();
    }
    if (!request) return;
    // Send only on the game tick, outside our mutex to allow game callbacks.
    bool success = false;
    try {
        if (active.load() && Hive(client) == request->host && GetLocalPlayer(client)) {
            auto packet = createPacket(PacketId::CommandRequest);
            bool stillRegistered = false;
            { std::lock_guard guard(mutex); stillRegistered = active.load() &&
                MyClientParty::Registered(ReadConfig(), request->tag, GetTickCount64()); }
            auto* sender = stillRegistered && packet ? GetPacketSender(client) : nullptr;
            if (CanSend(sender)) {
                WriteCommand(*packet, retry ? MyClientParty::AcceptAnyCommand() : MyClientParty::AcceptCommand(request->tag));
                Send(sender, *packet); success = true;
            }
        }
    } catch (...) { success = false; }
    std::lock_guard guard(mutex);
    if (active.load()) {
        state = success ? MyClientParty::Status::Sent : MyClientParty::Status::Failed;
        if (success) {
            ++sent;
            if (retry) MyClientLog::Get().info("Hive party: accept sent without a name");
            else {
                request->at = GetTickCount64();
                retryCandidate = std::move(request);
            }
        }
        Publish();
    }
}
}
