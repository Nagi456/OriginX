#pragma once
// Replay playback: a tiny Bedrock server on 127.0.0.1 that plays a .mcrec recording back to the game.
// The HUD starts it and the DLL takes the game there (or the HUD opens minecraft://connect/?serverUrl=127.0.0.1&serverPort=<port>); the game joins it
// like any server and receives the recorded server packets with their original timing.
//
//   RakNet: offline handshake (ping/pong, open connection 1/2), then datagrams of frames. Everything we send is
//           reliable ordered on channel 0 and resent until acknowledged; the client's frames are acknowledged,
//           de-duplicated and reassembled from splits.
//   Game:   RequestNetworkSettings -> the recorded NetworkSettings (no encryption is ever started), Login ->
//           PlayStatus(LoginSuccess) + the recorded ResourcePacksInfo, pack answer -> the recorded
//           ResourcePackStack, pack answer -> the recording (from the start; before the record mark it is sent
//           at once, after it with the recorded delays). Our batches are never compressed (prefix 0xFF).
//   Player: the client's own movement (recorded PlayerAuthInput) becomes a MovePlayer teleport of the local
//           player, so the replay is seen from the recorded player's eyes.
//
// No sockets here: Session takes datagrams in and hands datagrams out, so the whole exchange is unit-tested on the
// host (tests/replay_server.cpp). ReplayPlayer.h runs it on a Windows UDP socket.
#include "ReplayChunks.h"
#include "ReplayWorld.h"
#include "ReplayArmor.h"
#include "ReplayFormat.h"
#include "ReplayPoseTrack.h"
#include "ReplayWire.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace MyClientReplayServer {

// ---- RakNet ----
constexpr uint8_t kMagic[16] = {0x00, 0xff, 0xff, 0x00, 0xfe, 0xfe, 0xfe, 0xfe, 0xfd, 0xfd, 0xfd, 0xfd, 0x12, 0x34, 0x56, 0x78};
namespace Msg {
constexpr uint8_t ConnectedPing = 0x00, UnconnectedPing = 0x01, UnconnectedPingOpen = 0x02, ConnectedPong = 0x03,
                  OpenRequest1 = 0x05, OpenReply1 = 0x06, OpenRequest2 = 0x07, OpenReply2 = 0x08,
                  ConnectionRequest = 0x09, ConnectionAccepted = 0x10, NewIncoming = 0x13, Disconnect = 0x15,
                  UnconnectedPong = 0x1c, Game = 0xfe;
}
inline void PutMagic(Out& o) { o.Raw(reinterpret_cast<const char*>(kMagic), 16); }
inline bool HasMagic(In& in) { const std::string m = in.Bytes(16); return in.ok && std::memcmp(m.data(), kMagic, 16) == 0; }
// IPv4 address: 4, the octets inverted, port big-endian. `ip` in host order (127.0.0.1 = 0x7f000001).
inline void PutAddress(Out& o, uint32_t ip, uint16_t port) {
    o.U8(4); o.U8(~(ip >> 24)); o.U8(~(ip >> 16)); o.U8(~(ip >> 8)); o.U8(~ip); o.U16be(port);
}
inline void SkipAddress(In& in) { in.U8() == 6 ? in.Skip(2 + 2 + 4 + 16 + 4) : in.Skip(4 + 2); }

inline bool IsReliable(uint8_t r) { return r == 2 || r == 3 || r == 4 || r == 6 || r == 7; }
inline bool IsSequenced(uint8_t r) { return r == 1 || r == 4; }
inline bool IsOrdered(uint8_t r) { return r == 1 || r == 3 || r == 4 || r == 7; }

struct Frame {
    uint8_t reliability = 0;
    bool split = false;
    uint32_t reliableIndex = 0, sequenceIndex = 0, orderIndex = 0;
    uint8_t orderChannel = 0;
    uint32_t splitCount = 0, splitIndex = 0;
    uint16_t splitId = 0;
    std::string body;
};

inline void PutFrame(Out& o, const Frame& f) {
    o.U8(static_cast<uint32_t>(f.reliability << 5) | (f.split ? 0x10u : 0u));
    o.U16be(static_cast<uint32_t>(f.body.size() * 8));
    if (IsReliable(f.reliability)) o.U24le(f.reliableIndex);
    if (IsSequenced(f.reliability)) o.U24le(f.sequenceIndex);
    if (IsOrdered(f.reliability)) { o.U24le(f.orderIndex); o.U8(f.orderChannel); }
    if (f.split) { o.U32be(f.splitCount); o.U16be(f.splitId); o.U32be(f.splitIndex); }
    o.Raw(f.body);
}
inline size_t FrameSize(const Frame& f) { return 3 + 3 + 4 + (f.split ? 10 : 0) + f.body.size(); }

// Frames of one data datagram (after the flags byte and the sequence number). False on a malformed one.
inline bool ReadFrames(In& in, std::vector<Frame>& out) {
    while (in.Left() > 0) {
        Frame f;
        const uint32_t flags = in.U8();
        f.reliability = static_cast<uint8_t>(flags >> 5);
        f.split = (flags & 0x10) != 0;
        const size_t bytes = (in.U16be() + 7) / 8;
        if (IsReliable(f.reliability)) f.reliableIndex = in.U24le();
        if (IsSequenced(f.reliability)) f.sequenceIndex = in.U24le();
        if (IsOrdered(f.reliability)) { f.orderIndex = in.U24le(); f.orderChannel = static_cast<uint8_t>(in.U8()); }
        if (f.split) { f.splitCount = in.U32be(); f.splitId = static_cast<uint16_t>(in.U16be()); f.splitIndex = in.U32be(); }
        f.body = in.Bytes(bytes);
        if (!in.ok) return false;
        out.push_back(std::move(f));
    }
    return true;
}

// ACK / NAK body: ranges of datagram sequence numbers.
inline std::string AckPacket(uint8_t id, std::vector<uint32_t> seqs) {
    std::sort(seqs.begin(), seqs.end());
    seqs.erase(std::unique(seqs.begin(), seqs.end()), seqs.end());
    Out records; uint32_t count = 0;
    for (size_t i = 0; i < seqs.size();) {
        size_t j = i;
        while (j + 1 < seqs.size() && seqs[j + 1] == seqs[j] + 1) ++j;
        if (i == j) { records.U8(1); records.U24le(seqs[i]); }
        else { records.U8(0); records.U24le(seqs[i]); records.U24le(seqs[j]); }
        ++count; i = j + 1;
    }
    Out o; o.U8(id); o.U16be(count); o.Raw(records.b);
    return o.b;
}
inline std::vector<uint32_t> ReadAck(In& in) {
    std::vector<uint32_t> seqs;
    const uint32_t count = in.U16be();
    for (uint32_t i = 0; i < count && in.ok; ++i) {
        const bool single = in.U8() != 0;
        const uint32_t a = in.U24le(), b = single ? a : in.U24le();
        if (!in.ok || b < a || b - a > 4096) break;
        for (uint32_t s = a; s <= b; ++s) seqs.push_back(s);
    }
    return seqs;
}

// ---- Game packets ----
namespace Id {
constexpr uint32_t Login = 1, PlayStatus = 2, ServerToClientHandshake = 3, Disconnect = 5, PacksInfo = 6, PackStack = 7,
                   PackResponse = 8, StartGame = 11, MovePlayer = 19, PackDataInfo = 82, PackChunkData = 83, Transfer = 85,
                   NetworkSettings = 143, PlayerAuthInput = 144, RequestNetworkSettings = 193;
}
namespace PackStatus { constexpr uint32_t SendPacks = 2, HaveAllPacks = 3, Completed = 4; }   // as numbered before 1.26.40

// The status of a ResourcePackClientResponse, in the numbering above. Before 1.26.40 it is one byte (none, refused,
// send packs, have all packs, completed). From 1.26.40 on it is a varint without "none" (refused 0 ... completed 3)
// followed by the same status as a lowercase name; the name decides when it is there. 0 = not readable.
inline uint32_t PackResponseStatus(In in) {
    const uint32_t value = static_cast<uint32_t>(in.VarU64());
    if (!in.ok) return 0;
    In name = in;
    const uint64_t length = name.VarU64();
    if (name.ok && length > 0 && length <= 40 && name.Left() >= length) {
        const std::string text(name.p + name.at, static_cast<size_t>(length));
        if (text == "downloading") return PackStatus::SendPacks;
        if (text == "downloadingfinished") return PackStatus::HaveAllPacks;
        if (text == "resourcepackstackfinished") return PackStatus::Completed;
        if (text == "cancel") return 1;
    }
    return value;   // the old one-byte form (a value below 128 reads the same as a varint)
}

// The recorded NetworkSettings with compression switched off in practice (threshold 65535): the game then sends its
// pack answers uncompressed, which this server can read (it has no zlib). The answers to the recorded server's
// threshold were compressed and only a 2.5 s timeout moved the join on, twice.
inline std::string UncompressedSettings(std::string settings) {
    In in(settings);
    in.VarU64();
    if (!in.ok || settings.size() < in.at + 2) return settings;
    settings[in.at] = static_cast<char>(0xFF);
    settings[in.at + 1] = static_cast<char>(0xFF);
    // ...and no compression algorithm at all (0xFFFF = none): the Login (larger than any threshold) then comes
    // readable too, and its name finds the recorded player (2026-11-30, see LoginName).
    if (settings.size() >= in.at + 4) { settings[in.at + 2] = static_cast<char>(0xFF); settings[in.at + 3] = static_cast<char>(0xFF); }
    return settings;
}

inline uint32_t GameId(const std::string& packet) { return MyClientReplay::PacketId(packet.data(), packet.size()); }
// The packet body after its header varint.
inline In Body(const std::string& packet) { In in(packet); in.VarU64(); return in; }

inline std::string Header(uint32_t id) { Out o; o.VarU64(id); return o.b; }
inline std::string PlayStatus(uint32_t status) { Out o; o.Raw(Header(Id::PlayStatus)); o.U32be(status); return o.b; }
// Used only when the recording has no NetworkSettings: the client then compresses nothing below 64 KiB.
inline std::string DefaultNetworkSettings() {
    Out o; o.Raw(Header(Id::NetworkSettings)); o.U16le(0xFFFF); o.U16le(0xFFFF); o.U8(0); o.U8(0); o.F32le(0.f); return o.b;
}
// Local player teleported to the recorded eye position (MovePlayer mode 2 = teleport). Since 1.26.40 the teleport
// cause and source are behind a "present" byte (before, the mode alone said they follow); every game version
// MyClient supports is newer, and the old layout was misread from 26.51 on.
inline std::string MovePlayer(uint64_t runtimeId, float x, float y, float z, float pitch, float yaw, float headYaw, uint64_t tick) {
    Out o; o.Raw(Header(Id::MovePlayer));
    o.VarU64(runtimeId); o.F32le(x); o.F32le(y); o.F32le(z); o.F32le(pitch); o.F32le(yaw); o.F32le(headYaw);
    o.U8(2); o.U8(1); o.VarU64(0); o.U8(1); o.U32le(0); o.U32le(0); o.VarU64(tick);
    return o.b;
}
struct Pose { float pitch, yaw, x, y, z, headYaw; };
// PlayerAuthInput starts with pitch, yaw, position, move vector, head yaw (stable since 1.16).
inline bool ReadPose(const std::string& packet, Pose& p) {
    In in = Body(packet);
    p.pitch = in.F32le(); p.yaw = in.F32le(); p.x = in.F32le(); p.y = in.F32le(); p.z = in.F32le();
    in.F32le(); in.F32le(); p.headYaw = in.F32le();
    return in.ok && p.x == p.x && p.y == p.y && p.z == p.z && p.pitch == p.pitch && p.yaw == p.yaw && p.headYaw == p.headYaw;
}
// StartGame: entity unique id (zigzag varint), then the runtime id of the local player.
inline bool ReadRuntimeId(const std::string& packet, uint64_t& id) {
    In in = Body(packet); in.VarU64(); id = in.VarU64(); return in.ok;
}

// ---- Free camera (2026-11-11) ----
// The viewer is not the recorded player any more: StartGame gives the viewer ids of its own and the spectator
// game mode (it flies through everything, the recording's world around it), and the recorded player is added as
// another player (its player-list entry from the recording, under a changed UUID, then AddPlayer) that the
// recorded movement, swings and held items move. Layouts of 1.26.40 and later (the versions MyClient supports).
namespace FreeCam {
constexpr uint32_t LevelEvent = 25, PlaySound = 86, SpawnParticle = 118, LevelSoundEvent = 123, LevelEventGeneric = 124;
constexpr uint32_t PlayerList = 63, PlayerSkin = 93, AddPlayer = 12, SetPlayerGameType = 62, Respawn = 45, MobEquipment = 31, Animate = 44,
                   CorrectPrediction = 161, UpdateAbilities = 187, SetTime = 10, ChangeDimension = 61,
                   Interact = 33, ContainerOpen = 46, ContainerClose = 47, ModalForm = 100, ModalFormResponse = 101, OpenSign = 303, CloseForm = 310;
constexpr uint64_t ViewerRuntimeId = 0x7FFFFFF0u;   // far above any id a server hands out, and within 32 bits (some fields are read as 32-bit varints)
constexpr int64_t ViewerUniqueId = int64_t(1) << 40;
constexpr int32_t Spectator = 6;
inline uint64_t ZigZag(int64_t v) { return (static_cast<uint64_t>(v) << 1) ^ static_cast<uint64_t>(v >> 63); }
inline int64_t UnZigZag(uint64_t v) { return static_cast<int64_t>(v >> 1) ^ -static_cast<int64_t>(v & 1); }

struct Player { std::string uuid, name, record; size_t uuidAt = 0, trustAt = 0; };   // record: the raw PlayerList entry; trustAt: its skin's "trusted" word
struct Start { int64_t uniqueId = 0; uint64_t runtimeId = 0; int32_t gameMode = 0; float x = 0, y = 0, z = 0, pitch = 0, yaw = 0; };

inline bool ReadStart(const std::string& packet, Start& s) {
    In in = Body(packet);
    s.uniqueId = UnZigZag(in.VarU64()); s.runtimeId = in.VarU64();
    s.gameMode = static_cast<int32_t>(UnZigZag(in.VarU64()));
    s.x = in.F32le(); s.y = in.F32le(); s.z = in.F32le(); s.pitch = in.F32le(); s.yaw = in.F32le();
    return in.ok;
}
// The same StartGame for the viewer: its own ids, spectator, and `at` as its place (null: the recorded one, where the
// recorded player had joined - 32769 blocks up when that was a first join); everything else unchanged.
inline std::string ViewerStartGame(const std::string& packet, const Pose* at = nullptr, int32_t gameMode = Spectator) {
    In in = Body(packet);
    in.VarU64(); in.VarU64(); in.VarU64();
    if (!in.ok) return packet;
    Out o; o.Raw(Header(Id::StartGame)); o.VarU64(ZigZag(ViewerUniqueId)); o.VarU64(ViewerRuntimeId); o.VarU64(ZigZag(gameMode));
    if (at && in.Left() >= 20) {
        o.F32le(at->x); o.F32le(at->y); o.F32le(at->z); o.F32le(at->pitch); o.F32le(at->yaw);
        in.at += 20;
    }
    o.Raw(packet.data() + in.at, packet.size() - in.at);
    return o.b;
}
// Seen from the recorded player's eyes the viewer is that player: a packet about it, under the viewer's ids. The game keeps
// the ids it was given at the start, so the view can change without connecting again. Other packets come back as they are.
inline std::string AsViewer(uint32_t id, const std::string& packet, const Start& self) {
    In in = Body(packet);
    const auto runtime = [&](size_t before) -> std::string {   // the runtime id stands `before` bytes behind the header
        in.Skip(before);
        const size_t from = in.at;
        if (in.VarU64() != self.runtimeId || !in.ok) return packet;
        Out o; o.Raw(packet.data(), from); o.VarU64(ViewerRuntimeId); o.Raw(packet.data() + in.at, packet.size() - in.at);
        return o.b;
    };
    const auto unique = [&](int skip) -> std::string {   // one of its varints is the unique id
        for (int i = 0; i < skip; ++i) in.VarU64();
        const size_t from = in.at;
        if (UnZigZag(in.VarU64()) != self.uniqueId || !in.ok) return packet;
        Out o; o.Raw(packet.data(), from); o.VarU64(ZigZag(ViewerUniqueId)); o.Raw(packet.data() + in.at, packet.size() - in.at);
        return o.b;
    };
    switch (id) {
    case 18: case 19: case 27: case 28: case 29: case 31: case 32: case 39: case 40: case 111: case 138: case 318: return runtime(0);
    case Animate: return runtime(1);
    case Respawn: return runtime(13);
    case 17: in.VarU64(); return runtime(0);              // the taker of an item
    case 41: case 151: return unique(1);                  // the rider; UpdatePlayerGameType
    case UpdateAbilities: {
        uint64_t u = in.U32le(); u |= static_cast<uint64_t>(in.U32le()) << 32;
        if (!in.ok || static_cast<int64_t>(u) != self.uniqueId) return packet;
        Out o; o.Raw(Header(id)); o.U32le(static_cast<uint32_t>(ViewerUniqueId)); o.U32le(static_cast<uint32_t>(static_cast<uint64_t>(ViewerUniqueId) >> 32));
        o.Raw(packet.data() + in.at, packet.size() - in.at);
        return o.b;
    }
    default: return packet;
    }
}
inline std::string GameTypePacket(int32_t gameMode) { Out o; o.Raw(Header(SetPlayerGameType)); o.VarU64(ZigZag(gameMode)); return o.b; }
inline std::string RemoveActor(int64_t uniqueId) { Out o; o.Raw(Header(14)); o.VarU64(ZigZag(uniqueId)); return o.b; }
// ChangeDimension (dimension, position, ...) that puts the viewer at `at`.
inline std::string ViewerChangeDimension(const std::string& packet, const Pose& at) {
    In in = Body(packet);
    const uint64_t dimension = in.VarU64();
    if (!in.ok || in.Left() < 12) return packet;
    in.at += 12;
    Out o; o.Raw(Header(ChangeDimension)); o.VarU64(dimension); o.F32le(at.x); o.F32le(at.y); o.F32le(at.z);
    o.Raw(packet.data() + in.at, packet.size() - in.at);
    return o.b;
}

// Third person: three blocks behind a player at `p` and one up, looking at it.
inline Pose Behind(const Pose& p) {
    const float yaw = p.yaw * 3.14159265f / 180.f;
    return {15.f, p.yaw, p.x + std::sin(yaw) * 3.f, p.y + 1.f, p.z - std::cos(yaw) * 3.f, p.yaw};
}

// Skips one Skin (1.26.40+ layout); false when the packet ends inside it.
inline bool SkipString(In& in) { const uint64_t n = in.VarU64(); if (!in.ok || n > in.Left()) { in.ok = false; return false; } in.at += static_cast<size_t>(n); return true; }
inline bool SkipImage(In& in) { in.U32le(); in.U32le(); return SkipString(in); }
inline bool SkipSkin(In& in, size_t* trustAt = nullptr) {
    for (int i = 0; i < 3; ++i) SkipString(in);
    SkipImage(in);
    for (uint64_t n = in.VarU64(); in.ok && n; --n) { SkipImage(in); in.VarU64(); in.F32le(); in.VarU64(); }
    SkipImage(in);
    for (int i = 0; i < 5; ++i) SkipString(in);
    in.U8(); in.U32le();
    for (uint64_t n = in.VarU64(); in.ok && n; --n) { SkipString(in); in.U32le(); in.Need(16); in.at += in.ok ? 16 : 0; in.U8(); SkipString(in); }
    for (uint64_t n = in.VarU64(); in.ok && n; --n) { SkipString(in); for (int k = 0; k < 4; ++k) in.U32le(); }
    for (int i = 0; i < 5; ++i) in.U8();
    if (trustAt) *trustAt = in.at;
    SkipString(in); SkipString(in);
    return in.ok;
}
// The recorded player is somebody else to the game, and somebody else's skin that its server did not call trusted is replaced by
// a default one ("Only Allow Trusted Skins"; your own world says "false" about your own skin). It is the viewer's: trusted.
inline void TrustSkin(std::string& packet, size_t trustAt) {
    In in(packet); in.at = std::min(trustAt, packet.size());
    if (trustAt == 0 || !SkipString(in)) return;
    packet.replace(trustAt, in.at - trustAt, std::string("\4true", 5));
}
// The PlayerList "add" entry of the player whose unique id is `uniqueId`, raw (to be sent again under another UUID).
inline bool FindPlayer(const std::string& packet, int64_t uniqueId, Player& out, const std::string& byName = {}) {
    In in = Body(packet);
    const uint64_t count = in.VarU64();
    for (uint64_t i = 0; in.ok && i < count && in.Left() > 0; ++i) {
        const size_t start = in.at;
        const uint64_t type = in.VarU64(); in.U8();
        if (!in.Need(16)) return false;
        const size_t uuidAt = in.at; in.at += 16;
        if (type != 1) continue;   // remove: only the UUID
        const int64_t id = UnZigZag(in.VarU64());
        const uint64_t nameLength = in.VarU64();
        if (!in.ok || nameLength > in.Left()) return false;
        const std::string name(in.p + in.at, static_cast<size_t>(nameLength)); in.at += static_cast<size_t>(nameLength);
        SkipString(in); SkipString(in); in.U32le();
        size_t trustAt = 0;
        if (!SkipSkin(in, &trustAt)) return false;
        in.U8(); in.U8(); in.U8(); in.U32le();
        if (!in.ok) return false;
        if (byName.empty() ? id == uniqueId : name == byName) {
            out.record.assign(in.p + start, in.at - start);
            out.uuidAt = uuidAt - start;
            out.trustAt = trustAt - start;
            out.uuid.assign(in.p + uuidAt, 16);
            out.name = name;
            return true;
        }
    }
    return false;
}
// The player name in a Login (the "ThirdPartyName" of its client data, else the "displayName" of its identity):
// the JWTs' payloads are base64url JSON. "" when there is none. Hive lists players under ids of its own, not
// StartGame's, so the viewer's name (the same account as the recorded player's) finds the entry instead.
inline std::string Base64UrlDecode(const std::string& text) {
    std::string out; uint32_t bits = 0; int count = 0;
    for (char ch : text) {
        int v = ch >= 'A' && ch <= 'Z' ? ch - 'A' : ch >= 'a' && ch <= 'z' ? ch - 'a' + 26 : ch >= '0' && ch <= '9' ? ch - '0' + 52
              : ch == '-' || ch == '+' ? 62 : ch == '_' || ch == '/' ? 63 : -1;
        if (v < 0) break;
        bits = (bits << 6) | static_cast<uint32_t>(v); count += 6;
        if (count >= 8) { count -= 8; out.push_back(static_cast<char>((bits >> count) & 0xFF)); }
    }
    return out;
}
inline std::string JsonText(const std::string& json, const std::string& key) {
    const std::string tag = "\"" + key + "\"";
    size_t at = json.find(tag);
    if (at == std::string::npos) return {};
    at = json.find(':', at + tag.size());
    if (at == std::string::npos) return {};
    at = json.find('"', at);
    if (at == std::string::npos) return {};
    const size_t end = json.find('"', at + 1);
    return end == std::string::npos ? std::string{} : json.substr(at + 1, end - at - 1);
}
inline std::string LoginName(const std::string& packet) {
    std::string third, display;
    for (size_t at = packet.find("eyJ"); at != std::string::npos && at < packet.size(); at = packet.find("eyJ", at + 1)) {
        const size_t dot = packet.find('.', at);
        if (dot == std::string::npos) break;
        const size_t end = packet.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_", dot + 1);
        const std::string payload = Base64UrlDecode(packet.substr(dot + 1, (end == std::string::npos ? packet.size() : end) - dot - 1));
        if (third.empty()) third = JsonText(payload, "ThirdPartyName");
        if (display.empty()) display = JsonText(payload, "displayName");
        at = dot;
    }
    return !third.empty() ? third : display;
}

// The recorded player under a UUID of its own (the viewer signs in as the same person: the game would take an entry
// with its own UUID for itself).
inline std::string ReplayedUuid(std::string uuid) { if (uuid.size() == 16) uuid[15] = static_cast<char>(uuid[15] ^ 0x5A); return uuid; }
inline std::string ReplayedPlayerList(const Player& p) {
    std::string record = p.record;
    if (p.uuidAt + 16 <= record.size()) record.replace(p.uuidAt, 16, ReplayedUuid(p.uuid));
    TrustSkin(record, p.trustAt);
    Out o; o.Raw(Header(PlayerList)); o.VarU64(1); o.Raw(record);
    return o.b;
}
// A PlayerSkin about the recorded player, for its stand-in. "" = about somebody else, or not readable.
inline std::string ReplayedPlayerSkin(const std::string& packet, const Player& p) {
    In in = Body(packet);
    const size_t uuidAt = in.at;
    if (p.uuid.size() != 16 || in.Bytes(16) != p.uuid) return {};
    size_t trustAt = 0;
    if (!SkipSkin(in, &trustAt)) return {};
    std::string changed = packet;
    changed.replace(uuidAt, 16, ReplayedUuid(p.uuid));
    TrustSkin(changed, trustAt);
    return changed;
}
inline std::string AddRecordedPlayer(const Player& p, const Start& s) {
    Out o; o.Raw(Header(AddPlayer));
    o.Raw(ReplayedUuid(p.uuid));
    o.VarU64(p.name.size()); o.Raw(p.name);
    o.VarU64(s.runtimeId);
    o.VarU64(0);                                                     // platform chat id
    o.F32le(s.x); o.F32le(s.y); o.F32le(s.z);
    o.F32le(0); o.F32le(0); o.F32le(0);                              // velocity
    o.F32le(s.pitch); o.F32le(s.yaw); o.F32le(s.yaw);
    o.U16le(0); o.U16le(0); o.VarU64(0); o.U8(0); o.VarU64(0); o.VarU64(0);   // held item: air
    o.VarU64(ZigZag(s.gameMode == 5 ? 0 : s.gameMode));
    o.VarU64(0);                                                     // metadata (the recording's own set_entity_data follows)
    o.VarU64(0); o.VarU64(0);                                        // entity properties
    o.U32le(static_cast<uint32_t>(s.uniqueId)); o.U32le(static_cast<uint32_t>(static_cast<uint64_t>(s.uniqueId) >> 32));
    o.U8(1); o.U8(0);                                                // member, normal commands
    o.U8(0);                                                         // ability layers
    o.VarU64(0);                                                     // links
    o.VarU64(0);                                                     // device id
    // Device: unknown, as servers send it. 26.51 no longer takes 7 (Windows) and ends the connection with BadPacket.
    o.U32le(0xFFFFFFFFu);
    return o.b;
}
// The viewer may fly through everything (the spectator mode asks for it; this says it outright).
constexpr uint32_t Flies = (1u << 8) | (1u << 9) | (1u << 10) | (1u << 17), Walks = 0x3F;   // invulnerable, flying, may fly, no clip; build ... attack
inline std::string ViewerAbilities(uint32_t enabled = Flies) {
    Out o; o.Raw(Header(UpdateAbilities));
    o.U32le(static_cast<uint32_t>(ViewerUniqueId)); o.U32le(static_cast<uint32_t>(static_cast<uint64_t>(ViewerUniqueId) >> 32));
    o.U8(1); o.U8(0); o.U8(1);
    o.U16le(1);                                                      // base layer
    o.U32le(0xFFFFFu);                                               // every ability is set by this layer
    o.U32le(enabled);
    o.F32le(0.05f); o.F32le(1.f); o.F32le(0.1f);
    return o.b;
}
// The recorded player moved to the recorded pose (MovePlayer mode 0: a smooth move of another player).
// Moves the viewer back to where its camera was (after a jump back, the new connection starts it at the beginning).
inline std::string MoveViewer(const Pose& p, uint64_t tick);
inline std::string MoveRecorded(uint64_t runtimeId, float x, float y, float z, float pitch, float yaw, float headYaw, uint64_t tick) {
    Out o; o.Raw(Header(Id::MovePlayer));
    o.VarU64(runtimeId); o.F32le(x); o.F32le(y); o.F32le(z); o.F32le(pitch); o.F32le(yaw); o.F32le(headYaw);
    o.U8(0); o.U8(1); o.VarU64(0); o.U8(0); o.VarU64(tick);   // no teleport data
    return o.b;
}
// The game asks its server before it opens the inventory (Interact 6) and waits for the answer (author, 2026-12-30: E did nothing,
// or only when the recorded player had opened its own). "" = another Interact. Window ids: 1-100, as a server counts them.
inline std::string InventoryAnswer(const std::string& interact, const Pose& viewer, uint32_t window) {
    In in = Body(interact);
    if (in.U8() != 6 || !in.ok) return {};
    Out o; o.Raw(Header(ContainerOpen)); o.U8(window); o.U8(0xFF);   // the player's own inventory
    for (const float v : {viewer.x, viewer.y, viewer.z}) o.VarU64(ZigZag(static_cast<int64_t>(std::floor(v))) & 0xFFFFFFFFu);
    o.VarU64(ZigZag(-1));
    return o.b;
}
// What opens or closes a screen in front of the recorded player: not for a viewer who flies around by themselves.
inline bool RecordedScreen(uint32_t id) { return id == ContainerOpen || id == ContainerClose || id == ModalForm || id == OpenSign; }
// A seek jumps over these (sounds and particles of the skipped time would all play at once).
inline bool Transient(uint32_t id) {
    return id == LevelEvent || id == PlaySound || id == SpawnParticle || id == LevelSoundEvent || id == LevelEventGeneric || id == Animate;
}
// The time of day (game ticks; the editor's Look): sent again and again, the game moves its own clock on meanwhile.
inline std::string SetTimePacket(int32_t time) { Out o; o.Raw(Header(10)); o.VarU64(ZigZag(time)); return o.b; }
// Transfer to this same server without reloading the world (reload_world false, no gathering info): the game connects
// again and the recording is played from its start, fast, up to the time asked for.
inline std::string TransferHere(uint16_t port) {
    Out o; o.Raw(Header(Id::Transfer)); o.VarU64(9); o.Raw("127.0.0.1"); o.U16le(port); o.U8(0); o.U8(0);
    return o.b;
}
}  // namespace FreeCam
inline std::string FreeCam::MoveViewer(const Pose& p, uint64_t tick) {
    return MovePlayer(ViewerRuntimeId, p.x, p.y, p.z, p.pitch, p.yaw, p.headYaw, tick);
}

// A batch (0xFE game message): each packet behind its varint length. `prefix`: compression is on (0xFF = none).
inline std::string Batch(const std::vector<std::string>& packets, bool prefix) {
    Out o; o.U8(Msg::Game); if (prefix) o.U8(0xFF);
    for (const auto& p : packets) { o.VarU64(p.size()); o.Raw(p); }
    return o.b;
}
// Packets of a client batch. False when it is compressed (we never read those; the handshake then goes on time).
inline bool ReadBatch(const std::string& message, bool prefix, std::vector<std::string>& packets) {
    In in(message);
    if (in.U8() != Msg::Game) return false;
    if (prefix && in.U8() != 0xFF) return false;
    while (in.ok && in.Left() > 0) {
        const uint64_t len = in.VarU64();
        if (!in.ok || len > in.Left()) return false;
        packets.push_back(in.Bytes(static_cast<size_t>(len)));
    }
    return in.ok;
}

// Server packets of the recording that are not played back: the connection setup (sent by the handshake
// instead), encryption, packs data, and anything that would end or move the connection.
inline bool Replayed(const std::string& packet) {
    switch (GameId(packet)) {
    case Id::NetworkSettings: case Id::ServerToClientHandshake: case Id::Disconnect: case Id::Transfer:
    case Id::PacksInfo: case Id::PackStack: case Id::PackDataInfo: case Id::PackChunkData:
        return false;
    case Id::PlayStatus: { In in = Body(packet); return in.U32be() == 3 && in.ok; }   // only PlayerSpawn
    default: return true;
    }
}

// ---- Recording ----
struct Record { bool sent = false, mark = false; uint32_t delta = 0; std::string data; };

// Reads a .mcrec file record by record. The FILE is owned (closed by the destructor).
class Recording {
    FILE* file_ = nullptr;
    uint64_t playableEnd_ = 0;
public:
    MyClientReplay::Header header{};
    std::string networkSettings, packsInfo, packStack;   // first recorded copies (full packets)
    bool hasStartGame = false, hasMark = false;
    uint64_t runtimeId = 0;
    FreeCam::Start start;          // the recorded player as StartGame gave it
    FreeCam::Player self;          // its PlayerList entry (free camera); empty = not found, playback from its eyes
    bool HasSelf() const { return !self.record.empty(); }
    // The recorded player's entry by name (the Login's), when its id did not find it. True when found.
    bool FindSelfByName(const std::string& name) {
        if (HasSelf() || name.empty()) return HasSelf();
        for (const auto& packet : lists)
            if (FreeCam::FindPlayer(packet, start.uniqueId, self, name)) break;
        if (HasSelf()) lists.clear();
        return HasSelf();
    }
    std::vector<std::string> lists;   // PlayerList packets seen while opening (only until the entry is found)
    uint64_t markMs = 0, totalMs = 0;   // record mark, end (ms from the first record); played length = total - mark
    // Where the recorded player was, about 20 a second (32 bytes each: 2 MB an hour), and when it changed worlds.
    struct Place { uint64_t ms; Pose pose; };
    std::vector<Place> places;
    std::vector<uint64_t> worldChanges;
    // The last place at `ms` (the first one before that); null when the file has none.
    const Pose* PlaceAt(uint64_t ms) const {
        if (places.empty()) return nullptr;
        const auto after = std::upper_bound(places.begin(), places.end(), ms, [](uint64_t at, const Place& p) { return at < p.ms; });
        return after == places.begin() ? &after->pose : &(after - 1)->pose;
    }
    size_t WorldAt(uint64_t ms) const {
        return static_cast<size_t>(std::upper_bound(worldChanges.begin(), worldChanges.end(), ms) - worldChanges.begin());
    }
    std::string error, warning;

    Recording() = default;
    Recording(const Recording&) = delete;
    Recording& operator=(const Recording&) = delete;
    ~Recording() { if (file_) std::fclose(file_); }

    static bool Seek(FILE* f, uint64_t at) {
#ifdef _WIN32
        return _fseeki64(f, static_cast<long long>(at), SEEK_SET) == 0;
#else
        return fseeko(f, static_cast<off_t>(at), SEEK_SET) == 0;
#endif
    }
    // Takes the file and scans it once (headers only, plus the few setup packets).
    bool Open(FILE* f) {
        file_ = f;
        if (!file_) { error = "Could not open the file."; return false; }
        if (std::fread(&header, sizeof header, 1, file_) != 1 || std::memcmp(header.magic, "MCREC001", 8) != 0 ||
            header.version < 1 || header.version > MyClientReplay::Version) { error = "Not a replay file."; return false; }
#ifdef _WIN32
        if (_fseeki64(file_, 0, SEEK_END) != 0) { error = "Could not read recording size."; return false; }
        const auto end = _ftelli64(file_);
#else
        if (fseeko(file_, 0, SEEK_END) != 0) { error = "Could not read recording size."; return false; }
        const auto end = ftello(file_);
#endif
        if (end < 0 || !Seek(file_, sizeof header)) { error = "Could not read recording size."; return false; }
        const uint64_t fileEnd = static_cast<uint64_t>(end);
        uint64_t at = sizeof header, ms = 0;
        playableEnd_ = at;
        for (;;) {
            if (at == fileEnd) break; // clean EOF is distinct from an incomplete record
            if (fileEnd - at < 8) { warning = "Recording has a truncated record header; playing the complete prefix only."; break; }
            uint32_t head[2];
            if (std::fread(head, 4, 2, file_) != 2) { warning = "Recording read failed; playing the complete prefix only."; break; }
            const bool sent = (head[0] & MyClientReplay::SentFlag) != 0;
            const uint32_t size = head[0] & ~MyClientReplay::SentFlag;
            if (size > MyClientReplay::MaxPacket) { warning = "Recording has an oversized record; playing the complete prefix only."; break; }
            if (size > fileEnd - at - 8) { warning = "Recording has a truncated record payload; playing the complete prefix only."; break; }
            ms += head[1];
            at += 8;
            if (size == 0) {
                if (!sent && !hasMark) { hasMark = true; markMs = ms; }
                totalMs = ms; playableEnd_ = at;
                continue; // sent: a FormerMark; both zero-size forms advance the valid clock
            }
            if (!sent) {
                char idBytes[2] = {};
                const size_t got = std::fread(idBytes, 1, size < 2 ? size : 2, file_);
                const uint32_t id = MyClientReplay::PacketId(idBytes, got);
                std::string* keep = id == Id::NetworkSettings ? &networkSettings : id == Id::PacksInfo ? &packsInfo :
                                    id == Id::PackStack ? &packStack : nullptr;
                const bool list = id == FreeCam::PlayerList && lists.size() < 16 && size <= (16u << 20);
                if ((keep && keep->empty() && size <= (1u << 20)) || (id == Id::StartGame && !hasStartGame) || list) {
                    std::string packet(size, '\0');
                    if (!Seek(file_, at) || std::fread(&packet[0], 1, size, file_) != size) break;
                    if (keep) *keep = packet;
                    else if (list) lists.push_back(std::move(packet));
                    else { hasStartGame = true; ReadRuntimeId(packet, runtimeId); FreeCam::ReadStart(packet, start); }
                }
                if (id == FreeCam::ChangeDimension) worldChanges.push_back(ms);
            }
            else {
                std::string packet(std::min<size_t>(size, 40), '\0');   // the pose is at the start of PlayerAuthInput
                Pose pose;
                if (std::fread(&packet[0], 1, packet.size(), file_) == packet.size() && GameId(packet) == Id::PlayerAuthInput && ReadPose(packet, pose))
                    places.push_back({ms, pose});
            }
            at += size;
            if (!Seek(file_, at)) break;
            totalMs = ms; playableEnd_ = at;
        }
        if (!hasStartGame) { error = "This recording has no world data (StartGame)."; return false; }
        for (const auto& packet : lists)   // the recorded player's own entry (the list may come before StartGame)
            if (FreeCam::FindPlayer(packet, start.uniqueId, self)) break;
        if (HasSelf()) lists.clear();   // else kept: the viewer's name may find it (FindSelfByName)
        if (packsInfo.empty() || packStack.empty()) { error = "This recording started mid-connection (no pack list); it cannot be played."; return false; }
        if (!hasMark) markMs = 0;
        return Seek(file_, sizeof header);
    }
    std::string VersionWarning(const std::string& current) const {
        const char* end = std::find(header.game, header.game + sizeof header.game, '\0');
        const std::string recorded(header.game, end);
        if (recorded.empty() || current.empty() || recorded == current) return {};
        return "Recorded with Minecraft " + recorded + "; current game is " + current + ". Playback may be incompatible.";
    }
    std::string Warnings(const std::string& current) const {
        const std::string version = VersionWarning(current);
        return warning + (warning.empty() || version.empty() ? "" : " ") + version;
    }
    uint64_t LengthMs() const { return totalMs > markMs ? totalMs - markMs : 0; }
    bool Rewind() { return file_ && Seek(file_, sizeof header); }
    // Next record; false at the end (or a damaged tail).
    bool Next(Record& r) {
        if (!file_) return false;
#ifdef _WIN32
        const auto at = _ftelli64(file_);
#else
        const auto at = ftello(file_);
#endif
        if (at < 0 || static_cast<uint64_t>(at) >= playableEnd_) return false;
        uint32_t head[2];
        if (std::fread(head, 4, 2, file_) != 2) return false;
        r.sent = (head[0] & MyClientReplay::SentFlag) != 0;
        const uint32_t size = head[0] & ~MyClientReplay::SentFlag;
        r.delta = head[1];
        r.mark = size == 0 && !r.sent;   // size 0 and sent = a FormerMark: nothing to play (its delta still counts)
        if (size > MyClientReplay::MaxPacket) return false;
        r.data.assign(size, '\0');
        return size == 0 || std::fread(&r.data[0], 1, size, file_) == size;
    }
};

// ---- The connection to the game ----
enum class State { Waiting, Connecting, Settings, Login, Packs, Stack, Playing, Finished, Closed };

class Session {
public:
    // Datagrams to send to the client (the wrapper empties it after every call).
    std::vector<std::string> out;

    explicit Session(uint64_t guid = 0x4d79436c52706c79ull) : guid_(guid) {}
    bool Open(FILE* f) { return rec_.Open(f); }
    const Recording& Rec() const { return rec_; }
    State GetState() const { return state_; }
    uint64_t PositionMs() const { return playMs_ < rec_.LengthMs() ? static_cast<uint64_t>(playMs_) : rec_.LengthMs(); }
    bool Paused() const { return paused_; }
    void SetPaused(bool p) { paused_ = p; if (!p) stepMs_ = 0; }
    // Video export (2026-11-12): moves the paused clock on by `ms`; the records then due go out as in normal play.
    // Only while paused, never backwards.
    void Step(double ms) { if (paused_ && ms > 0) stepMs_ += ms; }
    float Speed() const { return speed_; }
    void SetSpeed(float s) { speed_ = s < 0.25f ? 0.25f : s > 8.f ? 8.f : s; }
    // The time of day the viewer sees (-1: as recorded): the recording's own SetTime packets are dropped meanwhile.
    void SetTimeOverride(int32_t t) { if (t != timeOverride_) { timeOverride_ = t; timeSentAt_ = 0; } }
    int32_t TimeOverride() const { return timeOverride_; }
    bool PacksRequested() const { return packsRequested_; }
    // Free camera (default): the viewer flies as a spectator and the recorded player is shown as another player
    // (only when the recording has its PlayerList entry). Off: seen from the recorded player's eyes.
    // 2026-11-30 user: Hive recordings played as the recorded player in survival (no flying): Hive lists players
    // under ids other than StartGame's (999), so the entry was never found and the free camera was turned off.
    // Now the viewer flies either way; without the entry the recorded player is just not shown.
    void SetFreeCamera(bool on) { freeCamera_ = on; }
    bool FreeCamera() const { return freeCamera_ != cameraLater_; }   // what was asked for last

    // Jumps to `ms` (from the record mark). Forward: the records up to there go out at once (without their sounds and
    // particles). Back: the recording is read from its start up to there without sending, and the game, still connected, is
    // told only what is different (Rewind). Into another dimension it connects again (Transfer to this same server): a new
    // world has to be loaded anyway.
    void SeekTo(uint64_t ms, uint64_t now) {
        if (ms > rec_.LengthMs()) ms = rec_.LengthMs();
        back_ = -1;
        if (state_ != State::Playing && state_ != State::Finished) { seekTo_ = static_cast<double>(ms); return; }
        if (static_cast<double>(ms) >= playMs_) { seekTo_ = static_cast<double>(ms); if (state_ == State::Finished) state_ = State::Playing; return; }
        if (WorldOf(static_cast<double>(ms)) != WorldOf(playMs_)) { SendBack(now); Restart(static_cast<double>(ms)); return; }
        if (!Settled()) { back_ = static_cast<double>(ms); seekTo_ = -1; return; }   // it still loads: right after (Play)
        Rewind(static_cast<double>(ms), now);
    }
    bool Rewinding() const { return rewinding_; }
    // The game has finished loading the replay's world (again, after a jump into another dimension).
    bool InWorld() const { return inWorld_; }
    size_t Backlog() const { return queuedBytes_ + unacked_.size() * mtu_; }
    // The camera changed: the viewer becomes the recorded player, or steps out of it, in the same world and at the same time.
    void SwitchCamera(bool free) {
        cameraLater_ = false;
        if (free == freeCamera_) return;
        if (state_ != State::Playing && state_ != State::Finished) { freeCamera_ = free; return; }
        if (!Settled()) { cameraLater_ = true; return; }
        std::vector<std::string> batch;
        LeaveSelf(batch);
        freeCamera_ = free;
        if (free) {
            haveViewerPose_ = haveLastRecorded_;
            if (haveLastRecorded_) viewerPose_ = rec_.HasSelf() ? FreeCam::Behind(lastRecorded_) : lastRecorded_;
        }
        EnterSelf(batch, true);
        SendGame(batch);
    }
    bool HasViewerPose() const { return haveViewerPose_; }
    uint16_t port = 0;   // our port (shown in the ping answer)

    // What the game sent back and how the connection ended, one line for hud-replay.log (2026-12-08: a recording from
    // the author's own BDS server ended in the game's "Block" error, InitialConnection-90, with nothing in the logs).
    std::string Diagnostics() const {
        static const char* const names[] = {"Waiting", "Connecting", "Settings", "Login", "Packs", "Stack", "Playing", "Finished", "Closed"};
        const std::string before = "pings " + std::to_string(diag_.pings) + ", open request 1 x" + std::to_string(diag_.open1) +
            (diag_.open1 ? " (RakNet " + std::to_string(diag_.open1Protocol) + ", " + std::to_string(diag_.open1Size) + " bytes)" : std::string()) +
            ", open request 2 x" + std::to_string(diag_.open2) + "; send failed " + std::to_string(diag_.sendFailed) +
            (diag_.sendFailed ? " (last error " + std::to_string(diag_.sendError) + ")" : std::string()) +
            ", ignored " + std::to_string(diag_.ignored);
        if (!diag_.connections) return "not joined (the game never connected); " + before;
        const auto ids = [](const std::deque<uint32_t>& list) {
            std::string text;
            for (const uint32_t id : list) text += (text.empty() ? "" : " ") + std::to_string(id);
            return text;
        };
        std::string text = "reached " + std::string(names[static_cast<int>(diag_.reached)]) + ", connections " +
                           std::to_string(diag_.connections) + "; ended: " + (diag_.end.empty() ? "still open" : diag_.end);
        if (diag_.playingAt && diag_.endAt >= diag_.playingAt)
            text += " " + std::to_string((diag_.endAt - diag_.playingAt) / 1000) + "." + std::to_string((diag_.endAt - diag_.playingAt) / 100 % 10) +
                    " s after the world data started";
        text += "; " + before;
        if (!diag_.gameDisconnect.empty()) text += "; the game's Disconnect: \"" + diag_.gameDisconnect + "\"";
        if (!diag_.refused.empty()) text += "; the game could not read packet" + diag_.refused;
        text += "; from the game:";
        for (const auto& [id, count] : diag_.fromGame) text += " " + std::to_string(id) + "x" + std::to_string(count);
        text += "; jumps back while connected " + std::to_string(diag_.rewinds) + "; ground: asked for " + std::to_string(chunks_.asked) + ", given " + std::to_string(chunks_.given) + ", not recorded yet " +
                std::to_string(chunks_.unknown);
        text += "; blob misses " + std::to_string(diag_.blobMisses) + ", hits " + std::to_string(diag_.blobHits) +
                "; unreadable batches " + std::to_string(diag_.unreadable) + "; last from the game: " + ids(diag_.lastFromGame) +
                "; last sent to the game: " + ids(diag_.lastToGame) + " ";
        return text;
    }

    // The HUD could not send a datagram (`error`: WSAGetLastError), or dropped one that did not come from this PC.
    void NoteSendFailed(uint32_t error) { ++diag_.sendFailed; diag_.sendError = error; }
    void NoteIgnored() { ++diag_.ignored; }

    // Ends the connection (the game shows its disconnected screen).
    void Stop(uint64_t now) {
        if (diag_.end.empty()) { diag_.end = "stopped by OriginX"; diag_.endAt = now; }
        if (state_ == State::Closed || state_ == State::Waiting) { state_ = State::Closed; return; }
        Out o; o.U8(Msg::Disconnect);
        Queue(o.b, 0);
        Flush(now);
        state_ = State::Closed;
    }

    // One datagram from the client at `ip`:`port` (host order).
    void OnDatagram(const char* data, size_t size, uint32_t ip, uint16_t clientPort, uint64_t now) {
        if (size == 0 || state_ == State::Closed) return;
        In in(data, size);
        const uint32_t id = in.U8();
        if (!(id & 0x80)) { Offline(id, in, ip, clientPort, now); return; }
        if (state_ == State::Waiting) return;
        // Only the connection being served: after a jump back the old one still says goodbye from its own port.
        if (ip != clientIp_ || clientPort != clientPort_) return;
        lastHeard_ = now;
        if (id & 0x40) {   // ACK
            for (uint32_t s : ReadAck(in)) unacked_.erase(s);
            return;
        }
        if (id & 0x20) {   // NAK: send those again now
            for (uint32_t s : ReadAck(in)) {
                auto it = unacked_.find(s);
                if (it == unacked_.end()) continue;
                Resend(it->second, now);
                unacked_.erase(it);
            }
            return;
        }
        const uint32_t seq = in.U24le();
        std::vector<Frame> frames;
        if (!in.ok || !ReadFrames(in, frames)) return;
        acks_.push_back(seq);
        for (auto& f : frames) OnFrame(std::move(f), now);
        NoteState();
    }

    // Advances the replay and the transport; call often (every few ms).
    void Pump(uint64_t now) {
        if (state_ == State::Closed || state_ == State::Waiting) return;
        // Also while connecting (2026-12-09: a game that gave up there left the bar on "Joining..." for good).
        if (lastHeard_ && now - lastHeard_ > 15000) {
            if (diag_.end.empty()) { diag_.end = "nothing from the game for 15 s"; diag_.endAt = now; }
            state_ = State::Closed; return;
        }
        NoteState();
        if (!acks_.empty()) { out.push_back(AckPacket(0xC0, acks_)); acks_.clear(); }
        // Handshake steps the client answers with a (maybe compressed) pack response: go on after a while anyway.
        if (state_ == State::Packs && now - stateAt_ > 2500) SendStack(now);
        else if (state_ == State::Stack && now - stateAt_ > 2500) StartPlaying(now);
        if (state_ == State::Playing) Play(now);
        // Resend what was not acknowledged within 400 ms (loopback answers in a few).
        for (auto it = unacked_.begin(); it != unacked_.end();) {
            if (now - it->second.sentAt > 400) { Resend(it->second, now); it = unacked_.erase(it); }
            else ++it;
        }
        Flush(now);
    }


private:
    struct Sent { std::vector<Frame> frames; uint64_t sentAt; };

    Recording rec_;
    uint64_t guid_;
    State state_ = State::Waiting;
    uint64_t stateAt_ = 0, lastHeard_ = 0;
    uint32_t clientIp_ = 0; uint16_t clientPort_ = 0;
    size_t mtu_ = 1400;
    // send side
    uint32_t datagramSeq_ = 0, reliableIndex_ = 0, orderIndex_ = 0; uint16_t splitId_ = 0;
    std::deque<Frame> queue_;
    size_t queuedBytes_ = 0;
    std::map<uint32_t, Sent> unacked_;
    // receive side
    std::vector<uint32_t> acks_;
    std::set<uint32_t> seenReliable_;
    struct Split { uint32_t count = 0, got = 0; std::vector<std::string> parts; };
    std::map<uint16_t, Split> splits_;
    bool compression_ = false;   // every batch now carries the compression byte (after NetworkSettings, unless the Login came without one)
    bool packsRequested_ = false;
    // playback
    ReplayWorld world_;          // who and what is there, and the recorded player's own state
    ReplayChunks chunks_;        // the blocks known at this moment of the recording, for the game's requests
    Record pending_; bool hasPending_ = false, ended_ = false;
    uint64_t fileMs_ = 0;        // time of the last record taken from the file
    double playMs_ = 0;          // playback position (ms after the mark)
    uint64_t lastPlayAt_ = 0;
    bool paused_ = false; float speed_ = 1.f;
    int32_t timeOverride_ = -1; uint64_t timeSentAt_ = 0; bool spawned_ = false;
    double stepMs_ = 0;   // Step while paused, added by the next Play
    uint32_t window_ = 1;    // the viewer's next inventory window
    int screen_ = -1; uint32_t screenType_ = 0xFF;   // first person: the recorded player's window that is open now (-1: none)
    ReplayArmor armor_;
    std::string selfSkin_;   // the recorded player's skin since it changed it, for its stand-in
    bool inWorld_ = false;   // the game finished loading the world: the clock runs
    static constexpr uint32_t kSetLocalPlayerAsInitialized = 113, kClientCacheBlobStatus = 135, kPacketViolationWarning = 156;
    static constexpr uint64_t kInWorldWaitMs = 30000;
    uint64_t tick_ = 0;
    bool freeCamera_ = true, selfShown_ = false, viewerReady_ = false;
    double back_ = -1; bool cameraLater_ = false;   // a jump back and a change of the view asked for while the game was loading
    double seekTo_ = -1;            // a jump forward still to make (ms after the mark); -1 = none
    double skipUntil_ = -1;         // records up to here are a jump's: no sounds and particles
    bool rewinding_ = false, haveViewerPose_ = false;
    Pose viewerPose_{};
    // Where this connection's free camera starts (StartPlaying); `placing_`: the records up to the start are going out.
    bool haveViewerStart_ = false, placing_ = false;
    Pose viewerStart_{};
    bool haveLastRecorded_ = false;   // the recorded player's last pose sent (HoldAtRecordedPose)
    Pose lastRecorded_{};
    // Diagnostics(): kept over a jump back (Restart).
    struct Diag {
        std::map<uint32_t, uint32_t> fromGame;   // game packets the game sent, by id
        uint32_t unreadable = 0, connections = 0, rewinds = 0;
        uint64_t blobMisses = 0, blobHits = 0, playingAt = 0, endAt = 0;
        std::deque<uint32_t> lastFromGame, lastToGame;
        std::string gameDisconnect, end, refused;
        State reached = State::Waiting;
        // Before the connection (2026-12-09: "never connected" although the game was asked to join): what came.
        uint32_t pings = 0, open1 = 0, open2 = 0, open1Protocol = 0, open1Size = 0;
        uint32_t sendFailed = 0, sendError = 0, ignored = 0;
    } diag_;
    static void Keep(std::deque<uint32_t>& list, uint32_t id) { list.push_back(id); if (list.size() > 12) list.pop_front(); }
    void NoteState() { if (state_ != State::Closed && state_ > diag_.reached) diag_.reached = state_; }
    void NoteFromGame(const std::string& p) {
        const uint32_t id = GameId(p);
        ++diag_.fromGame[id];
        Keep(diag_.lastFromGame, id);
        if (id == kClientCacheBlobStatus) {   // misses (8-byte blob ids), then hits
            In in = Body(p);
            const uint64_t misses = in.VarU64();
            if (!in.ok || misses > in.Left() / 8) return;
            in.at += static_cast<size_t>(misses) * 8;
            const uint64_t hits = in.VarU64();
            if (!in.ok) return;
            diag_.blobMisses += misses; diag_.blobHits += hits;
        }
        else if (id == kPacketViolationWarning && diag_.refused.size() < 400) {   // names the packet the game could not read
            In in = Body(p);
            const auto number = [&in] { const uint64_t v = in.VarU64(); return static_cast<int64_t>(v >> 1) ^ -static_cast<int64_t>(v & 1); };
            const int64_t type = number(), severity = number(), packet = number();
            const uint64_t length = in.VarU64();
            if (!in.ok) { diag_.refused += " (not readable)"; return; }
            diag_.refused += " " + std::to_string(packet) + " (type " + std::to_string(type) + ", severity " + std::to_string(severity) + ": ";
            for (const char ch : in.Bytes(static_cast<size_t>(std::min<uint64_t>(length, std::min<uint64_t>(in.Left(), 160))))) diag_.refused += ch >= 0x20 && ch < 0x7f ? ch : ' ';
            diag_.refused += ")";
        }
        else if (id == Id::Disconnect && diag_.gameDisconnect.empty()) {   // its reason text, as far as it is readable
            std::string text, run;
            for (size_t i = Body(p).at; i <= p.size(); ++i) {
                const char ch = i < p.size() ? p[i] : '\0';
                if (ch >= 0x20 && ch < 0x7f) { run.push_back(ch); continue; }
                if (run.size() >= 4) text += (text.empty() ? "" : " | ") + run;
                run.clear();
            }
            diag_.gameDisconnect = text.substr(0, 200);
        }
    }
    // First person, smooth view (2026-11-28 author report: the replay looked choppy). The recorded pose comes about 20
    // times a second, and teleporting the local player to each one moved the view in 20 steps a second (Frame
    // Generation cannot smooth that). Each new pose is now reached from the one shown over the time since the
    // previous pose, with poses in between about every 8 ms: the view runs one recorded step (~50 ms) behind.
    bool haveShown_ = false, smoothing_ = false;
    Pose shown_{}, smoothFrom_{}, smoothTo_{};
    double smoothStart_ = 0, smoothLen_ = 0, smoothDone_ = -1, lastPoseAt_ = -1;
    uint64_t lastSmoothAt_ = 0;

    // Tells the game to connect again. Restart drops everything still queued, and the word was dropped with it when megabytes of
    // the recording were on the way: the game waited for a server that had begun anew. So then it goes ahead of all that,
    // unordered (reliability 2), as the packets before it never come.
    void SendBack(uint64_t now) {
        if (queue_.empty() && unacked_.size() < 1024) { SendGame({FreeCam::TransferHere(port)}); Flush(now); return; }
        Keep(diag_.lastToGame, Id::Transfer);
        Frame f; f.reliability = 2; f.reliableIndex = reliableIndex_++; f.body = Batch({FreeCam::TransferHere(port)}, compression_);
        Emit({f}, now);
    }

    // In the replay's world and told about it: it can be changed from now on.
    bool Settled() const { return inWorld_ && spawned_; }
    size_t WorldOf(double ms) const { return rec_.WorldAt(rec_.markMs + static_cast<uint64_t>(ms)); }
    std::string Mine(const std::string& packet) const { return FreeCam::AsViewer(GameId(packet), packet, rec_.start); }

    // The recorded player goes off the viewer's screen: the player it is seen as, or what the viewer has of it.
    void LeaveSelf(std::vector<std::string>& batch) {
        if (freeCamera_) {
            if (selfShown_) batch.push_back(FreeCam::RemoveActor(rec_.start.uniqueId));
            selfShown_ = false;
            return;
        }
        if (screen_ >= 0) { Out o; o.Raw(Header(FreeCam::ContainerClose)); o.U8(static_cast<uint32_t>(screen_)); o.U8(screenType_); o.U8(1); batch.push_back(o.b); screen_ = -1; }
        for (const auto& p : world_.LeaveSelf()) batch.push_back(Mine(p));
    }
    // And comes back as it is at this moment. `turned`: the view changed (the viewer's own place and way of moving too).
    void EnterSelf(std::vector<std::string>& batch, bool turned) {
        track_.Clear(); haveShown_ = smoothing_ = false; lastPoseAt_ = -1;
        const std::string link = world_.SelfLink();
        if (!freeCamera_) {
            bool mode = false, abilities = false;
            for (const auto& [key, p] : world_.Self()) { mode = mode || key == "62"; abilities = abilities || key == "187"; }
            if (!mode) batch.push_back(FreeCam::GameTypePacket(rec_.start.gameMode));
            if (!abilities) batch.push_back(FreeCam::ViewerAbilities(FreeCam::Walks));
            for (const auto& [key, p] : world_.Self()) batch.push_back(Mine(p));
            if (haveLastRecorded_) {
                const Pose& r = lastRecorded_;
                batch.push_back(MovePlayer(FreeCam::ViewerRuntimeId, r.x, r.y, r.z, r.pitch, r.yaw, r.headYaw, ++tick_));
                shown_ = r; haveShown_ = true;
            }
            if (!link.empty()) batch.push_back(Mine(link));
            return;
        }
        if (turned) {
            batch.push_back(FreeCam::GameTypePacket(FreeCam::Spectator));
            batch.push_back(FreeCam::ViewerAbilities());
            if (haveViewerPose_) batch.push_back(FreeCam::MoveViewer(viewerPose_, ++tick_));
        }
        if (!rec_.HasSelf()) return;
        selfShown_ = true;
        FreeCam::Start at = rec_.start;
        if (haveLastRecorded_) { at.x = lastRecorded_.x; at.y = lastRecorded_.y; at.z = lastRecorded_.z; at.pitch = lastRecorded_.pitch; at.yaw = lastRecorded_.yaw; }
        batch.push_back(FreeCam::ReplayedPlayerList(rec_.self));
        batch.push_back(FreeCam::AddRecordedPlayer(rec_.self, at));
        if (!selfSkin_.empty()) batch.push_back(selfSkin_);
        if (const std::string worn = armor_.Packet(rec_.runtimeId); !worn.empty()) batch.push_back(worn);
        for (const auto& [key, p] : world_.Self())   // what others see of it
            if (const uint32_t id = GameId(p); id == 28 || id == 31 || id == 39) batch.push_back(p);
        if (haveLastRecorded_) { trackShown_ = ValuesOf(lastRecorded_); lastTracked_ = lastRecorded_; batch.push_back(MoveTo(trackShown_)); }
        if (!link.empty()) batch.push_back(link);
    }

    // What a record means for the state of the world (the viewer is told elsewhere).
    void Know(const Record& r) {
        const uint32_t id = GameId(r.data);
        Pose pose;
        if (r.sent) {
            if (id == Id::PlayerAuthInput && ReadPose(r.data, pose)) { lastRecorded_ = pose; haveLastRecorded_ = true; }
            else if (id == FreeCam::MobEquipment) world_.RecordHand(r.data);
        }
        else if (Replayed(r.data)) {
            chunks_.Record(id, r.data);
            world_.Record(id, r.data);
            if (rec_.HasSelf()) {
                armor_.Record(r.data);
                if (id == FreeCam::PlayerSkin) if (const std::string skin = FreeCam::ReplayedPlayerSkin(r.data, rec_.self); !skin.empty()) selfSkin_ = skin;
            }
        }
    }
    // Back in time within the same world, the game stays connected: it is told what is different there.
    void Rewind(double target, uint64_t now) {
        std::vector<std::string> batch;
        LeaveSelf(batch);
        for (auto& p : world_.Leave()) batch.push_back(std::move(p));
        const ReplayWorld world = std::move(world_);
        const ReplayChunks chunks = std::move(chunks_);
        world_.Begin(rec_.start.uniqueId, rec_.runtimeId); chunks_.Clear(); armor_.Clear(); selfSkin_.clear();
        rec_.Rewind();
        hasPending_ = ended_ = haveLastRecorded_ = false; fileMs_ = 0;
        while (rec_.Next(pending_)) {
            const uint64_t at = fileMs_ + pending_.delta;
            if (at >= rec_.markMs && static_cast<double>(at - rec_.markMs) > target) { hasPending_ = true; break; }
            fileMs_ = at;
            if (!pending_.mark && !pending_.data.empty()) Know(pending_);
        }
        for (auto& p : ReplayWorld::Columns(world, world_)) batch.push_back(std::move(p));
        for (auto& p : ReplayChunks::Back(chunks, chunks_)) batch.push_back(std::move(p));
        for (auto& p : world_.Enter()) batch.push_back(std::move(p));
        EnterSelf(batch, false);
        std::vector<std::string> part; size_t bytes = 0;
        for (auto& p : batch) {
            bytes += p.size(); part.push_back(std::move(p));
            if (bytes > (256u << 10)) { SendGame(part); part.clear(); bytes = 0; }
        }
        if (!part.empty()) SendGame(part);
        playMs_ = skipUntil_ = target; seekTo_ = back_ = -1; stepMs_ = 0; timeSentAt_ = 0;
        lastPlayAt_ = now; state_ = State::Playing; ++diag_.rewinds;
    }

    // Back to waiting for the game, the recording from its start (a jump back into another dimension; see SeekTo).
    void Restart(double target) {
        // The viewer's place counts only in the world it was in.
        if (rec_.WorldAt(rec_.markMs + static_cast<uint64_t>(target)) != rec_.WorldAt(rec_.markMs + static_cast<uint64_t>(playMs_)))
            haveViewerPose_ = false;
        state_ = State::Waiting; stateAt_ = 0; lastHeard_ = 0; inWorld_ = false; screen_ = -1; clientIp_ = 0; clientPort_ = 0;
        datagramSeq_ = reliableIndex_ = orderIndex_ = 0; splitId_ = 0;
        queue_.clear(); queuedBytes_ = 0; unacked_.clear(); acks_.clear(); seenReliable_.clear(); splits_.clear();
        compression_ = false;
        chunks_.Clear(); world_.Clear(); selfSkin_.clear(); track_.Clear(); armor_.Clear();
        rec_.Rewind();
        hasPending_ = ended_ = false; fileMs_ = 0; playMs_ = 0; selfShown_ = false; viewerReady_ = false;
        seekTo_ = target; back_ = -1; rewinding_ = true;
        haveShown_ = smoothing_ = false; lastPoseAt_ = -1;
    }

    static float LerpAngle(float a, float b, float t) {
        float d = std::fmod(b - a, 360.f);
        if (d > 180.f) d -= 360.f;
        if (d < -180.f) d += 360.f;
        return a + d * t;
    }
    static Pose Lerp(const Pose& a, const Pose& b, float t) {
        Pose p;
        p.x = a.x + (b.x - a.x) * t; p.y = a.y + (b.y - a.y) * t; p.z = a.z + (b.z - a.z) * t;
        p.pitch = a.pitch + (b.pitch - a.pitch) * t; p.yaw = LerpAngle(a.yaw, b.yaw, t); p.headYaw = LerpAngle(a.headYaw, b.headYaw, t);
        return p;
    }
    // A recorded pose in first person: straight there (the first one, before the mark, in a jump, after a teleport
    // such as an ender pearl) or smoothly from the pose shown (SmoothStep).
    void FirstPersonPose(const Pose& pose, bool reachedMark, double poseAt, std::vector<std::string>& batch) {
        const auto far = [](float u, float v) { return std::fabs(u - v) > 8.f; };
        const bool jump = !haveShown_ || !reachedMark || poseAt <= skipUntil_ || lastPoseAt_ < 0 || poseAt < lastPoseAt_ ||
                          far(shown_.x, pose.x) || far(shown_.y, pose.y) || far(shown_.z, pose.z);
        if (jump) {
            batch.push_back(MovePlayer(FreeCam::ViewerRuntimeId, pose.x, pose.y, pose.z, pose.pitch, pose.yaw, pose.headYaw, ++tick_));
            shown_ = pose; haveShown_ = true; smoothing_ = false;
        } else {
            smoothFrom_ = shown_; smoothTo_ = pose; smoothStart_ = poseAt;
            smoothLen_ = std::min(150.0, std::max(10.0, poseAt - lastPoseAt_));
            smoothing_ = true; smoothDone_ = 0;   // the start is the pose shown already
        }
        lastPoseAt_ = reachedMark ? poseAt : -1;
    }
    // Free camera: the recorded player on an even beat (ReplayPoseTrack.h). Straight there before the mark, in a jump and
    // after a teleport.
    ReplayPoseTrack track_; Pose lastTracked_{}; ReplayPoseTrack::Values trackShown_{}; uint64_t trackAt_ = 0;
    static ReplayPoseTrack::Values ValuesOf(const Pose& p) { return {p.x, p.y, p.z, p.pitch, p.yaw, p.headYaw}; }
    std::string MoveTo(const ReplayPoseTrack::Values& v) { return FreeCam::MoveRecorded(rec_.runtimeId, v[0], v[1], v[2], v[3], v[4], v[5], ++tick_); }
    void RecordedPose(const Pose& pose, bool reachedMark, double poseAt, std::vector<std::string>& batch) {
        const auto far = [](float u, float v) { return std::fabs(u - v) > 8.f; };
        const bool jump = track_.Empty() || !reachedMark || poseAt <= skipUntil_ || far(lastTracked_.x, pose.x) || far(lastTracked_.y, pose.y) || far(lastTracked_.z, pose.z);
        if (jump) {
            track_.Clear();
            trackShown_ = ValuesOf(pose);
            batch.push_back(MoveTo(trackShown_));
        }
        if (reachedMark) track_.Add(poseAt, ValuesOf(pose));
        lastTracked_ = pose;
    }
    void TrackStep(uint64_t now, std::vector<std::string>& batch) {
        if (!freeCamera_ || now - trackAt_ < 12) return;
        ReplayPoseTrack::Values v;
        if (!track_.At(playMs_, v) || v == trackShown_) return;
        trackShown_ = v; trackAt_ = now;
        batch.push_back(MoveTo(v));
    }
    // The pose in between, about every 8 ms of real time while the playback clock moves (never twice the same).
    void SmoothStep(uint64_t now, std::vector<std::string>& batch) {
        if (!smoothing_ || freeCamera_) return;
        const double t = std::min(1.0, std::max(0.0, (playMs_ - smoothStart_) / smoothLen_));
        if (t <= smoothDone_ || (t < 1.0 && now - lastSmoothAt_ < 8)) return;
        shown_ = Lerp(smoothFrom_, smoothTo_, static_cast<float>(t));
        batch.push_back(MovePlayer(FreeCam::ViewerRuntimeId, shown_.x, shown_.y, shown_.z, shown_.pitch, shown_.yaw, shown_.headYaw, ++tick_));
        smoothDone_ = t; lastSmoothAt_ = now;
        if (t >= 1.0) smoothing_ = false;
    }

    void Offline(uint32_t id, In& in, uint32_t ip, uint16_t clientPort, uint64_t now) {
        Out o;
        if (id == Msg::UnconnectedPing || id == Msg::UnconnectedPingOpen) ++diag_.pings;
        else if (id == Msg::OpenRequest1) ++diag_.open1;
        else if (id == Msg::OpenRequest2) ++diag_.open2;
        if (id == Msg::UnconnectedPing || id == Msg::UnconnectedPingOpen) {
            const uint64_t time = in.U64be();
            if (!HasMagic(in)) return;
            const std::string p = std::to_string(port);
            const std::string motd = "MCPE;OriginX Replay;0;0.0.0;0;1;" + std::to_string(guid_) + ";Replay;Survival;1;" + p + ";" + p + ";0;";
            o.U8(Msg::UnconnectedPong); o.U64be(time); o.U64be(guid_); PutMagic(o); o.U16be(static_cast<uint32_t>(motd.size())); o.Raw(motd);
        }
        else if (id == Msg::OpenRequest1) {
            if (!HasMagic(in)) return;
            diag_.open1Size = static_cast<uint32_t>(in.n);
            diag_.open1Protocol = in.U8();
            mtu_ = std::min<size_t>(std::max<size_t>(in.n + 28, 576), 1400);
            o.U8(Msg::OpenReply1); PutMagic(o); o.U64be(guid_); o.U8(0); o.U16be(static_cast<uint32_t>(mtu_));
        }
        else if (id == Msg::OpenRequest2) {
            if (!HasMagic(in)) return;
            SkipAddress(in);
            const uint32_t mtu = in.U16be();
            if (!in.ok) return;
            if (mtu >= 576 && mtu < mtu_) mtu_ = mtu;
            o.U8(Msg::OpenReply2); PutMagic(o); o.U64be(guid_); PutAddress(o, ip, clientPort); o.U16be(static_cast<uint32_t>(mtu_)); o.U8(0);
            if (state_ == State::Waiting) { ++diag_.connections; state_ = State::Connecting; stateAt_ = now; lastHeard_ = now; clientIp_ = ip; clientPort_ = clientPort; }
        }
        else return;
        out.push_back(o.b);
    }

    void OnFrame(Frame f, uint64_t now) {
        if (IsReliable(f.reliability)) {
            if (!seenReliable_.insert(f.reliableIndex).second) return;   // a resend we already have
            while (seenReliable_.size() > 4096) seenReliable_.erase(seenReliable_.begin());
        }
        if (f.split) {
            if (f.splitCount == 0 || f.splitCount > 8192 || f.splitIndex >= f.splitCount) return;
            Split& s = splits_[f.splitId];
            if (s.count != f.splitCount) { s = Split{}; s.count = f.splitCount; s.parts.resize(f.splitCount); }
            if (s.parts[f.splitIndex].empty() && !f.body.empty()) { s.parts[f.splitIndex] = std::move(f.body); ++s.got; }
            if (s.got < s.count) return;
            std::string whole;
            for (auto& part : s.parts) whole += part;
            splits_.erase(f.splitId);
            OnMessage(whole, now);
            return;
        }
        OnMessage(f.body, now);
    }

    void OnMessage(const std::string& m, uint64_t now) {
        if (m.empty()) return;
        In in(m);
        const uint32_t id = in.U8();
        if (id == Msg::ConnectedPing) {
            const uint64_t time = in.U64be();
            Out o; o.U8(Msg::ConnectedPong); o.U64be(time); o.U64be(now);
            Queue(o.b, 0);
        }
        else if (id == Msg::ConnectionRequest) {
            in.U64be();
            const uint64_t time = in.U64be();
            Out o; o.U8(Msg::ConnectionAccepted); PutAddress(o, clientIp_, clientPort_); o.U16be(0);
            for (int i = 0; i < 20; ++i) PutAddress(o, 0, 0);
            o.U64be(time); o.U64be(now);
            Queue(o.b, 3);
        }
        else if (id == Msg::NewIncoming) {
            if (state_ == State::Connecting) { state_ = State::Settings; stateAt_ = now; }
        }
        else if (id == Msg::Disconnect) {
            if (diag_.end.empty()) { diag_.end = "the game closed the connection"; diag_.endAt = now; }
            state_ = State::Closed;
        }
        else if (id == Msg::Game) OnGame(m, now);
    }

    void OnGame(const std::string& m, uint64_t now) {
        std::vector<std::string> packets;
        bool readable = ReadBatch(m, compression_, packets);
        if (state_ == State::Login && !readable) {
            // "No compression at all" (UncompressedSettings) switches the game's compression layer off, and with it the byte in
            // front of every batch, both ways (read in the official 26.51 server: enabled = algorithm != 0xFFFF). A version that
            // writes the byte anyway is still understood: the Login tells which it is.
            packets.clear();
            if (ReadBatch(m, false, packets) && packets.size() == 1 && GameId(packets[0]) == Id::Login) { compression_ = false; readable = true; }
            else packets.clear();
        }
        if (!readable) ++diag_.unreadable;
        for (const auto& p : packets) NoteFromGame(p);
        if (state_ == State::Settings || state_ == State::Connecting) {
            for (const auto& p : packets)
                if (GameId(p) == Id::RequestNetworkSettings) {
                    // The answer to RequestNetworkSettings is the last uncompressed batch.
                    SendGame({rec_.networkSettings.empty() ? DefaultNetworkSettings() : UncompressedSettings(rec_.networkSettings)});
                    compression_ = true;
                    state_ = State::Login; stateAt_ = now;
                }
            return;
        }
        if (state_ == State::Login) {
            // Login (or a compressed batch, which here can only be the Login).
            bool login = !readable;
            for (const auto& p : packets)
                if (GameId(p) == Id::Login) { login = true; rec_.FindSelfByName(FreeCam::LoginName(p)); }
            if (!login) return;
            SendGame({PlayStatus(0), rec_.packsInfo});
            state_ = State::Packs; stateAt_ = now;
            return;
        }
        if (state_ == State::Playing || state_ == State::Finished) {
            std::vector<std::string> ground;
            size_t groundBytes = 0;
            if (freeCamera_)
                for (const auto& p : packets) {
                    if (GameId(p) == FreeCam::Interact) {
                        const std::string answer = FreeCam::InventoryAnswer(p, haveViewerPose_ ? viewerPose_ : viewerStart_, window_);
                        if (!answer.empty()) { ground.push_back(answer); window_ = window_ % 100 + 1; }
                    }
                    else if (GameId(p) == FreeCam::ContainerClose) ground.push_back(p);   // the server says it back, then it is closed
                }
            else   // the viewer closes the recorded player's window by hand: the game waits for the answer
                for (const auto& p : packets)
                    if (GameId(p) == FreeCam::ContainerClose && screen_ >= 0 && Body(p).U8() == static_cast<uint32_t>(screen_)) { ground.push_back(p); screen_ = -1; }
            for (const auto& p : packets) {
                Pose pose;
                if (GameId(p) == kSetLocalPlayerAsInitialized || GameId(p) == Id::PlayerAuthInput) inWorld_ = true;
                if (GameId(p) == ReplayChunks::kRequest)
                    for (const auto& answer : chunks_.Answer(p)) {
                        ground.push_back(answer); groundBytes += answer.size();
                        if (groundBytes > (256u << 10)) { SendGame(ground); ground.clear(); groundBytes = 0; }
                    }
                if (GameId(p) == Id::PlayerAuthInput && ReadPose(p, pose)) {
                    viewerPose_ = pose; haveViewerPose_ = true;
                    HoldAtRecordedPose(pose);
                }
            }
            if (!ground.empty()) SendGame(ground);
            return;
        }
        for (const auto& p : packets) {
            if (GameId(p) != Id::PackResponse) continue;
            const uint32_t status = PackResponseStatus(Body(p));
            if (!status) continue;
            if (status == PackStatus::SendPacks) packsRequested_ = true;
            if (state_ == State::Packs && (status == PackStatus::HaveAllPacks || status == PackStatus::SendPacks)) SendStack(now);
            else if (state_ == State::Stack && status == PackStatus::Completed) StartPlaying(now);
        }
    }

    // From the recorded player's eyes the viewer only watches: no recorded movement comes while paused or after the
    // end, and the game then let the viewer walk and look around in the recorded world (2026-11-12, user report:
    // "the replay ended and I could move"). Any own movement is put back to the last recorded pose. Moving freely is
    // the free camera's job (K).
    static bool PoseMoved(const Pose& a, const Pose& b) {
        const auto far = [](float u, float v, float limit) { return std::fabs(u - v) > limit; };
        return far(a.x, b.x, 0.05f) || far(a.y, b.y, 0.05f) || far(a.z, b.z, 0.05f) || far(a.pitch, b.pitch, 0.5f) || far(a.yaw, b.yaw, 0.5f);
    }
    void HoldAtRecordedPose(const Pose& viewer) {
        if (freeCamera_ || !haveLastRecorded_ || !(paused_ || state_ == State::Finished)) return;
        if (!PoseMoved(viewer, lastRecorded_)) return;
        const Pose& r = lastRecorded_;
        SendGame({MovePlayer(FreeCam::ViewerRuntimeId, r.x, r.y, r.z, r.pitch, r.yaw, r.headYaw, ++tick_)});
        shown_ = r; smoothing_ = false;   // held at the recorded pose, not in between
    }

    void SendStack(uint64_t now) { SendGame({rec_.packStack}); state_ = State::Stack; stateAt_ = now; }
    void StartPlaying(uint64_t now) {
        if (!diag_.playingAt) diag_.playingAt = now;
        world_.Begin(rec_.start.uniqueId, rec_.runtimeId);
        state_ = State::Playing; stateAt_ = now; lastPlayAt_ = now; playMs_ = 0; spawned_ = false; inWorld_ = false;
        // The free camera: where the viewer was before a jump back, else behind the recorded player at the time shown
        // first (from its eyes when it is not in the recording's player list and so not shown).
        placing_ = true;
        haveViewerStart_ = haveViewerPose_;
        if (haveViewerPose_) viewerStart_ = viewerPose_;
        else if (const Pose* recorded = rec_.PlaceAt(rec_.markMs + (seekTo_ > 0 ? static_cast<uint64_t>(seekTo_) : 0))) {
            haveViewerStart_ = true;
            viewerStart_ = rec_.HasSelf() ? FreeCam::Behind(*recorded) : *recorded;
        }
    }

    // The recorded player closed a window, or its server did. The recorded answer to its own closing says "you closed it"
    // (last byte 0), and the viewer's game, which did not, left the screen open (author, 2026-12-30): here the server closes it.
    void CloseScreen(const std::string& close, std::vector<std::string>& batch) {
        const uint32_t window = Body(close).U8();
        if (screen_ < 0 || window != static_cast<uint32_t>(screen_)) return;
        screen_ = -1;
        Out o; o.Raw(Header(FreeCam::ContainerClose)); o.U8(window); o.U8(screenType_); o.U8(1);
        batch.push_back(o.b);
    }

    // Takes the records that are due. Before the mark everything goes at once; after it, by the recorded clock.
    void Play(uint64_t now) {
        const uint64_t step = now - lastPlayAt_;
        lastPlayAt_ = now;
        std::vector<std::string> batch;
        size_t batchBytes = 0;
        const auto flushBatch = [&] { if (!batch.empty()) { SendGame(batch); batch.clear(); batchBytes = 0; } };
        bool reachedMark = !rec_.hasMark || fileMs_ >= rec_.markMs;
        // The clock starts when the game is in the world, not while it is still loading (2026-12-01, user report: the
        // recording ran on during the connecting screen). The game says so with SetLocalPlayerAsInitialized (or its
        // first PlayerAuthInput); after 30 s without either it starts anyway.
        if (!inWorld_ && now - stateAt_ >= kInWorldWaitMs) inWorld_ = true;
        if (Settled() && cameraLater_) SwitchCamera(!freeCamera_);
        if (Settled() && back_ >= 0) Rewind(back_, now);
        if (reachedMark && !paused_ && inWorld_) playMs_ += static_cast<double>(step) * speed_;
        if (paused_ && stepMs_ > 0) playMs_ += stepMs_;
        stepMs_ = 0;
        if (seekTo_ >= 0) {   // a jump: everything up to there is due now
            if (seekTo_ > playMs_) { skipUntil_ = seekTo_; playMs_ = seekTo_; }
            seekTo_ = -1;
        }
        // Back-pressure: no more than ~4 MB on the way (the setup burst can be tens of MB).
        while (Backlog() < (4u << 20)) {
            if (!hasPending_) {
                if (ended_ || !rec_.Next(pending_)) { ended_ = true; break; }
                hasPending_ = true;
            }
            const uint64_t at = fileMs_ + pending_.delta;
            reachedMark = !rec_.hasMark || at >= rec_.markMs;
            if (reachedMark && static_cast<double>(at - rec_.markMs) > playMs_) { placing_ = false; break; }   // not due yet
            fileMs_ = at;
            hasPending_ = false;
            if (pending_.mark || pending_.data.empty()) continue;   // a mark, or a FormerMark
            const bool free = freeCamera_;
            const uint32_t id = GameId(pending_.data);
            if (!pending_.sent && Replayed(pending_.data)) world_.Record(id, pending_.data);
            if (reachedMark && static_cast<double>(at - rec_.markMs) <= skipUntil_ && FreeCam::Transient(id)) continue;
            const size_t previousBatchSize = batch.size();
            if (pending_.sent) {
                if (id == FreeCam::MobEquipment) world_.RecordHand(pending_.data);
                Pose pose;
                if (id == Id::PlayerAuthInput && ReadPose(pending_.data, pose)) {
                    lastRecorded_ = pose; haveLastRecorded_ = true;
                    if (free) RecordedPose(pose, reachedMark, static_cast<double>(at - rec_.markMs), batch);
                    else FirstPersonPose(pose, reachedMark, static_cast<double>(at - rec_.markMs), batch);
                }
                // The recorded player's own swings, held item and sounds (same layout both ways). A server never sends
                // these back to the player who made them (2026-11-28 Hive recording: 1945 swings and 205 item changes
                // sent, 0 and 3 received about itself), so in the player's own eyes the hand stayed still with the
                // first item (a snowball while mining) and its sounds were missing. Free camera: for the others to see.
                else if ((!free || selfShown_) &&
                         (id == FreeCam::Animate || id == FreeCam::MobEquipment || id == FreeCam::LevelSoundEvent))
                    batch.push_back(free ? pending_.data : Mine(pending_.data));
                else if (!free && id == FreeCam::ContainerClose) CloseScreen(pending_.data, batch);
                else if (!free && id == FreeCam::ModalFormResponse) batch.push_back(Header(FreeCam::CloseForm));
            }
            else if (free && FreeCam::RecordedScreen(id)) {}
            else if (id == FreeCam::ContainerClose) CloseScreen(pending_.data, batch);
            else if (free && (id == FreeCam::SetPlayerGameType || id == FreeCam::CorrectPrediction || id == FreeCam::Respawn)) {
                // about the local player, who is the viewer now: they would take its free camera away
            }
            else if (id == FreeCam::SetTime && timeOverride_ >= 0) {
                // the editor's time of day is shown instead (sent below)
            }
            else if (Replayed(pending_.data)) {
                chunks_.Record(id, pending_.data);
                if (rec_.HasSelf() && armor_.Record(pending_.data) && free && selfShown_) batch.push_back(armor_.Packet(rec_.runtimeId));
                if (id == FreeCam::PlayerSkin && rec_.HasSelf()) {
                    if (const std::string skin = FreeCam::ReplayedPlayerSkin(pending_.data, rec_.self); !skin.empty()) {
                        selfSkin_ = skin;
                        if (free && selfShown_) batch.push_back(skin);
                    }
                }
                if (id == FreeCam::ContainerOpen) { In in = Body(pending_.data); screen_ = static_cast<int>(in.U8()); screenType_ = in.U8(); }
                const bool spawn = id == Id::PlayStatus;
                if (spawn) spawned_ = true;
                batch.push_back(free && id == Id::StartGame ? FreeCam::ViewerStartGame(pending_.data, haveViewerStart_ ? &viewerStart_ : nullptr)
                                : free && id == FreeCam::ChangeDimension && placing_ && haveViewerStart_ ? FreeCam::ViewerChangeDimension(pending_.data, viewerStart_)
                                : free ? std::move(pending_.data)
                                : id == Id::StartGame ? FreeCam::ViewerStartGame(pending_.data, nullptr, rec_.start.gameMode) : Mine(pending_.data));
                if (!free && spawn) viewerReady_ = true;
                if (free && spawn && !viewerReady_) {
                    viewerReady_ = true;
                    if (rec_.HasSelf()) {
                        selfShown_ = true;
                        batch.push_back(FreeCam::ReplayedPlayerList(rec_.self));
                        batch.push_back(FreeCam::AddRecordedPlayer(rec_.self, rec_.start));
                        if (!selfSkin_.empty()) batch.push_back(selfSkin_);
                        if (const std::string worn = armor_.Packet(rec_.runtimeId); !worn.empty()) batch.push_back(worn);
                    }
                    batch.push_back(FreeCam::ViewerAbilities());
                    if (rewinding_ && haveViewerStart_) batch.push_back(FreeCam::MoveViewer(viewerStart_, ++tick_));
                }
                if (spawn) rewinding_ = false;
            }
            // Count actual output, including replayed outbound and generated camera/spawn packets.
            for (size_t i = previousBatchSize; i < batch.size(); ++i) batchBytes += batch[i].size();
            if (batchBytes > (256u << 10)) flushBatch();
        }
        if (timeOverride_ >= 0 && spawned_ && (!timeSentAt_ || now - timeSentAt_ >= 250)) {
            batch.push_back(FreeCam::SetTimePacket(timeOverride_));
            timeSentAt_ = now;
        }
        SmoothStep(now, batch);
        TrackStep(now, batch);
        flushBatch();
        if (ended_ && !hasPending_ && queue_.empty()) state_ = State::Finished;
    }

    void SendGame(const std::vector<std::string>& packets) {
        for (const auto& p : packets) Keep(diag_.lastToGame, GameId(p));
        Queue(Batch(packets, compression_), 3);
    }

    // Queues one message, split to fit the datagram size. reliability 3 = reliable ordered, 0 = unreliable.
    void Queue(const std::string& body, uint8_t reliability) {
        const size_t room = mtu_ - 60;   // IP/UDP, datagram and frame headers
        const uint32_t order = reliability ? orderIndex_++ : 0;
        if (body.size() <= room) {
            Frame f; f.reliability = reliability; f.body = body; f.orderIndex = order;
            if (IsReliable(reliability)) f.reliableIndex = reliableIndex_++;
            queuedBytes_ += f.body.size();
            queue_.push_back(std::move(f));
            return;
        }
        const uint32_t count = static_cast<uint32_t>((body.size() + room - 1) / room);
        const uint16_t id = splitId_++;
        for (uint32_t i = 0; i < count; ++i) {
            Frame f; f.reliability = 3; f.split = true; f.splitCount = count; f.splitId = id; f.splitIndex = i;
            f.orderIndex = order; f.reliableIndex = reliableIndex_++;
            f.body = body.substr(i * room, room);
            queuedBytes_ += f.body.size();
            queue_.push_back(std::move(f));
        }
    }

    void Emit(std::vector<Frame> frames, uint64_t now) {
        Out o; o.U8(0x84); o.U24le(datagramSeq_);
        for (const auto& f : frames) PutFrame(o, f);
        out.push_back(o.b);
        bool reliable = false;
        for (const auto& f : frames) reliable = reliable || IsReliable(f.reliability);
        if (reliable) unacked_[datagramSeq_] = Sent{std::move(frames), now};
        datagramSeq_ = (datagramSeq_ + 1) & 0xFFFFFF;
    }
    void Resend(Sent& s, uint64_t now) {
        std::vector<Frame> frames;
        for (auto& f : s.frames) if (IsReliable(f.reliability)) frames.push_back(std::move(f));
        if (!frames.empty()) Emit(std::move(frames), now);
    }
    // Packs queued frames into datagrams (at most 2048 unacknowledged ones on the way).
    void Flush(uint64_t now) {
        while (!queue_.empty() && unacked_.size() < 2048) {
            std::vector<Frame> frames;
            size_t size = 4;
            while (!queue_.empty() && (frames.empty() || size + FrameSize(queue_.front()) <= mtu_ - 28)) {
                size += FrameSize(queue_.front());
                queuedBytes_ -= queue_.front().body.size();
                frames.push_back(std::move(queue_.front()));
                queue_.pop_front();
            }
            Emit(std::move(frames), now);
        }
    }
};

}  // namespace MyClientReplayServer
