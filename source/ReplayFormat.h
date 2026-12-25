#pragma once
// Replay recording file (.mcrec): every packet the game receives from the server, with a timestamp.
//   Header (48 bytes): magic "MCREC001", version, reserved, start time (unix ms), game version text.
//   Then records: u32 size, u32 delta (ms since the previous record), `size` bytes of one raw game packet
//   (packet id varint + body, already decrypted/decompressed/unbatched by the game).
//   Version 3: bit 31 of the size marks a packet the client SENT (your own movement, actions); the
//   rest are packets received from the server. The client's Login packet is never stored (sign-in tokens).
//   Version 2: a record with size 0 marks where the player pressed record. Packets before it come from the
//   buffer kept since joining (the world data the server only sends at the start); playback starts at the mark.
//   Version 4: a record with size 0 and bit 31 set (FormerMark) is a mark already saved as a recording of its own:
//   readers skip it (its delta still counts). The session file goes on after a recording is saved, so a second
//   recording in the same world keeps the world data from joining too (2026-11-28: it had none and could not play).
// Playback: ReplayServer.h (a local server the game joins), started by the HUD through ReplayPlayer.h.
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <type_traits>

namespace MyClientReplay {
constexpr uint32_t Version = 4;        // the newest a reader takes
constexpr uint32_t PlainVersion = 3;   // written while a file has no FormerMark, so earlier players still read it
constexpr uint32_t SentFlag = 0x80000000u;   // in a record's size: sent by the client
constexpr uint32_t FormerMark = SentFlag;     // a whole size field: a mark already saved (version 4), skipped
constexpr uint64_t MaxBytes = 1ull << 30;   // stop recording at 1 GiB
constexpr uint32_t MaxPacket = 32u << 20;   // a single packet above this is skipped (never happens in practice)

// `durationSec` stays 0 until the recording is closed normally (a crash leaves it 0 = unknown).
struct Header { char magic[8]; uint32_t version, durationSec; uint64_t startUnixMs; char game[16]; };
static_assert(sizeof(Header) == 40 && std::is_trivially_copyable<Header>::value);

// Packet id = low 10 bits of the leading varint (one or two bytes for every id the game uses).
inline uint32_t PacketId(const char* data, size_t size) {
    if (size == 0) return 0xFFFFFFFFu;
    const auto b0 = static_cast<uint8_t>(data[0]);
    if ((b0 & 0x80) && size > 1) return ((b0 & 0x7Fu) | ((static_cast<uint8_t>(data[1]) & 0x7Fu) << 7)) & 0x3FFu;
    return b0 & 0x3FFu;
}
namespace Ids {
constexpr uint32_t Login = 1, PlayStatus = 2, PacksInfo = 6, PackStack = 7, StartGame = 11, LevelChunk = 58,
                   NetworkSettings = 143, SubChunk = 174;
}
// What only a server sends: the connection that receives one of these is the client's side.
inline bool FromServerOnly(uint32_t id) {
    return id == Ids::NetworkSettings || id == Ids::PlayStatus || id == Ids::PacksInfo || id == Ids::PackStack ||
           id == Ids::StartGame;
}
// PlayStatus(LoginSuccess): the first answer to a Login (header byte 0x02, then the status as a big-endian u32 = 0).
inline bool IsLoginSuccess(const char* data, size_t size) {
    return size >= 5 && static_cast<uint8_t>(data[0]) == Ids::PlayStatus && data[1] == 0 && data[2] == 0 && data[3] == 0 &&
           data[4] == 0;
}

// Which connection a recording follows. Both ends of a connection inside the game pass the same hooks: a world you
// host on BatchedNetworkPeer, and your own world on LocalNetworkPeer (2026-11-28: the game talks to its own world
// through that one, never BatchedNetworkPeer, so test114 recorded nothing there). Without this the server's side
// (the client's packets as it receives them, the Login with its sign-in tokens, what it sends) was stored as if the
// server had sent it. The client's side is the connection that receives what only a server sends (FromServerOnly);
// every other one is left out. The Login is never kept, in either direction. Thread-safe: the game's network threads
// call Keep. `newClient` is set when this packet made another connection the client's side (a new connection).
class ConnectionFilter {
    std::atomic<const void*> client_{nullptr};
    std::atomic<uint32_t> skipped_{0};
public:
    bool Keep(const void* connection, uint32_t id, bool sent, bool* newClient = nullptr) {
        if (!sent && FromServerOnly(id)) {
            const bool changed = client_.exchange(connection) != connection;
            if (changed) skipped_.store(0);
            if (newClient) *newClient = changed;
            return true;
        }
        const void* client = client_.load(std::memory_order_relaxed);
        if (connection != client) {
            if (client) skipped_.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        return id != Ids::Login;
    }
    // Packets of another connection left out since the client's side was last found (a hosted world: many).
    uint32_t Skipped() const { return skipped_.load(std::memory_order_relaxed); }
};

class Writer {
    FILE* file_ = nullptr;
    uint64_t bytes_ = 0, lastMs_ = 0, startMs_ = 0, markAt_ = 0, markMs_ = 0;
    uint32_t packets_ = 0;
    bool marked_ = false;
    static uint32_t Seconds(uint64_t from, uint64_t to) { return to > from ? static_cast<uint32_t>((to - from) / 1000) : 0; }
public:
    // Where a recording ends inside a session file that goes on: its first `bytes`, its mark at `markAt`, its length
    // from the mark.
    struct Cut { uint64_t bytes = 0, markAt = 0; uint32_t seconds = 0; };
    Writer() = default;
    Writer(const Writer&) = delete;
    Writer& operator=(const Writer&) = delete;
    ~Writer() { Close(); }
    bool IsOpen() const { return file_ != nullptr; }
    uint64_t Bytes() const { return bytes_; }
    uint32_t Packets() const { return packets_; }

#ifdef _WIN32
    bool Open(const wchar_t* path, uint64_t unixMs, uint64_t nowMs, const char* game) {
        Close();
        file_ = _wfopen(path, L"wb");
#else
    bool Open(const char* path, uint64_t unixMs, uint64_t nowMs, const char* game) {
        Close();
        file_ = std::fopen(path, "wb");
#endif
        if (!file_) return false;
        std::setvbuf(file_, nullptr, _IOFBF, 1 << 20);
        Header h{};
        std::memcpy(h.magic, "MCREC001", 8);
        h.version = PlainVersion;   // Version once a FormerMark is in the file (Unmark)
        h.startUnixMs = unixMs;
        if (game) std::strncpy(h.game, game, sizeof(h.game) - 1);
        if (std::fwrite(&h, sizeof h, 1, file_) != 1) { Close(); return false; }
        bytes_ = sizeof h; packets_ = 0; lastMs_ = nowMs; startMs_ = nowMs; marked_ = false;
        return true;
    }
    // Returns false when the file is closed, full or a write failed (the caller then stops recording).
    // `sent` = a packet the client sent to the server.
    bool Append(const char* data, size_t size, uint64_t nowMs, bool sent = false) {
        if (!file_ || size == 0 || size > MaxPacket) return file_ != nullptr;
        if (bytes_ + size + 8 > MaxBytes) return false;
        const uint32_t sz = static_cast<uint32_t>(size) | (sent ? SentFlag : 0u);
        const uint64_t d = nowMs >= lastMs_ ? nowMs - lastMs_ : 0;
        const uint32_t delta = d > 0xFFFFFFFFull ? 0xFFFFFFFFu : static_cast<uint32_t>(d);
        if (std::fwrite(&sz, 4, 1, file_) != 1 || std::fwrite(&delta, 4, 1, file_) != 1 ||
            std::fwrite(data, 1, size, file_) != size) return false;
        bytes_ += size + 8; packets_++; lastMs_ = nowMs;
        return true;
    }
    // "Recording starts here" (a size-0 record). False when the write failed.
    bool Mark(uint64_t nowMs) {
        if (!file_) return false;
        const uint32_t sz = 0;
        const uint64_t d = nowMs >= lastMs_ ? nowMs - lastMs_ : 0;
        const uint32_t delta = d > 0xFFFFFFFFull ? 0xFFFFFFFFu : static_cast<uint32_t>(d);
        if (std::fwrite(&sz, 4, 1, file_) != 1 || std::fwrite(&delta, 4, 1, file_) != 1) return false;
        markAt_ = bytes_; markMs_ = nowMs; marked_ = true;
        bytes_ += 8; lastMs_ = nowMs;
        return true;
    }
    // Saving a recording while the session goes on, in two steps. 1: everything so far on disk, and where the
    // recording ends (CopyRecording copies it out from another handle). The file is not changed. False: no mark.
    bool CutPoint(Cut& cut) {
        if (!file_ || !marked_ || std::fflush(file_) != 0) return false;
        cut.bytes = bytes_; cut.markAt = markAt_; cut.seconds = Seconds(markMs_, lastMs_);
        return true;
    }
    // 2, once the copy is saved: the mark becomes a FormerMark (a crash later must not save it again) and the header
    // says Version. False: a write failed, the writer may be anywhere in the file (the caller closes and drops it).
    bool Unmark() {
        if (!file_ || !marked_) return false;
        const uint32_t former = FormerMark, version = Version;
        const bool ok = Seek(static_cast<long long>(markAt_)) && std::fwrite(&former, 4, 1, file_) == 1 &&
                        Seek(static_cast<long long>(offsetof(Header, version))) && std::fwrite(&version, 4, 1, file_) == 1 &&
                        std::fflush(file_) == 0 && Seek(static_cast<long long>(bytes_));   // the next record goes at the end
        marked_ = false;
        return ok;
    }
    void Flush() { if (file_) std::fflush(file_); }
    void Close() {
        if (!file_) return;
        const uint32_t sec = marked_ ? Seconds(markMs_, lastMs_) : Seconds(startMs_, lastMs_);   // the recorded part
        if (std::fseek(file_, static_cast<long>(offsetof(Header, durationSec)), SEEK_SET) == 0)
            std::fwrite(&sec, 4, 1, file_);
        std::fclose(file_); file_ = nullptr;
    }
private:
    bool Seek(long long at) {
#ifdef _WIN32
        return _fseeki64(file_, at, SEEK_SET) == 0;
#else
        return fseeko(file_, static_cast<off_t>(at), SEEK_SET) == 0;
#endif
    }
};

// A recording cut from a session file (Writer::CutPoint): its first `cut.bytes` bytes, the length in the header. Its
// mark is still a mark there (Unmark comes after). `in` is read from its start. False when a read or write fails.
inline bool CopyRecording(FILE* in, FILE* out, const Writer::Cut& cut) {
    if (!in || !out || cut.bytes < sizeof(Header) || cut.markAt < sizeof(Header) || cut.markAt + 8 > cut.bytes) return false;
    std::string buffer(1 << 20, '\0');
    for (uint64_t left = cut.bytes; left > 0;) {
        const size_t want = left < buffer.size() ? static_cast<size_t>(left) : buffer.size();
        if (std::fread(&buffer[0], 1, want, in) != want || std::fwrite(buffer.data(), 1, want, out) != want) return false;
        left -= want;
    }
    return std::fseek(out, static_cast<long>(offsetof(Header, durationSec)), SEEK_SET) == 0 &&
           std::fwrite(&cut.seconds, 4, 1, out) == 1 && std::fflush(out) == 0;
}
}
