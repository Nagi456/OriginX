// What OriginX tells the Discord app on this PC (DiscordStatus.h).
#include "../DiscordStatus.h"
#include <cassert>
#include <cstdio>
using namespace DiscordStatus;
using nlohmann::json;

int main()
{
    // where you are: never which server
    assert(PlaceOf(false, false, "") == Place::Menu);
    assert(PlaceOf(false, true, "play.example.net") == Place::Menu);   // the address is known before the world is there
    assert(PlaceOf(true, false, "") == Place::World);
    assert(PlaceOf(true, true, "play.example.net") == Place::Server);
    assert(PlaceOf(true, true, "127.0.0.1") == Place::World);          // a replay played back on this PC
    assert(PlaceOf(true, true, "localhost") == Place::World);

    // the game's version as players know it
    assert(ShortVersion("26.71.1") == "1.26.71");      // as launcher/VersionId.h writes it
    assert(ShortVersion("1.21.120.4") == "1.21.120");
    assert(ShortVersion("") == "");

    Shown s; s.pid = 4321; s.place = Place::Server; s.version = "1.26.71"; s.start = 1767250000; s.english = false;
    const json ja = json::parse(SetActivity(s, 7));
    assert(ja["cmd"] == "SET_ACTIVITY" && ja["nonce"] == "7" && ja["args"]["pid"] == 4321);
    const json& a = ja["args"]["activity"];
    assert(a["details"] == "サーバー" && a["state"] == "Minecraft 1.26.71");
    assert(a["timestamps"]["start"] == 1767250000);
    assert(a["assets"]["large_image"].get<std::string>().rfind("https://", 0) == 0 && a["assets"]["large_text"] == "OriginX");
    s.english = true;
    assert(json::parse(SetActivity(s, 8))["args"]["activity"]["details"] == "Server");
    s.place = Place::Menu;
    assert(json::parse(SetActivity(s, 9))["args"]["activity"]["details"] == "Title screen");
    s.english = false;
    assert(json::parse(SetActivity(s, 9))["args"]["activity"]["details"] == "タイトル画面");
    s.place = Place::World;   // short: Discord itself writes "Playing" above it
    assert(json::parse(SetActivity(s, 9))["args"]["activity"]["details"] == "ワールド");
    s.version.clear();   // not known: no half line
    assert(json::parse(SetActivity(s, 9))["args"]["activity"]["state"] == "Minecraft");
    // nothing shown: the activity is taken away
    const json none = json::parse(ClearActivity(4321, 10));
    assert(none["args"]["pid"] == 4321 && none["args"]["activity"].is_null());
    const json hello = json::parse(Hello());
    assert(hello["v"] == 1 && hello["client_id"] == "1565323840320438302");

    // a frame: what it is, how long it is (both little-endian), the text
    assert(Frame(Op::Hello, "ab") == std::string("\0\0\0\0\2\0\0\0ab", 10));
    Reader r; Message m;
    const std::string two = Frame(Op::Text, "{\"evt\":\"READY\"}") + Frame(Op::Ping, "x");
    for (size_t i = 0; i + 1 < two.size(); ++i) r.Add(two.data() + i, 1);   // in pieces
    assert(r.Next(m) && m.op == Op::Text && IsReady(m.text));
    assert(!r.Next(m) && !r.Broken());
    r.Add(two.data() + two.size() - 1, 1);
    assert(r.Next(m) && m.op == Op::Ping && m.text == "x" && !r.Next(m));
    r.Add("\1\0\0\0\xff\xff\xff\x7f", 8);      // a length no Discord sends
    assert(!r.Next(m) && r.Broken());
    assert(!IsReady("{\"evt\":\"ERROR\"}") && !IsReady("nonsense") && !IsReady("[1]") && !IsReady("{\"evt\":5}"));

    // when to send: what changed, held still for a moment (a server moving you to another world), not too often
    Sender send;
    Shown at = s; at.place = Place::Server;
    send.Want(at, 1000);
    assert(!send.Due(1000) && !send.Due(1000 + SettleMs - 1) && send.Due(1000 + SettleMs));
    send.Sent(4000);
    send.Want(at, 4100); assert(!send.Due(60000));                        // the same again: nothing
    at.place = Place::Menu;   send.Want(at, 61000);
    at.place = Place::Server; send.Want(at, 61500);                       // there and back
    assert(!send.Due(90000));
    at.place = Place::World;  send.Want(at, 100000);
    assert(send.Due(100000 + SettleMs)); send.Sent(100000 + SettleMs);
    at.place = Place::Menu;   send.Want(at, 100001 + SettleMs);
    assert(!send.Due(100000 + SettleMs + GapMs - 1));                     // Discord takes 5 in 20 seconds
    assert(send.Due(100001 + SettleMs + GapMs));
    send.Forget();                                                        // a new connection knows nothing yet
    assert(send.Due(200000));
    send.Want(Shown{}, 300000);                                           // off: taken away at once
    assert(send.Due(300000));
    std::puts("discord_status ok");
}
