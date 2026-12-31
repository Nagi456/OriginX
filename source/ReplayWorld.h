#pragma once
// What a game that watches a replay has to be told to stand in the recorded world at one moment: who and what is there, the
// recorded player's own state (items, health...), the lists on the screen. With it the view changes and time goes back while
// the game stays connected; before, it was sent to the server again and loaded the world every time (author, 2026-12-30).
// Blocks: ReplayChunks.h. Layouts: 1.26.50 and later; a packet that cannot be read is kept as it is or left out.
#include "ReplayWire.h"
#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace MyClientReplayServer {

class ReplayWorld {
public:
    using List = std::vector<std::pair<std::string, std::string>>;   // key -> packet, oldest first; the same key again replaces

    void Begin(int64_t selfUnique, uint64_t selfRuntime) { Clear(); selfUnique_ = selfUnique; selfRuntime_ = selfRuntime; }
    void Clear() { entities_.clear(); byRuntime_.clear(); objectives_.clear(); bosses_.clear(); people_.clear(); world_.clear(); self_.clear(); links_.clear(); columns_.clear(); count_ = 0; }

    // A packet of the recorded server that is due (`id` its packet id).
    void Record(uint32_t id, const std::string& p) {
        In in(p); in.VarU64();
        switch (id) {
        case 12: { int64_t unique; uint64_t runtime; if (PlayerIds(p, unique, runtime)) Add(unique, runtime, p); return; }
        case 13: case 15: case 22: { const int64_t unique = Zig(in); const uint64_t runtime = in.VarU64(); if (in.ok) Add(unique, runtime, p); return; }
        case 14: { const int64_t unique = Zig(in); if (in.ok) Remove(unique); return; }
        case 18: case 19: case 28: case 29: case 31: case 32: case 39: case 111: {
            const uint64_t runtime = in.VarU64();
            if (!in.ok) return;
            const std::string key = KeyOf(id, in);
            if (runtime == selfRuntime_) { if (id != 18 && id != 19 && id != 111) State(self_, key, p); return; }
            const auto it = byRuntime_.find(runtime);
            if (it == byRuntime_.end()) return;
            List& state = entities_[it->second].state;
            if (id == 18 || id == 19) EraseIf(state, [](const auto& e) { return e.first.rfind("111:", 0) == 0 || e.first == "18" || e.first == "19"; });
            State(state, key, p);
            return;
        }
        case 41: Put(links_, Pair(in), p); return;
        case 48: Put(self_, "48", p); return;
        case 49: {   // a whole window: its single places before it are old
            const std::string window = std::to_string(in.VarU64());
            EraseIf(self_, [&](const auto& e) { return e.first.rfind("50:" + window + ":", 0) == 0; });
            Put(self_, "49:" + window, p); return;
        }
        case 50: { const std::string window = std::to_string(in.VarU64()); Put(self_, "50:" + window + ":" + std::to_string(in.VarU64()), p); return; }
        case 62: Put(self_, "62", p); return;
        case 187: { uint64_t unique = in.U32le(); unique |= static_cast<uint64_t>(in.U32le()) << 32; if (in.ok && static_cast<int64_t>(unique) == selfUnique_) Put(self_, "187", p); return; }
        case 63: case 93: people_.push_back({"", p}); return;
        case 10: case 43: case 59: case 60: case 121: Put(world_, std::to_string(id), p); return;
        case 72: world_.push_back({"", p}); return;
        case 61: entities_.clear(); byRuntime_.clear(); links_.clear(); columns_.clear(); return;   // another dimension: the game forgets them
        case 106: { const std::string name = Name(in); if (in.ok) objectives_.erase(name); return; }
        case 107: { Name(in); const std::string name = Name(in); if (in.ok) objectives_[name].push_back(p); return; }
        case 108: {   // scores: kept with the list they are for (a packet is about one)
            const uint64_t entries = in.VarU64(), kind = in.VarU64();
            Name(in); Zig(in);
            if (kind == 0 && in.U8() == 0) return;
            const std::string name = Name(in);
            const auto it = in.ok && entries ? objectives_.find(name) : objectives_.end();
            if (it != objectives_.end()) it->second.push_back(p);
            return;
        }
        case 74: {
            const int64_t unique = Zig(in); const uint32_t kind = in.U8();
            if (!in.ok) return;
            if (kind == 2) bosses_.erase(unique);
            else if (kind == 0) { bosses_[unique].clear(); Put(bosses_[unique], "0", p); }
            else if (const auto it = bosses_.find(unique); it != bosses_.end()) Put(it->second, std::to_string(kind), p);
            return;
        }
        case 58: { const int x = static_cast<int>(Zig(in)), z = static_cast<int>(Zig(in)); if (in.ok) columns_[{x, z}] = {p, {}}; return; }
        case 21: case 56: {
            const int x = static_cast<int>(Zig(in)); Zig(in); const int z = static_cast<int>(Zig(in));
            const auto it = in.ok ? columns_.find({x >> 4, z >> 4}) : columns_.end();
            if (it == columns_.end() || AsksForBlocks(it->second.packet)) return;   // those are in ReplayChunks
            in.at = 0; in.VarU64();
            const std::string place = std::to_string(Zig(in)) + " " + std::to_string(Zig(in)) + " " + std::to_string(Zig(in));
            Put(it->second.changes, std::to_string(id) + ":" + place, p);
            return;
        }
        default: return;
        }
    }
    // What the recorded player sent about its own hand (MobEquipment).
    void RecordHand(const std::string& p) { Put(self_, "31", p); }

    // Everything that came after `then` was over is taken off the screen, so that `then` can be put there.
    std::vector<std::string> Leave() const {
        std::vector<std::string> out;
        for (const auto& [unique, e] : entities_) { Out o; o.VarU64(14); PutZig(o, unique); out.push_back(o.b); }
        for (const auto& [name, packets] : objectives_) { Out o; o.VarU64(106); o.VarU64(name.size()); o.Raw(name); out.push_back(o.b); }
        for (const auto& [unique, packets] : bosses_) {   // hide_bar
            const std::string& shown = packets.front().second;
            In in(shown); in.VarU64(); Zig(in);
            Out o; o.VarU64(74); PutZig(o, unique); o.U8(2); in.U8(); o.Raw(shown.data() + in.at, shown.size() - in.at);
            out.push_back(o.b);
        }
        return out;
    }
    // Everybody and everything, in the order they came. Not the recorded player and not the blocks.
    std::vector<std::string> Enter() const {
        std::vector<std::string> out;
        for (const auto& [key, p] : people_) out.push_back(p);
        for (const auto& [key, p] : world_) out.push_back(p);
        for (const auto& [name, packets] : objectives_) out.insert(out.end(), packets.begin(), packets.end());
        for (const auto& [unique, packets] : bosses_) for (const auto& [key, p] : packets) out.push_back(p);
        std::map<uint64_t, const Entity*> order;
        for (const auto& [unique, e] : entities_) order[e.number] = &e;
        for (const auto& [number, e] : order) { out.push_back(e->packet); for (const auto& [key, p] : e->state) out.push_back(p); }
        for (const auto& [key, p] : links_) if (!Rides(key)) out.push_back(p);
        return out;
    }
    const List& Self() const { return self_; }
    // What the recorded player sits on (its SetActorLink, "" = nothing): said once the player is there.
    std::string SelfLink() const { for (const auto& [key, p] : links_) if (Rides(key) && p.size() > 7 && LinkKind(p) != 0) return p; return {}; }
    // Takes that player's effects and seat away again; both under the ids of the packets given.
    std::vector<std::string> LeaveSelf() const {
        std::vector<std::string> out;
        for (const auto& [key, p] : self_)
            if (key.rfind("28:", 0) == 0) {
                In in(p); in.VarU64(); in.VarU64(); in.U8();
                Out o; o.VarU64(28); o.VarU64(selfRuntime_); o.U8(3); o.VarU64(in.VarU64()); o.VarU64(0); o.U8(0); o.VarU64(0); o.VarU64(0); o.U8(0);
                out.push_back(o.b);
            }
        if (std::string link = SelfLink(); !link.empty()) {
            In in(link); in.VarU64(); Zig(in); Zig(in);
            link[in.at] = 0;   // kind 0: gets off
            out.push_back(link);
        }
        return out;
    }

    // The columns to send for `then` to a game that stands in `now`: what it has let go of since (outside the view), and columns
    // that came with their blocks and look different.
    static std::vector<std::string> Columns(const ReplayWorld& now, const ReplayWorld& then) {
        std::vector<std::string> out;
        const View seen = now.Seen(), wanted = then.Seen();
        for (const auto& [at, c] : then.columns_) {
            const auto it = now.columns_.find(at);
            const bool same = it != now.columns_.end() && it->second.packet == c.packet && it->second.changes == c.changes;
            const bool gone = it == now.columns_.end() || (seen.known && !seen.Has(at.first, at.second));
            if (wanted.known && !wanted.Has(at.first, at.second)) continue;
            if (!gone && (same || AsksForBlocks(c.packet))) continue;
            out.push_back(c.packet);
            for (const auto& [key, p] : c.changes) out.push_back(p);
        }
        return out;
    }
    size_t Entities() const { return entities_.size(); }

    // The ids an AddPlayer gives (its unique id is behind the item, the metadata and the properties).
    static bool PlayerIds(const std::string& p, int64_t& unique, uint64_t& runtime) {
        In in(p); in.VarU64(); in.Skip(16); Name(in); runtime = in.VarU64(); Name(in);
        in.Skip(9 * 4);
        in.Skip(4); in.VarU64(); if (in.U8()) in.VarU64(); in.VarU64(); Name(in);   // the item in the hand
        in.VarU64();                                                                 // game mode
        std::string keys;
        if (!Metadata(in, keys)) return false;
        for (uint64_t n = in.VarU64(); in.ok && n; --n) { in.VarU64(); in.VarU64(); }
        for (uint64_t n = in.VarU64(); in.ok && n; --n) { in.VarU64(); in.U32le(); }
        uint64_t u = in.U32le(); u |= static_cast<uint64_t>(in.U32le()) << 32; unique = static_cast<int64_t>(u);
        return in.ok;
    }

private:
    struct Entity { uint64_t number = 0, runtime = 0; std::string packet; List state; };
    struct Column { std::string packet; List changes; };
    struct View {
        bool known = false; int x = 0, z = 0, radius = 0;   // chunks
        bool Has(int cx, int cz) const { const int64_t dx = cx - x, dz = cz - z, r = radius; return dx * dx + dz * dz <= r * r; }
    };
    int64_t selfUnique_ = 0; uint64_t selfRuntime_ = ~0ull, count_ = 0;
    std::map<int64_t, Entity> entities_;
    std::map<uint64_t, int64_t> byRuntime_;
    std::map<std::string, std::vector<std::string>> objectives_;
    std::map<int64_t, List> bosses_;
    List people_, world_, self_, links_;
    std::map<std::pair<int, int>, Column> columns_;

    static int64_t Zig(In& in) { const uint64_t v = in.VarU64(); return static_cast<int64_t>(v >> 1) ^ -static_cast<int64_t>(v & 1); }
    static void PutZig(Out& o, int64_t v) { o.VarU64((static_cast<uint64_t>(v) << 1) ^ static_cast<uint64_t>(v >> 63)); }
    static std::string Name(In& in) { const uint64_t n = in.VarU64(); if (!in.ok || n > in.Left()) { in.ok = false; return {}; } return in.Bytes(static_cast<size_t>(n)); }
    static std::string Pair(In& in) { const int64_t a = Zig(in), b = Zig(in); return std::to_string(a) + ">" + std::to_string(b); }
    bool Rides(const std::string& link) const { return EndsWith(link, ">" + std::to_string(selfUnique_)); }
    static uint32_t LinkKind(const std::string& p) { In in(p); in.VarU64(); Zig(in); Zig(in); return in.U8(); }
    static bool AsksForBlocks(const std::string& chunk) {   // sub-chunk count -1 or -2: the game asks for the pieces itself
        In in(chunk); in.VarU64(); Zig(in); Zig(in); Zig(in);
        return static_cast<uint32_t>(in.VarU64()) >= 0xFFFFFFFEu;
    }
    template <class F> static void EraseIf(List& list, F f) { list.erase(std::remove_if(list.begin(), list.end(), f), list.end()); }
    static bool EndsWith(const std::string& s, const std::string& end) { return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0; }
    static void Put(List& list, const std::string& key, const std::string& p) {
        if (!key.empty()) EraseIf(list, [&](const auto& e) { return e.first == key; });
        list.push_back({key, p});
    }
    static void State(List& list, const std::string& key, const std::string& p) {
        if (key == "gone") { EraseIf(list, [&](const auto& e) { return e.first == "28:" + KeyOfEffect(p); }); return; }
        Put(list, key, p);
    }
    static std::string KeyOfEffect(const std::string& p) { In in(p); in.VarU64(); in.VarU64(); in.U8(); return std::to_string(in.VarU64()); }
    // Which part of its entity's state a packet is about ("" = not known: kept beside the others). `in` stands behind the id.
    static std::string KeyOf(uint32_t id, In in) {
        const std::string head = std::to_string(id);
        if (id == 28) { const uint32_t kind = in.U8(); return kind == 3 ? "gone" : head + ":" + std::to_string(in.VarU64()); }
        if (id == 29) {
            std::string names;
            for (uint64_t n = in.VarU64(); in.ok && n; --n) {
                in.Skip(24); names += ":" + Name(in);
                for (uint64_t m = in.VarU64(); in.ok && m; --m) { Name(in); Name(in); in.Skip(13); }
            }
            return in.ok ? head + names : std::string();
        }
        if (id == 39) {
            std::string keys;
            if (!Metadata(in, keys)) return {};
            for (uint64_t n = in.VarU64(); in.ok && n; --n) { keys += ":i" + std::to_string(in.VarU64()); in.VarU64(); }
            for (uint64_t n = in.VarU64(); in.ok && n; --n) { keys += ":f" + std::to_string(in.VarU64()); in.U32le(); }
            return in.ok ? head + keys : std::string();
        }
        if (id == 111) {   // which of the six it moves
            std::string there = ":";
            for (int i = 0; i < 6; ++i) { const bool has = in.U8() != 0; there += has ? '1' : '0'; if (has) in.Skip(i < 3 ? 4 : 1); }
            return in.ok ? head + there : std::string();
        }
        return head;
    }
    // One NBT value in the form of the network (varints).
    static void SkipTag(In& in, uint32_t kind, int depth) {
        if (depth > 32) { in.ok = false; return; }
        switch (kind) {
        case 1: in.U8(); break;
        case 2: in.U16le(); break;
        case 3: case 4: in.VarU64(); break;
        case 5: in.Skip(4); break;
        case 6: in.Skip(8); break;
        case 7: case 8: Name(in); break;
        case 9: { const uint32_t each = in.U8(); for (int64_t n = Zig(in); in.ok && n > 0; --n) SkipTag(in, each, depth + 1); break; }
        case 10: while (in.ok) { const uint32_t next = in.U8(); if (!next) break; Name(in); SkipTag(in, next, depth + 1); } break;
        case 11: for (int64_t n = Zig(in); in.ok && n > 0; --n) in.VarU64(); break;
        default: in.ok = false;
        }
    }
    // Entity data: key, kind, value. 1.26.50 and later write the kind twice (read off real recordings).
    static bool Metadata(In& in, std::string& keys) {
        for (const bool twice : {true, false}) {
            In at = in; std::string found;
            for (uint64_t n = at.VarU64(); at.ok && n; --n) {
                found += ":" + std::to_string(at.VarU64());
                const uint64_t kind = at.VarU64();
                if (twice && at.VarU64() != kind) at.ok = false;
                switch (kind) {
                case 0: at.U8(); break;
                case 1: at.U16le(); break;
                case 2: case 7: at.VarU64(); break;
                case 3: at.U32le(); break;
                case 4: Name(at); break;
                case 6: at.VarU64(); at.VarU64(); at.VarU64(); break;
                case 8: at.Skip(12); break;
                case 5: if (at.U8() != 10) at.ok = false; else { Name(at); SkipTag(at, 10, 0); } break;
                default: at.ok = false;
                }
            }
            if (at.ok) { in = at; keys = found; return true; }
        }
        in.ok = false;
        return false;
    }
    void Add(int64_t unique, uint64_t runtime, const std::string& p) {
        Remove(unique);
        entities_[unique] = {++count_, runtime, p, {}};
        byRuntime_[runtime] = unique;
    }
    void Remove(int64_t unique) {
        const auto it = entities_.find(unique);
        if (it == entities_.end()) return;
        if (const auto r = byRuntime_.find(it->second.runtime); r != byRuntime_.end() && r->second == unique) byRuntime_.erase(r);
        EraseIf(links_, [&](const auto& e) { return e.first.rfind(std::to_string(unique) + ">", 0) == 0 || EndsWith(e.first, ">" + std::to_string(unique)); });
        entities_.erase(it);
    }
    View Seen() const {
        for (const auto& [key, p] : world_)
            if (key == "121") {
                In in(p); in.VarU64();
                const int64_t x = Zig(in); Zig(in); const int64_t z = Zig(in); const uint64_t blocks = in.VarU64();
                if (in.ok && blocks < 100000) return {true, static_cast<int>(x >> 4), static_cast<int>(z >> 4), static_cast<int>(blocks >> 4)};
            }
        return {};
    }
};

}  // namespace MyClientReplayServer
