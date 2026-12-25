// g++ -std=c++17 -Wall -Wextra -Werror -I. tests/launcher_client_offer.cpp -o /tmp/co && /tmp/co
#include "launcher/ClientOffer.h"
#include <cassert>
#include <string>

using MyClientLauncher::ClientOffer;
using MyClientLauncher::GateClientOffer;
using MyClientLauncher::LauncherTakesBar;
using MyClientLauncher::LookAgainAfterClientUpdate;
using MyClientLauncher::Offer;

int main()
{
    ClientOffer offer;
    // The chosen version's DLL is not saved: Home offers it.
    GateClientOffer(offer, true, L"OriginX test (26.51.1)");
    assert(offer.offered && !offer.done && offer.detail == L"OriginX test (26.51.1)");
    // Switched to another version without updating (author 2026-11-29): the offer names the version now chosen,
    // not the one it was first made for.
    GateClientOffer(offer, true, L"OriginX test (26.62.1)");
    assert(offer.offered && !offer.done && offer.detail == L"OriginX test (26.62.1)");
    // A version whose DLL is saved: no offer.
    GateClientOffer(offer, false, L"OriginX test (26.60.5)");
    assert(!offer.offered);
    // Updated: the done offer stays (Launch takes it away) while that version is chosen...
    GateClientOffer(offer, true, L"OriginX test (26.45.1)");
    offer.done = true;
    GateClientOffer(offer, false, L"OriginX test (26.45.1)");
    assert(offer.offered && offer.done);
    // ...and another missing version is offered afresh.
    GateClientOffer(offer, true, L"OriginX test (26.51.1)");
    assert(offer.offered && !offer.done && offer.detail == L"OriginX test (26.51.1)");

    // A client update and a launcher update at once (author, 2026-12-22: after the client's update the launcher's
    // was offered only after a restart).
    // Found first: the launcher goes first, also over the client's standing offer.
    assert(LauncherTakesBar(true, false, Offer::None));
    assert(LauncherTakesBar(true, false, Offer::Client));
    // Found while the client's update runs: that one is not disturbed (up to launcher 62 it was, and "updated" then
    // stood for both)...
    assert(!LauncherTakesBar(true, true, Offer::Client));
    // ...and once it is done the launcher takes the bar, over the client's "updated".
    assert(LauncherTakesBar(true, false, Offer::Client));
    // Offered already, or nothing found: the bar stays as it is.
    assert(!LauncherTakesBar(true, false, Offer::Launcher) && !LauncherTakesBar(true, true, Offer::Launcher));
    assert(!LauncherTakesBar(false, false, Offer::None) && !LauncherTakesBar(false, false, Offer::Client));
    // The client's update is done: ask for a newer launcher, unless one is found already or a check is still out.
    assert(LookAgainAfterClientUpdate(false, false));
    assert(!LookAgainAfterClientUpdate(true, false));
    assert(!LookAgainAfterClientUpdate(false, true));
    return 0;
}
