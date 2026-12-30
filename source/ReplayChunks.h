#pragma once
// The blocks of a replay, handed out when the game asks (author 2026-12-30: "the replay opens, but there is no ground").
// A server sends a chunk without its blocks (LevelChunk); the game then asks for the pieces it wants (SubChunkRequest, 16 blocks
// each) and gets them (SubChunk). A recording holds the answers to the recorded game's questions. Sent only at their recorded
// place they come before this game asks, or not again when it asks twice, and it leaves them out. This keeps the newest state
// of every recorded piece, with the block changes since, and answers.
// Layouts: 1.26.50 and later. Another layout is not understood, and then nothing is kept or answered.
#include "ReplayWire.h"
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace MyClientReplayServer {

class ReplayChunks {
public:
    static constexpr uint32_t kUpdateBlock = 21, kBlockEntity = 56, kLevelChunk = 58, kUpdateSubChunkBlocks = 172, kSubChunk = 174, kRequest = 175;
    uint64_t asked = 0, given = 0, unknown = 0;   // pieces, for hud-replay.log

    void Clear() { pieces_.clear(); order_.clear(); bytes_ = 0; dimension_ = 0; }
    size_t Pieces() const { return pieces_.size(); }

    // A packet of the recorded server that is due now. `id` = its packet id.
    void Record(uint32_t id, const std::string& packet) {
        In in(packet); in.VarU64();
        if (id == kLevelChunk) { Zig(in); Zig(in); const int d = Zig(in); if (in.ok) dimension_ = d; }
        else if (id == kSubChunk) RecordPieces(in);
        else if (id == kUpdateBlock) {
            const Block b{Zig(in), Zig(in), Zig(in)};
            const uint64_t block = in.VarU64(), flags = in.VarU64(), layer = in.VarU64();
            if (in.ok) Change(b, static_cast<uint32_t>(layer), block, flags);
        }
        else if (id == kUpdateSubChunkBlocks) {
            Zig(in); Zig(in); Zig(in);
            for (uint32_t layer = 0; layer < 2; ++layer) {
                const uint64_t count = in.VarU64();
                for (uint64_t i = 0; in.ok && i < count && i < 8192; ++i) {
                    const Block b{Zig(in), Zig(in), Zig(in)};
                    const uint64_t block = in.VarU64(), flags = in.VarU64();
                    in.VarU64(); in.VarU64();   // the entity it came from, and how
                    if (in.ok) Change(b, layer, block, flags);
                }
            }
        }
        else if (id == kBlockEntity) {
            const Block b{Zig(in), Zig(in), Zig(in)};
            if (Piece* piece = in.ok ? Find(b) : nullptr) piece->entities[b] = packet;
        }
    }

    // The answer to the game's SubChunkRequest: the pieces known by now, then what changed in them since they were recorded.
    std::vector<std::string> Answer(const std::string& request) {
        In in(request); in.VarU64();
        const int dimension = Zig(in);
        const uint64_t count = in.VarU64();
        if (!in.ok || count > 4096 || in.Left() < count * 3 + 12) return {};
        const std::string offsets = in.Bytes(static_cast<size_t>(count) * 3), origin = in.Bytes(12);
        In o(origin);
        const int ox = Whole(o), oy = Whole(o), oz = Whole(o);
        std::vector<const Piece*> found;
        Out entries;
        for (size_t i = 0; i < offsets.size(); i += 3) {
            ++asked;
            const auto it = pieces_.find(Key{dimension, ox + Small(offsets[i]), oy + Small(offsets[i + 1]), oz + Small(offsets[i + 2])});
            if (it == pieces_.end()) { ++unknown; continue; }   // not recorded yet: it is sent at its recorded place
            ++given;
            entries.Raw(offsets.substr(i, 3)); entries.Raw(it->second.body);
            found.push_back(&it->second);
        }
        if (found.empty()) return {};
        Out answer; answer.VarU64(kSubChunk); answer.U8(0); PutZig(answer, dimension); answer.Raw(origin); answer.VarU64(found.size()); answer.Raw(entries.b);
        std::vector<std::string> packets{answer.b};
        for (const Piece* piece : found) {
            for (const auto& [at, change] : piece->changes) {
                Out u; u.VarU64(kUpdateBlock);
                PutZig(u, at.first.x); PutZig(u, at.first.y); PutZig(u, at.first.z);
                u.VarU64(change.first); u.VarU64(change.second); u.VarU64(at.second);
                packets.push_back(u.b);
            }
            for (const auto& [at, packet] : piece->entities) packets.push_back(packet);
        }
        return packets;
    }

private:
    struct Block { int x, y, z; bool operator<(const Block& o) const { return std::tie(x, y, z) < std::tie(o.x, o.y, o.z); } };
    struct Key {
        int dimension, x, y, z;
        bool operator<(const Key& o) const { return std::tie(dimension, x, y, z) < std::tie(o.dimension, o.x, o.y, o.z); }
    };
    struct Piece {
        std::string body;   // its entry in the SubChunk packet, after the three offsets
        std::map<std::pair<Block, uint32_t>, std::pair<uint64_t, uint64_t>> changes;   // place and layer -> block, flags
        std::map<Block, std::string> entities;   // chests, signs...: the whole packet
    };
    static constexpr size_t kMaxBytes = 192u << 20;   // far more than one view; a very long recording drops its oldest pieces
    std::map<Key, Piece> pieces_;
    std::deque<Key> order_;
    size_t bytes_ = 0;
    int dimension_ = 0;

    static int Zig(In& in) { const uint32_t v = static_cast<uint32_t>(in.VarU64()); return static_cast<int>(v >> 1) ^ -static_cast<int>(v & 1); }
    static void PutZig(Out& out, int v) { out.VarU64((static_cast<uint32_t>(v) << 1) ^ static_cast<uint32_t>(v >> 31)); }
    static int Whole(In& in) { return static_cast<int>(in.U32le()); }
    static int Small(char c) { return static_cast<signed char>(c); }

    Piece* Find(const Block& b) {
        const auto it = pieces_.find(Key{dimension_, b.x >> 4, b.y >> 4, b.z >> 4});
        return it == pieces_.end() ? nullptr : &it->second;
    }
    void Change(const Block& b, uint32_t layer, uint64_t block, uint64_t flags) {
        if (Piece* piece = Find(b)) { piece->changes[{b, layer}] = {block, flags}; if (layer == 0) piece->entities.erase(b); }
    }
    static bool SkipHeights(In& in) {   // its kind, then 16 rows of 16 when there are any
        if (in.U8() > 4) return false;
        const uint32_t there = in.U8();
        if (there > 1) return false;
        if (there) for (int row = 0; row < 16; ++row) { if (in.VarU64() != 16) return false; in.Skip(16); }
        return in.ok;
    }
    void RecordPieces(In in) {
        if (in.U8() != 0) return;   // the server's stored copies: only their numbers are here
        const int dimension = Zig(in), ox = Whole(in), oy = Whole(in), oz = Whole(in);
        const uint64_t count = in.VarU64();
        std::vector<std::pair<Key, std::string>> read;
        for (uint64_t i = 0; i < count; ++i) {
            if (!in.ok || i >= 4096) return;
            const std::string at = in.Bytes(3);
            const size_t from = in.at;
            const uint32_t result = in.U8(), there = in.U8();
            if (!in.ok || result > 6 || there > 1) return;
            if (there) { const uint64_t length = in.VarU64(); if (!in.ok || length > in.Left()) return; in.Skip(static_cast<size_t>(length)); }
            if (!SkipHeights(in) || !SkipHeights(in)) return;
            const uint32_t stored = in.U8();
            if (!in.ok || stored > 1) return;
            if (stored) in.Skip(8);
            if (!in.ok) return;
            if (result == 1 || result == 6)   // blocks, or all air; the others are "there is no such piece"
                read.emplace_back(Key{dimension, ox + Small(at[0]), oy + Small(at[1]), oz + Small(at[2])}, std::string(in.p + from, in.at - from));
        }
        if (in.Left() != 0) return;   // another layout
        for (auto& [key, body] : read) {
            Piece& piece = pieces_[key];
            if (piece.body.empty()) order_.push_back(key);
            bytes_ += body.size(); bytes_ -= piece.body.size();
            piece.body = std::move(body); piece.changes.clear(); piece.entities.clear();
        }
        while (bytes_ > kMaxBytes && order_.size() > 1) {
            const auto it = pieces_.find(order_.front());
            order_.pop_front();
            if (it != pieces_.end()) { bytes_ -= it->second.body.size(); pieces_.erase(it); }
        }
    }
};

}  // namespace MyClientReplayServer
