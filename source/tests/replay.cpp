#include "../ReplayFormat.h"
#include <cassert>
#include <vector>
int main()
{
    using namespace MyClientReplay;
    const char* path = "/tmp/myclient-replay-test.mcrec";
    {
        Writer w;
        assert(w.Open(path, 1700000000000ull, 1000, "26.51.1"));
        assert(w.Append("abc", 3, 1100));
        std::string big(5000, 'x');
        assert(w.Append(big.data(), big.size(), 4350));
        assert(w.Append("", 0, 1400));          // empty packets are ignored
        assert(w.Packets() == 2 && w.Bytes() == sizeof(Header) + 3 + 8 + 5000 + 8);
        assert(w.Mark(4500));                   // "recording starts here"
        assert(w.Append("z", 1, 4600, true));    // sent by the client
        assert(w.Packets() == 3 && w.Bytes() == sizeof(Header) + 3 + 8 + 5000 + 8 + 8 + 1 + 8);
        w.Close();
    }
    FILE* f = std::fopen(path, "rb");
    assert(f);
    Header h{};
    assert(std::fread(&h, sizeof h, 1, f) == 1);
    // The length is the recorded part (mark at 4500 to the last packet at 4600), not the buffer before it.
    assert(h.durationSec == 0 && std::memcmp(h.magic, "MCREC001", 8) == 0 && h.version == PlainVersion && h.startUnixMs == 1700000000000ull);
    uint32_t sz, delta;
    assert(std::fread(&sz, 4, 1, f) == 1 && std::fread(&delta, 4, 1, f) == 1 && sz == 3 && delta == 100);
    char buf[16]{};
    assert(std::fread(buf, 1, 3, f) == 3 && std::string(buf) == "abc");
    assert(std::fread(&sz, 4, 1, f) == 1 && std::fread(&delta, 4, 1, f) == 1 && sz == 5000 && delta == 3250);
    std::vector<char> skip(5000);
    assert(std::fread(skip.data(), 1, 5000, f) == 5000);
    assert(std::fread(&sz, 4, 1, f) == 1 && std::fread(&delta, 4, 1, f) == 1 && sz == 0 && delta == 150);   // the mark
    assert(std::fread(&sz, 4, 1, f) == 1 && std::fread(&delta, 4, 1, f) == 1 && sz == (1u | SentFlag) && delta == 100);
    // packet ids: one-byte and two-byte varints
    assert(PacketId("\x0b", 1) == Ids::StartGame && PacketId("\x8f\x01", 2) == Ids::NetworkSettings && PacketId("", 0) == 0xFFFFFFFFu);
    std::fclose(f);
    std::remove(path);

    // A world you host: the game is the client AND the server, so two connections pass the same hooks.
    // Only the one that receives what a server sends (NetworkSettings, StartGame) is recorded.
    {
        ConnectionFilter keep;
        int client = 0, server = 0;
        assert(!keep.Keep(&client, 5, false));                   // nothing known yet: nothing recorded
        assert(!keep.Keep(&server, 193, false));                  // the server receives RequestNetworkSettings
        assert(keep.Keep(&client, Ids::NetworkSettings, false));  // the client receives NetworkSettings
        assert(!keep.Keep(&server, Ids::Login, false));            // the server receives the Login (sign-in tokens)
        assert(!keep.Keep(&server, 12, true));                     // what the server sends to the client
        assert(keep.Keep(&client, Ids::StartGame, false));
        assert(keep.Keep(&client, 144, true));                    // the client's own movement
        assert(!keep.Keep(&server, 144, false));                   // ...as the server receives it
        assert(!keep.Keep(&client, Ids::Login, true));             // never the Login, in either direction
        assert(keep.Skipped() == 3);                               // the server side's, once the client is known
        // A server joined later (another connection object): its StartGame follows the new client side.
        int other = 0;
        bool fresh = false;
        assert(keep.Keep(&other, Ids::StartGame, false, &fresh) && fresh && !keep.Keep(&client, 5, false) && keep.Keep(&other, 5, false));
        assert(keep.Keep(&other, Ids::StartGame, false, &fresh) && !fresh);   // the same connection again
    }
    // Your own world (LocalNetworkPeer): no NetworkSettings; the client's side is known from its first PlayStatus,
    // so the packs before StartGame (which playback answers the game with) are kept.
    {
        ConnectionFilter keep;
        int client = 0, server = 0;
        bool fresh = false;
        assert(!keep.Keep(&server, Ids::Login, false));                       // the server receives the Login
        assert(keep.Keep(&client, Ids::PlayStatus, false, &fresh) && fresh);   // LoginSuccess
        assert(keep.Keep(&client, Ids::PacksInfo, false, &fresh) && !fresh);
        assert(!keep.Keep(&server, 8, false));                                 // the pack answer, as the server gets it
        assert(keep.Keep(&client, 8, true));                                   // ...as the client sends it
        assert(keep.Keep(&client, Ids::PackStack, false) && keep.Keep(&client, Ids::StartGame, false));
        assert(keep.Keep(&client, Ids::LevelChunk, false) && !keep.Keep(&server, Ids::LevelChunk, true));
        assert(keep.Skipped() == 2);
        assert(IsLoginSuccess("\x02\0\0\0\0", 5) && !IsLoginSuccess("\x02\0\0\0\x03", 5) && !IsLoginSuccess("\x02\0\0", 3));
    }
    // A second recording in the same world: the session goes on after the first is saved, and each recording copied
    // out of it (CutPoint, CopyRecording, then Unmark) starts with everything since joining, its own mark the only mark.
    {
        const char* session = "/tmp/myclient-replay-session.part";
        const char* first = "/tmp/myclient-replay-first.mcrec";
        const char* second = "/tmp/myclient-replay-second.mcrec";
        const auto copy = [&](const Writer::Cut& cut, const char* to) {
            FILE* in = std::fopen(session, "rb");
            FILE* out = std::fopen(to, "wb");
            const bool ok = in && out && CopyRecording(in, out, cut);
            std::fclose(out);
            std::fclose(in);
            return ok;
        };
        const auto at = [](const char* file, uint64_t offset, uint32_t& size, uint32_t& delta) {
            FILE* f = std::fopen(file, "rb");
            std::fseek(f, static_cast<long>(offset), SEEK_SET);
            const bool ok = std::fread(&size, 4, 1, f) == 1 && std::fread(&delta, 4, 1, f) == 1;
            std::fclose(f);
            return ok;
        };
        const auto header = [](const char* file) { Header h{}; FILE* f = std::fopen(file, "rb"); assert(std::fread(&h, sizeof h, 1, f) == 1); std::fclose(f); return h; };
        Writer w;
        assert(w.Open(session, 1, 0, "26.51.1"));
        assert(w.Append("world", 5, 100));          // StartGame, chunks... since joining
        Writer::Cut cut;
        assert(!w.CutPoint(cut) && !w.Unmark());     // nothing recorded yet: nothing to cut
        assert(w.Mark(2000) && w.Append("one", 3, 5000));
        assert(w.CutPoint(cut) && cut.markAt == sizeof(Header) + 8 + 5 && cut.bytes == cut.markAt + 8 + 8 + 3 && cut.seconds == 3);
        assert(copy(cut, first));
        uint32_t size = 0, delta = 0;
        assert(at(session, cut.markAt, size, delta) && size == 0);     // still a mark until Unmark (a crash now keeps it)
        assert(header(session).version == PlainVersion);
        assert(w.Unmark() && !w.Unmark());
        assert(at(session, cut.markAt, size, delta) && size == FormerMark && delta == 1900);
        assert(header(session).version == Version);                     // readers before version 4 would take it for a mark
        assert(w.Append("more", 4, 6000) && w.Mark(7000) && w.Append("two", 3, 9500));   // goes on at the end
        Writer::Cut next;
        assert(w.CutPoint(next) && next.markAt == cut.bytes + 8 + 4 && next.seconds == 2);
        assert(copy(next, second) && w.Unmark());
        w.Close();
        // The first copy: version 3 (no FormerMark in it), its mark a mark, its length from the mark.
        const Header h1 = header(first);
        assert(h1.version == PlainVersion && h1.durationSec == 3);
        assert(at(first, cut.markAt, size, delta) && size == 0 && delta == 1900);
        FILE* c = std::fopen(first, "rb");
        std::fseek(c, 0, SEEK_END);
        assert(static_cast<uint64_t>(std::ftell(c)) == cut.bytes);
        std::fclose(c);
        // The second copy: the world data and the first recording before its mark, the first mark a FormerMark.
        const Header h2 = header(second);
        assert(h2.version == Version && h2.durationSec == 2);
        assert(at(second, cut.markAt, size, delta) && size == FormerMark);
        assert(at(second, next.markAt, size, delta) && size == 0 && delta == 1000);
        std::remove(session);
        std::remove(first);
        std::remove(second);
    }
    std::puts("replay ok");
}
