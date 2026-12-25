#pragma once
// Which build this DLL is: "r58-test130" for a test build, "dev" for one built by hand. tools/build_client.py sets
// MYCLIENT_RELEASE from ORIGINX_RELEASE; tools/package_update.py refuses a test package whose DLL does not carry
// "OriginX release <tag>" for that test number, and the game's log names it on its first line
// (author 2026-11-29: the log did not say which test was running).
#ifndef MYCLIENT_RELEASE
#define MYCLIENT_RELEASE "dev"
#endif
namespace MyClientRelease {
inline constexpr char kMarker[] = "OriginX release " MYCLIENT_RELEASE;
inline constexpr const char* Tag() { return kMarker + sizeof("OriginX release ") - 1; }
}
