#include "../TextureReloadPolicy.h"
#include <cassert>
int main() {
    using MyClientTexturePolicy::AllowInWorld;
    using MyClientTexturePolicy::IsTitleForReload;
    assert(IsTitleForReload(false, false, "start_screen"));
    assert(!IsTitleForReload(false, false, "settings_screen"));
    assert(!IsTitleForReload(false, false, "progress_screen"));
    assert(!IsTitleForReload(true, false, "start_screen"));
    assert(!IsTitleForReload(false, true, "start_screen"));
    MyClientTexturePolicy::StartupTitleReload startup;
    // Login/settings/loading must not enqueue one startup attempt every four seconds.
    for (uint64_t now : {1u, 4001u, 8001u, 12001u}) assert(!startup.Due(now, false, false));
    assert(!startup.Due(13000, true, false));
    assert(!startup.Due(16999, true, false));
    assert(startup.Due(17000, true, false)); // title path has no dependency on liveReady
    assert(!startup.Due(21000, true, true)); // existing deferred/pending request owns retry
    assert(!startup.Due(22000, false, false));
    assert(!startup.Due(23000, true, false));
    assert(startup.Due(27000, true, false));

    // The first title reload waits for the title doll: a reload in the middle of the doll's first texture load left it
    // empty until a world was joined. Bounded, and only once.
    using First = MyClientTexturePolicy::FirstTitleReload;
    using Packs = MyClientTexturePolicy::PlacedPacks;
    using Do = First::Do;
    const Packs none{}, loading{true, true, false}, there{true, false, true}, lacking{true, false, false};
    First first;
    assert(first.Next(1000, false, false, none) == Do::Reload);   // not on the title: the reload's own rules decide
    assert(first.Next(2000, true, false, none) == Do::Wait);
    assert(first.Next(2600, true, false, none) == Do::Wait);
    assert(first.Next(2700, true, true, none) == Do::Reload);     // doll built
    first.Began();
    assert(first.Next(2800, true, false, none) == Do::Reload);    // later reloads (Done in the texture page) start at once
    assert(first.Next(2900, true, false, there) == Do::Reload);
    First slow;
    assert(slow.Next(5000, true, false, none) == Do::Wait);
    assert(slow.Next(7999, true, false, none) == Do::Wait);
    assert(slow.Next(8000, true, false, none) == Do::Reload);     // no doll within 3 s: go on without it
    First left;
    assert(left.Next(100, true, false, none) == Do::Wait);
    assert(left.Next(200, false, false, none) == Do::Reload);     // left the title: count again on return
    assert(left.Next(9000, true, false, none) == Do::Wait);
    assert(left.Next(11999, true, false, none) == Do::Wait);

    // The packs were in place before the game started. In half of the author's starts the game was done reading at once, in
    // the others 2 to 4 s later, and the doll was built before that had been noticed: everything was read a second time, and
    // the whole home screen stopped for 0.3 to 2.9 s.
    First quick;
    assert(quick.Next(1000, true, false, there) == Do::Nothing);
    First busy;
    assert(busy.Next(1000, false, false, loading) == Do::Wait);   // asked before the title is up (toast_screen)
    assert(busy.Next(1100, true, false, loading) == Do::Wait);
    assert(busy.Next(2000, true, true, loading) == Do::Wait);     // the doll is built, the game still reads
    assert(busy.Next(5100, true, true, loading) == Do::Wait);
    assert(busy.Next(5200, false, true, loading) == Do::Wait);    // the player went on to the server list
    assert(busy.Next(5300, false, true, there) == Do::Nothing);
    First missing;                                                // it is done and does not have them: read again, as before
    assert(missing.Next(1000, true, true, loading) == Do::Wait);
    assert(missing.Next(3000, true, true, lacking) == Do::Reload);
    First never;                                                  // it never says that it is done
    assert(never.Next(1000, true, true, loading) == Do::Wait);
    assert(never.Next(20999, true, true, loading) == Do::Wait);
    assert(never.Next(21000, true, true, loading) == Do::Reload);
    First changed;                                                // the player switched a pack while the game was reading
    assert(changed.Next(1000, true, true, loading) == Do::Wait);
    assert(changed.Next(1500, true, true, none) == Do::Reload);

    assert(AllowInWorld(1, false, false));
    assert(!AllowInWorld(0, false, false));
    assert(!AllowInWorld(2, false, false));
    assert(!AllowInWorld(1, true, false));
    assert(!AllowInWorld(1, false, true));
    assert(!AllowInWorld(2, false, true));
}
