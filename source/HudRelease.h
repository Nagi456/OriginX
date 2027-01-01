#pragma once
// Which build this HUD is: "r58" = the general release, "r58-test350" = a moderators' test build, "dev" = built by
// hand. build.sh and build-hud.yml set MYCLIENT_RELEASE from ORIGINX_RELEASE, as tools/build_client.py does for the DLL
// (client/ReleaseTag.h), and tools/package_update.py refuses a HUD whose name is not the release it is packed as.
//
// The general release leaves out what is not ready for everyone (docs/operating-policy.md, author 2026-12-24): Replay.
// Left out means nowhere in the menu, no key, and nothing running for it: the DLL keeps every packet of the session
// while the HUD asks for it, so that a recording can start mid-game.
#include <string_view>

#ifndef MYCLIENT_RELEASE
#define MYCLIENT_RELEASE "dev"
#endif

namespace HudRelease {

[[gnu::used]] inline constexpr char kMarker[] = "OriginX HUD release " MYCLIENT_RELEASE;

// 'r' and digits only
constexpr bool IsGeneral(std::string_view tag)
{
    if (tag.size() < 2 || tag[0] != 'r') return false;
    for (const char c : tag.substr(1))
        if (c < '0' || c > '9') return false;
    return true;
}

inline constexpr bool kGeneral = IsGeneral(MYCLIENT_RELEASE);
inline constexpr bool kReplay = !kGeneral;
inline constexpr bool kDiscordStatus = !kGeneral;   // until it was seen in the real Discord (test403)

}  // namespace HudRelease
