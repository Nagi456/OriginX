// The state of a recorded world: what a jump back and a change of the view tell a game that stays connected.
#undef NDEBUG
#include "../ReplayServer.h"
#include <cassert>
#include <cstdio>
using namespace MyClientReplayServer;
namespace {
uint64_t Z(int64_t v) { return FreeCam::ZigZag(v); }
std::string Pk(uint32_t id, const Out& o) { return Header(id) + o.b; }
std::string Mob(int64_t unique, uint64_t runtime) { Out o; o.VarU64(Z(unique)); o.VarU64(runtime); o.Raw("body"); return Pk(13, o); }
std::string Item(int64_t unique, uint64_t runtime) { Out o; o.VarU64(Z(unique)); o.VarU64(runtime); o.Raw("item"); return Pk(15, o); }
std::string Gone(int64_t unique) { return FreeCam::RemoveActor(unique); }
std::string At(uint64_t runtime, char x) { Out o; o.VarU64(runtime); o.U8(0); o.Raw(std::string(15, x)); return Pk(18, o); }
std::string Nudge(uint64_t runtime, bool x, bool y, char v) { Out o; o.VarU64(runtime); o.U8(x); if (x) o.Raw(std::string(4, v)); o.U8(y); if (y) o.Raw(std::string(4, v)); o.U8(0); o.U8(0); o.U8(0); o.U8(0); o.U32le(0); o.VarU64(1); return Pk(111, o); }
std::string Data(uint64_t runtime, uint32_t key, uint32_t value) { Out o; o.VarU64(runtime); o.VarU64(1); o.VarU64(key); o.VarU64(0); o.VarU64(0); o.U8(value); o.VarU64(0); o.VarU64(0); o.VarU64(9); return Pk(39, o); }
std::string Effect(uint64_t runtime, uint32_t kind, int effect) { Out o; o.VarU64(runtime); o.U8(kind); o.VarU64(Z(effect)); o.VarU64(0); o.U8(1); o.VarU64(0); o.VarU64(0); o.U8(0); return Pk(28, o); }
std::string Text(const std::string& s) { Out o; o.VarU64(s.size()); o.Raw(s); return o.b; }
std::string Board(const std::string& name) { Out o; o.Raw(Text("sidebar") + Text(name) + Text("Title") + Text("dummy")); o.VarU64(0); return Pk(107, o); }
std::string Score(const std::string& name, int id) { Out o; o.VarU64(1); o.VarU64(3); o.Raw(Text("fake_player")); o.VarU64(Z(id)); o.Raw(Text(name)); o.U32le(5); o.Raw(Text("line")); return Pk(108, o); }
std::string Unboard(const std::string& name) { Out o; o.Raw(Text(name)); return Pk(106, o); }
std::string Boss(int64_t unique, uint32_t kind) { Out o; o.VarU64(Z(unique)); o.U8(kind); o.Raw(Text("Boss") + Text("Boss")); o.F32le(1); o.U8(0); o.U8(0); return Pk(74, o); }
std::string Link(int64_t ridden, int64_t rider, uint32_t kind) { Out o; o.VarU64(Z(ridden)); o.VarU64(Z(rider)); o.U8(kind); o.U8(0); o.U8(0); o.F32le(0); return Pk(41, o); }
std::string View(int x, int z, int radius) { Out o; o.VarU64(Z(x)); o.VarU64(Z(64)); o.VarU64(Z(z)); o.VarU64(static_cast<uint64_t>(radius)); o.U32le(0); return Pk(121, o); }
std::string Chunk(int x, int z, uint32_t count, const std::string& body = "") { Out o; o.VarU64(Z(x)); o.VarU64(Z(z)); o.VarU64(0); o.VarU64(count); o.U8(0); o.U8(0); o.Raw(Text(body)); return Pk(58, o); }
std::string Update(int x, int y, int z, uint32_t block, uint32_t layer = 0) { Out o; o.VarU64(Z(x)); o.VarU64(Z(y) & 0xFFFFFFFF); o.VarU64(Z(z)); o.VarU64(block); o.VarU64(3); o.VarU64(layer); return Pk(21, o); }
// A piece whose blocks are `list` in turn, one layer.
std::string Piece(int cx, int cy, int cz, const std::vector<uint32_t>& list) {
    Out b; b.U8(9); b.U8(1); b.U8(static_cast<uint32_t>(cy)); b.U8(2 << 1 | 1);
    for (int w = 0; w < 256; ++w) { uint32_t word = 0; for (int i = 0; i < 16; ++i) word |= static_cast<uint32_t>((w * 16 + i) % list.size()) << (i * 2); b.U32le(word); }
    b.VarU64(Z(static_cast<int>(list.size()))); for (const uint32_t v : list) b.VarU64(Z(static_cast<int32_t>(v)) & 0xFFFFFFFF);
    Out o; o.U8(0); o.VarU64(0); o.U32le(static_cast<uint32_t>(cx)); o.U32le(static_cast<uint32_t>(cy)); o.U32le(static_cast<uint32_t>(cz)); o.VarU64(1);
    o.Raw(std::string("\0\0\0", 3)); o.U8(1); o.U8(1); o.Raw(Text(b.b)); o.U8(0); o.U8(0); o.U8(0); o.U8(0); o.U8(0);
    return Pk(174, o);
}
template <class W> void Tell(W& w, const std::string& p) { w.Record(GameId(p), p); }
int Count(const std::vector<std::string>& list, const std::string& p) { return static_cast<int>(std::count(list.begin(), list.end(), p)); }
}

int main()
{
    ReplayWorld w; w.Begin(-50, 5);
    // who is there: gone ones are not, moves are only the last ones, in the order they came
    Tell(w, Mob(1, 11)); Tell(w, Item(2, 12)); Tell(w, Mob(3, 13)); Tell(w, Gone(2)); Tell(w, Gone(99));
    Tell(w, At(11, 'a')); Tell(w, Nudge(11, true, false, 'b')); Tell(w, Nudge(11, true, false, 'c')); Tell(w, Nudge(11, false, true, 'd'));
    Tell(w, Data(11, 4, 1)); Tell(w, Data(11, 4, 2)); Tell(w, Data(11, 7, 3)); Tell(w, Effect(11, 1, 5)); Tell(w, Effect(11, 1, 6)); Tell(w, Effect(11, 3, 5));
    assert(w.Entities() == 2);
    auto e = w.Enter();
    assert(e.front() == Mob(1, 11) && e.back() == Mob(3, 13) && Count(e, Item(2, 12)) == 0);
    assert(Count(e, At(11, 'a')) == 1 && Count(e, Nudge(11, true, false, 'b')) == 0 && Count(e, Nudge(11, true, false, 'c')) == 1 && Count(e, Nudge(11, false, true, 'd')) == 1);
    assert(Count(e, Data(11, 4, 1)) == 0 && Count(e, Data(11, 4, 2)) == 1 && Count(e, Data(11, 7, 3)) == 1);
    assert(Count(e, Effect(11, 1, 5)) == 0 && Count(e, Effect(11, 1, 6)) == 1);
    Tell(w, At(11, 'z')); e = w.Enter();
    assert(Count(e, At(11, 'z')) == 1 && Count(e, At(11, 'a')) == 0 && Count(e, Nudge(11, false, true, 'd')) == 0);
    // the same id again is somebody new
    Tell(w, Mob(3, 14)); e = w.Enter(); assert(w.Entities() == 2 && Count(e, Mob(3, 13)) == 0 && e.back() == Mob(3, 14));
    // lists on the screen: only those that are still there
    Tell(w, Board("a")); Tell(w, Score("a", 1)); Tell(w, Unboard("a")); Tell(w, Board("b")); Tell(w, Score("b", 1)); Tell(w, Boss(70, 0)); Tell(w, Boss(71, 0)); Tell(w, Boss(71, 2));
    e = w.Enter();
    assert(Count(e, Board("a")) + Count(e, Score("a", 1)) == 0 && Count(e, Board("b")) == 1 && Count(e, Score("b", 1)) == 1 && Count(e, Boss(70, 0)) == 1 && Count(e, Boss(71, 0)) == 0);
    auto l = w.Leave();
    assert(l.size() == 4 && Count(l, Gone(1)) == 1 && Count(l, Gone(3)) == 1 && Count(l, Unboard("b")) == 1 && Count(l, Boss(70, 2)) == 1);
    // the recorded player: not among the others; its seat and effects can be taken off again
    Tell(w, Effect(5, 1, 9)); Tell(w, Data(5, 0, 1)); Tell(w, Link(1, -50, 2)); Tell(w, Link(1, 3, 1));
    e = w.Enter(); assert(Count(e, Effect(5, 1, 9)) == 0 && Count(e, Link(1, -50, 2)) == 0 && Count(e, Link(1, 3, 1)) == 1 && w.SelfLink() == Link(1, -50, 2));
    l = w.LeaveSelf(); assert(l.size() == 2 && l[1] == Link(1, -50, 0));
    { In in = Body(l[0]); assert(GameId(l[0]) == 28 && in.VarU64() == 5 && in.U8() == 3 && in.VarU64() == Z(9)); }
    Tell(w, Link(1, -50, 0)); assert(w.SelfLink().empty());
    // its windows: a whole one replaces the single places before it
    const auto place = [](uint32_t window, uint32_t at) { Out o; o.VarU64(window); o.VarU64(at); o.Raw("x"); return Pk(50, o); };
    const auto whole = [](uint32_t window) { Out o; o.VarU64(window); o.VarU64(0); return Pk(49, o); };
    const size_t before = w.Self().size();
    Tell(w, place(0, 1)); Tell(w, place(0, 2)); Tell(w, place(0, 2)); Tell(w, place(119, 0)); assert(w.Self().size() == before + 3);
    Tell(w, whole(0)); assert(w.Self().size() == before + 2);

    // the ground: nothing again while the view is the same; what the game has let go of since, and what came with its blocks and changed
    {
        ReplayWorld now, then;
        for (ReplayWorld* x : {&then, &now}) { Tell(*x, View(0, 0, 32)); Tell(*x, Chunk(0, 0, 0xFFFFFFFFu)); Tell(*x, Chunk(1, 0, 0xFFFFFFFEu)); Tell(*x, Chunk(0, 1, 4, "blocks")); Tell(*x, Chunk(9, 9, 0xFFFFFFFFu)); }
        assert(ReplayWorld::Columns(now, then).empty());
        Tell(now, Update(3, 70, 20, 8));   // in the column that came with its blocks
        Tell(now, Update(3, 70, 3, 8));    // the game asked for these: ReplayChunks
        auto c = ReplayWorld::Columns(now, then);
        assert(c.size() == 1 && c[0] == Chunk(0, 1, 4, "blocks"));
        Tell(now, View(800, 0, 32)); c = ReplayWorld::Columns(now, then);
        assert(c.size() == 3 && Count(c, Chunk(0, 0, 0xFFFFFFFFu)) == 1 && Count(c, Chunk(9, 9, 0xFFFFFFFFu)) == 0);
    }
    // blocks go back: to an earlier change, or to what the piece was made of; not touched ones are not sent
    {
        const uint32_t air = 3690217760u, dirt = 111, stone = 4000000000u;
        ReplayChunks now, then;
        for (ReplayChunks* x : {&then, &now}) { Tell(*x, Chunk(0, 0, 0xFFFFFFFFu)); Tell(*x, Piece(0, 4, 0, {air, dirt, stone})); Tell(*x, Update(1, 65, 2, 77)); Tell(*x, Update(5, 66, 6, 78)); }
        assert(ReplayChunks::Back(now, then).empty());
        Tell(now, Update(1, 65, 2, 88)); Tell(now, Update(0, 64, 0, 99)); Tell(now, Update(0, 65, 0, 99)); Tell(now, Update(0, 66, 0, 99)); Tell(now, Update(0, 67, 0, air));
        const auto b = ReplayChunks::Back(now, then);
        const auto back = [](int x, int y, int z, uint32_t block) { Out o; o.VarU64(Z(x)); o.VarU64(Z(y)); o.VarU64(Z(z)); o.VarU64(block); o.VarU64(2); o.VarU64(0); return Pk(21, o); };
        assert(b.size() == 4 && Count(b, back(1, 65, 2, 77)) == 1 && Count(b, back(0, 64, 0, air)) == 1 && Count(b, back(0, 65, 0, dirt)) == 1 && Count(b, back(0, 66, 0, stone)) == 1);
        // the piece itself came again, different
        Tell(now, Piece(0, 4, 0, {air, dirt}));
        assert(ReplayChunks::Back(now, then).size() > 1000);
        // recorded only later: as it came, so that what happens to it later is seen again
        ReplayChunks early; Tell(early, Chunk(0, 0, 0xFFFFFFFFu));
        ReplayChunks late; Tell(late, Chunk(0, 0, 0xFFFFFFFFu)); Tell(late, Piece(0, 4, 0, {dirt, air})); Tell(late, Update(0, 64, 0, 99));
        const auto r = ReplayChunks::Back(late, early); assert(r.size() == 1 && r[0] == back(0, 64, 0, dirt));
    }
    // seen from the player's eyes, packets about it are about the viewer
    {
        FreeCam::Start self; self.uniqueId = -50; self.runtimeId = 5;
        const uint64_t me = FreeCam::ViewerRuntimeId; const int64_t mine = FreeCam::ViewerUniqueId;
        assert(FreeCam::AsViewer(39, Data(5, 0, 1), self) == Data(me, 0, 1) && FreeCam::AsViewer(39, Data(6, 0, 1), self) == Data(6, 0, 1));
        assert(FreeCam::AsViewer(41, Link(1, -50, 2), self) == Link(1, mine, 2) && FreeCam::AsViewer(41, Link(1, 3, 2), self) == Link(1, 3, 2));
        const auto swing = [](uint64_t who) { Out o; o.U8(1); o.VarU64(who); o.F32le(0); o.U8(0); return Pk(44, o); };
        assert(FreeCam::AsViewer(44, swing(5), self) == swing(me));
        const auto able = [](int64_t who) { Out o; const uint64_t u = static_cast<uint64_t>(who); o.U32le(static_cast<uint32_t>(u)); o.U32le(static_cast<uint32_t>(u >> 32)); o.Raw("rest"); return Pk(187, o); };
        assert(FreeCam::AsViewer(187, able(-50), self) == able(mine) && FreeCam::AsViewer(187, able(7), self) == able(7));
    }
    // broken packets do no harm
    for (uint32_t id = 0; id < 330; ++id) for (size_t n = 0; n < 12; ++n) { const std::string p = Header(id) + std::string(n, '\xff'); w.Record(id, p); (void)FreeCam::AsViewer(id, p, {}); }
    w.Enter(); w.Leave(); w.LeaveSelf();
    std::puts("replay world ok");
}
