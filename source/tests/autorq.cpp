#include "../AutoRq.h"
#include <cassert>
using namespace MyClientAutoRq;
#define SEC "\xC2\xA7"   // Minecraft colour-code marker
int main() {
    assert(kModeCount == 10 && Command(0).empty() && Command(11).empty());
    assert(Command(1) == "/q SKY" && Command(4) == "/q SKY-MEGA" && Command(5) == "/q BED" && Command(9) == "/q BED-DUELS" && Command(10) == "/q BED-DUELS-DUOS");
    // Which game this is, from the server's answer to "/connection" (author's picture 2026-12-30: SKY-DUOS20). The other lines
    // of the answer hold addresses.
    assert(ServerCode("You are connected to server name SKY-DUOS20") == "SKY-DUOS" && ServerCode(SEC "7You are connected to server name " SEC "bBED7") == "BED");
    assert(ServerCode("You are connected to server name SKY-MEGA") == "SKY-MEGA" && ServerCode("You are connected to server name BED-DUELS-DUOS104 ") == "BED-DUELS-DUOS");
    assert(ServerCode("You are connected to server 10.0.0.1:36003").empty() && ServerCode("You are connected to server name 12").empty());
    assert(ServerCode("Steve: You are connected to server name SKY1").empty() && ServerCode("You are connected to server name sky/op 1").empty());
    assert(ConnectionLine("You are connected to public IP 10.0.0.1") && ConnectionLine(SEC "aYou are connected to server 10.0.0.1:1") && !ConnectionLine("You are connected"));
    assert(Playable("SKY-DUOS") && Playable("SG") && !Playable("HUB") && !Playable("LOBBY") && !Playable("") && !Playable("CS-ABC") && !Playable("REPLAY"));
    using A = Requeue::Act;
    using E = Requeue::Event;
    std::string send;
    {   // a fixed mode, as before: once per death, never on the first sample, never twice within the cooldown
        Requeue g;
        assert(g.Tick("SKY", {true}, 1000, send) == A::None);
        assert(g.Tick("SKY", {false}, 1100, send) == A::None && g.Tick("SKY", {true}, 1200, send) == A::Queue && send == "/q SKY");
        assert(g.Tick("SKY", {true}, 1300, send) == A::None);
        assert(g.Tick("SKY", {false}, 1400, send) == A::None && g.Tick("SKY", {true}, 1500, send) == A::None);
        assert(g.Tick("SKY", {false}, 20000, send) == A::None && g.Tick("SKY", {true}, 21000, send) == A::Queue);
    }
    {   // Bed Wars Solo gives you back while your bed stands: only a death that lasts, or your team's end, counts
        Requeue g;
        g.Tick("BED", {false}, 1000, send);
        for (int t = 2000; t < 8000; t += 50) assert(g.Tick("BED", {true}, t, send) == A::None);
        g.Tick("BED", {false}, 8000, send);
        for (int t = 9000; t < 9000 + 10000; t += 50) assert(g.Tick("BED", {true}, t, send) == A::None);
        assert(g.Tick("BED", {true}, 19000, send) == A::Queue && send == "/q BED");
        g.Tick("BED", {false}, 40000, send);
        assert(g.Tick("BED", {true}, 41000, send) == A::None && g.Tick("BED", {true, E::TeamOut}, 41200, send) == A::Queue);
    }
    {   // a team mode waits for the team
        Requeue g;
        g.Tick("BED-DUOS", {false}, 1000, send);
        assert(g.Tick("BED-DUOS", {true}, 2000, send) == A::None && g.Tick("BED-DUOS", {true}, 60000, send) == A::None);
        assert(g.Tick("BED-DUOS", {true, E::TeamOut}, 60050, send) == A::Queue && send == "/q BED-DUOS");
    }
    {   // Auto: nothing is asked while you play; the first death asks, once
        Requeue g;
        for (int t = 1000; t < 60000; t += 50) assert(g.Tick("", {false}, t, send) == A::None);
        assert(!g.Line("You are connected to public IP 10.0.0.1", 60000));   // typed by the player: shown
        assert(g.Tick("", {true}, 60000, send) == A::Ask && send == "/connection" && g.Tick("", {true}, 60050, send) == A::None);
        assert(g.Line("You are connected to public IP 10.0.0.1", 60100) && g.Line("You are connected to internal IP 10.0.0.2", 60100));
        assert(!g.Line("Red Team has been eliminated!", 60100));
        assert(g.Line("You are connected to server name SKY-DUOS20", 60100) && g.Line("You are connected to server 10.0.0.1:1", 60100));
        assert(!g.Line("You are connected to public IP 10.0.0.1", 60200));    // four lines, no more
        assert(g.Tick("", {true}, 60150, send) == A::None);                   // Duos: the mate still plays
        assert(g.Tick("", {true, E::TeamOut}, 90000, send) == A::Queue && send == "/q SKY-DUOS");
        assert(g.Tick("", {true}, 90050, send) == A::None);
        // the next game is another one: asked again
        g.Tick("", {false}, 120000, send);
        assert(g.Tick("", {true}, 130000, send) == A::Ask);
        g.Line("You are connected to server name SKY3", 130100);
        assert(g.Tick("", {true}, 130150, send) == A::Queue && send == "/q SKY");
    }
    {   // Auto, won: asked while alive, queued when the answer is there
        Requeue g;
        g.Tick("", {false}, 1000, send);
        assert(g.Tick("", {false, E::Over}, 2000, send) == A::Ask && g.Tick("", {false}, 2050, send) == A::None);
        g.Line("You are connected to server name BED-MEGA1", 2100);
        assert(g.Tick("", {false}, 2150, send) == A::Queue && send == "/q BED-MEGA" && g.Tick("", {false}, 2200, send) == A::None);
    }
    {   // no answer: once more after 3 s, then nothing; an answer that names no game: nothing
        Requeue g;
        g.Tick("", {false}, 1000, send);
        int asks = 0;
        for (int t = 2000; t < 60000; t += 50) { const auto a = g.Tick("", {true}, t, send); asks += a == A::Ask; assert(a != A::Queue); }
        assert(asks == 2);
        Requeue h;
        h.Tick("", {false}, 1000, send); h.Tick("", {true}, 2000, send); h.Line("You are connected to server name HUB12", 2100);
        for (int t = 2150; t < 30000; t += 50) assert(h.Tick("", {true}, t, send) == A::None);
    }
    {   // off, or another world: forgets what it saw
        Requeue g;
        g.Tick("SKY", {false}, 1000, send); g.Reset();
        assert(g.Tick("SKY", {true}, 1100, send) == A::None);
    }
    // on the wire: 0 off, 1..10 a fixed mode, 255 the game being played
    assert(Command(kAuto).empty() && Code(1) == "SKY" && Code(10) == "BED-DUELS-DUOS" && Code(kAuto).empty() && kAuto == 255);
    // Team modes wait for the whole team; solo modes (Sky/Bed Solo, Duels 1v1) fire on your own death.
    assert(!TeamMode(1) && TeamMode(2) && TeamMode(4) && !TeamMode(5) && TeamMode(6) && !TeamMode(9) && TeamMode(10));
    assert(!TeamMode(0) && !TeamMode(99));
    // Team elimination: the colour of the team name is compared with your name tag's colour.
    const auto red = TeamEliminated(SEC "c" SEC "lRed Team" SEC "r" SEC "7 has been eliminated!");
    assert(red.found && red.color == 'c' && red.team == "Red");
    const auto blue = TeamEliminated(SEC "9Blue Team has been eliminated!");
    assert(blue.found && blue.color == '9' && blue.team == "Blue");
    const auto plain = TeamEliminated("Yellow Team has been eliminated!");
    assert(plain.found && plain.color == 0 && plain.team == "Yellow");
    const auto jp = TeamEliminated(SEC "a" "\xE7\xB7\x91\xE3\x83\x81\xE3\x83\xBC\xE3\x83\xA0\xE3\x81\xAF\xE5\x85\xA8\xE6\xBB\x85\xE3\x81\x97\xE3\x81\x9F\xEF\xBC\x81");
    assert(jp.found && jp.color == 'a');
    const auto bracket = TeamEliminated(SEC "e[Yellow] Team has been eliminated!");
    assert(bracket.found && bracket.color == 'e' && bracket.team == "Yellow");
    assert(!TeamEliminated("You have been eliminated!").found && !TeamEliminated("Red Team won the game!").found);
    assert(PartyAllSpectating("All members of your party are now spectating") &&
           PartyAllSpectating(SEC "c" SEC "lALL MEMBERS OF YOUR PARTY ARE NOW SPECTATING!") &&
           !PartyAllSpectating("A member of your party is now spectating") && !PartyAllSpectating("Party disbanded"));
    assert(NameColor(SEC "cPlayerName") == 'c' && NameColor(SEC "e[+] " SEC "9LongPlayerName") == '9');
    assert(NameColor("PlayerName") == 0 && NameColor(SEC "l" SEC "bName" SEC "r") == 'b');
    // Game end (any mode): "<name> is the WINNER!", colour codes and case ignored.
    assert(GameOver(SEC "a" SEC "lCyan" SEC "r" SEC "f is the " SEC "6" SEC "lWINNER!"));
    assert(GameOver("Steve123 is the WINNER!") && GameOver("Red Team is the winner!"));
    assert(!GameOver("Steve123 has been ELIMINATED!") && !GameOver("Winner winner") && !GameOver(""));
    return 0;
}
