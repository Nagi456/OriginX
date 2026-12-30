// Pause screen in the client pack (PauseLook.h): layout A, buttons at the left, chosen by the author on 2026-12-27
// ("一時停止画面は左に並べるやつで"). `--dump` prints the JSON for tools/check_home_ui.py.
#include "gradient_look.h"
#include "../PauseLook.h"
#include <cmath>
#include <cassert>
#include <cstring>
#include <iostream>
#include <set>

static bool Has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

int main(int argc, char** argv)
{
    const std::string json = PauseLook::Json();
    if (argc > 1 && std::strcmp(argv[1], "--dump") == 0) { std::cout << json; return 0; }
    const auto part = [&](const std::string& from, size_t length) { const size_t at = json.find(from); assert(at != std::string::npos); return json.substr(at, length); };

    // Our own content, also over a texture pack's pause screen; Minecraft Education keeps its own.
    assert(Has(json, "\"$screen_content\": \"pause.originx_pause_content\"") && Has(json, "\"$screen_content\": \"edu_pause.pause_screen_content\""));
    // The game's own buttons, so a press does what it always did - every one the game can show, also the rare ones.
    for (const char* b : {"@pause.return_to_game_button\"", "@pause.settings_button\"", "@pause.store_button\"", "@pause.store_error_button\"", "@pause.quit_button\"",
                          "@pause.buy_button\"", "@pause.feedback_button_primary\"", "@pause.realms_stories_button\"", "@pause.unread_story_count_panel\"",
                          "@pause.achievements_button_small\"", "@pause.how_to_play_button_small\"", "@pause.take_screenshot_button\"", "@pause.take_screenshot_gamepad_button_with_tooltip\"",
                          "@pause.settings_button_small\"", "@pause.store_button_small\"", "@pause.store_button_small_disabled\"", "@pause.realms_stories_button_small\"",
                          "@pause.dressing_room_button\"", "@pause.dressing_room_button_gamepad\"", "@pause.profile_button\"", "@pause.skin_viewer_panel\"",
                          "@friendsbutton.button_base\"", "@friendsbutton.social_notification_icon_panel\"", "@friendsbutton.friends_drawer_popup\"",
                          "@pause.pause_announcement_panel_grey\"", "@pause.pause_announcement_panel_green\"", "@pause.gamepad_helpers\"", "@pause.keyboard_helpers\"", "@pause.debug_drawer_button_panel\""})
        if (!Has(json, b)) { std::cerr << "missing " << b << "\n"; return 1; }
    // Layout A: at the left, in this order, one size; the small ones under them; the doll at the right.
    const std::string column = part("\"originx_pause_column\": {", 400);
    assert(Has(column, "\"anchor_from\": \"left_middle\"") && Has(column, "\"anchor_to\": \"left_middle\""));
    size_t last = 0;
    for (const char* b : {"{ \"resume@pause.originx_pause_row\"", "{ \"settings@pause.originx_pause_row\"", "{ \"store@pause.originx_pause_row\"", "{ \"quit@pause.originx_pause_row\"", "{ \"small\": {"}) {
        const size_t at = json.find(b);
        if (at == std::string::npos || at <= last) { std::cerr << "order " << b << "\n"; return 1; }
        last = at;
    }
    assert(Has(part("\"originx_pause_player\": {", 300), "\"anchor_from\": \"right_middle\""));
    // A picture the game cannot find is not drawn as its magenta stand-in (the shade covers the whole screen).
    for (size_t at = 0; (at = json.find("\"texture\": \"textures/ui/originx_", at)) != std::string::npos; ++at)
        if (!Has(json.substr(at, json.find('}', at) - at), "\"allow_debug_missing_texture\": false")) { std::cerr << "stand-in " << json.substr(at, 60) << "\n"; return 1; }
    // Resume stands out, the others do not.
    assert(Has(part("\"return_to_game_button@pause.return_to_game_button\"", 420), "textures/ui/" + std::string(HomeLook::kPlay) + "\""));
    assert(Has(part("\"quit_button@pause.quit_button\"", 420), "textures/ui/" + std::string(HomeLook::kButton) + "\""));
    // Every picture says whether it keeps its shape (test371's dark strip).
    size_t pictures = 0, told = 0;
    for (size_t at = 0; (at = json.find("\"type\": \"image\"", at)) != std::string::npos; ++at, ++pictures)
        told += json.substr(at, json.find('}', at) - at).find("\"keep_ratio\": ") != std::string::npos;
    assert(pictures >= 4 && told == pictures);

    // Its own pictures.
    std::set<std::string> names;
    for (const auto& [name, p] : PauseLook::Pictures()) {
        assert(names.insert(name).second && Has(json, "textures/ui/originx_home/" + std::string(name) + "\""));
        assert(p.w > 0 && p.h > 0 && p.px.size() == static_cast<size_t>(p.w) * static_cast<size_t>(p.h));
    }
    assert(names == (std::set<std::string>{"pause_cup", "pause_help", "pause_camera"}));
    // The shade is painted by the game, not a picture (see tests/home_look.cpp: the pink screen): darkest at the left behind
    // the buttons and gone from two thirds on, so the world stays in sight.
    assert(!Has(json, "pause_shade"));
    const auto coat = GradientLook::Read(json, "\"shade\": {");
    assert(!coat.empty());
    double before = 1;
    for (int i = 0; i <= 100; ++i) {
        const double x = i / 100.0, t = std::fmin(1.0, std::fmax(0.0, (x - 0.06) / 0.60)), was = 0.78 * (1 - t * t * (3 - 2 * t)), now = GradientLook::Alpha(coat, x, 0.5);
        assert(now <= before + 1e-9 && std::fabs(now - was) < 0.06);
        before = now;
    }
    assert(before == 0);
    for (const auto& c : coat) assert(GradientLook::Indigo(c, 0x090D1E));
    // The small icons are light: the game's own question mark is dark grey and cannot be seen on our dark button.
    for (const auto& [name, p] : PauseLook::Pictures()) {
        assert(p.w == 14 && p.h == 14);
        size_t drawn = 0;
        for (const uint32_t c : p.px) if (c >> 24) { ++drawn; assert((c >> 24) == 255 && ((c >> 8) & 255) >= 0x90); }
        assert(drawn >= 20 && drawn <= 90);
    }
    std::cout << "pause_look ok\n";
}
