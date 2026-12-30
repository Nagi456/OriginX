// The PC's key and the pass (PcPass.h) against a request and a pass made with the Worker's own code (worker/src/pass.ts).
#undef NDEBUG
#include "../PcPass.h"
#include <cassert>
#include <cstdio>
using namespace PcPass;
int main()
{
    const std::string token = "v1.eyJzdWIiOiI0MiIsImlhdCI6MTc5MzI3NTIwMCwiZXhwIjoxODAxMDUxMjAwfQ.Jcq8MiovQvtgy5sbY5LejQRVBCn3D3gbaJIaLq3rdxQ", sig = "Uvk0LSrPxlvlDa7QgIVkV5CLRozNZ_wenHiap6lyBfen6KGienDSPPbGiB7tNcVRYxLtZRQi52vlc-Gdg3-SAA", pass = "p1.eyJzdWIiOiI0MiIsInBjIjoiNmtwc1ktS2NVZ3EtOVZCN0V5N0YtWlZIZHE2LXZudVNRaDdxYVJSRzBpdyIsImNoIjpbInN0YWJsZSJdLCJpYXQiOjE3OTMyNzUyMDAsImV4cCI6MTc5Mzg4MDAwMH0.MSXmQMo2p1_OUV3m94EMsThqijBfBrpb4Zjy79_JYS200i_ZxhSR9W6eviKOr2q8gLsksHAZASlahV8kwV6xAw";
    const int64_t at = 1793275200, day = 86400;
    Key seed; seed.fill(7);
    const Pc pc = PcFromSeed(seed);
    assert(pc.Name() == "6kpsY-KcUgq-9VB7Ey7F-ZVHdq6-vnuSQh7qaRRG0iw");
    assert(RequestBody(pc, "ask", at, token) == "{\"pc\":\"" + pc.Name() + "\",\"action\":\"ask\",\"at\":" + std::to_string(at) + ",\"sig\":\"" + sig + "\"}");
    Key worker; assert(KeyFromText("PuioLP4yt9rnFQMms7hvj9pFFeqFL4BLHy28w3hNrBI", worker) && !KeyFromText("AAAA", worker));
    assert(KeyFromText("PuioLP4yt9rnFQMms7hvj9pFFeqFL4BLHy28w3hNrBI", worker));
    Pass read;
    const auto check = [&](const std::string& text, const std::string& name, const std::string& release, int64_t now, int64_t seen = 0) { return CheckPass(text, worker, name, release, now, seen, &read); };
    assert(check(pass, pc.Name(), "r59", at + 1) == Check::Ok);
    assert(read.user == "42" && read.until == at + 7 * day && read.channels == std::vector<std::string>{"stable"});
    assert(check(pass, pc.Name(), "r59", at + 7 * day - 1) == Check::Ok);
    assert(check(pass, pc.Name(), "r59", at + 7 * day) == Check::Expired);
    // the folder copied to another PC
    seed.fill(8);
    assert(check(pass, PcFromSeed(seed).Name(), "r59", at + 1) == Check::OtherPc);
    // the clock put back: before the pass was made, or before a time this PC has already seen
    assert(check(pass, pc.Name(), "r59", at - 300) == Check::Ok && check(pass, pc.Name(), "r59", at - 3600) == Check::ClockBack);
    assert(check(pass, pc.Name(), "r59", at + day, at + 8 * day) == Check::ClockBack);
    // a test build needs test or early in the pass
    assert(check(pass, pc.Name(), "r58-test391", at + 1) == Check::Channel);
    assert(BuildAllowed("r58-test391", {"stable", "early"}) && BuildAllowed("r58-test391", {"stable", "test"}) && !BuildAllowed("r59", {}));
    // nothing, damaged, changed or signed by someone else
    assert(check("", pc.Name(), "r59", at) == Check::Missing);
    for (size_t i = 0; i < pass.size(); i += 7) { std::string bad = pass; bad[i] = bad[i] == 'A' ? 'B' : 'A'; assert(check(bad, pc.Name(), "r59", at + 1) == Check::Broken); }
    assert(check("p1.e30", pc.Name(), "r59", at) == Check::Broken && check("p1..", pc.Name(), "r59", at) == Check::Broken);
    Key other = PcFromSeed(seed).pub;
    assert(CheckPass(pass, other, pc.Name(), "r59", at + 1, 0) == Check::Broken);
    // the Worker's answers
    Answer r = ReadAnswer(200, "{\"state\":\"ok\",\"pass\":\"" + pass + "\",\"preview\":\"waiting\"}");
    assert(r.state == State::Ok && r.pass == pass && r.preview == "waiting");
    r = ReadAnswer(200, "{\"state\":\"other-pc\",\"limit\":1,\"moveAt\":1767000000}");
    assert(r.state == State::OtherPc && r.moveAt == 1767000000);
    assert(ReadAnswer(200, "{\"state\":\"blocked\"}").state == State::Blocked);
    assert(ReadAnswer(200, "{\"state\":\"not-member\"}").state == State::NotMember);
    assert(ReadAnswer(401, "{\"error\":\"login\"}").state == State::Login);
    r = ReadAnswer(409, "{\"state\":\"clock\",\"now\":1767000000}");
    assert(r.state == State::Clock && r.now == 1767000000);
    // no answer, an outage, a page that is not ours, an answer without its pass: the saved pass decides
    assert(ReadAnswer(0, "").state == State::NoAnswer && ReadAnswer(503, "{\"error\":\"busy\"}").state == State::NoAnswer);
    assert(ReadAnswer(200, "<html>").state == State::NoAnswer && ReadAnswer(200, "{\"state\":\"ok\"}").state == State::NoAnswer);
    assert(ReadAnswer(200, "{\"state\":\"new thing\"}").state == State::NoAnswer);
    assert(Refuses(State::OtherPc) && Refuses(State::Blocked) && Refuses(State::NotMember) && !Refuses(State::NoAnswer) && !Refuses(State::Login) && !Refuses(State::Ok));
    // the file: the pass and the latest time seen; "moved" is what is left when another PC took over
    Saved saved = ReadSaved(SavedText({pass, at + 5, false}));
    assert(saved.pass == pass && saved.seen == at + 5 && !saved.moved);
    saved = ReadSaved(SavedText({"", 9, true}));
    assert(saved.pass.empty() && saved.moved);
    assert(ReadSaved("").pass.empty() && ReadSaved("junk").pass.empty() && ReadSaved("p1.a.b\r\n12\r\n").seen == 12);
    std::puts("pc pass ok");
}
