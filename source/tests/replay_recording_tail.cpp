#include "../ReplayServer.h"
#include <cassert>
#include <cstring>
using namespace MyClientReplayServer;

FILE* Fixture(const std::string& tail) {
    FILE* f = std::tmpfile(); assert(f);
    MyClientReplay::Header h{};
    std::memcpy(h.magic, "MCREC001", 8); h.version = MyClientReplay::Version;
    std::memcpy(h.game, "26.51.1", 7);
    assert(std::fwrite(&h, sizeof h, 1, f) == 1);
    const auto write = [&](const std::string& packet, uint32_t delta) {
        uint32_t head[2]{static_cast<uint32_t>(packet.size()), delta};
        assert(std::fwrite(head, sizeof head, 1, f) == 1);
        assert(std::fwrite(packet.data(), 1, packet.size(), f) == packet.size());
    };
    write(Header(Id::PacksInfo) + "info", 0);
    write(Header(Id::PackStack) + "stack", 0);
    write(Header(Id::StartGame) + std::string("\x02\x07", 2), 100);
    write({}, 400); // final valid zero-size mark counts towards duration
    assert(std::fwrite(tail.data(), 1, tail.size(), f) == tail.size());
    std::rewind(f); return f;
}
int main() {
    {
        Recording r; assert(r.Open(Fixture("")));
        assert(r.totalMs == 500 && r.markMs == 500 && r.LengthMs() == 0);
        assert(r.warning.empty());
        Record packet; int count = 0; while (r.Next(packet)) ++count;
        assert(count == 4);
    }
    {
        Recording r; assert(r.Open(Fixture("\x01")));
        assert(r.totalMs == 500 && r.LengthMs() == 0);
        assert(r.warning.find("header") != std::string::npos);
        assert(r.error.empty());
        const auto combined = r.Warnings("26.60.5");
        assert(combined.find("header") != std::string::npos && combined.find("26.60.5") != std::string::npos);
    }
    {
        uint32_t head[]{200, 9000};
        Recording r; assert(r.Open(Fixture(std::string(reinterpret_cast<char*>(head), sizeof head) + "\x09partial")));
        assert(r.totalMs == 500 && r.LengthMs() == 0);
        assert(r.warning.find("payload") != std::string::npos);
        Record packet; int count = 0; while (r.Next(packet)) ++count;
        assert(count == 4); // invalid record never enters playback or seek length
    }
    {
        for (const uint32_t flags : {0u, MyClientReplay::SentFlag}) {
            uint32_t head[]{flags | 200u, 9000};
            Recording r; assert(r.Open(Fixture(std::string(reinterpret_cast<char*>(head), sizeof head) + "xx")));
            assert(r.totalMs == 500 && r.warning.find("payload") != std::string::npos);
        }
        uint32_t head[]{MyClientReplay::MaxPacket + 1u, 9000};
        Recording r; assert(r.Open(Fixture(std::string(reinterpret_cast<char*>(head), sizeof head))));
        assert(r.totalMs == 500 && r.warning.find("oversized") != std::string::npos);
    }
    {
        Recording r; assert(r.Open(Fixture("")));
        assert(r.VersionWarning("26.51.1").empty());
        assert(!r.VersionWarning("26.60.5").empty());
        assert(r.VersionWarning("").empty());
        std::memset(r.header.game, 0, sizeof r.header.game);
        assert(r.VersionWarning("26.60.5").empty());
    }
}
