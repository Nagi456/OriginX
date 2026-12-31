// Replay playback server: a fake game client joins it and receives a recording.
#include "../ReplayServer.h"
#include <cassert>
#include <cmath>
using namespace MyClientReplayServer;

namespace {
std::string Packet(uint32_t id, const std::string& body) { return Header(id) + body; }

// The client side: what a Bedrock client sends, and everything it gets back.
struct Client {
    Session& s;
    uint64_t now = 1000;
    uint32_t seq = 0, reliable = 0, order = 0;
    std::vector<std::string> messages;            // connected messages received (reassembled)
    std::map<uint16_t, std::vector<std::string>> splits;
    std::set<uint32_t> gotReliable;
    bool dropNext = false;                        // lose the next data datagram (no ACK) once

    void Datagram(const std::string& d) { s.OnDatagram(d.data(), d.size(), 0x7f000001, 50000, now); Collect(); }
    void Send(const std::string& message) {
        Frame f; f.reliability = 3; f.reliableIndex = reliable++; f.orderIndex = order++; f.body = message;
        Out o; o.U8(0x84); o.U24le(seq++); PutFrame(o, f);
        Datagram(o.b);
    }
    void SendSplit(const std::string& message, size_t piece) {
        const uint32_t count = static_cast<uint32_t>((message.size() + piece - 1) / piece);
        const uint32_t ord = order++;
        for (uint32_t i = count; i-- > 0;) {   // out of order on purpose
            Frame f; f.reliability = 3; f.split = true; f.splitCount = count; f.splitId = 9; f.splitIndex = i;
            f.reliableIndex = reliable++; f.orderIndex = ord; f.body = message.substr(i * piece, piece);
            Out o; o.U8(0x84); o.U24le(seq++); PutFrame(o, f);
            Datagram(o.b);
        }
    }
    void Pump(uint64_t ms) { now += ms; s.Pump(now); Collect(); }
    void Collect() {
        std::vector<uint32_t> acks;
        for (const auto& d : s.out) {
            In in(d);
            const uint32_t id = in.U8();
            if (!(id & 0x80) || (id & 0x40)) { messages.push_back(d); continue; }   // offline replies / our ACKs
            const uint32_t ds = in.U24le();
            if (dropNext) { dropNext = false; continue; }
            acks.push_back(ds);
            std::vector<Frame> frames;
            assert(ReadFrames(in, frames));
            for (auto& f : frames) {
                if (IsReliable(f.reliability) && !gotReliable.insert(f.reliableIndex).second) continue;
                if (!f.split) { messages.push_back(f.body); continue; }
                auto& parts = splits[f.splitId];
                parts.resize(f.splitCount);
                parts[f.splitIndex] = f.body;
                bool all = true; for (auto& p : parts) all = all && !p.empty();
                if (all) { std::string m; for (auto& p : parts) m += p; messages.push_back(m); splits.erase(f.splitId); }
            }
        }
        s.out.clear();
        if (!acks.empty()) { const auto a = AckPacket(0xC0, acks); s.OnDatagram(a.data(), a.size(), 0x7f000001, 50000, now); }
    }
    // Game packets received so far (in order), `prefix` after NetworkSettings.
    std::vector<std::string> Games() {
        std::vector<std::string> all;
        for (const auto& m : messages) {
            if (m.empty() || static_cast<uint8_t>(m[0]) != Msg::Game) continue;
            std::vector<std::string> packets;
            const bool prefix = m.size() > 1 && m[1] == '\xff';   // no compression, said in front of the batch (a first packet of 127 bytes would look the same)
            if (!ReadBatch(m, prefix, packets)) { packets.clear(); assert(ReadBatch(m, !prefix, packets)); }
            for (auto& p : packets) all.push_back(p);
        }
        return all;
    }
};
}

int main()
{
    // Free camera: the packets are byte for byte what the game's own reading code takes (tried on the official 26.51.1
    // server's; bedrock-protocol also makes device 7, "Win10", which the game refuses: BadPacket), and the recorded player's PlayerList entry is found and renamed.
    {
        FreeCam::Player p; p.uuid = std::string(15, '\0') + "\x01"; p.name = "Recorder";
        FreeCam::Start st; st.uniqueId = 1; st.runtimeId = 1; st.x = 1; st.y = 2; st.z = 3;
        std::string add = FreeCam::AddRecordedPlayer(p, st);
        add[1 + 15] = 0x01;   // compare with the UUID as given (AddRecordedPlayer changes its last byte)
        const char* hex = "0c00000000000000000000000000000001085265636f7264657201000000803f00000040000040400000000000000000"
                          "0000000000000000000000000000000000000000000000000000000001000000000000000100000000ffffffff";
        std::string want;
        for (const char* c = hex; c[0] && c[1]; c += 2) want.push_back(static_cast<char>(std::stoi(std::string(c, 2), nullptr, 16)));
        assert(add == want);
        // MovePlayer since 1.26.40: a "teleport data present" byte before the tick
        const std::string move = FreeCam::MoveRecorded(1, 0, 0, 0, 0, 0, 0, 5);
        assert(move.size() == 1 + 1 + 24 + 1 + 1 + 1 + 1 + 1 && move[move.size() - 2] == 0 && move.back() == 5);
        const std::string tp = MovePlayer(1, 0, 0, 0, 0, 0, 0, 5);
        assert(tp.size() == move.size() + 8 && tp[29] == 1);
        // a PlayerList with a removal and two players; the one with unique id -3 is found, skin and all
        Out skin;
        for (int i = 0; i < 3; ++i) skin.VarU64(0);                       // id, play fab id, resource patch
        skin.U32le(2); skin.U32le(1); skin.VarU64(8); skin.Raw("12345678");  // 2x1 picture
        skin.VarU64(1); skin.U32le(1); skin.U32le(1); skin.VarU64(4); skin.Raw("abcd"); skin.VarU64(0); skin.F32le(1); skin.VarU64(0);
        skin.U32le(0); skin.U32le(0); skin.VarU64(0);                     // cape
        for (int i = 0; i < 5; ++i) { skin.VarU64(1); skin.Raw("g"); }
        skin.U8(1); skin.U32le(0);
        skin.VarU64(1); skin.VarU64(2); skin.Raw("id"); skin.U32le(3); skin.Raw(std::string(16, 'u')); skin.U8(0); skin.VarU64(0);
        skin.VarU64(1); skin.VarU64(4); skin.Raw("body"); for (int k = 0; k < 4; ++k) skin.U32le(k);
        for (int i = 0; i < 5; ++i) skin.U8(0);
        skin.VarU64(4); skin.Raw("true"); skin.VarU64(0);
        auto entry = [&](char tag, int64_t uid, const std::string& name) {
            Out e; e.VarU64(1); e.U8(0); e.Raw(std::string(16, tag)); e.VarU64(FreeCam::ZigZag(uid)); e.VarU64(name.size()); e.Raw(name);
            e.VarU64(0); e.VarU64(0); e.U32le(7); e.Raw(skin.b); e.U8(0); e.U8(0); e.U8(0); e.U32le(0xFF00FF00u); return e.b;
        };
        Out list; list.Raw(Header(FreeCam::PlayerList)); list.VarU64(4);
        list.VarU64(0); list.U8(1); list.Raw(std::string(16, 'r'));        // a removal: UUID only
        list.Raw(entry('a', 5, "Other")); const std::string mine = entry('b', -3, "Me"); list.Raw(mine); list.Raw(entry('c', 9, "Third"));
        // 2026-11-30: by name (Hive lists players under ids other than StartGame's): the Login's name finds it.
        {
            const std::string login = std::string("\x01junk eyJhbGciOiJFUzM4NCJ9.") + "eyJleHRyYURhdGEiOnsiZGlzcGxheU5hbWUiOiJTaG93biIsIlhVSUQiOiIxIn19" + ".sig eyJhbGciOiJFUzM4NCJ9." + "eyJUaGlyZFBhcnR5TmFtZSI6IlJlY29yZGVyIiwieCI6MX0" + ".sig";
            assert(FreeCam::LoginName(login) == "Shown" || FreeCam::LoginName(login) == "Recorder");
            assert(FreeCam::LoginName(std::string("eyJhbGciOiJFUzM4NCJ9.") + "eyJleHRyYURhdGEiOnsiZGlzcGxheU5hbWUiOiJTaG93biIsIlhVSUQiOiIxIn19" + ".x") == "Shown");
            assert(FreeCam::LoginName("no tokens") == "");
            FreeCam::Player byName;
            assert(FreeCam::FindPlayer(list.b, 999, byName, "Me") && byName.name == "Me" && byName.uuid == std::string(16, 'b'));
            assert(!FreeCam::FindPlayer(list.b, 999, byName = {}, "Nobody") && byName.record.empty());
        }
        FreeCam::Player found;
        assert(FreeCam::FindPlayer(list.b, -3, found) && found.name == "Me" && found.record == mine && found.uuid == std::string(16, 'b'));
        assert(!FreeCam::FindPlayer(list.b, 4, found) || found.name == "Me");
        const std::string again = FreeCam::ReplayedPlayerList(found);
        FreeCam::Player renamed;
        assert(FreeCam::FindPlayer(again, -3, renamed) && renamed.uuid != found.uuid && renamed.uuid.substr(0, 15) == found.uuid.substr(0, 15));
        // 2026-12-30 author report: the recorded player wore a default skin. Its own world had marked the skin as not trusted, and
        // the game's "Only Allow Trusted Skins" replaces such a skin on everybody but yourself.
        {
            Out doubted; doubted.Raw(skin.b.substr(0, skin.b.size() - 6)); doubted.VarU64(5); doubted.Raw("false"); doubted.VarU64(3); doubted.Raw("sum");
            Out e; e.VarU64(1); e.U8(0); e.Raw(std::string(16, 'b')); e.VarU64(FreeCam::ZigZag(-3)); e.VarU64(2); e.Raw("Me"); e.VarU64(0); e.VarU64(0); e.U32le(7);
            const std::string head = e.b;
            e.Raw(doubted.b); e.U8(0); e.U8(0); e.U8(0); e.U32le(5);
            Out own; own.Raw(Header(FreeCam::PlayerList)); own.VarU64(1); own.Raw(e.b);
            FreeCam::Player me; assert(FreeCam::FindPlayer(own.b, -3, me));
            const std::string shown = FreeCam::ReplayedPlayerList(me);
            assert(shown.find("false") == std::string::npos && shown.find("true") != std::string::npos && shown.find("sum") != std::string::npos);
            FreeCam::Player back; assert(FreeCam::FindPlayer(shown, -3, back) && back.record.size() == me.record.size() - 1);
            // a skin changed while recording is put on the recorded player too
            Out change; change.Raw(Header(FreeCam::PlayerSkin)); change.Raw(std::string(16, 'b')); change.Raw(doubted.b); change.VarU64(3); change.Raw("new"); change.VarU64(0);
            const std::string worn = FreeCam::ReplayedPlayerSkin(change.b, me);
            assert(worn.size() == change.b.size() - 1 && worn.find(FreeCam::ReplayedUuid(me.uuid)) == Header(FreeCam::PlayerSkin).size() && worn.find("false") == std::string::npos);
            assert(worn.substr(worn.size() - 5) == std::string("\3new\0", 5));
            FreeCam::Player other = me; other.uuid = std::string(16, 'q');
            assert(FreeCam::ReplayedPlayerSkin(change.b, other).empty() && FreeCam::ReplayedPlayerSkin(change.b.substr(0, 60), me).empty());
        }
        // StartGame for the viewer: own ids, spectator, the rest untouched
        Out sg; sg.Raw(Header(Id::StartGame)); sg.VarU64(FreeCam::ZigZag(-3)); sg.VarU64(7); sg.VarU64(FreeCam::ZigZag(1)); sg.F32le(1); sg.F32le(2); sg.F32le(3); sg.F32le(0); sg.F32le(90); sg.Raw("REST");
        FreeCam::Start before; assert(FreeCam::ReadStart(sg.b, before) && before.uniqueId == -3 && before.runtimeId == 7 && before.gameMode == 1);
        const std::string viewer = FreeCam::ViewerStartGame(sg.b);
        FreeCam::Start after; assert(FreeCam::ReadStart(viewer, after) && after.uniqueId == FreeCam::ViewerUniqueId &&
                                     after.runtimeId == FreeCam::ViewerRuntimeId && after.gameMode == FreeCam::Spectator && after.y == 2);
        assert(viewer.substr(viewer.size() - 4) == "REST");
    }
    // ResourcePackClientResponse status: the one-byte form before 1.26.40, the varint + name form after.
    {
        assert(PackResponseStatus(In(std::string("\x03\x00\x00", 3))) == PackStatus::HaveAllPacks);
        assert(PackResponseStatus(In(std::string("\x04\x00\x00", 3))) == PackStatus::Completed);
        Out have; have.VarU64(2); have.VarU64(19); have.Raw("downloadingfinished");
        assert(PackResponseStatus(In(have.b)) == PackStatus::HaveAllPacks);
        Out done; done.VarU64(3); done.VarU64(25); done.Raw("resourcepackstackfinished");
        assert(PackResponseStatus(In(done.b)) == PackStatus::Completed);
        Out send; send.VarU64(1); send.VarU64(11); send.Raw("downloading"); send.U16le(0);
        assert(PackResponseStatus(In(send.b)) == PackStatus::SendPacks);
        assert(PackResponseStatus(In(std::string())) == 0);
        // the recorded NetworkSettings with the compression threshold raised and no algorithm, everything else kept
        Out ns; ns.Raw(Header(Id::NetworkSettings)); ns.U16le(1); ns.U16le(0); ns.U8(0); ns.U8(0); ns.F32le(0.f);
        const std::string patched = UncompressedSettings(ns.b);
        In p(patched); p.VarU64(); assert(p.U16le() == 0xFFFF && p.U16le() == 0xFFFF && patched.size() == ns.b.size() && patched.substr(6) == ns.b.substr(6));
    }
    // Varints, ACK ranges and frames survive a round trip.
    {
        Out o; o.VarU64(300); o.VarU64(193);
        In in(o.b); assert(in.VarU64() == 300 && in.VarU64() == 193 && in.Left() == 0);
        const std::string ack = AckPacket(0xC0, {5, 3, 4, 9, 4});
        In a(ack); a.U8(); const auto seqs = ReadAck(a);
        assert((seqs == std::vector<uint32_t>{3, 4, 5, 9}));
        Frame f; f.reliability = 3; f.reliableIndex = 7; f.orderIndex = 2; f.split = true; f.splitCount = 3; f.splitId = 4; f.splitIndex = 1; f.body = "hello";
        Out fo; PutFrame(fo, f); In fi(fo.b); std::vector<Frame> back;
        assert(ReadFrames(fi, back) && back.size() == 1 && back[0].body == "hello" && back[0].reliableIndex == 7 && back[0].splitIndex == 1 && back[0].splitCount == 3);
    }

    // A recording: setup packets, StartGame (runtime id 7), a chunk, the mark, then movement and a chat line.
    const char* path = "/tmp/myclient-replay-server-test.mcrec";
    const std::string settings = Packet(Id::NetworkSettings, std::string("\x00\x01\x00\x00\x00\x00\x00\x00\x00\x00", 10));
    const std::string info = Packet(Id::PacksInfo, "INFO"), stack = Packet(Id::PackStack, "STACK");
    Out sg; sg.VarU64(14); sg.VarU64(7); sg.Raw("rest-of-startgame");
    const std::string startGame = Packet(Id::StartGame, sg.b);
    const std::string chunk = Packet(58, std::string(20000, 'c'));
    Out pai; pai.F32le(10.f); pai.F32le(90.f); pai.F32le(1.5f); pai.F32le(65.62f); pai.F32le(-3.f); pai.F32le(0); pai.F32le(0); pai.F32le(91.f); pai.Raw("more");
    const std::string authInput = Packet(Id::PlayerAuthInput, pai.b);
    const std::string text = Packet(9, "chat");
    // The recorded player's own swing, held item and sound (sent by the client; a server never sends them back to it).
    const std::string swing = Packet(FreeCam::Animate, std::string("\x02\x07", 2)), held = Packet(FreeCam::MobEquipment, "\x07item");
    const std::string sound = Packet(FreeCam::LevelSoundEvent, "sound"), chatSent = Packet(9, "mine");
    {
        MyClientReplay::Writer w;
        assert(w.Open(path, 1700000000000ull, 0, "26.51.1"));
        assert(w.Append(settings.data(), settings.size(), 0));
        assert(w.Append(PlayStatus(0).data(), PlayStatus(0).size(), 5));
        assert(w.Append(info.data(), info.size(), 10));
        assert(w.Append(stack.data(), stack.size(), 20));
        assert(w.Append(startGame.data(), startGame.size(), 100));
        assert(w.Append(chunk.data(), chunk.size(), 5000));
        assert(w.Append(PlayStatus(3).data(), PlayStatus(3).size(), 6000));
        MyClientReplay::Writer::Cut earlier;   // a recording saved before in the same session: skipped in playback
        assert(w.Mark(30000) && w.CutPoint(earlier) && w.Unmark());
        assert(w.Mark(60000));
        assert(w.Append(authInput.data(), authInput.size(), 60500, true));
        assert(w.Append(swing.data(), swing.size(), 61900, true));
        assert(w.Append(held.data(), held.size(), 61900, true));
        assert(w.Append(sound.data(), sound.size(), 61900, true));
        assert(w.Append(chatSent.data(), chatSent.size(), 61900, true));   // other client packets stay out
        assert(w.Append(text.data(), text.size(), 62000));
        w.Close();
    }

    {
        // 2026-11-30: a recording without its player's PlayerList entry (Hive: listed under other ids) still gets the
        // free camera: the viewer starts as a spectator that may fly, and no recorded player is added.
        Session f;
        assert(f.Open(std::fopen(path, "rb")) && !f.Rec().HasSelf() && f.FreeCamera());
    }
    Session s;
    s.port = 19150;
    s.SetFreeCamera(false);   // this part checks playback from the recorded player's eyes
    assert(s.Open(std::fopen(path, "rb")));
    assert(s.Rec().hasMark && s.Rec().markMs == 60000 && s.Rec().LengthMs() == 2000 && s.Rec().runtimeId == 7);
    assert(s.Rec().packsInfo == info && s.Rec().packStack == stack && s.Rec().networkSettings == settings);

    Client c{s, 1000, 0, 0, 0, {}, {}, {}, false};
    // Offline handshake.
    { Out o; o.U8(Msg::UnconnectedPing); o.U64be(1); PutMagic(o); o.U64be(2); c.Datagram(o.b); }
    assert(c.messages.size() == 1 && static_cast<uint8_t>(c.messages[0][0]) == Msg::UnconnectedPong && c.messages[0].find("OriginX Replay") != std::string::npos);
    { Out o; o.U8(Msg::OpenRequest1); PutMagic(o); o.U8(11); o.Raw(std::string(1300, '\0')); c.Datagram(o.b); }
    assert(static_cast<uint8_t>(c.messages.back()[0]) == Msg::OpenReply1);
    { In r(c.messages.back()); r.U8(); r.Skip(16); r.U64be(); r.U8(); assert(r.U16be() == 1300 + 1 + 16 + 1 + 28); }
    { Out o; o.U8(Msg::OpenRequest2); PutMagic(o); PutAddress(o, 0x7f000001, 19150); o.U16be(1200); o.U64be(2); c.Datagram(o.b); }
    assert(static_cast<uint8_t>(c.messages.back()[0]) == Msg::OpenReply2 && s.GetState() == State::Connecting);
    // Connected handshake.
    { Out o; o.U8(Msg::ConnectionRequest); o.U64be(2); o.U64be(1234); o.U8(0); c.Send(o.b); }
    c.Pump(1);
    assert(static_cast<uint8_t>(c.messages.back()[0]) == Msg::ConnectionAccepted);
    { Out o; o.U8(Msg::NewIncoming); c.Send(o.b); }
    assert(s.GetState() == State::Settings);
    { Out o; o.U8(Msg::ConnectedPing); o.U64be(77); c.Send(o.b); c.Pump(1); }
    assert(static_cast<uint8_t>(c.messages.back()[0]) == Msg::ConnectedPong);
    // Game handshake: settings, login (split, compressed = unreadable), packs.
    c.Send(Batch({Packet(Id::RequestNetworkSettings, std::string("\x00\x00\x03\x20", 4))}, false));
    c.Pump(1);
    assert(s.GetState() == State::Login && c.Games().back() == UncompressedSettings(settings));   // threshold 65535: answers come uncompressed
    const std::string me = [] { Out o; o.VarU64(FreeCam::ViewerRuntimeId); return o.b; }();   // the viewer is the recorded player
    std::string login = "\xfe\x00" + std::string(5000, 'L');   // zlib-compressed batch
    c.SendSplit(login, 1000);
    c.Pump(1);
    assert(s.GetState() == State::Packs);
    { auto g = c.Games(); assert(g.size() == 3 && g[1] == PlayStatus(0) && g[2] == info); }
    c.Send(Batch({Packet(Id::PackResponse, std::string("\x03\x00\x00", 3))}, true));
    c.Pump(1);
    assert(s.GetState() == State::Stack && c.Games().back() == stack);
    c.Send(Batch({Packet(Id::PackResponse, std::string("\x04\x00\x00", 3))}, true));
    c.dropNext = true;   // one datagram of the burst gets lost: it must come again
    c.Pump(1);
    assert(s.GetState() == State::Playing);
    c.Pump(450);   // past the 400 ms resend time, before the movement at +500 ms
    {
        // Before the mark: everything at once, without the recorded setup packets.
        auto g = c.Games();
        FreeCam::Start own; assert(FreeCam::ReadStart(startGame, own) || own.runtimeId == 7);
        assert(g.size() == 7 && g[4] == FreeCam::ViewerStartGame(startGame, nullptr, s.Rec().start.gameMode) && g[5] == chunk && g[6] == PlayStatus(3));
    }
    // The game is still loading the world (2026-12-01, user report: the recording ran on while Replay connected):
    // the clock waits for SetLocalPlayerAsInitialized (113), the game's own "I am in the world".
    assert(s.PositionMs() == 0);
    c.Send(Batch({Packet(113, std::string("\x07", 1))}, true));
    c.Pump(450);
    assert(c.Games().size() == 7);
    assert(s.PositionMs() == 450);
    // After the mark: the movement at +500 ms, the chat line at +2000 ms.
    c.Pump(500);
    {
        auto g = c.Games();
        assert(g.size() == 8 && GameId(g[7]) == Id::MovePlayer);
        In m = Body(g[7]);
        assert(m.VarU64() == FreeCam::ViewerRuntimeId);
        const float x = m.F32le(), y = m.F32le(), z = m.F32le(), pitch = m.F32le(), yaw = m.F32le(), head = m.F32le();
        assert(x == 1.5f && std::fabs(y - 65.62f) < 1e-4 && z == -3.f && pitch == 10.f && yaw == 90.f && head == 91.f);
        assert(m.U8() == 2);
    }
    // The viewer's own input, as the game sends it (PlayerAuthInput: pitch, yaw, x, y, z, move x/z, head yaw).
    const auto viewerInput = [&](float pitch, float yaw, float x, float y, float z) {
        Out o; o.F32le(pitch); o.F32le(yaw); o.F32le(x); o.F32le(y); o.F32le(z); o.F32le(0); o.F32le(0); o.F32le(yaw); o.Raw("more");
        c.Send(Batch({Packet(Id::PlayerAuthInput, o.b)}, true));
        c.Pump(1);
    };
    const auto heldBack = [&](size_t at) {   // a MovePlayer back to the last recorded pose
        auto g = c.Games();
        if (g.size() <= at || GameId(g[at]) != Id::MovePlayer) return false;
        In m = Body(g[at]);
        if (m.VarU64() != FreeCam::ViewerRuntimeId) return false;
        const float x = m.F32le(), y = m.F32le(), z = m.F32le(), pitch = m.F32le(), yaw = m.F32le();
        return x == 1.5f && std::fabs(y - 65.62f) < 1e-4 && z == -3.f && pitch == 10.f && yaw == 90.f;
    };
    viewerInput(10.f, 90.f, 4.f, 65.62f, -3.f);   // playing: the next recorded movement does the job, nothing extra
    assert(c.Games().size() == 8);
    s.SetPaused(true);
    c.Pump(5000);
    assert(c.Games().size() == 8);   // paused: nothing more
    viewerInput(10.f, 90.f, 4.f, 65.62f, -3.f);   // paused, the viewer walked: put back
    assert(c.Games().size() == 9 && heldBack(8));
    viewerInput(10.f, 90.f, 1.5f, 65.62f, -3.f);  // back where it was: nothing
    assert(c.Games().size() == 9);
    viewerInput(40.f, 90.f, 1.5f, 65.62f, -3.f);  // looked around: put back too
    assert(c.Games().size() == 10 && heldBack(9));
    // Export steps the paused clock by one frame at a time: the records due go out, the clock stays paused.
    {
        const uint64_t before = s.PositionMs();
        const size_t games = c.Games().size();
        s.Step(500.0);
        c.Pump(1);
        assert(s.PositionMs() == before + 500 && s.Paused() && c.Games().size() == games);   // the chat line (at 2000) is not due yet
        s.Step(-5.0);   // never backwards
        c.Pump(1);
        assert(s.PositionMs() == before + 500);
        s.SetPaused(false);
        s.Step(100.0);  // only while paused
        s.SetPaused(true);
        c.Pump(0);
        assert(s.PositionMs() == before + 500);
    }
    s.SetPaused(false);
    s.SetSpeed(2.f);
    c.Pump(800);                     // 800 ms at x2 passes the chat line
    {
        auto g = c.Games();
        assert(g.size() == 14 && g[10] == Packet(FreeCam::Animate, "\x02" + me) && g[11] == Packet(FreeCam::MobEquipment, me + "item") && g[12] == sound && g[13] == text);
    }
    c.Pump(10);
    assert(s.GetState() == State::Finished && s.PositionMs() == 2000);
    viewerInput(10.f, 90.f, 1.5f, 70.f, -3.f);    // after the end the viewer cannot walk off either
    assert(c.Games().size() == 15 && heldBack(14));
    s.Stop(c.now);
    assert(s.GetState() == State::Closed);

    // A recording copied from a session that went on (version 4): an earlier, already saved mark (FormerMark) is
    // skipped; playback starts at the recording's own mark.
    {
        MyClientReplay::Writer w;
        assert(w.Open(path, 1700000000000ull, 0, "26.51.1"));
        for (const std::string* p : {&settings, &info, &stack, &startGame}) assert(w.Append(p->data(), p->size(), 10));
        assert(w.Mark(1000) && w.Append(text.data(), text.size(), 1500));
        MyClientReplay::Writer::Cut cut;
        assert(w.CutPoint(cut) && w.Unmark());
        assert(w.Mark(3000) && w.Append(text.data(), text.size(), 3500));
        w.Close();
        Session again;
        assert(again.Open(std::fopen(path, "rb")) && again.Rec().markMs == 3000 && again.Rec().LengthMs() == 500);
    }

    // First person, smooth view: the first pose straight away, the next one reached in steps over the time between
    // the two (about every 8 ms), a teleport (more than 8 blocks) straight away again.
    {
        const auto pose = [&](float x) {
            Out o; o.F32le(0); o.F32le(350.f + x); o.F32le(x); o.F32le(65.f); o.F32le(0); o.F32le(0); o.F32le(0); o.F32le(350.f + x); o.Raw("more");
            return Packet(Id::PlayerAuthInput, o.b);
        };
        {
            MyClientReplay::Writer w;
            assert(w.Open(path, 1700000000000ull, 0, "26.51.1"));
            for (const std::string* p : {&settings, &info, &stack, &startGame}) assert(w.Append(p->data(), p->size(), 10));
            assert(w.Append(PlayStatus(3).data(), PlayStatus(3).size(), 20));
            assert(w.Mark(1000));
            const std::string a = pose(0), b = pose(1), c = pose(40);
            assert(w.Append(a.data(), a.size(), 1100, true) && w.Append(b.data(), b.size(), 1150, true) && w.Append(c.data(), c.size(), 1300, true));
            assert(w.Append(text.data(), text.size(), 1400));
            w.Close();
        }
        Session t;
        t.port = 19151;
        t.SetFreeCamera(false);
        assert(t.Open(std::fopen(path, "rb")));
        Client d{t, 1000, 0, 0, 0, {}, {}, {}, false};
        { Out o; o.U8(Msg::OpenRequest1); PutMagic(o); o.U8(11); o.Raw(std::string(1300, '\0')); d.Datagram(o.b); }
        { Out o; o.U8(Msg::OpenRequest2); PutMagic(o); PutAddress(o, 0x7f000001, 19151); o.U16be(1200); o.U64be(2); d.Datagram(o.b); }
        { Out o; o.U8(Msg::ConnectionRequest); o.U64be(2); o.U64be(1234); o.U8(0); d.Send(o.b); }
        d.Pump(1);
        { Out o; o.U8(Msg::NewIncoming); d.Send(o.b); }
        d.Send(Batch({Packet(Id::RequestNetworkSettings, std::string("\x00\x00\x03\x20", 4))}, false));
        d.Pump(1);
        d.SendSplit("\xfe\x00" + std::string(5000, 'L'), 1000);
        d.Pump(1);
        d.Send(Batch({Packet(Id::PackResponse, std::string("\x03\x00\x00", 3))}, true));
        d.Pump(1);
        d.Send(Batch({Packet(Id::PackResponse, std::string("\x04\x00\x00", 3))}, true));
        d.Pump(1);
        assert(t.GetState() == State::Playing);
        d.Send(Batch({Packet(113, std::string("\x07", 1))}, true));   // the game is in the world
        const auto moves = [&] {   // the x of every MovePlayer so far
            std::vector<float> xs;
            for (const auto& g : d.Games()) if (GameId(g) == Id::MovePlayer) { In m = Body(g); m.VarU64(); xs.push_back(m.F32le()); }
            return xs;
        };
        d.Pump(100);   // the first pose: straight there
        assert(moves().size() == 1 && moves()[0] == 0.f);
        for (int i = 0; i < 20; i++) d.Pump(5);   // the second pose (+150 ms) is reached over 50 ms, in steps
        std::vector<float> xs = moves();
        assert(xs.size() >= 4 && xs[1] > 0.f && xs[1] < 1.f && xs.back() == 1.f);
        for (size_t i = 1; i < xs.size(); i++) assert(xs[i] > xs[i - 1]);
        d.Pump(150);   // the third pose is 39 blocks away (a teleport): straight there, no steps in between
        xs = moves();
        assert(xs.back() == 40.f && xs[xs.size() - 2] == 1.f);
    }

    // The pre-mark fast-forward must bound batches of replayed outbound packets too.
    {
        MyClientReplay::Writer w;
        assert(w.Open(path, 0, 0, "26.51.1"));
        for (const auto& packet : {info, stack, startGame}) assert(w.Append(packet.data(), packet.size(), 0));
        const std::string outbound = Packet(FreeCam::Animate, std::string(1024, 'a'));
        for (unsigned i = 0; i < 600; ++i) assert(w.Append(outbound.data(), outbound.size(), i + 1, true));
        assert(w.Mark(1000)); w.Close();
        Session t; t.SetFreeCamera(false); assert(t.Open(std::fopen(path, "rb")));   // own swings are sent in first person
        Client d{t, 1000, 0, 0, 0, {}, {}, {}, false};
        { Out o; o.U8(Msg::OpenRequest1); PutMagic(o); o.U8(11); o.Raw(std::string(1300, '\0')); d.Datagram(o.b); }
        { Out o; o.U8(Msg::OpenRequest2); PutMagic(o); PutAddress(o, 0x7f000001, 19151); o.U16be(1200); o.U64be(2); d.Datagram(o.b); }
        { Out o; o.U8(Msg::ConnectionRequest); o.U64be(2); o.U64be(1234); o.U8(0); d.Send(o.b); }
        d.Pump(1);
        { Out o; o.U8(Msg::NewIncoming); d.Send(o.b); }
        d.Send(Batch({Packet(Id::RequestNetworkSettings, "settings")}, false)); d.Pump(1);
        d.Send(Batch({Packet(Id::Login, "login")}, true)); d.Pump(1);
        d.Send(Batch({Packet(Id::PackResponse, std::string("\x03\x00\x00", 3))}, true)); d.Pump(1);
        d.Send(Batch({Packet(Id::PackResponse, std::string("\x04\x00\x00", 3))}, true));
        for (int i = 0; i < 30; ++i) d.Pump(1);
        unsigned swings = 0;
        for (const auto& message : d.messages) {
            std::vector<std::string> packets;
            if (ReadBatch(message, true, packets))
                for (const auto& packet : packets) if (GameId(packet) == FreeCam::Animate) ++swings;
        }
        assert(swings == 600);
        for (const auto& message : d.messages) if (!message.empty() && static_cast<uint8_t>(message[0]) == Msg::Game)
            assert(message.size() < (270u << 10)); // threshold plus one source packet and batch framing
    }

    // Diagnostics (2026-12-08: a BDS recording ended in the game's "Block" error): what the game sent back and how
    // the connection ended, for hud-replay.log.
    {
        MyClientReplay::Writer w;
        assert(w.Open(path, 0, 0, "26.62.1"));
        for (const auto& packet : {settings, info, stack, startGame}) assert(w.Append(packet.data(), packet.size(), 0));
        assert(w.Append(PlayStatus(3).data(), PlayStatus(3).size(), 1));
        assert(w.Mark(1000)); w.Close();
        Session t; assert(t.Open(std::fopen(path, "rb")));
        assert(t.Diagnostics().find("not joined") != std::string::npos);
        Client d{t, 1000, 0, 0, 0, {}, {}, {}, false};
        { Out o; o.U8(Msg::OpenRequest2); PutMagic(o); PutAddress(o, 0x7f000001, 19151); o.U16be(1200); o.U64be(2); d.Datagram(o.b); }
        { Out o; o.U8(Msg::ConnectionRequest); o.U64be(2); o.U64be(1234); o.U8(0); d.Send(o.b); }
        { Out o; o.U8(Msg::NewIncoming); d.Send(o.b); }
        d.Send(Batch({Packet(Id::RequestNetworkSettings, "settings")}, false)); d.Pump(1);
        d.Send(Batch({Packet(Id::Login, "login")}, true)); d.Pump(1);
        d.Send(Batch({Packet(Id::PackResponse, std::string("\x03\x00\x00", 3))}, true)); d.Pump(1);
        d.Send(Batch({Packet(Id::PackResponse, std::string("\x04\x00\x00", 3))}, true)); d.Pump(1);
        d.Pump(100);
        // ClientCacheBlobStatus: 2 misses, then 1 hit (each an 8-byte blob id); a SubChunkRequest; the game's own
        // Disconnect with its reason; then the RakNet goodbye.
        Out blobs; blobs.VarU64(2); blobs.Raw(std::string(16, 'm')); blobs.VarU64(1); blobs.Raw(std::string(8, 'h'));
        d.Send(Batch({Packet(135, blobs.b), Packet(175, "request")}, true));
        Out refuse; refuse.VarU64(0); refuse.VarU64(4); refuse.VarU64(24); refuse.VarU64(8); refuse.Raw("bad\nname");   // zigzag: severity 2, packet 12
        d.Send(Batch({Packet(156, refuse.b)}, true));
        Out bye; bye.VarU64(0); bye.U8(0); bye.VarU64(23); bye.Raw("disconnectionScreen.bad"); bye.VarU64(0);
        d.Send(Batch({Packet(Id::Disconnect, bye.b)}, true));
        d.Pump(250);
        { Out o; o.U8(Msg::Disconnect); d.Send(o.b); }
        assert(t.GetState() == State::Closed);
        const std::string text = t.Diagnostics();
        assert(text.find("blob misses 2, hits 1") != std::string::npos);
        assert(text.find("the game could not read packet 12 (type 0, severity 2: bad name)") != std::string::npos);
        assert(text.find("135x1") != std::string::npos && text.find("175x1") != std::string::npos);
        assert(text.find("disconnectionScreen.bad") != std::string::npos);
        assert(text.find("the game closed the connection 0.3 s after the world data started") != std::string::npos);
        assert(text.find("reached Finished") != std::string::npos);   // the short recording was played to its end
        assert(text.find("last sent to the game: ") != std::string::npos && text.find(" 11 ") != std::string::npos);   // StartGame went out
    }

    // 2026-12-30 author report: the replay opened, but without any ground. The game asks for a chunk's blocks (SubChunkRequest).
    {
        const auto zig = [](Out& o, int v) { o.VarU64((static_cast<uint32_t>(v) << 1) ^ static_cast<uint32_t>(v >> 31)); };
        const auto chunk = [&](int x, int z) { Out o; o.VarU64(58); zig(o, x); zig(o, z); zig(o, 0); o.VarU64(0); return o.b; };
        const auto entry = [](Out& o, int dx, int dy, int dz, const std::string& blocks, bool heights) {
            o.U8(dx); o.U8(dy); o.U8(dz); o.U8(1); o.U8(1); o.VarU64(blocks.size()); o.Raw(blocks);
            o.U8(heights ? 1 : 0); o.U8(heights ? 1 : 0);
            if (heights) for (int i = 0; i < 16; ++i) { o.VarU64(16); o.Raw(std::string(16, '\4')); }
            o.U8(4); o.U8(0); o.U8(0);
        };
        const auto sub = [&](int ox, int oy, int oz, std::vector<std::pair<std::string, std::string>> list) {   // offsets, blocks
            Out o; o.VarU64(174); o.U8(0); zig(o, 0); o.U32le(ox); o.U32le(oy); o.U32le(oz); o.VarU64(list.size());
            for (auto& [at, blocks] : list) entry(o, at[0], at[1], at[2], blocks, blocks.size() > 3);
            return o.b;
        };
        const auto ask = [&](int ox, int oy, int oz, const std::string& offsets) {
            Out o; o.VarU64(175); zig(o, 0); o.VarU64(offsets.size() / 3); o.Raw(offsets); o.U32le(ox); o.U32le(oy); o.U32le(oz); return o.b;
        };
        const auto update = [&](int x, int y, int z, int block, int layer) { Out o; o.VarU64(21); zig(o, x); zig(o, y); zig(o, z); o.VarU64(block); o.VarU64(3); o.VarU64(layer); return o.b; };
        const std::string at1("\1\xfc\0", 3), at2("\2\xfc\0", 3), at3("\3\xfc\0", 3);
        {   // the parts on their own
            ReplayChunks c;
            c.Record(58, chunk(1, 0)); c.Record(174, sub(0, 0, 0, {{at1, "stone"}, {at2, "air"}}));
            assert(c.Pieces() == 2);
            auto a = c.Answer(ask(-1, 0, 0, std::string("\2\xfc\0\3\xfc\0\4\xfc\0", 9)));   // the same places seen from another origin; the third is not known
            assert(a.size() == 1 && a[0].find("stone") != std::string::npos && a[0].find("air") != std::string::npos);
            assert(c.asked == 3 && c.given == 2 && c.unknown == 1);
            c.Record(21, update(17, -60, 5, 77, 0)); c.Record(21, update(17, -60, 5, 78, 0)); c.Record(21, update(500, -60, 5, 9, 0));
            a = c.Answer(ask(0, 0, 0, at1));
            assert(a.size() == 2 && a[1] == update(17, -60, 5, 78, 0));   // the last change only, and only this piece's
            Out many; many.VarU64(172); zig(many, 16); zig(many, -64); zig(many, 0); many.VarU64(1);
            zig(many, 18); zig(many, -61); zig(many, 2); many.VarU64(300); many.VarU64(3); many.VarU64(1); many.VarU64(0); many.VarU64(0);
            c.Record(172, many.b);
            a = c.Answer(ask(0, 0, 0, at1));
            assert(a.size() == 3 && a[1] == update(17, -60, 5, 78, 0) && a[2] == update(18, -61, 2, 300, 0));
            c.Record(174, sub(0, 0, 0, {{at1, "granite"}}));   // recorded again: the changes are in it
            a = c.Answer(ask(0, 0, 0, at1));
            assert(a.size() == 1 && a[0].find("granite") != std::string::npos && a[0] == sub(0, 0, 0, {{at1, "granite"}}));
            std::string cut = sub(0, 0, 0, {{at3, "broken"}}); cut.pop_back();
            c.Record(174, cut); c.Record(174, sub(0, 0, 0, {{at3, "longer"}}) + "x"); assert(c.Pieces() == 2);   // another layout: left alone
            assert(c.Answer("").empty() && c.Answer(ask(0, 0, 0, at3)).empty() && c.Answer(std::string("\xaf\x01\0\xff\xff\xff\xff\x0f", 8)).empty());
            c.Clear(); assert(c.Pieces() == 0 && c.Answer(ask(0, 0, 0, at1)).empty());
        }
        const char* p2 = "replay_ground.mcrec";
        MyClientReplay::Writer w2; assert(w2.Open(p2, 1, 0, "t"));
        for (const auto& packet : {settings, info, stack, startGame, PlayStatus(3), chunk(1, 0), sub(0, 0, 0, {{at1, "bedrock"}}), update(16, -64, 0, 5, 0)}) assert(w2.Append(packet.data(), packet.size(), 1));
        assert(w2.Mark(10)); { const auto late = sub(0, 0, 0, {{at2, "lava"}}); assert(w2.Append(late.data(), late.size(), 60000)); } w2.Close();
        Session t; assert(t.Open(std::fopen(p2, "rb")));
        Client d{t, 1000, 0, 0, 0, {}, {}, {}, false};
        { Out o; o.U8(Msg::OpenRequest2); PutMagic(o); PutAddress(o, 0x7f000001, 19151); o.U16be(1200); o.U64be(2); d.Datagram(o.b); }
        { Out o; o.U8(Msg::ConnectionRequest); o.U64be(2); o.U64be(1234); o.U8(0); d.Send(o.b); }
        { Out o; o.U8(Msg::NewIncoming); d.Send(o.b); }
        d.Send(Batch({Packet(Id::RequestNetworkSettings, "settings")}, false)); d.Pump(1);
        d.Send(Batch({Packet(Id::Login, std::string(130, 'l'))}, false)); d.Pump(1);
        d.Send(Batch({Packet(Id::PackResponse, std::string("\x03\x00\x00", 3))}, false)); d.Pump(1);
        d.Send(Batch({Packet(Id::PackResponse, std::string("\x04\x00\x00", 3))}, false)); d.Pump(1);
        d.Pump(100);
        d.messages.clear();
        d.Send(Batch({ask(0, 0, 0, at1 + at2)}, false)); d.Pump(5);   // asked again, long after the recorded answer went by
        std::vector<std::string> sent;
        for (const auto& m : d.messages) { std::vector<std::string> packets; if (!m.empty() && static_cast<uint8_t>(m[0]) == Msg::Game && ReadBatch(m, false, packets)) sent.insert(sent.end(), packets.begin(), packets.end()); }
        assert(std::find(sent.begin(), sent.end(), sub(0, 0, 0, {{at1, "bedrock"}})) != sent.end());
        assert(std::find(sent.begin(), sent.end(), update(16, -64, 0, 5, 0)) != sent.end());
        assert(t.Diagnostics().find("ground: asked for 2, given 1, not recorded yet 1") != std::string::npos);
        std::remove(p2);
    }

    // 2026-12-30 author report: "Block" (BadPacket) on 26.51. Told that there is no compression (0xFFFF), the game switches
    // its compression layer off: its batches have no compression byte, and it takes one in ours for a packet's length.
    {
        Session t; assert(t.Open(std::fopen(path, "rb")));
        Client d{t, 1000, 0, 0, 0, {}, {}, {}, false};
        { Out o; o.U8(Msg::OpenRequest2); PutMagic(o); PutAddress(o, 0x7f000001, 19151); o.U16be(1200); o.U64be(2); d.Datagram(o.b); }
        { Out o; o.U8(Msg::ConnectionRequest); o.U64be(2); o.U64be(1234); o.U8(0); d.Send(o.b); }
        { Out o; o.U8(Msg::NewIncoming); d.Send(o.b); }
        d.Send(Batch({Packet(Id::RequestNetworkSettings, "settings")}, false)); d.Pump(1);
        d.messages.clear();
        d.Send(Batch({Packet(Id::Login, std::string(130, 'l'))}, false)); d.Pump(1);
        const auto got = [&](uint32_t id) {
            for (const auto& m : d.messages) {
                std::vector<std::string> packets;
                if (!m.empty() && static_cast<uint8_t>(m[0]) == Msg::Game && ReadBatch(m, false, packets))
                    for (const auto& p : packets) if (GameId(p) == id) return true;
            }
            return false;
        };
        assert(got(Id::PlayStatus) && got(Id::PacksInfo));
        d.Send(Batch({Packet(Id::PackResponse, std::string("\x03\x00\x00", 3))}, false)); d.Pump(1);
        assert(got(Id::PackStack));
        d.Send(Batch({Packet(Id::PackResponse, std::string("\x04\x00\x00", 3))}, false)); d.Pump(1);
        d.Pump(100);
        assert(t.GetState() >= State::Playing && t.GetState() != State::Closed && got(Id::StartGame));
        assert(t.Diagnostics().find("unreadable batches 0") != std::string::npos);
    }

    // 2026-12-09 author report (test213): after the game's Terracotta error the bar stayed on "Joining..." and no
    // "Replay ended" line came even after 30 s. A game that goes quiet while still connecting ends the playback too.
    {
        Session t; assert(t.Open(std::fopen(path, "rb")));
        Client d{t, 1000, 0, 0, 0, {}, {}, {}, false};
        { Out o; o.U8(Msg::OpenRequest2); PutMagic(o); PutAddress(o, 0x7f000001, 19151); o.U16be(1200); o.U64be(2); d.Datagram(o.b); }
        assert(t.GetState() == State::Connecting);
        d.Pump(14000);
        assert(t.GetState() == State::Connecting);
        d.Pump(2000);
        assert(t.GetState() == State::Closed);
        const std::string text = t.Diagnostics();
        assert(text.find("reached Connecting") != std::string::npos);
        assert(text.find("nothing from the game for 15 s") != std::string::npos);
    }

    // 2026-12-09 (test214): "not joined (the game never connected)" although the game was asked to join 127.0.0.1:19150.
    // The line now says what the game did send before the connection: pings, open requests (RakNet protocol, size),
    // and what could not be sent back or was ignored.
    {
        Session t; assert(t.Open(std::fopen(path, "rb")));
        Client d{t, 1000, 0, 0, 0, {}, {}, {}, false};
        { Out o; o.U8(Msg::UnconnectedPing); o.U64be(5); PutMagic(o); o.U64be(2); d.Datagram(o.b); }
        { Out o; o.U8(Msg::OpenRequest1); PutMagic(o); o.U8(11); o.Raw(std::string(1000, '\0')); d.Datagram(o.b); }
        { Out o; o.U8(Msg::OpenRequest1); PutMagic(o); o.U8(11); o.Raw(std::string(500, '\0')); d.Datagram(o.b); }
        t.NoteSendFailed(10054);
        t.NoteIgnored();
        assert(t.GetState() == State::Waiting);
        const std::string text = t.Diagnostics();
        assert(text.find("not joined (the game never connected)") != std::string::npos);
        assert(text.find("pings 1, open request 1 x2 (RakNet 11, 518 bytes), open request 2 x0") != std::string::npos);
        assert(text.find("send failed 1 (last error 10054), ignored 1") != std::string::npos);
        Session quiet; assert(quiet.Open(std::fopen(path, "rb")));
        assert(quiet.Diagnostics().find("pings 0, open request 1 x0, open request 2 x0") != std::string::npos);
    }

    // Where the free camera starts (test360, found with the official server): it started where the recorded player had
    // joined, for a first join 32769 blocks up, and not where the recording begins.
    {
        const auto input = [](float x, float y, float z, float yaw) {
            Out o; o.F32le(40.f); o.F32le(yaw); o.F32le(x); o.F32le(y); o.F32le(z); o.F32le(0); o.F32le(0); o.F32le(yaw); o.Raw("more");
            return Packet(Id::PlayerAuthInput, o.b);
        };
        const auto portal = [](int dimension, float x, float y, float z) {
            Out o; o.VarU64(FreeCam::ZigZag(dimension)); o.F32le(x); o.F32le(y); o.F32le(z); o.U8(0); o.U8(0);
            return Packet(FreeCam::ChangeDimension, o.b);
        };
        Out join; join.VarU64(FreeCam::ZigZag(7)); join.VarU64(7); join.VarU64(0);
        join.F32le(1000.f); join.F32le(32769.62f); join.F32le(1000.f); join.F32le(0); join.F32le(0); join.Raw("rest");
        const std::string joined = Packet(Id::StartGame, join.b);
        // The recorded player: walks before the mark (at 10 s), goes through a portal at 13 s, stands far off at 14 s.
        const auto write = [&](bool portalBefore) {
            MyClientReplay::Writer w;
            assert(w.Open(path, 1700000000000ull, 0, "26.51.1"));
            const auto put = [&](const std::string& packet, uint64_t at, bool sent = false) { assert(w.Append(packet.data(), packet.size(), at, sent)); };
            put(settings, 0); put(info, 0); put(stack, 0); put(joined, 0); put(PlayStatus(3), 10);
            put(input(5, 70, 5, 0), 100, true);
            if (portalBefore) put(portal(1, 50, 60, 70), 5000);
            put(input(200, 80, 300, 0), 9990, true);
            assert(w.Mark(10000));
            put(input(200, 80, 301, 0), 10050, true);
            if (!portalBefore) { put(portal(1, 25, 40, 37), 13000); put(input(25, 40, 37, 90), 13050, true); }
            put(input(28, 40, 37, 90), 14000, true);
            put(text, 16000);
            w.Close();
        };
        // The game joins (again: every connection has its own port) and stands in the world.
        const auto enter = [&](Client& c) {
            { Out o; o.U8(Msg::OpenRequest1); PutMagic(o); o.U8(11); o.Raw(std::string(1300, '\0')); c.Datagram(o.b); }
            { Out o; o.U8(Msg::OpenRequest2); PutMagic(o); PutAddress(o, 0x7f000001, 19150); o.U16be(1200); o.U64be(2); c.Datagram(o.b); }
            { Out o; o.U8(Msg::ConnectionRequest); o.U64be(2); o.U64be(1234); o.U8(0); c.Send(o.b); }
            c.Pump(1);
            { Out o; o.U8(Msg::NewIncoming); c.Send(o.b); }
            c.Send(Batch({Packet(Id::RequestNetworkSettings, std::string("\x00\x00\x03\x20", 4))}, false)); c.Pump(1);
            c.Send(Batch({Packet(Id::Login, "login")}, true)); c.Pump(1);
            c.Send(Batch({Packet(Id::PackResponse, std::string("\x03\x00\x00", 3))}, true)); c.Pump(1);
            c.Send(Batch({Packet(Id::PackResponse, std::string("\x04\x00\x00", 3))}, true)); c.Pump(1);
            c.Send(Batch({Packet(113, std::string("\x07", 1))}, true)); c.Pump(1);
        };
        struct Placed { bool start = false; FreeCam::Start at; int moved = 0; float portalX = 0, portalY = 0, portalZ = 0; };
        const auto placed = [&](Client& c) {   // what this connection's viewer was told
            Placed p;
            for (const auto& packet : c.Games()) {
                if (GameId(packet) == Id::StartGame) p.start = FreeCam::ReadStart(packet, p.at);
                if (GameId(packet) == Id::MovePlayer && Body(packet).VarU64() == FreeCam::ViewerRuntimeId) ++p.moved;
                if (GameId(packet) == FreeCam::ChangeDimension) { In in = Body(packet); in.VarU64(); p.portalX = in.F32le(); p.portalY = in.F32le(); p.portalZ = in.F32le(); }
            }
            return p;
        };
        const auto at = [](const FreeCam::Start& s, float x, float y, float z) {
            return std::fabs(s.x - x) < 0.01f && std::fabs(s.y - y) < 0.01f && std::fabs(s.z - z) < 0.01f;
        };
        write(false);
        {   // the recorded player is not shown (Hive without its entry): from its eyes
            Session t; assert(t.Open(std::fopen(path, "rb")));
            Client c{t, 1000, 0, 0, 0, {}, {}, {}, false};
            enter(c);
            const Placed p = placed(c);
            assert(p.start && at(p.at, 200, 80, 300) && p.at.pitch == 40.f && p.at.yaw == 0.f && p.at.gameMode == FreeCam::Spectator);
        }
        // shown: a few blocks behind it, looking at it (yaw 0 looks along +z)
        const Pose stood{40.f, 0.f, 200.f, 80.f, 300.f, 0.f};
        const Pose behind = FreeCam::Behind(stood);
        assert(std::fabs(behind.x - 200.f) < 0.01f && behind.y > 80.5f && behind.z < 298.f && behind.z > 295.f && behind.yaw == 0.f && behind.pitch > 0.f);
        const Pose east = FreeCam::Behind(Pose{0.f, -90.f, 10.f, 64.f, 20.f, -90.f});   // looks along +x
        assert(east.x < 8.f && std::fabs(east.z - 20.f) < 0.01f);
        {
            Session t; assert(t.Open(std::fopen(path, "rb")));
            Client c{t, 1000, 0, 0, 0, {}, {}, {}, false};
            enter(c);
            // The viewer flies off, then jumps back within the same world: its own place again.
            Out o; o.F32le(5.f); o.F32le(30.f); o.F32le(210.f); o.F32le(90.f); o.F32le(310.f); o.F32le(0); o.F32le(0); o.F32le(30.f); o.Raw("more");
            c.Pump(2000);
            c.Send(Batch({Packet(Id::PlayerAuthInput, o.b)}, true)); c.Pump(1);
            // 2026-12-30 author report: the inventory opened late or not at all. The game asks (Interact 6) and waits for the answer.
            const auto count = [&](uint32_t id, const std::string& body) { int n = 0; for (const auto& p : c.Games()) n += p == Packet(id, body); return n; };
            const std::string open("\x01\xff\xa4\x03\xb4\x01\xec\x04\x01", 9), later("\x02\xff\xa4\x03\xb4\x01\xec\x04\x01", 9);   // 210 90 310
            c.Send(Batch({Packet(FreeCam::Interact, std::string("\4\0\0", 3))}, true)); c.Pump(1);
            assert(count(FreeCam::ContainerOpen, open) == 0);
            c.Send(Batch({Packet(FreeCam::Interact, std::string("\6\1\0", 3))}, true)); c.Pump(1);
            assert(count(FreeCam::ContainerOpen, open) == 1);
            c.Send(Batch({Packet(FreeCam::ContainerClose, std::string("\1\xff\0", 3))}, true)); c.Pump(1);
            assert(count(FreeCam::ContainerClose, std::string("\1\xff\0", 3)) == 1);
            c.Send(Batch({Packet(FreeCam::Interact, std::string("\6\1\0", 3))}, true)); c.Pump(1);
            assert(count(FreeCam::ContainerOpen, later) == 1);
            // 2026-12-30 author request: no loading again. The game stays connected, and the viewer where it is.
            const auto told = [&](uint32_t id) { int n = 0; for (const auto& p : c.Games()) n += GameId(p) == id; return n; };
            const int moved = placed(c).moved;
            t.SeekTo(500, c.now); c.Pump(1);
            assert(t.GetState() == State::Playing && t.PositionMs() >= 500 && t.PositionMs() < 600 && !t.Rewinding());
            assert(told(Id::Transfer) == 0 && told(Id::StartGame) == 1 && placed(c).moved == moved);
            Client& again = c;
            Placed p;
            // On to behind the portal, then back in front of it: the viewer's place is in the other world, so it starts
            // where the recorded player is at that time.
            t.SeekTo(5000, again.now);
            again.Pump(5);
            Out n; n.F32le(5.f); n.F32le(30.f); n.F32le(26.f); n.F32le(45.f); n.F32le(36.f); n.F32le(0); n.F32le(0); n.F32le(30.f); n.Raw("more");
            again.Send(Batch({Packet(Id::PlayerAuthInput, n.b)}, true)); again.Pump(1);
            t.SeekTo(1000, again.now);
            again.Collect();   // the word to connect again is for the old connection
            Client front{t, again.now + 10, 0, 0, 0, {}, {}, {}, false};
            enter(front);
            p = placed(front);
            assert(p.start && at(p.at, 200, 80, 301));
            // From its eyes and back to the free camera behind the portal: near it there, not inside its head or at the
            // place before; and still the same connection.
            t.SeekTo(5000, front.now); front.Pump(5);
            front.Send(Batch({Packet(Id::PlayerAuthInput, n.b)}, true)); front.Pump(1);
            t.SwitchCamera(false); front.Pump(1);
            const auto viewer = [&] {   // the last pose the viewer was put at
                Pose at{};
                for (const auto& packet : front.Games())
                    if (GameId(packet) == Id::MovePlayer) { In in = Body(packet); if (in.VarU64() == FreeCam::ViewerRuntimeId) { at.x = in.F32le(); at.y = in.F32le(); at.z = in.F32le(); } }
                return at;
            };
            assert(!t.FreeCamera() && std::fabs(viewer().x - 28.f) < 0.01f && std::fabs(viewer().z - 37.f) < 0.01f);
            t.SwitchCamera(true); front.Pump(1);
            assert(t.FreeCamera() && std::fabs(viewer().x - 28.f) < 0.01f && std::fabs(viewer().y - 40.f) < 0.01f);
            int types = 0; for (const auto& packet : front.Games()) { types += GameId(packet) == FreeCam::SetPlayerGameType; assert(GameId(packet) != Id::Transfer); }
            assert(types == 2 && t.GetState() == State::Playing);
        }
        write(true);
        {   // a portal before the mark leaves the viewer where the recording begins; its own place in the portal is not used
            Session t; assert(t.Open(std::fopen(path, "rb")));
            Client c{t, 1000, 0, 0, 0, {}, {}, {}, false};
            enter(c);
            const Placed p = placed(c);
            assert(at(p.at, 200, 80, 300) && std::fabs(p.portalX - 200.f) < 0.01f && std::fabs(p.portalZ - 300.f) < 0.01f);
        }
        {   // the recorded player's eyes: everything as recorded
            Session t; t.SetFreeCamera(false); assert(t.Open(std::fopen(path, "rb")));
            Client c{t, 1000, 0, 0, 0, {}, {}, {}, false};
            enter(c);
            const Placed p = placed(c);
            assert(at(p.at, 1000, 32769.62f, 1000) && p.portalX == 50.f);
        }
        // 2026-12-30 author reports: seen from the player's eyes, the inventory it opened stayed open until the viewer closed it
        // (the recorded answer says "you closed it yourself", which a viewer did not); and after a jump the game was gone.
        {
            MyClientReplay::Writer w;
            assert(w.Open(path, 1700000000000ull, 0, "26.51.1"));
            const auto put = [&](const std::string& packet, uint64_t when, bool sent = false) { assert(w.Append(packet.data(), packet.size(), when, sent)); };
            put(settings, 0); put(info, 0); put(stack, 0); put(joined, 0); put(PlayStatus(3), 10); put(input(5, 70, 5, 0), 100, true);
            assert(w.Mark(1000));
            const std::string where("\0\0\0\1", 4);
            put(Packet(FreeCam::ContainerOpen, std::string("\2\xff", 2) + where), 2000);
            put(Packet(FreeCam::ContainerClose, std::string("\2\xf7\0", 3)), 2500, true);
            put(Packet(FreeCam::ContainerClose, std::string("\2\xf7\0", 3)), 2540);
            put(Packet(FreeCam::ContainerOpen, std::string("\3\xff", 2) + where), 3000);
            put(Packet(FreeCam::ContainerClose, std::string("\3\xf7\0", 3)), 4000, true);
            put(Packet(FreeCam::ContainerClose, std::string("\3\xf7\0", 3)), 4040);
            put(Packet(FreeCam::ContainerOpen, std::string("\4\0", 2) + where), 5000);     // a chest the server closes
            put(Packet(FreeCam::ContainerClose, std::string("\4\0\1", 3)), 5500);
            put(Packet(FreeCam::ModalForm, "form"), 6000);
            put(Packet(101, "answer"), 6500, true);
            for (int i = 0; i < 6; ++i) put(Packet(Id::MovePlayer, std::string(1u << 20, 'x')), 9000);
            put(text, 9900);
            w.Close();
            const auto closes = [](Client& c, const std::string& body) { int n = 0; for (const auto& p : c.Games()) n += p == Packet(FreeCam::ContainerClose, body); return n; };
            const auto all = [](Client& c, uint32_t id) { int n = 0; for (const auto& p : c.Games()) n += GameId(p) == id; return n; };
            {
                Session t; t.SetFreeCamera(false); assert(t.Open(std::fopen(path, "rb")));
                Client c{t, 1000, 0, 0, 0, {}, {}, {}, false};
                enter(c);
                assert(t.InWorld());
                c.Pump(1100);
                assert(all(c, FreeCam::ContainerOpen) == 1 && all(c, FreeCam::ContainerClose) == 0);
                c.Pump(450);
                assert(closes(c, std::string("\2\xff\1", 3)) == 1);          // the server closes it, when the player did
                c.Send(Batch({Packet(FreeCam::ContainerClose, std::string("\2\xff\1", 3))}, true));   // the game says it did: no echo
                c.Pump(100);
                assert(all(c, FreeCam::ContainerClose) == 1);
                // the viewer closes the second one by hand: answered at once, and nothing more when the player closes it
                c.Pump(500);
                assert(all(c, FreeCam::ContainerOpen) == 2);
                c.Send(Batch({Packet(FreeCam::ContainerClose, std::string("\3\xff\0", 3))}, true)); c.Pump(1);
                assert(closes(c, std::string("\3\xff\0", 3)) == 1);
                c.Pump(1500);
                assert(all(c, FreeCam::ContainerClose) == 2);
                c.Pump(1000);
                assert(closes(c, std::string("\4\0\1", 3)) == 1 && all(c, FreeCam::ContainerClose) == 3);
                c.Pump(500);
                assert(all(c, FreeCam::ModalForm) == 1 && all(c, FreeCam::CloseForm) == 0);
                c.Pump(600);
                assert(all(c, FreeCam::CloseForm) == 1);
                // A jump back while megabytes are still on the way goes behind them, on the same connection.
                c.Pump(2600);
                assert(t.Backlog() > (1u << 20));
                t.SeekTo(500, c.now);
                assert(t.GetState() == State::Playing && t.PositionMs() == 500 && t.InWorld());
                for (int i = 0; i < 20; ++i) c.Pump(5);
                assert(all(c, Id::Transfer) == 0 && t.Backlog() < (1u << 20));
            }
            // Into another dimension the game does connect again: that word must not be dropped with what is queued.
            {
                MyClientReplay::Writer far;
                assert(far.Open(path, 1700000000000ull, 0, "26.51.1"));
                const auto add = [&](const std::string& packet, uint64_t when, bool sent = false) { assert(far.Append(packet.data(), packet.size(), when, sent)); };
                add(settings, 0); add(info, 0); add(stack, 0); add(joined, 0); add(PlayStatus(3), 10); add(input(5, 70, 5, 0), 100, true);
                assert(far.Mark(1000));
                add(portal(1, 25, 40, 37), 3000);
                for (int i = 0; i < 6; ++i) add(Packet(Id::MovePlayer, std::string(1u << 20, 'x')), 4000);
                add(text, 9900);
                far.Close();
                Session t; assert(t.Open(std::fopen(path, "rb")));
                Client c{t, 1000, 0, 0, 0, {}, {}, {}, false};
                enter(c);
                c.Pump(3100);
                assert(t.Backlog() > (1u << 20));
                t.SeekTo(500, c.now);
                assert(t.GetState() == State::Waiting && !t.InWorld());
                int found = 0;
                for (const auto& d : t.out) {
                    In in(d); in.U8(); in.U24le();
                    std::vector<Frame> frames; assert(ReadFrames(in, frames));
                    for (const auto& f : frames) if (f.body == Batch({FreeCam::TransferHere(t.port)}, true)) { ++found; assert(f.reliability == 2); }
                }
                assert(found == 1);
            }
            write(true);
            {   // the free camera shows none of the recorded screens
                Session t; assert(t.Open(std::fopen(path, "rb")));
                Client c{t, 1000, 0, 0, 0, {}, {}, {}, false};
                enter(c);
                c.Pump(6000);
                assert(all(c, FreeCam::ContainerOpen) == 0 && all(c, FreeCam::ContainerClose) == 0 && all(c, FreeCam::CloseForm) == 0);
            }
        }
    }

    // Files the player refuses.
    {
        FILE* f = std::fopen(path, "wb"); std::fputs("not a replay", f); std::fclose(f);
        Session bad; assert(!bad.Open(std::fopen(path, "rb")) && !bad.Rec().error.empty());
    }
    std::remove(path);
    // Time of day: SetTime (id 10) with the time as a signed varint.
    {
        const std::string p = MyClientReplayServer::FreeCam::SetTimePacket(6000);
        assert(p == std::string("\x0a\xe0\x5d", 3));
    }
    std::puts("replay server ok");
}
