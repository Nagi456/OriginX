#include "HudSession.h"
#include <cassert>
int main() {
    HudSession::Identity identity;
    assert(!identity.Observe(10));
    assert(!identity.Observe(10));
    assert(identity.Observe(20));
    assert(!identity.Observe(20));
    assert(identity.Observe(0));
    assert(!identity.Observe(30));

    // The packs are written once for each game, when it draws its first picture. test363's log (2026-12-26): the game drew
    // nothing for 3.4 s while a world was loading, was taken for closed, and its packs were deleted under it.
    HudSession::PacksForGame packs;
    assert(!packs.First(0, true) && !packs.First(40, false));
    assert(packs.First(40, true));
    assert(!packs.First(40, true));
    assert(!packs.First(40, false));   // a long load, or minimized
    assert(!packs.First(40, true));    // and back: nothing to write again
    assert(packs.First(41, true));     // another game

    // Closing: the folders go once the game's process has ended. While it still runs, or another game has started
    // meanwhile (its packs are already in the same folders), they stay.
    using HudSession::CleanUp;
    using HudSession::CleanUpFor;
    assert(CleanUpFor(true, false) == CleanUp::All);
    assert(CleanUpFor(false, false) == CleanUp::ListOnly);
    assert(CleanUpFor(true, true) == CleanUp::Nothing);
    assert(CleanUpFor(false, true) == CleanUp::Nothing);

    // While a game starts, its pack folders and list are left alone until it has read them (it shows the title screen, or a
    // world). The author's log (2026-12-28, the first start after an update): the HUD wrote a new pack 2 s before the game
    // read its list, the game no longer found the pack it knew, and drew every picture only that pack has in pink.
    HudSession::StartHold hold;
    assert(!hold.Holding(0, false, 1000));               // no game: nothing to wait for
    assert(hold.Holding(50, false, 1000) && hold.Holding(50, false, 30000));
    assert(!hold.Holding(50, true, 30100));
    assert(!hold.Holding(50, false, 30200));             // once read, for the whole game (Settings, a loading screen...)
    assert(hold.Holding(51, false, 40000));              // the next game
    assert(!hold.Holding(51, false, 40000 + HudSession::StartHold::LimitMs));   // a DLL that never says so: not for ever
    HudSession::StartHold late;
    assert(!late.Holding(60, true, 5));                  // OriginX started while the game was open

    // The very first start: the game's own pictures come some seconds after its title screen (author, 2027-01-01: the home
    // screen changed twice, with the game's own look in between).
    HudSession::SkyHold sky;
    assert(sky.Holding(7, false, 1000) && sky.Holding(7, false, 9000));
    assert(!sky.Holding(7, true, 9100));                                  // there: one change, with the background
    assert(!sky.Holding(7, false, 9200));                                 // and never again for this game
    assert(sky.Holding(8, false, 50000));                                 // another game
    assert(!sky.Holding(8, false, 50000 + HudSession::SkyHold::LimitMs)); // pictures that never come: without them
    assert(!sky.Holding(8, false, 90000));
    assert(!sky.Holding(0, false, 1000));                                 // no game: nothing to wait for
}
