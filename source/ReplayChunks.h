#pragma once
// The blocks of a replay, handed out when the game asks (author 2026-12-30: "the replay opens, but there is no ground").
// A server sends a chunk without its blocks (LevelChunk); the game then asks for the pieces it wants (SubChunkRequest, 16 blocks
// each) and gets them (SubChunk). A recording holds the answers to the recorded game's questions. Sent only at their recorded
// place they come before this game asks, or not again when it asks twice, and it leaves them out. This keeps the newest state
// of every recorded piece, with the block changes since, and answers.
// Layouts: 1.26.50 and later. Another layout is not understood, and then nothing is kept or answered.
#include "ReplayWire.h"
#include <cstdint>
#include <cstring>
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

    // Block changes that turn the ground of `now` into the ground of `then`, for a game that has the first (time goes back while
    // it stays connected). Pieces recorded only after `then` go back to how they were when they came.
    static std::vector<std::string> Back(const ReplayChunks& now, const ReplayChunks& then) {
        std::vector<std::string> out;
        const uint32_t air = now.Air();
        for (const auto& [key, piece] : now.pieces_) {
            const auto it = then.pieces_.find(key);
            const Piece* old = it == then.pieces_.end() ? nullptr : &it->second;
            const bool same = !old || old->body == piece.body;
            std::map<Place, uint32_t> want;   // what differs -> the block it was
            Blocks before[2];
            const bool read = Read(old ? old->body : piece.body, air, before);
            if (!read) continue;
            const auto was = [&](const Place& at) {
                if (old) if (const auto c = old->changes.find(at); c != old->changes.end()) return static_cast<uint32_t>(c->second.first);
                return before[at.second].At(at.first.x & 15, at.first.y & 15, at.first.z & 15);
            };
            if (!same) {
                Blocks after[2];
                if (Read(piece.body, air, after))
                    for (int i = 0; i < 4096; ++i)
                        for (uint32_t layer = 0; layer < 2; ++layer) {
                            const Place at{{key.x * 16 + (i >> 8), key.y * 16 + (i & 15), key.z * 16 + ((i >> 4) & 15)}, layer};
                            if (after[layer].At(i >> 8, i & 15, (i >> 4) & 15) != was(at)) want[at] = was(at);
                        }
            }
            for (const auto& [at, change] : piece.changes) if (at.second < 2) { const uint32_t w = was(at); if (w != change.first) want[at] = w; else want.erase(at); }
            if (old) for (const auto& [at, change] : old->changes) if (at.second < 2 && !piece.changes.count(at) && same) want[at] = static_cast<uint32_t>(change.first);
            for (const auto& [at, block] : want) {
                Out u; u.VarU64(kUpdateBlock);
                PutZig(u, at.first.x); PutZig(u, at.first.y); PutZig(u, at.first.z);
                u.VarU64(block); u.VarU64(2); u.VarU64(at.second);   // tell the screen, no neighbours
                out.push_back(u.b);
            }
            if (old)
                for (const auto& [at, packet] : old->entities) {
                    const auto e = piece.entities.find(at);
                    if (e == piece.entities.end() || e->second != packet) out.push_back(packet);
                }
        }
        return out;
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
    using Place = std::pair<Block, uint32_t>;   // and layer
    // One layer of a piece: 4096 numbers into its list of blocks.
    struct Blocks {
        std::vector<uint32_t> list; std::string words; int bits = 0;
        uint32_t At(int x, int y, int z) const {
            if (bits == 0) return list[0];
            const int i = x << 8 | z << 4 | y, each = 32 / bits;
            uint32_t word; std::memcpy(&word, words.data() + static_cast<size_t>(i / each) * 4, 4);
            const uint32_t n = (word >> (i % each * bits)) & ((1u << bits) - 1);
            return n < list.size() ? list[n] : list[0];
        }
    };
    static constexpr uint32_t kHashedAir = 3690217760u;   // minecraft:air where blocks go by the hash of their name
    // A piece's entry in SubChunk (after the three offsets): its result, then the blocks.
    static bool Read(const std::string& body, uint32_t air, Blocks (&layers)[2]) {
        for (auto& l : layers) { l.list = {air}; l.bits = 0; }
        In in(body);
        const uint32_t result = in.U8();
        if (in.U8() == 0) return in.ok && result == 6;   // all air
        in.VarU64();
        const uint32_t version = in.U8();
        if (version != 8 && version != 9) return false;
        const uint32_t count = in.U8();
        if (version == 9) in.U8();
        for (uint32_t i = 0; in.ok && i < count; ++i) {
            Blocks b;
            const uint32_t head = in.U8();
            b.bits = static_cast<int>(head >> 1);
            if (!(head & 1) || b.bits > 16) return false;   // 1 = numbers of this connection, not names
            if (b.bits) { const size_t each = 32 / b.bits; b.words = in.Bytes((4096 + each - 1) / each * 4); }
            const uint64_t entries = b.bits ? static_cast<uint32_t>(Zig(in)) : 1;
            if (!in.ok || entries == 0 || entries > 4096) return false;
            for (uint64_t e = 0; e < entries; ++e) b.list.push_back(static_cast<uint32_t>(Zig(in)));
            if (in.ok && i < 2) layers[i] = std::move(b);
        }
        return in.ok;
    }
    // The number of air: known when blocks go by hashes; else what the highest pieces are made of.
    uint32_t Air() const {
        const Piece* top = nullptr; int y = -1000;
        for (const auto& [key, piece] : pieces_) {
            Blocks l[2];
            if (piece.body.empty() || piece.body[0] != 1 || !Read(piece.body, 0, l)) continue;
            for (const uint32_t b : l[0].list) if (b == kHashedAir) return b;
            if (key.y > y) { y = key.y; top = &piece; }
        }
        if (!top) return kHashedAir;
        Blocks l[2]; Read(top->body, 0, l);
        std::map<uint32_t, int> seen;
        for (int i = 0; i < 4096; ++i) ++seen[l[0].At(i >> 8, i & 15, (i >> 4) & 15)];
        uint32_t best = 0; int most = -1;
        for (const auto& [block, n] : seen) if (n > most) { most = n; best = block; }
        return best;
    }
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
