#pragma once
// Home's "update required" offer for the OriginX DLL of the chosen game version (MyClientLauncher.cpp
// UpdateLaunchGate). Pure: tests/launcher_client_offer.cpp runs it on Linux.
#include <string>

namespace MyClientLauncher {

struct ClientOffer {
    bool offered = false;   // the banner offers the DLL update
    bool done = false;      // it was fetched (Launch uses the saved copy; Launch clears the offer)
    std::wstring detail;    // what the banner names: channel and game version
};

// missing = the chosen version's DLL is not saved; detail = that version's banner text.
// 2026-11-29 (author): switching to another version without updating kept the first version's offer. A standing
// offer now follows the chosen version.
inline void GateClientOffer(ClientOffer& offer, bool missing, const std::wstring& detail)
{
    if (missing && (!offer.offered || offer.done || offer.detail != detail))
    {
        offer.offered = true;
        offer.done = false;
        offer.detail = detail;
    }
    else if (!missing && offer.offered && !offer.done) offer.offered = false;
}

// What Home's bar offers. Launcher: the downloaded launcher is put in place when the user presses Update.
// Client: the chosen version's DLL package is not saved yet; Update downloads it without launching.
enum class Offer { None, Launcher, Client };

// A found launcher takes the bar, except from a running update: it waits until that one is done.
inline bool LauncherTakesBar(bool found, bool running, Offer offer) { return found && !running && offer != Offer::Launcher; }

// The client's update is done: is a newer launcher asked for once more? (Author, 2026-12-22: a launcher published
// after this one opened was offered only after a restart.) A check still out brings its own answer.
inline bool LookAgainAfterClientUpdate(bool found, bool checking) { return !found && !checking; }

} // namespace MyClientLauncher
