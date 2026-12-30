#include "PartyData.h"
#include <cassert>
#include <iostream>
using namespace MyClientParty;
int main() {
    Config c{}; c.at = 100; c.enabled = 1; c.count = 2;
    std::strcpy(c.tags[0], "Test Player"); std::strcpy(c.tags[1], "Alex");
    assert(Registered(c, "test player", 101));
    assert(!Registered(c, "Test", 101)); assert(!Registered(c, "Other", 101));
    // The HUD may stand still for a moment (a pack is read, the PC is busy): its settings count for LeaseMs.
    assert(Registered(c, "Alex", 100 + LeaseMs)); assert(!Registered(c, "Alex", 101 + LeaseMs)); assert(!Active(c, 99));
    assert(LeaseMs >= 5000);
    // Capitals never matter, whichever side has them; "#" is only in the newer way of writing the same name.
    for (auto saved : {"RULINGWEB9802", "rulingweb9802", "RulingWeb9802", "rULINGwEB9802"})
        for (auto shown : {"RulingWeb9802", "RULINGWEB9802", "rulingweb9802"}) {
            Config one{}; one.at = 100; one.enabled = 1; one.count = 1; std::strcpy(one.tags[0], saved);
            assert(Registered(one, shown, 101)); assert(!Registered(one, "RulingWeb980", 101));
        }
    { Config one{}; one.at = 100; one.enabled = 1; one.count = 1; std::strcpy(one.tags[0], "Alex#1234");
      assert(Registered(one, "Alex1234", 101)); assert(Registered(one, "ALEX#1234", 101)); assert(!Registered(one, "Alex", 101)); }
    c.enabled = 2; assert(!Active(c, 100)); c.enabled = 1;
    c.count = 65; assert(!Active(c, 100)); c.count = 2;
    std::memset(c.tags[1], 'A', TagBytes); assert(!Active(c, 100)); std::strcpy(c.tags[1], "Alex");
    assert(HiveDomain("GEO.HIVEBEDROCK.NETWORK.")); assert(HiveDomain("as.hivebedrock.network"));
    assert(!HiveDomain("geo.hivebedrock.network.evil.com")); assert(!HiveDomain("evilhivebedrock.network"));
    assert(HostName("https://NetherNet.PlayHive.com:19132/x") == "nethernet.playhive.com");
    assert(!HiveDomain("https://nethernet.playhive.com.evil.com:19132"));
    assert(HiveDomain("https://nethernet.playhive.com:19132")); assert(HiveDomain("geo.hivebedrock.network"));
    assert(!HiveDomain("evilplayhive.com")); assert(!HiveDomain("127.0.0.1")); assert(HostName("1.2.3.4:19132") == "1.2.3.4");
    assert(Invite("Test Playerからパーティへの招待が来ています",0,false,false) == "Test Player");
    assert(Invite("§aAlex§r has invited you to their party!",6,false,false) == "Alex");
    // The real English wording (screenshot): name, then "wants you to join their party!"
    assert(Invite("RulingWeb9802 wants you to join their party!",0,false,false) == "RulingWeb9802");
    assert(Invite("§fRulingWeb9802 §bwants you to join their party!§r",6,false,false) == "RulingWeb9802");
    assert(Invite("RulingWeb9802 wants you to join their party!",1,true,false).empty());      // a player chat line must never count
    assert(Invite("<Other> RulingWeb9802 wants you to join their party!",0,false,false).empty());
    assert(Invite("RulingWeb9802 wants you to join their party! now",0,false,false).empty());
    // A rank picture in front of the name (Hive's own font pictures, U+E000 to U+F8FF); a chat line still never counts.
    assert(Invite("\xee\x84\x80 \xc2\xa7" "fRulingWeb9802 wants you to join their party!",0,false,false) == "RulingWeb9802");
    assert(Invite("\xef\xa3\xbf\xee\x80\x80RulingWeb9802 wants you to join their party!",0,false,false) == "RulingWeb9802");
    assert(Invite("\xee\x84\x80 Other: RulingWeb9802 wants you to join their party!",0,false,false).empty());
    assert(Invite("\xee\x84\x80 Other \xc2\xbb RulingWeb9802 wants you to join their party!",0,false,false).empty());
    assert(Invite("Alexからパーティーへの招待が来ています。",0,false,false) == "Alex");
    assert(Invite("Alex has invited you to their party!",1,true,false).empty());
    assert(Invite("Alex has invited you to their party!",0,true,false).empty());
    assert(Invite("Alex has invited you to their party!",0,false,true).empty());
    assert(Invite("Alex has invited you to their party!",7,false,false).empty());
    assert(Invite("<Other> Alex has invited you to their party!",0,false,false).empty());
    assert(Invite("Alex has invited you to their party! extra",0,false,false).empty());
    assert(Invite("Alex\nhas invited you to their party!",0,false,false) == "Alex");
    assert(Invite(std::string(1025,'A'),0,false,false).empty());
    // The author's logs (2026-12-28): four real invites, "<8> wants you to join their party!", were not read. One letter this
    // file did not know threw the whole line away. Whatever stands around the name goes; the words and the name have to be right.
    const auto invites = [](const std::string& line) { return Invite(line, 0, false, false); };
    for (const char* code : {"g", "h", "i", "j", "m", "n", "p", "q", "s", "t", "u", "v", "x", "G"})   // Bedrock's newer colours, and any other
        assert(invites(std::string("\xc2\xa7") + code + "Alex\xc2\xa7r \xc2\xa7" + code + "wants you to join their party!") == "Alex");
    assert(Clean("\xc2\xa7xAlex") == "Alex" && Clean("Alex\xc2\xa7") == "Alex" && Clean("\xc2\xa7\xe3\x81\x82" "Alex") == "Alex");
    assert(invites("\nAlex wants you to join their party!\n") == "Alex" && invites("\r\n Alex wants you to join their party! \t") == "Alex");
    assert(invites("Alex\xc2\xa0wants you to join their party!") == "Alex");                             // a space of another kind
    assert(invites("\xe2\x80\x8b" "Al\xe2\x81\xa0" "ex wants you to join their party!\xef\xbb\xbf") == "Alex");   // letters without a width
    for (const char* sign : {"\xee\x84\x80", "\xef\xa3\xbf", "\xf3\xb0\x80\x80", "\xe2\x98\x85", "\xe2\x9c\xa6 ", "\xc2\xbb ", "\xf0\x9f\x91\x91", "\"", "[", "* "}) {
        assert(invites(std::string(sign) + "Alex wants you to join their party!") == "Alex");
        assert(invites(std::string("Alex") + sign + " wants you to join their party!") == "Alex");
    }
    assert(invites("Alex wants you to join their party! \xee\x84\x80") == "Alex");
    // Still nobody else's name: letters of any alphabet belong to it, and two things in front of the words are no name.
    assert(invites("\xe3\x81\x82" "Alex wants you to join their party!").empty() && invites("Al\xc3\xa9x wants you to join their party!").empty());
    assert(invites("Other \xc2\xbb Alex wants you to join their party!").empty() && invites("[Other] Alex wants you to join their party!").empty());
    assert(invites("Other\nAlex wants you to join their party!") == "Other Alex");   // (a name nobody has registered)
    assert(invites(" wants you to join their party!").empty() && invites("\xe2\x98\x85 wants you to join their party!").empty());
    assert(AcceptCommand("Test Player") == "/party accept \"Test Player\"");
    for (auto invalid : {"", " Alex", "Alex ", "Alex\n", "Alex\"", "Alex;op", "@a", "こんにちは"})
        assert(AcceptCommand(invalid).empty());
    assert(NoInviteReply("§cその人から招待は来ていません！", 0, false));
    assert(NoInviteReply("その人から招待が来ていません", 6, false));
    for (auto reply : {"NO INVITE from that player", "They have not invited you",
                       "You don't have an invite", "You do not have an invite", "No pending invite"})
        assert(NoInviteReply(reply, 6, false));
    assert(!NoInviteReply("No invite", 0, true));
    assert(!NoInviteReply("No invite", 1, false));
    assert(!NoInviteReply("Alex wants you to join their party!", 0, false));
    assert(AcceptAnyCommand() == "/party accept");
    assert(TooFastReply("\xc2\xa7" "cYou're issuing commands too quickly, try again later.", 0, false));
    assert(!TooFastReply("You're issuing commands too quickly, try again later.", 0, true));
    assert(!TooFastReply("Alex wants you to join their party!", 0, false));

    // ---- Inbox: what is sent, and when.
    const auto on = [](uint64_t at, std::initializer_list<const char*> names) {
        Config k{}; k.at = at; k.enabled = 1;
        for (auto n : names) std::strcpy(k.tags[k.count++], n);
        return k;
    };
    const std::string alex = "/party accept \"Alex\"", bob = "/party accept \"Bob\"";
    // One pass of the game tick at `now`: the command it sends ("" for none).
    const auto tick = [&](Inbox& in, uint64_t now, bool hive = true) {
        const auto s = in.Tick(on(now, {"aLEX", "Bob"}), hive, now);
        if (s) in.Sent(*s, true, now);
        return s ? s->command : std::string{};
    };
    {   // The invite is accepted at once, as Hive writes the name, and only once.
        Inbox in; in.Invited("Alex", 100000);
        assert(tick(in, 100050) == alex); for (uint64_t t = 100100; t < 130000; t += 50) assert(tick(in, t).empty());
    }
    {   // The same line twice (within DuplicateMs) is one invite.
        Inbox in; in.Invited("Alex", 100000); assert(tick(in, 100050) == alex);
        in.Invited("Alex", 100400); for (uint64_t t = 100450; t < 110000; t += 50) assert(tick(in, t).empty());
    }
    {   // The same friend invites again 10 s later: accepted again (was ignored for 30 s).
        Inbox in; in.Invited("Alex", 100000); assert(tick(in, 100050) == alex);
        in.Invited("ALEX", 110000); assert(tick(in, 110050) == "/party accept \"ALEX\"");
    }
    {   // An invite too soon after a command waits for Hive's pause (was thrown away).
        Inbox in; in.Invited("Alex", 100000); assert(tick(in, 100050) == alex);
        in.Invited("Bob", 101000); assert(tick(in, 101050).empty()); assert(tick(in, 103049).empty()); assert(tick(in, 103050) == bob);
    }
    {   // A loading screen, or being between two Hive servers: the invite waits (was thrown away).
        Inbox in; in.Invited("Alex", 100000);
        assert(tick(in, 100050, false).empty()); assert(tick(in, 106000, false).empty()); assert(tick(in, 108000) == alex);
        in.Invited("Bob", 200000); assert(tick(in, 200000 + InviteLifeMs + 1).empty()); assert(in.Dropped() == Drop::Late);
    }
    {   // The HUD's settings are old for a moment: the invite waits for new ones; switched off: it is dropped.
        Inbox in; in.Invited("Alex", 100000);
        assert(!in.Tick(on(90000, {"Alex"}), true, 100050)); assert(!in.Tick(Config{}, true, 100100)); assert(tick(in, 100150) == alex);
        in.Invited("Bob", 120000); auto off = on(120050, {"Bob"}); off.enabled = 0;
        assert(!in.Tick(off, true, 120050)); assert(in.Dropped() == Drop::Off); assert(tick(in, 120100).empty());
    }
    {   // Not on the list: nothing is sent, and it says so once.
        Inbox in; in.Invited("Stranger", 100000);
        assert(tick(in, 100050).empty()); assert(in.Dropped() == Drop::NotListed); assert(in.Dropped() == Drop::None); assert(tick(in, 100100).empty());
    }
    {   // The command could not be sent: tried again on the next tick.
        Inbox in; in.Invited("Alex", 100000);
        const auto s = in.Tick(on(100050, {"Alex"}), true, 100050); assert(s); in.Sent(*s, false, 100050);
        assert(tick(in, 100100) == alex);
    }
    {   // Hive has no invite under that name (someone who is not the leader): once without a name, RetryDelayMs later.
        Inbox in; in.Invited("Alex", 100000); assert(tick(in, 100050) == alex);
        assert(in.NoInvite(100200)); assert(!in.NoInvite(100250));
        assert(tick(in, 103049).empty()); assert(tick(in, 103050) == "/party accept");
        assert(!in.NoInvite(103300)); for (uint64_t t = 103350; t < 120000; t += 50) assert(tick(in, t).empty());
        assert(!in.NoInvite(130000));
    }
    {   // "You're issuing commands too quickly": the same command again after the pause, twice at most.
        Inbox in; in.Invited("Alex", 100000); assert(tick(in, 100050) == alex);
        assert(in.TooFast(100200)); assert(tick(in, 103199).empty()); assert(tick(in, 103200) == alex);
        assert(in.TooFast(103400)); assert(tick(in, 106400) == alex);
        assert(!in.TooFast(106600)); for (uint64_t t = 106650; t < 120000; t += 50) assert(tick(in, t).empty());
        assert(!in.TooFast(130000));   // a command the player typed
    }
    {   // It worked: "too quickly" after that is about a command the player typed.
        Inbox in; in.Invited("Alex", 100000); assert(tick(in, 100050) == alex); assert(in.Joined(100300)); assert(!in.Joined(100350));
        assert(!in.TooFast(101000)); assert(tick(in, 104000).empty());
    }
    {   // An invite that arrives while a command is being sent is not lost.
        Inbox in; in.Invited("Alex", 100000); const auto s = in.Tick(on(100050, {"Alex", "Bob"}), true, 100050); assert(s);
        in.Invited("Bob", 100050); in.Sent(*s, true, 100051); assert(tick(in, 103060) == bob);
    }
    {   // Refused as too fast while the accept without a name was tried: that one is what goes again.
        Inbox in; in.Invited("Alex", 100000); assert(tick(in, 100050) == alex); assert(in.NoInvite(100200));
        assert(tick(in, 103050) == "/party accept"); assert(in.TooFast(103200)); assert(tick(in, 106200) == "/party accept");
    }
    {   // A new invite takes the place of a retry; Reset forgets everything.
        Inbox in; in.Invited("Alex", 100000); assert(tick(in, 100050) == alex); assert(in.NoInvite(100200));
        in.Invited("Bob", 100500); assert(tick(in, 103050) == bob);
        in.Invited("Alex", 110000); in.Reset(); assert(tick(in, 110050).empty());
    }

    // ---- What the menu says goes back to "waiting" by itself.
    assert(ShownStatus(Status::Sent, 100000, 100000 + StatusMs) == Status::Sent);
    assert(ShownStatus(Status::Sent, 100000, 100001 + StatusMs) == Status::Ready);
    assert(ShownStatus(Status::UnknownFormat, 100000, 100001 + StatusMs) == Status::Ready);

    // ---- The log's picture of a line that was not read: Hive's own words, never a name or anything else.
    assert(Shape("RulingWeb9802 wants you to join their party!") == "<13> wants you to join their party!");
    assert(Shape("\xc2\xa7" "aYou \xc2\xa7" "fjoined Alex's party.") == "You joined <4>'s party. [codes af]");
    assert(Shape("Secret 1234 words") == "<6> <4> <5>");
    // What stands in a word it does not know, as the kind of letter only: this decides what an unread line had in it.
    assert(Shape("\xee\x84\x80 Alex") == "<3: U+E1xx> <4>");
    assert(Shape("\xe2\x98\x85\xee\x84\x80\xee\x84\x81" "Alex5 wants") == "<14: U+26xx, U+E1xx, 5 plain> wants");
    assert(Shape("\n\xc2\xa7gAlex\xc2\xa7r wants\xc2\xa7g") == "<4> wants [codes gr] [control 0a]");
    assert(Shape("Al\"ex") == "<5: U+00xx, 4 plain>");
    assert(LooksLikeInvite("Alex wants you to join Bob's party!")); assert(LooksLikeInvite("New party invitation")); assert(LooksLikeInvite("Alex sent you a party request"));
    assert(LooksLikeJoined("You joined the party")); assert(!LooksLikeJoined("Alex wants you to join their party!")); assert(!LooksLikeJoined("Joined"));
    assert(!LooksLikeInvite("You joined the party")); assert(!LooksLikeInvite("Alex joined the party!")); assert(!LooksLikeInvite("Hello"));

    // ---- The box in the menu: Japanese input's wide letters and stray spaces are the same name.
    assert(TypedTag(L"\uFF32\uFF55ling\uFF37eb\uFF19\uFF18") == "RulingWeb98");
    assert(TypedTag(L"  Test\u3000Player \n") == "Test Player"); assert(TypedTag(L"RulingWeb9802") == "RulingWeb9802");
    assert(TypedTag(L"\u3053\u3093").empty()); assert(TypedTag(L"").empty()); assert(TypedTag(L"a;b").empty());
    std::cout << "PASS: party names, lease, host, invite parser, command safety and when each accept is sent\n";
}
