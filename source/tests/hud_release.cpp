// What the general release leaves out (author 2026-12-24: Replay stays in the test builds). This file is the general
// build: MYCLIENT_RELEASE is what build.sh passes for `ORIGINX_RELEASE=r58`.
#define MYCLIENT_RELEASE "r58"
#include "../HudRelease.h"
#include "../ConfigShare/Code.h"
#include <cassert>
#include <cstdio>

int main()
{
    using HudRelease::IsGeneral;
    static_assert(IsGeneral("r58") && IsGeneral("r9") && IsGeneral("r1234"));
    // a moderator's test build and one built by hand keep everything
    static_assert(!IsGeneral("r58-test350") && !IsGeneral("dev") && !IsGeneral("") && !IsGeneral("r") && !IsGeneral("58") && !IsGeneral("r58x"));
    static_assert(HudRelease::kGeneral && !HudRelease::kReplay && !HudRelease::kDiscordStatus);
    assert(std::string(HudRelease::kMarker) == "OriginX HUD release r58");

    // A settings code made in a test build with Replay on: the general build neither shows nor applies that one.
    ConfigShare::Snapshot s;
    s.values = {{1, 1}, {22, 1}};
    assert(ConfigShare::FindById(1) && !ConfigShare::FindById(22));
    const auto made = ConfigShare::DecodeCode(ConfigShare::EncodeCode(s, ConfigShare::AllCategories, "a", "b"));
    assert(made.ok() && made.snapshot.values.size() == 1);
    // the same code as a test build writes it, id 22 included
    std::vector<uint8_t> body{ConfigShare::CodeVersion, uint8_t(ConfigShare::SchemaVersion), uint8_t(ConfigShare::Category::Modules), 0, 0, 2, 1, 2, 22, 2};
    const uint32_t crc = ConfigShare::detail::Crc32(body.data(), body.size());
    for (int i = 0; i < 4; ++i) body.push_back(uint8_t(crc >> (8 * i)));
    const auto got = ConfigShare::DecodeCode("OXC." + ConfigShare::detail::Base64UrlEncode(body));
    assert(got.ok() && got.snapshot.values.size() == 1 && got.snapshot.Find(1) && !got.snapshot.Find(22));
    std::puts("hud_release: ok");
}
