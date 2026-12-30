#pragma once
// Home Screen: Minecraft's title screen in OriginX's look (layout C on background A, chosen by the author on 2026-12-27; design note
// docs/superpowers/specs/2026-12-27-home-screen-design.md). Pure data: the pack's ui/start_screen.json and its button
// pictures. The buttons, the player doll and the bottom line are the game's own controls, only placed and painted
// differently, so what a press does, the language and what is visible stay the game's.
#include "InventoryLook.h"
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace HomeLook {

using InventoryLook::Picture;
inline constexpr int kPx = 4;                       // picture pixels per UI unit
inline constexpr int kSide = 16, kSlice = 5;        // a button picture's side and its unstretched edge, in UI units
// The pictures' names under textures/ui. The game ships a picture under each of them in all six versions and names it nowhere
// (no screen, not in the program), so painting over it changes nothing else. A name only our pack has becomes the game's
// magenta stand-in whenever the pack is away for a moment, as while the packs are read again behind the first home screen.
// With these the game reads its own picture then, and the DLL gives it ours (HomePictures.h). Should that fail in some version, the
// dark buttons are the game's black box, the logo a few faint dots, and Play keeps the blue painted under it. The boxes' names
// have a stretching file (.json) in the game too. The names stand in the JSON of HomeLook and PauseLook as well.
inline constexpr const char *kPlay = "promotion_slot", *kPlayHover = "divider", *kButton = "mainbanners_transparency",
                            *kButtonHover = "coin_button_borderless", *kMark = "hint_burst_small";

namespace detail {
// A rounded box with a line around it; the edge is smoothed. Colours are 0xAARRGGBB.
inline Picture Box(uint32_t fill, uint32_t line)
{
    constexpr int side = kSide * kPx;
    constexpr double radius = 2.25 * kPx, width = 0.75 * kPx;
    Picture p{side, side, std::vector<uint32_t>(static_cast<size_t>(side) * side)};
    const auto cover = [](double d) { return d <= -0.5 ? 1.0 : d >= 0.5 ? 0.0 : 0.5 - d; };
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x) {
            const double qx = std::fabs(x + 0.5 - side / 2.0) - (side / 2.0 - radius), qy = std::fabs(y + 0.5 - side / 2.0) - (side / 2.0 - radius);
            const double ax = qx > 0 ? qx : 0, ay = qy > 0 ? qy : 0, inner = (qx > qy ? qx : qy);
            const double d = std::sqrt(ax * ax + ay * ay) + (inner < 0 ? inner : 0) - radius;
            const double body = cover(d), core = cover(d + width);   // inside the box / inside its line
            const auto mix = [&](int shift) { return ((fill >> shift) & 255) * core + ((line >> shift) & 255) * (1 - core); };
            const int a = static_cast<int>(mix(24) * body + 0.5);
            if (a <= 0) continue;
            uint32_t c = static_cast<uint32_t>(a) << 24;
            for (const int shift : {16, 8, 0}) c |= static_cast<uint32_t>(mix(shift) + 0.5) << shift;
            p.px[static_cast<size_t>(y) * side + static_cast<size_t>(x)] = c;
        }
    return p;
}
} // namespace detail

// Written as textures/ui/<name>.png with <name>.json (Slices) beside it.
inline std::vector<std::pair<const char*, Picture>> Pictures()
{
    return {{kPlay, detail::Box(0xFF2F6FDC, 0xFF8FC4FF)}, {kPlayHover, detail::Box(0xFF4685F2, 0xFFFFFFFF)},
            {kButton, detail::Box(0xCC0F1528, 0xCC3C4E78)}, {kButtonHover, detail::Box(0xE61C2A50, 0xFF8FC4FF)}};
}

inline std::string Slices()
{
    return "{\"nineslice_size\":" + std::to_string(kSlice) + ",\"base_size\":[" + std::to_string(kSide) + "," + std::to_string(kSide) + "]}";
}

// Whether the background pictures with this id (HomeSky::Id) hold the dark themselves: made since 2026-12-30.
inline bool DarkSky(const std::string& skyId) { return skyId.rfind("v3-", 0) == 0; }

// darkSky: the pictures hold the even part of the dark (HomeBackdrop::Darken); else the screen paints it.
inline std::string Json(bool darkSky = true)
{
    std::string json = R"JSON({
  "namespace": "start",

  "start_screen@common.base_screen": { "$screen_content": "start.originx_home_content" },

  "originx_home_label@common_buttons.new_ui_binding_button_label": { "layer": 5 },

  "originx_home_content": {
    "type": "panel",
    "bindings": [ { "binding_name": "(not #screen_needs_rebuild)", "binding_name_override": "#visible" } ],
    "controls": [
      { "shade": { "type": "panel", "size": [ "100%", "100%" ], "layer": 0, "controls": [
          { "all": { "type": "custom", "renderer": "gradient_renderer", "color1": [ 0.0314, 0.051, 0.1176, 0.5 ], "color2": [ 0.0314, 0.051, 0.1176, 0.5 ], "size": [ "100%", "100%" ] } },
          { "top": { "type": "custom", "renderer": "gradient_renderer", "color1": [ 0.0314, 0.051, 0.1176, 0.24 ], "color2": [ 0.0314, 0.051, 0.1176, 0 ], "size": [ "100%", "45%" ], "anchor_from": "top_middle", "anchor_to": "top_middle" } },
          { "bottom": { "type": "custom", "renderer": "gradient_renderer", "color1": [ 0.0314, 0.051, 0.1176, 0 ], "color2": [ 0.0314, 0.051, 0.1176, 0.48 ], "size": [ "100%", "55%" ], "anchor_from": "bottom_middle", "anchor_to": "bottom_middle" } }
      ] } },
      { "middle@start.originx_home_middle": { "layer": 2 } },
      { "corner@start.originx_home_corner": { "layer": 2 } },
      { "player@start.originx_home_player": { "layer": 2 } },
      { "text_panel@start.text_panel": { "layer": 2 } },
      {
        "friendsdrawer_button_panel@start.originx_home_social": {
          "layer": 2, "$focus_id": "friendsdrawer_button",
          "bindings": [ { "binding_name": "#friends_drawer_button_enabled", "binding_name_override": "#visible" } ]
        }
      }
    ]
  },

  "originx_home_gap": { "type": "panel", "size": [ "100%", 4 ] },

  "originx_home_middle": {
    "type": "stack_panel", "orientation": "vertical", "size": [ 150, "100%c" ], "anchor_from": "center", "anchor_to": "center", "offset": [ 0, -10 ],
    "controls": [
      { "title": { "type": "panel", "size": [ "100%", 44 ], "controls": [ { "mark": { "type": "image", "texture": "textures/ui/hint_burst_small", "allow_debug_missing_texture": false, "size": [ 160, 44 ], "keep_ratio": true } } ] } },
      { "gap_0@start.originx_home_gap": { "size": [ "100%", 26 ] } },
      {
        "main_buttons": {
          "type": "stack_panel", "orientation": "vertical", "size": [ "100%", "100%c" ],
          "bindings": [ { "binding_name": "(not #showing_new_player_flow_buttons)", "binding_name_override": "#visible" } ],
          "controls": [
            { "play": { "type": "panel", "size": [ "100%", 26 ], "ignored": "(not $play_button_visible)", "controls": [ { "under": { "type": "custom", "renderer": "gradient_renderer", "color1": [ 0.1843, 0.4353, 0.8627, 1 ], "color2": [ 0.1843, 0.4353, 0.8627, 1 ], "size": [ "100% - 2px", "100% - 2px" ] } },
              { "play_button@start.play_button": {
              "size": [ "100%", "100%" ], "$border_visible": false, "$button_image_size": [ "100%", "100%" ], "$default_button_texture": "textures/ui/promotion_slot", "$hover_button_texture": "textures/ui/divider", "$pressed_button_texture": "textures/ui/divider",
              "$default_text_color": [ 1.0, 1.0, 1.0 ] } } ] } },
            { "gap_1@start.originx_home_gap": {} },
            { "settings": { "type": "panel", "size": [ "100%", 26 ], "controls": [ { "settings_button@start.settings_button": {
              "size": [ "100%", "100%" ], "$border_visible": false, "$button_image_size": [ "100%", "100%" ], "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless",
              "$default_text_color": [ 0.87, 0.91, 0.98 ] } } ] } },
            { "gap_2@start.originx_home_gap": {} },
            { "realms": { "type": "panel", "size": [ "100%", 26 ], "ignored": "($trial or $is_preview_app)",
              "bindings": [ { "binding_name": "#realms_promo_visible", "binding_name_override": "#visible" } ],
              "controls": [ { "realms_button@start.realms_button": {
              "size": [ "100%", "100%" ], "$button_text": "menu.realms", "$border_visible": false, "$button_image_size": [ "100%", "100%" ], "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless",
              "$dark_button_default_text_color": [ 0.87, 0.91, 0.98 ] } } ] } },
            { "gap_3@start.originx_home_gap": { "ignored": "($trial or $is_preview_app)",
              "bindings": [ { "binding_name": "#realms_promo_visible", "binding_name_override": "#visible" } ] } },
            { "store": { "type": "panel", "size": [ "100%", 26 ], "controls": [ { "store_button@start.store_button": {
              "size": [ "100%", "100%" ], "$button_content": "start.originx_home_label", "$default_state_border_visible": false, "$hover_state_border_visible": false, "$pressed_state_border_visible": false,
              "$button_image_size": [ "100%", "100%" ], "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless",
              "$default_text_color": [ 0.87, 0.91, 0.98 ] } } ] } },
            { "buy_game@start.stacked_row": { "ignored": "$unlock_full_game_button_ignored", "controls": [ { "buy_game_button@start.buy_game_button": {} } ] } }
          ]
        }
      },
      {
        "new_player_buttons": {
          "type": "panel", "size": [ "100%", "100%c" ],
          "bindings": [ { "binding_name": "#showing_new_player_flow_buttons", "binding_name_override": "#visible" } ],
          "controls": [ { "main_buttons_panel_new_player_flow@start.main_buttons_panel_new_player_flow": {} } ]
        }
      }
    ]
  },

  "originx_home_profile": {
    "type": "panel", "size": [ 62, "100%" ],
    "controls": [ { "profile_button@start.profile_button": {
              "size": [ "100%", "100%" ], "$button_type_panel": "common_buttons.button_content_panel", "$button_state_panel": "common_buttons.new_ui_button_panel", "$anchor": "center", "$button_offset": [ 0, 0 ], "$button_pressed_offset": [ 0, 1 ], 
              "$button_content": "start.originx_home_label", "$button_text": "menu.profile", "$default_state_border_visible": false, "$hover_state_border_visible": false, "$pressed_state_border_visible": false,
              "$button_image_size": [ "100%", "100%" ], "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless",
              "$default_text_color": [ 0.87, 0.91, 0.98 ] } } ]
  },

  "originx_home_corner": {
    "type": "stack_panel", "orientation": "horizontal", "size": [ "100%c", 21 ], "anchor_from": "bottom_left", "anchor_to": "bottom_left", "offset": [ 5, "-14%" ],
    "controls": [
      { "inbox": { "type": "panel", "size": [ 24, "100%" ], "bindings": [ { "binding_name": "#inbox_enabled", "binding_name_override": "#visible" } ],
        "controls": [
          { "inbox_button@start.inbox_button": {
              "size": [ "100%", "100%" ], "$default_state_border_visible": false, "$hover_state_border_visible": false, "$pressed_state_border_visible": false,
              "$button_image_size": [ "100%", "100%" ], "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless",
              "$default_text_color": [ 0.87, 0.91, 0.98 ] } },
          { "inbox_button_unread_panel@start.inbox_button_unread_panel": { "layer": 12, "offset": [ 2, -3 ] } } ] } },
      { "gap_a": { "type": "panel", "size": [ 4, "100%" ], "bindings": [ { "binding_name": "#inbox_enabled", "binding_name_override": "#visible" } ] } },
      { "profile_a@start.originx_home_profile": { "bindings": [ { "binding_name": "#profile_button_a_visible", "binding_name_override": "#visible" } ] } },
      { "profile_b@start.originx_home_profile": { "bindings": [ { "binding_name": "#profile_button_b_visible", "binding_name_override": "#visible" } ] } },
      { "sign_in": { "type": "panel", "size": [ 94, 25 ], "bindings": [ { "binding_name": "#sign_in_visible", "binding_name_override": "#visible" } ],
        "controls": [ { "xbl_signin_button@start.xbl_signin_button": {} } ] } }
    ]
  },

  "originx_home_player": {
    "type": "stack_panel", "orientation": "vertical", "size": [ "50% - 75px", 134 ], "anchor_from": "bottom_right", "anchor_to": "bottom_right", "offset": [ 0, "-14%" ],
    "controls": [
      { "viewer_panel@start.skin_viewer_panel": { "size": [ "100%", "fill" ] } },
      { "dressing_room": { "type": "panel", "size": [ "100%", 21 ], "bindings": [ { "binding_name": "#persona_and_skins_enabled", "binding_name_override": "#visible" } ],
        "controls": [ { "dressing_room_button@start.dressing_room_button": {
              "size": [ 100, "100%" ], "max_size": [ "100%", "100%" ], "$button_state_panel": "common_buttons.new_ui_button_panel", "$anchor": "center", "$button_offset": [ 0, 0 ], "$button_pressed_offset": [ 0, 1 ], "$button_text_max_size": [ "100%", 10 ], "$border_visible": false, "$button_image_size": [ "100%", "100%" ], "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless",
              "$default_text_color": [ 0.87, 0.91, 0.98 ],
              "bindings": [ { "binding_name": "#dressing_room_button_visible", "binding_name_override": "#visible" } ] } } ] } }
    ]
  },

  "originx_home_fitting_panel": {
    "type": "panel", "layer": 1, "size": [ "100%c", "100%c" ], "$content_alpha|default": 1, "$button_image|default": "common_buttons.button_image",
    "$button_content_size_override|default": [ "100%c + 6px", "100%c + 6px" ], "anchor_from": "$anchor", "anchor_to": "$anchor",
    "controls": [ { "$button_image@$button_image": { "size": [ "100%c + 4px", "100%c + 4px" ], "layer": 1, "controls": [
      { "button_content": { "type": "panel", "size": "$button_content_size_override", "controls": [ { "$button_type_panel@$button_type_panel": { "layer": 3 } } ] } } ] } } ]
  },

  "originx_home_social": {
    "type": "panel", "anchor_from": "top_right", "anchor_to": "top_right", "offset": [ -5, 5 ], "size": [ "default", "default" ],
    "controls": [
      { "button@friendsbutton.button_base": { "$context": "start", "$button_state_panel": "start.originx_home_fitting_panel", "$button_content": "friendsbutton.friendsdrawer_hover_button_content",
        "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless",
        "$default_text_color": [ 0.87, 0.91, 0.98 ] } },
      { "badge@friendsbutton.social_notification_icon_panel": { "layer": 12 } }
    ]
  }
})JSON";
    if (darkSky) {
        const size_t at = json.find("          { \"all\": ");
        json.erase(at, json.find('\n', at) + 1 - at);
    }
    return json;
}

} // namespace HomeLook
