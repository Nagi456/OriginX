// Fast Inventory through the game's own Screen Animations setting (ScreenAnimations.h).
#include "../ScreenAnimations.h"
#include <cassert>
#include <cstdio>
using namespace MyClientScreens;
// The game: applies what the switch asks for; `saved` = options.txt, written when the test says so.
struct Game { bool on; bool saved; Keeper keeper; std::optional<bool> note;
    void Frame(bool wanted) { const Step s = keeper.Next(wanted, on); if (s.set) on = *s.set; if (s.noteChanged) note = keeper.Note(); }
    void Save() { saved = on; }
    void Restart() { on = saved; keeper = Keeper(note); } };
int main()
{
    {   // on and off in one session
        Game g{true, true};
        g.Frame(false); assert(g.on && !g.note);
        g.Frame(true); assert(!g.on && g.note == true);
        g.Frame(true); assert(!g.on);
        g.Frame(false); assert(g.on);
    }
    {   // the player's own setting is off: never changed, never switched on afterwards
        Game g{false, false};
        g.Frame(true); assert(!g.on && !g.note);
        g.Frame(false); assert(!g.on);
        g.on = true; g.Frame(false); assert(g.on);   // the player's own choice later stays
    }
    {   // the game wrote options.txt while it was on, then closed or crashed: the next start puts the setting back
        Game g{true, true};
        g.Frame(true); g.Save(); g.Restart(); assert(!g.on);
        g.Frame(false); assert(g.on);
        g.Restart();                                  // ...even when that session never saved options.txt
        g.Frame(false); assert(g.on);
        g.Save(); g.Restart(); g.Frame(false); assert(g.on && !g.note);   // saved right: nothing left to remember
        g.on = false; g.Frame(false); assert(!g.on);
    }
    {   // on again after such a start: the remembered value is still the player's, not the changed one
        Game g{true, true};
        g.Frame(true); g.Save(); g.Restart();
        g.Frame(true); assert(!g.on && g.note == true);
        g.Frame(false); assert(g.on);
    }
    {   // switched off, then the player turns the game's own setting off: it stays off, also after a restart
        Game g{true, true};
        g.Frame(true); g.Frame(false); assert(g.on);
        g.on = false; g.Frame(false); assert(!g.on && !g.note);
        g.Save(); g.Restart(); g.Frame(false); assert(!g.on);
    }
    {   // on the whole time: a setting switched back on in the game's screen goes off again
        Game g{true, true};
        g.Frame(true); g.on = true; g.Frame(true); assert(!g.on);
        g.Frame(false); assert(g.on);
    }
    {   // the title's picture only turns while the setting is on (author, 2026-12-26): held off in a world, the player's own outside it
        assert(HeldOff(true, true) && !HeldOff(true, false) && !HeldOff(false, true) && !HeldOff(false, false));
        Game g{true, true};
        const auto frame = [&g](bool inWorld) { g.Frame(HeldOff(true, inWorld)); return g.on; };
        assert(frame(false));                        // title
        assert(!frame(true) && !frame(true));        // joined
        assert(frame(false) && frame(false));        // left: it turns again
        assert(!frame(true)); g.Save(); g.Restart(); // the game ended in a world, with the file written there
        assert(frame(false) && !frame(true) && frame(false));
        g.on = false; assert(!frame(false) && !g.note);   // switched off by the player on the title: stays off
        assert(!frame(true) && !frame(false));
    }
    {   // SettingHold: a setting held on (Auto Jump) and one held off, both given back
        MyClientScreens::SettingHold on(true), off(false);
        bool jump = false, hidden = true;
        const auto step = [](MyClientScreens::SettingHold& h, bool wanted, bool& value) { const auto s = h.Next(wanted, value); if (s.set) value = *s.set; };
        step(on, true, jump); step(off, true, hidden);
        assert(jump && !hidden && on.Noted() && off.Noted());
        step(on, false, jump); step(off, false, hidden);
        assert(!jump && hidden);
        // Already as wanted: the player's own, nothing noted and nothing changed afterwards.
        MyClientScreens::SettingHold own(true); bool mine = true;
        step(own, true, mine); step(own, false, mine);
        assert(mine && !own.Noted());
    }
    std::puts("screen animations ok");
}
