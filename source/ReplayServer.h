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
#include "ReplayFormat.h"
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

// ---- Byte buffers ----
struct Out {
    std::string b;
    void U8(uint32_t v) { b.push_back(static_cast<char>(v & 0xFF)); }
    void U16be(uint32_t v) { U8(v >> 8); U8(v); }
    void U16le(uint32_t v) { U8(v); U8(v >> 8); }
    void U24le(uint32_t v) { U8(v); U8(v >> 8); U8(v >> 16); }
    void U32be(uint32_t v) { U8(v >> 24); U8(v >> 16); U8(v >> 8); U8(v); }
    void U32le(uint32_t v) { U8(v); U8(v >> 8); U8(v >> 16); U8(v >> 24); }
    void U64be(uint64_t v) { U32be(static_cast<uint32_t>(v >> 32)); U32be(static_cast<uint32_t>(v)); }
    void F32le(float f) { uint32_t v; std::memcpy(&v, &f, 4); U32le(v); }
    void VarU64(uint64_t v) { while (v >= 0x80) { U8(static_cast<uint32_t>(v) | 0x80); v >>= 7; } U8(static_cast<uint32_t>(v)); }
    void Raw(const std::string& s) { b += s; }
    void Raw(const char* p, size_t n) { b.append(p, n); }
};

struct In {
    const char* p; size_t n, at = 0; bool ok = true;
    In(const char* data, size_t size) : p(data), n(size) {}
    explicit In(const std::string& s) : p(s.data()), n(s.size()) {}
    size_t Left() const { return ok ? n - at : 0; }
    bool Need(size_t k) { if (!ok || n - at < k) ok = false; return ok; }
    uint32_t U8() { if (!Need(1)) return 0; return static_cast<uint8_t>(p[at++]); }
    uint32_t U16be() { uint32_t a = U8(); return (a << 8) | U8(); }
    uint32_t U16le() { uint32_t a = U8(); return a | (U8() << 8); }
    uint32_t U24le() { uint32_t a = U8(), b = U8(); return a | (b << 8) | (U8() << 16); }
    uint32_t U32be() { uint32_t a = U16be(); return (a << 16) | U16be(); }
    uint32_t U32le() { uint32_t a = U16le(); return a | (U16le() << 16); }
    uint64_t U64be() { uint64_t a = U32be(); return (a << 32) | U32be(); }
    float F32le() { const uint32_t v = U32le(); float f; std::memcpy(&f, &v, 4); return f; }
    uint64_t VarU64() {
        uint64_t v = 0;
        for (int shift = 0; shift < 70; shift += 7) {
            const uint32_t c = U8();
            if (!ok) return 0;
            v |= static_cast<uint64_t>(c & 0x7F) << shift;
            if (!(c & 0x80)) return v;
        }
        ok = false; return 0;
    }
    std::string Bytes(size_t k) { if (!Need(k)) return {}; std::string s(p + at, k); at += k; return s; }
    void Skip(size_t k) { if (Need(k)) at += k; }
};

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
constexpr uint32_t PlayerList = 63, AddPlayer = 12, SetPlayerGameType = 62, Respawn = 45, MobEquipment = 31, Animate = 44,
                   CorrectPrediction = 161, UpdateAbilities = 187, SetTime = 10;
constexpr uint64_t ViewerRuntimeId = 0x7FFFFFF0u;   // far above any id a server hands out, and within 32 bits (some fields are read as 32-bit varints)
constexpr int64_t ViewerUniqueId = int64_t(1) << 40;
constexpr int32_t Spectator = 6;
inline uint64_t ZigZag(int64_t v) { return (static_cast<uint64_t>(v) << 1) ^ static_cast<uint64_t>(v >> 63); }
inline int64_t UnZigZag(uint64_t v) { return static_cast<int64_t>(v >> 1) ^ -static_cast<int64_t>(v & 1); }

struct Player { std::string uuid, name, record; size_t uuidAt = 0; };   // record: the raw PlayerList entry
struct Start { int64_t uniqueId = 0; uint64_t runtimeId = 0; int32_t gameMode = 0; float x = 0, y = 0, z = 0, pitch = 0, yaw = 0; };

inline bool ReadStart(const std::string& packet, Start& s) {
    In in = Body(packet);
    s.uniqueId = UnZigZag(in.VarU64()); s.runtimeId = in.VarU64();
    s.gameMode = static_cast<int32_t>(UnZigZag(in.VarU64()));
    s.x = in.F32le(); s.y = in.F32le(); s.z = in.F32le(); s.pitch = in.F32le(); s.yaw = in.F32le();
    return in.ok;
}
// The same StartGame for the viewer: its own ids, spectator; everything after the game mode unchanged.
inline std::string ViewerStartGame(const std::string& packet) {
    In in = Body(packet);
    in.VarU64(); in.VarU64(); in.VarU64();
    if (!in.ok) return packet;
    Out o; o.Raw(Header(Id::StartGame)); o.VarU64(ZigZag(ViewerUniqueId)); o.VarU64(ViewerRuntimeId); o.VarU64(ZigZag(Spectator));
    o.Raw(packet.data() + in.at, packet.size() - in.at);
    return o.b;
}

// Skips one Skin (1.26.40+ layout); false when the packet ends inside it.
inline bool SkipString(In& in) { const uint64_t n = in.VarU64(); if (!in.ok || n > in.Left()) { in.ok = false; return false; } in.at += static_cast<size_t>(n); return true; }
inline bool SkipImage(In& in) { in.U32le(); in.U32le(); return SkipString(in); }
inline bool SkipSkin(In& in) {
    for (int i = 0; i < 3; ++i) SkipString(in);
    SkipImage(in);
    for (uint64_t n = in.VarU64(); in.ok && n; --n) { SkipImage(in); in.VarU64(); in.F32le(); in.VarU64(); }
    SkipImage(in);
    for (int i = 0; i < 5; ++i) SkipString(in);
    in.U8(); in.U32le();
    for (uint64_t n = in.VarU64(); in.ok && n; --n) { SkipString(in); in.U32le(); in.Need(16); in.at += in.ok ? 16 : 0; in.U8(); SkipString(in); }
    for (uint64_t n = in.VarU64(); in.ok && n; --n) { SkipString(in); for (int k = 0; k < 4; ++k) in.U32le(); }
    for (int i = 0; i < 5; ++i) in.U8();
    SkipString(in); SkipString(in);
    return in.ok;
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
        if (!SkipSkin(in)) return false;
        in.U8(); in.U8(); in.U8(); in.U32le();
        if (!in.ok) return false;
        if (byName.empty() ? id == uniqueId : name == byName) {
            out.record.assign(in.p + start, in.at - start);
            out.uuidAt = uuidAt - start;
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
    Out o; o.Raw(Header(PlayerList)); o.VarU64(1); o.Raw(record);
    return o.b;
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
    o.U32le(7);                                                      // Win10
    return o.b;
}
// The viewer may fly through everything (the spectator mode asks for it; this says it outright).
inline std::string ViewerAbilities() {
    Out o; o.Raw(Header(UpdateAbilities));
    o.U32le(static_cast<uint32_t>(ViewerUniqueId)); o.U32le(static_cast<uint32_t>(static_cast<uint64_t>(ViewerUniqueId) >> 32));
    o.U8(1); o.U8(0); o.U8(1);
    o.U16le(1);                                                      // base layer
    o.U32le(0xFFFFFu);                                               // every ability is set by this layer
    o.U32le((1u << 8) | (1u << 9) | (1u << 10) | (1u << 17));        // invulnerable, flying, may fly, no clip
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
    bool FreeCamera() const { return freeCamera_; }

    // Jumps to `ms` (from the record mark). Forward: the records up to there go out at once (without their sounds and
    // particles). Back: the game is sent to this same server again (Transfer, the world kept on screen) and the
    // recording is played from its start up to there; the viewer's camera is put back where it was.
    void SeekTo(uint64_t ms, uint64_t now) {
        if (ms > rec_.LengthMs()) ms = rec_.LengthMs();
        if (state_ != State::Playing && state_ != State::Finished) { seekTo_ = static_cast<double>(ms); return; }
        if (static_cast<double>(ms) >= playMs_) { seekTo_ = static_cast<double>(ms); if (state_ == State::Finished) state_ = State::Playing; return; }
        SendGame({FreeCam::TransferHere(port)});
        Flush(now);
        Restart(static_cast<double>(ms));
    }
    bool Rewinding() const { return rewinding_; }
    // The camera changed while playing: the game connects again and the playback goes on from the same time.
    void SwitchCamera(bool free, uint64_t now) {
        freeCamera_ = free;
        if (state_ != State::Playing && state_ != State::Finished) return;
        const double at = playMs_;
        SendGame({FreeCam::TransferHere(port)});
        Flush(now);
        Restart(at);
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
        text += "; from the game:";
        for (const auto& [id, count] : diag_.fromGame) text += " " + std::to_string(id) + "x" + std::to_string(count);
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

    size_t Backlog() const { return queuedBytes_ + unacked_.size() * mtu_; }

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
    bool compression_ = false;   // NetworkSettings sent: every batch now carries the compression byte
    bool packsRequested_ = false;
    // playback
    Record pending_; bool hasPending_ = false, ended_ = false;
    uint64_t fileMs_ = 0;        // time of the last record taken from the file
    double playMs_ = 0;          // playback position (ms after the mark)
    uint64_t lastPlayAt_ = 0;
    bool paused_ = false; float speed_ = 1.f;
    int32_t timeOverride_ = -1; uint64_t timeSentAt_ = 0; bool spawned_ = false;
    double stepMs_ = 0;   // Step while paused, added by the next Play
    bool inWorld_ = false;   // the game finished loading the world: the clock runs
    static constexpr uint32_t kSetLocalPlayerAsInitialized = 113, kClientCacheBlobStatus = 135;
    static constexpr uint64_t kInWorldWaitMs = 30000;
    uint64_t tick_ = 0;
    bool freeCamera_ = true, selfShown_ = false, viewerReady_ = false;
    double seekTo_ = -1;            // a jump forward still to make (ms after the mark); -1 = none
    double skipUntil_ = -1;         // records up to here are a jump's: no sounds and particles
    bool rewinding_ = false, haveViewerPose_ = false;
    Pose viewerPose_{};
    bool haveLastRecorded_ = false;   // the recorded player's last pose sent (HoldAtRecordedPose)
    Pose lastRecorded_{};
    // Diagnostics(): kept over a jump back (Restart).
    struct Diag {
        std::map<uint32_t, uint32_t> fromGame;   // game packets the game sent, by id
        uint32_t unreadable = 0, connections = 0;
        uint64_t blobMisses = 0, blobHits = 0, playingAt = 0, endAt = 0;
        std::deque<uint32_t> lastFromGame, lastToGame;
        std::string gameDisconnect, end;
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

    // Back to waiting for the game, the recording from its start (a jump back; see SeekTo).
    void Restart(double target) {
        state_ = State::Waiting; stateAt_ = 0; lastHeard_ = 0; clientIp_ = 0; clientPort_ = 0;
        datagramSeq_ = reliableIndex_ = orderIndex_ = 0; splitId_ = 0;
        queue_.clear(); queuedBytes_ = 0; unacked_.clear(); acks_.clear(); seenReliable_.clear(); splits_.clear();
        compression_ = false;
        rec_.Rewind();
        hasPending_ = ended_ = false; fileMs_ = 0; playMs_ = 0; selfShown_ = false; viewerReady_ = false;
        seekTo_ = target; rewinding_ = true;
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
            batch.push_back(MovePlayer(rec_.runtimeId, pose.x, pose.y, pose.z, pose.pitch, pose.yaw, pose.headYaw, ++tick_));
            shown_ = pose; haveShown_ = true; smoothing_ = false;
        } else {
            smoothFrom_ = shown_; smoothTo_ = pose; smoothStart_ = poseAt;
            smoothLen_ = std::min(150.0, std::max(10.0, poseAt - lastPoseAt_));
            smoothing_ = true; smoothDone_ = 0;   // the start is the pose shown already
        }
        lastPoseAt_ = reachedMark ? poseAt : -1;
    }
    // The pose in between, about every 8 ms of real time while the playback clock moves (never twice the same).
    void SmoothStep(uint64_t now, std::vector<std::string>& batch) {
        if (!smoothing_ || FreeCamera()) return;
        const double t = std::min(1.0, std::max(0.0, (playMs_ - smoothStart_) / smoothLen_));
        if (t <= smoothDone_ || (t < 1.0 && now - lastSmoothAt_ < 8)) return;
        shown_ = Lerp(smoothFrom_, smoothTo_, static_cast<float>(t));
        batch.push_back(MovePlayer(rec_.runtimeId, shown_.x, shown_.y, shown_.z, shown_.pitch, shown_.yaw, shown_.headYaw, ++tick_));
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
        const bool readable = ReadBatch(m, compression_, packets);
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
            for (const auto& p : packets) {
                Pose pose;
                if (GameId(p) == kSetLocalPlayerAsInitialized || GameId(p) == Id::PlayerAuthInput) inWorld_ = true;
                if (GameId(p) == Id::PlayerAuthInput && ReadPose(p, pose)) {
                    viewerPose_ = pose; haveViewerPose_ = true;
                    HoldAtRecordedPose(pose);
                }
            }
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
        if (FreeCamera() || !haveLastRecorded_ || !(paused_ || state_ == State::Finished)) return;
        if (!PoseMoved(viewer, lastRecorded_)) return;
        const Pose& r = lastRecorded_;
        SendGame({MovePlayer(rec_.runtimeId, r.x, r.y, r.z, r.pitch, r.yaw, r.headYaw, ++tick_)});
        shown_ = r; smoothing_ = false;   // held at the recorded pose, not in between
    }

    void SendStack(uint64_t now) { SendGame({rec_.packStack}); state_ = State::Stack; stateAt_ = now; }
    void StartPlaying(uint64_t now) { if (!diag_.playingAt) diag_.playingAt = now; state_ = State::Playing; stateAt_ = now; lastPlayAt_ = now; playMs_ = 0; spawned_ = false; inWorld_ = false; }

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
            if (reachedMark && static_cast<double>(at - rec_.markMs) > playMs_) break;   // not due yet
            fileMs_ = at;
            hasPending_ = false;
            if (pending_.mark || pending_.data.empty()) continue;   // a mark, or a FormerMark
            const bool free = FreeCamera();
            const uint32_t id = GameId(pending_.data);
            if (reachedMark && static_cast<double>(at - rec_.markMs) <= skipUntil_ && FreeCam::Transient(id)) continue;
            const size_t previousBatchSize = batch.size();
            if (pending_.sent) {
                Pose pose;
                if (id == Id::PlayerAuthInput && ReadPose(pending_.data, pose)) {
                    lastRecorded_ = pose; haveLastRecorded_ = true;
                    if (free) batch.push_back(FreeCam::MoveRecorded(rec_.runtimeId, pose.x, pose.y, pose.z, pose.pitch, pose.yaw, pose.headYaw, ++tick_));
                    else FirstPersonPose(pose, reachedMark, static_cast<double>(at - rec_.markMs), batch);
                }
                // The recorded player's own swings, held item and sounds (same layout both ways). A server never sends
                // these back to the player who made them (2026-11-28 Hive recording: 1945 swings and 205 item changes
                // sent, 0 and 3 received about itself), so in the player's own eyes the hand stayed still with the
                // first item (a snowball while mining) and its sounds were missing. Free camera: for the others to see.
                else if ((!free || selfShown_) &&
                         (id == FreeCam::Animate || id == FreeCam::MobEquipment || id == FreeCam::LevelSoundEvent))
                    batch.push_back(std::move(pending_.data));
            }
            else if (free && (id == FreeCam::SetPlayerGameType || id == FreeCam::CorrectPrediction || id == FreeCam::Respawn)) {
                // about the local player, who is the viewer now: they would take its free camera away
            }
            else if (id == FreeCam::SetTime && timeOverride_ >= 0) {
                // the editor's time of day is shown instead (sent below)
            }
            else if (Replayed(pending_.data)) {
                const bool spawn = id == Id::PlayStatus;
                if (spawn) spawned_ = true;
                batch.push_back(free && id == Id::StartGame ? FreeCam::ViewerStartGame(pending_.data) : std::move(pending_.data));
                if (free && spawn && !viewerReady_) {
                    viewerReady_ = true;
                    if (rec_.HasSelf()) {
                        selfShown_ = true;
                        batch.push_back(FreeCam::ReplayedPlayerList(rec_.self));
                        batch.push_back(FreeCam::AddRecordedPlayer(rec_.self, rec_.start));
                    }
                    batch.push_back(FreeCam::ViewerAbilities());
                    if (rewinding_ && haveViewerPose_) batch.push_back(FreeCam::MoveViewer(viewerPose_, ++tick_));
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
