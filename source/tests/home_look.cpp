// Home Screen: the pack's title screen (layout C on background A, chosen by the author on 2026-12-27) and its button pictures.
// `--dump` prints the JSON for tests/test_home_look_ui.py.
#include "gradient_look.h"
#include "../HomeBackdrop.h"
#include "../HomeLook.h"
#include <cmath>
#include <cassert>
#include <cstring>
#include <iostream>
#include <set>

static bool Has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

int main(int argc, char** argv)
{
    const std::string json = HomeLook::Json();
    if (argc > 1 && std::strcmp(argv[1], "--dump") == 0) { std::cout << json; return 0; }

    // The screen shows our own content, so a texture pack's title screen does not show through it.
    assert(Has(json, "\"$screen_content\": \"start.originx_home_content\""));
    // The game's own buttons, so a press does what it always did.
    for (const char* b : {"@start.play_button\"", "@start.settings_button\"", "@start.realms_button\"", "@start.store_button\"",
                          "@start.dressing_room_button\"", "@start.profile_button\"", "@start.inbox_button\"", "@start.xbl_signin_button\"",
                          "@friendsbutton.button_base\"", "@friendsbutton.social_notification_icon_panel\"", "@start.skin_viewer_panel\"", "@start.main_buttons_panel_new_player_flow\""})
        assert(Has(json, b));
    // Layout C: four buttons of one size under each other, in this order, and Inbox + Profile at the bottom left.
    size_t last = 0;
    for (const char* b : {"\"play\": { \"type\": \"panel\", \"size\": [ \"100%\", 26 ]", "\"settings\": { \"type\": \"panel\", \"size\": [ \"100%\", 26 ]",
                          "\"realms\": { \"type\": \"panel\", \"size\": [ \"100%\", 26 ]", "\"store\": { \"type\": \"panel\", \"size\": [ \"100%\", 26 ]"}) {
        const size_t at = json.find(b);
        assert(at != std::string::npos && at > last);
        last = at;
    }
    const size_t corner = json.find("\"originx_home_corner\": {");
    assert(corner != std::string::npos && json.find("\"anchor_from\": \"bottom_left\"", corner) != std::string::npos);
    // Mojang's line and the version stay.
    assert(Has(json, "@start.text_panel\""));
    // Advertisements, the sale ribbon, the yellow splash text and the title picture do not come back.
    for (const char* gone : {"gathering", "banner", "splash", "store_button_art", "play_button_art", "sale", "title_panel", "textures/ui/title"})
        for (size_t at = 0; (at = json.find(gone, at)) != std::string::npos; ++at)
            assert(at > 4 && json.compare(at - 4, std::strlen(HomeLook::kButton), HomeLook::kButton) == 0);   // "mainbanners_transparency": only the name of our dark box

    std::set<std::string> names;
    for (const auto& [name, p] : HomeLook::Pictures()) {
        assert(names.insert(name).second && Has(json, "textures/ui/" + std::string(name) + "\""));
        assert(p.w > 0 && p.h > 0 && p.px.size() == static_cast<size_t>(p.w) * static_cast<size_t>(p.h));
        // Round corners: clear outside, and the picture is the same from the left and from the right.
        assert(p.px.front() >> 24 == 0 && p.px.back() >> 24 == 0);
        for (int y = 0; y < p.h; ++y)
            for (int x = 0; x < p.w; ++x)
                assert(p.px[static_cast<size_t>(y * p.w + x)] == p.px[static_cast<size_t>(y * p.w + p.w - 1 - x)]);
    }
    // Every picture has a name the game ships a picture under itself (in all six versions) and uses nowhere. A name only our pack
    // has becomes the magenta stand-in whenever the pack is away for a moment, as in the reload right after the first home
    // screen (author 2026-12-28, still so in test382 after two repairs of the timing). These fall back to the game's picture.
    assert(names == (std::set<std::string>{HomeLook::kPlay, HomeLook::kPlayHover, HomeLook::kButton, HomeLook::kButtonHover}));
    // Test383 fell back to grey boxes and a green corner, and the author saw them (2026-12-29). Now the DLL gives these pictures
    // whichever pack the game reads them from (HomePictures.h), and should that fail, what the game has under these names is a black
    // box like our dark ones and a few faint dots; Play has its blue painted under it by the game. The boxes' names come with a
    // stretching file of the game's own, so ours is asked for as well.
    assert(std::string(HomeLook::kButton) == "mainbanners_transparency" && std::string(HomeLook::kButtonHover) == "coin_button_borderless");
    assert(std::string(HomeLook::kPlay) == "promotion_slot" && std::string(HomeLook::kPlayHover) == "divider" && std::string(HomeLook::kMark) == "hint_burst_small");
    {
        const size_t play = json.find("\"play\": { \"type\": \"panel\""), under = json.find("\"under\": {", play), button = json.find("@start.play_button\"", play);
        assert(play != std::string::npos && under < button);   // drawn first
        const std::string paint = json.substr(under, json.find('}', under) - under);
        double c[4];
        for (const char* key : {"\"color1\": ", "\"color2\": "}) {
            assert(std::sscanf(paint.c_str() + paint.find(key) + std::strlen(key), "[ %lf, %lf, %lf, %lf ]", c, c + 1, c + 2, c + 3) == 4 && c[3] == 1);
            const auto blue = HomeLook::Pictures().front().second;   // Play's own colour, so nothing shows at its edge
            const uint32_t want = blue.px[static_cast<size_t>(blue.h / 2 * blue.w + blue.w / 2)];
            for (int i = 0; i < 3; ++i) assert(static_cast<uint32_t>(c[i] * 255 + 0.5) == (want >> (16 - 8 * i) & 255));
        }
        assert(Has(paint, "\"gradient_renderer\"") && Has(paint, "\"size\": [ \"100% - 2px\", \"100% - 2px\" ]"));   // inside the picture's line
    }
    assert(!Has(json, "textures/ui/originx") && std::string(HomeLook::Json()).find("textures/ui/originx") == std::string::npos);
    // The dark layer over the background is painted by the game itself (gradient_renderer), not a picture. The game looks only
    // once whether a picture is its magenta stand-in and draws it unasked from the next frame on: while the packs were read
    // again our full-screen picture turned the whole home screen pink (author 2026-12-28; read in 26.51.1's image draw).
    assert(!Has(json, "originx_home/shade") && Has(json, "textures/ui/" + std::string(HomeLook::kMark) + "\""));
    const auto part = [&](const std::string& from, size_t length) { const size_t at = json.find(from); assert(at != std::string::npos); return json.substr(at, length); };
    const auto coat = GradientLook::Read(json, "\"shade\": {");
    // The even half of the dark is in the background pictures themselves (HomeBackdrop::Darken), so it is there before this screen
    // is drawn, e.g. on the way back from PLAY (author 2026-12-30). With pictures from before that, the screen paints it.
    assert(coat.size() == 2);
    const std::string before = HomeLook::Json(false);
    const auto old = GradientLook::Read(before, "\"shade\": {");
    assert(old.size() == 3 && HomeLook::DarkSky("v3-12345678-9") && !HomeLook::DarkSky("12345678-9") && !HomeLook::DarkSky(""));
    for (int i = 0; i <= 100; ++i) {
        // The look the author approved: 0.62 at the top, 0.50 at 45 %, 0.74 at the bottom, always the same indigo.
        const double y = i / 100.0, want = y < 0.45 ? 0.62 - 0.12 * y / 0.45 : 0.50 + 0.24 * (y - 0.45) / 0.55;
        assert(std::fabs(1 - (1 - GradientLook::Alpha(coat, 0.5, y)) * (1 - HomeBackdrop::kDark) - want) < 0.005);
        assert(std::fabs(GradientLook::Alpha(old, 0.5, y) - want) < 0.005);
    }
    for (const auto& c : old) assert(GradientLook::Indigo(c, 0x080D1E));
    // Every picture of ours says whether it keeps its shape (the game's default is to keep it).
    size_t pictures = 0, told = 0;
    for (size_t at = 0; (at = json.find("\"type\": \"image\"", at)) != std::string::npos; ++at, ++pictures)
        told += json.substr(at, json.find('}', at) - at).find("\"keep_ratio\": ") != std::string::npos;
    assert(pictures == 1 && told == pictures);
    // A picture the game cannot find is drawn as its magenta stand-in - the shade over the whole screen - unless told not to.
    for (size_t at = 0; (at = json.find("\"texture\": \"textures/ui/originx_", at)) != std::string::npos; ++at)
        if (!Has(json.substr(at, json.find('}', at) - at), "\"allow_debug_missing_texture\": false")) { std::cerr << "stand-in " << json.substr(at, 60) << "\n"; return 1; }
    // Social had the game's square frame around our round one, and its dark icon could hardly be seen.
    const std::string social = part("\"originx_home_social\": {", 1100);
    assert(Has(social, "\"$button_state_panel\": \"start.originx_home_fitting_panel\"") && !Has(json, "light_border_default_color"));
    assert(!Has(part("\"originx_home_fitting_panel\": {", 700), "focus_border") && Has(social, "friendsbutton.friendsdrawer_hover_button_content"));
    // The red "unread" mark sat under the letter: on the button's corner and above the letter, like the game's.
    assert(Has(part("@start.inbox_button_unread_panel\"", 90), "\"layer\": 12, \"offset\": [ 2, -3 ]"));
    // "Dressing Room" filled its button to the edge; narrow windows still keep it inside the screen.
    assert(Has(json, "\"size\": [ 100, \"100%\" ], \"max_size\": [ \"100%\", \"100%\" ]"));
    std::cout << "home_look ok\n";
}
