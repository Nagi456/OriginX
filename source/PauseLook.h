#pragma once
// Pause screen: Minecraft's pause screen in OriginX's look, the buttons at the left (layout A, chosen by the author on
// 2026-12-27; design note docs/superpowers/specs/2026-12-27-home-screen-design.md). Pure data like HomeLook.h, and only
// written together with it: its button pictures, logo and Social button are Home Screen's. The buttons are the game's own,
// only placed and painted differently - also the ones that are seldom shown (feedback, Realms, buying the game, controllers).
#include "HomeLook.h"

namespace PauseLook {

using InventoryLook::Picture;

// A small icon, 14 x 14: '#' light, '+' the quieter blue.
inline Picture Icon(const char* const (&rows)[14])
{
    Picture p{14, 14, std::vector<uint32_t>(14 * 14)};
    for (size_t y = 0; y < 14; ++y)
        for (size_t x = 0; x < 14; ++x) p.px[y * 14 + x] = rows[y][x] == '#' ? 0xFFDFE8FB : rows[y][x] == '+' ? 0xFF7F97C9 : 0;
    return p;
}

// Written as textures/ui/originx_home/<name>.png.
inline std::vector<std::pair<const char*, Picture>> Pictures()
{
    return {{"pause_cup", Icon({"..............",
                                "...########...",
                                ".++########++.",
                                ".+.########.+.",
                                ".+.########.+.",
                                "..+########+..",
                                "....######....",
                                ".....####.....",
                                "......##......",
                                "......##......",
                                "..............",
                                "....######....",
                                "....######....",
                                ".............."})},
            {"pause_help", Icon({"..............",
                                "....######....",
                                "...########...",
                                "...##....##...",
                                "...##....##...",
                                ".........##...",
                                ".......###....",
                                "......####....",
                                "......##......",
                                "......##......",
                                "..............",
                                "......##......",
                                "......##......",
                                ".............."})},
            {"pause_camera", Icon({"..............",
                                "..............",
                                "....#####.....",
                                "....#####.....",
                                ".############.",
                                ".#........+.#.",
                                ".#...####...#.",
                                ".#...#..#...#.",
                                ".#...#..#...#.",
                                ".#...####...#.",
                                ".#..........#.",
                                ".############.",
                                "..............",
                                ".............."})}};
}

inline const char* Json()
{
    return R"JSON({
  "namespace": "pause",

  "pause_screen@common.base_screen": {
    "$screen_content": "pause.originx_pause_content",
    "variables": [
      { "requires": "$ignore_edu_pause", "$screen_content": "pause.originx_pause_content", "$screen_bg_content": "common.screen_background", "$screen_background_alpha": 0.1 },
      { "requires": "(not $ignore_edu_pause)", "$screen_content": "edu_pause.pause_screen_content" }
    ]
  },

  "originx_pause_cup": { "type": "image", "texture": "textures/ui/originx_home/pause_cup", "allow_debug_missing_texture": false, "size": [ 14, 14 ], "keep_ratio": true, "layer": 3 },
  "originx_pause_help": { "type": "image", "texture": "textures/ui/originx_home/pause_help", "allow_debug_missing_texture": false, "size": [ 14, 14 ], "keep_ratio": true, "layer": 3 },
  "originx_pause_camera": { "type": "image", "texture": "textures/ui/originx_home/pause_camera", "allow_debug_missing_texture": false, "size": [ 14, 14 ], "keep_ratio": true, "layer": 3 },
  "originx_pause_store_error": {
    "type": "image", "texture": "textures/ui/mainbanners_transparency", "allow_debug_missing_texture": false, "keep_ratio": false, "layer": 9,
    "controls": [ { "label": { "type": "label", "text": "$store_button_text", "color": [ 0.48, 0.54, 0.66 ], "layer": 9 } } ]
  },
  "originx_pause_row": { "type": "panel", "size": [ "100%", 27 ] },

  "originx_pause_content": {
    "type": "panel", "size": [ "100%", "100%" ], "layer": 1, "$achievements_ignored|default": false,
    "variables": [
      { "requires": "$education_edition", "$achievements_ignored": true },
      { "requires": "$trial", "$achievements_ignored": true },
      { "requires": "(not $supports_xbl_achievements)", "$achievements_ignored": true }
    ],
    "controls": [
      { "shade": { "type": "panel", "size": [ "100%", "100%" ], "layer": 0, "controls": [
          { "near": { "type": "custom", "renderer": "gradient_renderer", "color1": [ 0.0353, 0.051, 0.1176, 0.592 ], "color2": [ 0.0353, 0.051, 0.1176, 0 ], "size": [ "60%", "100%" ], "gradient_direction": "horizontal", "anchor_from": "left_middle", "anchor_to": "left_middle" } },
          { "far": { "type": "custom", "renderer": "gradient_renderer", "color1": [ 0.0353, 0.051, 0.1176, 0.592 ], "color2": [ 0.0353, 0.051, 0.1176, 0 ], "size": [ "60%", "100%" ], "gradient_direction": "horizontal", "anchor_from": "left_middle", "anchor_to": "left_middle" } }
      ] } },
      { "column@pause.originx_pause_column": { "layer": 2 } },
      { "player@pause.originx_pause_player": { "layer": 2 } },
      { "corner@pause.originx_pause_corner": { "layer": 10 } },
      { "trial_time": { "type": "custom", "ignored": "(not $trial)", "renderer": "trial_time_renderer", "size": [ "default", 10 ], "offset": [ 8, 8 ], "layer": 3, "anchor_from": "top_left", "anchor_to": "top_left",
        "bindings": [ { "binding_name": "#is_trial_version", "binding_name_override": "#visible", "binding_type": "global" } ] } },
      { "gamepad_helpers@pause.gamepad_helpers": {} },
      { "keyboard_helpers@pause.keyboard_helpers": {} },
      { "debug_drawer_button_panel@pause.debug_drawer_button_panel": { "$focus_id": "debug_drawer_button", "anchor_from": "top_right", "anchor_to": "top_right", "offset": [ -50, 3 ] } }
    ]
  },

  "originx_pause_column": {
    "type": "panel", "size": [ 140, "100%c" ], "anchor_from": "left_middle", "anchor_to": "left_middle", "offset": [ "8%", 0 ],
    "focus_container": true, "use_last_focus": true, "focus_navigation_mode_left": "contained",
    "controls": [ { "stack": {
        "type": "stack_panel", "orientation": "vertical", "size": [ "100%", "100%c" ],
        "controls": [
          { "title": { "type": "panel", "size": [ "100%", 44 ], "controls": [ { "mark": { "type": "image", "texture": "textures/ui/hint_burst_small", "allow_debug_missing_texture": false, "size": [ 112, 31 ], "keep_ratio": true, "anchor_from": "top_left", "anchor_to": "top_left", "offset": [ -2, 0 ] } } ] } },
          { "resume@pause.originx_pause_row": { "controls": [ { "return_to_game_button@pause.return_to_game_button": {
              "size": [ "100%", 23 ], "anchor_from": "top_middle", "anchor_to": "top_middle", "offset": [ 0, 0 ], "$border_visible": false, "$button_image_size": [ "100%", "100%" ],
              "$default_button_texture": "textures/ui/promotion_slot", "$hover_button_texture": "textures/ui/divider", "$pressed_button_texture": "textures/ui/divider", "$default_text_color": [ 1.0, 1.0, 1.0 ] } } ] } },
          { "settings@pause.originx_pause_row": { "ignored": "$pause_menu_icon_settings_layout", "controls": [ { "settings_button@pause.settings_button": {
              "size": [ "100%", 23 ], "anchor_from": "top_middle", "anchor_to": "top_middle", "offset": [ 0, 0 ], "$border_visible": false, "$button_image_size": [ "100%", "100%" ],
              "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless", "$default_text_color": [ 0.87, 0.91, 0.98 ] } } ] } },
          { "feedback@pause.originx_pause_row": { "bindings": [ { "binding_name": "#feedback_button_visible", "binding_name_override": "#visible", "binding_type": "global" } ], "controls": [ { "feedback_button_primary@pause.feedback_button_primary": {
              "size": [ "100%", 23 ], "anchor_from": "top_middle", "anchor_to": "top_middle", "offset": [ 0, 0 ], "$border_visible": false, "$button_image_size": [ "100%", "100%" ],
              "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless", "$default_text_color": [ 0.87, 0.91, 0.98 ] } } ] } },
          { "realms@pause.originx_pause_row": { "bindings": [ { "binding_name": "#realms_stories_button_primary_visible", "binding_name_override": "#visible", "binding_type": "global" } ], "controls": [ { "realms_stories_button@pause.realms_stories_button": {
              "size": [ "100%", 23 ], "anchor_from": "top_middle", "anchor_to": "top_middle", "offset": [ 0, 0 ], "$border_visible": false, "$button_image_size": [ "100%", "100%" ],
              "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless", "$default_text_color": [ 0.87, 0.91, 0.98 ] } }, { "unread@pause.unread_story_count_panel": { "layer": 12 } } ] } },
          { "buy@pause.originx_pause_row": { "ignored": "(not $trial or $is_secondary_client)", "bindings": [ { "binding_name": "#is_trial_version", "binding_name_override": "#visible", "binding_type": "global" } ], "controls": [ { "buy_button@pause.buy_button": {
              "size": [ "100%", 23 ], "anchor_from": "top_middle", "anchor_to": "top_middle", "offset": [ 0, 0 ], "$border_visible": false, "$button_image_size": [ "100%", "100%" ],
              "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless", "$default_text_color": [ 0.87, 0.91, 0.98 ] } } ] } },
          { "store@pause.originx_pause_row": { "ignored": "($is_secondary_client or $is_editor_mode_enabled or $is_editor_playtest_roundtrip)", "bindings": [ { "binding_name": "(not #store_button_secondary_visible)", "binding_name_override": "#visible", "binding_type": "global" } ], "controls": [ { "store_button@pause.store_button": {
              "size": [ "100%", 23 ], "anchor_from": "top_middle", "anchor_to": "top_middle", "offset": [ 0, 0 ], "$border_visible": false, "$button_image_size": [ "100%", "100%" ],
              "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless", "$default_text_color": [ 0.87, 0.91, 0.98 ] } },
            { "store_error_button@pause.store_error_button": { "size": [ "100%", 23 ], "anchor_from": "top_middle", "anchor_to": "top_middle", "$tooltip_panel_content": "pause.originx_pause_store_error" } } ] } },
          { "quit@pause.originx_pause_row": { "controls": [ { "quit_button@pause.quit_button": {
              "size": [ "100%", 23 ], "anchor_from": "top_middle", "anchor_to": "top_middle", "offset": [ 0, 0 ], "$border_visible": false, "$button_image_size": [ "100%", "100%" ],
              "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless", "$default_text_color": [ 0.87, 0.91, 0.98 ] } } ] } },
          { "gap": { "type": "panel", "size": [ "100%", 4 ] } },
          { "small": { "type": "stack_panel", "orientation": "horizontal", "size": [ "100%", 22 ], "controls": [
            { "settings_small": { "type": "input_panel", "size": [ 26, 22 ], "ignored": "(not $pause_menu_icon_settings_layout)",
              "button_mappings": [ { "from_button_id": "button.controller_secondary_select", "to_button_id": "button.menu_settings", "mapping_type": "global", "scope": "controller" } ],
              "controls": [ { "box": { "type": "panel", "size": [ 22, 22 ], "anchor_from": "left_middle", "anchor_to": "left_middle", "controls": [
              { "button@pause.settings_button_small": {
                "size": [ "100%", "100%" ], "$default_state_border_visible": false, "$hover_state_border_visible": false, "$pressed_state_border_visible": false, "$button_image_size": [ "100%", "100%" ],
                "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless" } },
              { "tooltip_trigger@pause.icon_button_tooltip_trigger": { "$tooltip_text": "menu.settings" } } ] } } ] } },
            { "achievements": { "type": "input_panel", "size": [ 26, 22 ], "ignored": "$achievements_ignored", "bindings": [ { "binding_name": "#achievements_visible", "binding_name_override": "#visible", "binding_type": "global" } ],
              "button_mappings": [ { "from_button_id": "button.controller_secondary_select", "to_button_id": "button.menu_achievements", "mapping_type": "global", "scope": "controller" } ],
              "controls": [ { "box": { "type": "panel", "size": [ 22, 22 ], "anchor_from": "left_middle", "anchor_to": "left_middle", "controls": [
              { "button@pause.achievements_button_small": {
                "size": [ "100%", "100%" ], "$default_state_border_visible": false, "$hover_state_border_visible": false, "$pressed_state_border_visible": false, "$button_image_size": [ "100%", "100%" ], "$button_content": "pause.originx_pause_cup",
                "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless" } },
              { "tooltip_trigger@pause.icon_button_tooltip_trigger": { "$tooltip_text": "menu.achievements" } } ] } } ] } },
            { "how_to_play": { "type": "input_panel", "size": [ 26, 22 ],
              "button_mappings": [ { "from_button_id": "button.controller_secondary_select", "to_button_id": "button.menu_how_to_play", "mapping_type": "global", "scope": "controller" } ],
              "controls": [ { "box": { "type": "panel", "size": [ 22, 22 ], "anchor_from": "left_middle", "anchor_to": "left_middle", "controls": [
              { "button@pause.how_to_play_button_small": {
                "size": [ "100%", "100%" ], "$default_state_border_visible": false, "$hover_state_border_visible": false, "$pressed_state_border_visible": false, "$button_image_size": [ "100%", "100%" ], "$button_content": "pause.originx_pause_help",
                "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless" } },
              { "tooltip_trigger@pause.icon_button_tooltip_trigger": { "$tooltip_text": "menu.howToPlay" } } ] } } ] } },
            { "realms_small": { "type": "input_panel", "size": [ 26, 22 ], "bindings": [ { "binding_name": "#realms_stories_button_secondary_visible", "binding_name_override": "#visible", "binding_type": "global" } ],
              "controls": [ { "box": { "type": "panel", "size": [ 22, 22 ], "anchor_from": "left_middle", "anchor_to": "left_middle", "controls": [
              { "button@pause.realms_stories_button_small": {
                "size": [ "100%", "100%" ], "$default_state_border_visible": false, "$hover_state_border_visible": false, "$pressed_state_border_visible": false, "$button_image_size": [ "100%", "100%" ],
                "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless" } },
              { "tooltip_trigger@pause.icon_button_tooltip_trigger": { "$tooltip_text": "pauseScreen.realmsHub" } } ] } } ] } },
            { "store_small": { "type": "input_panel", "size": [ 26, 22 ], "ignored": "($is_secondary_client or $is_editor_mode_enabled or $is_editor_playtest_roundtrip)", "bindings": [ { "binding_name": "#store_button_secondary_visible", "binding_name_override": "#visible", "binding_type": "global" } ],
              "controls": [ { "box": { "type": "panel", "size": [ 22, 22 ], "anchor_from": "left_middle", "anchor_to": "left_middle", "controls": [
              { "button@pause.store_button_small": {
                "size": [ "100%", "100%" ], "$default_state_border_visible": false, "$hover_state_border_visible": false, "$pressed_state_border_visible": false, "$button_image_size": [ "100%", "100%" ],
                "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless" ,
                "bindings": [ { "binding_name": "#store_button_secondary_enabled", "binding_name_override": "#visible", "binding_type": "global" } ] } },
              { "disabled_button@pause.store_button_small_disabled": { "size": [ "100%", "100%" ], "bindings": [ { "binding_name": "#store_button_secondary_disabled", "binding_name_override": "#visible", "binding_type": "global" } ] } },
              { "tooltip_trigger@pause.icon_button_tooltip_trigger": { "$tooltip_text": "menu.store" } } ] } } ] } },
            { "screenshot": { "type": "input_panel", "size": [ "100%c + 4px", 22 ], "bindings": [ { "binding_name": "#screenshot_button_visible", "binding_name_override": "#visible", "binding_type": "global" } ],
              "button_mappings": [ { "from_button_id": "button.controller_secondary_select", "to_button_id": "button.screenshot", "mapping_type": "global", "scope": "controller" } ],
              "controls": [ { "box": { "type": "panel", "size": [ 22, 22 ], "anchor_from": "left_middle", "anchor_to": "left_middle", "bindings": [ { "binding_name": "(not #is_using_gamepad)", "binding_name_override": "#visible" } ], "controls": [
              { "button@pause.take_screenshot_button": {
                "size": [ "100%", "100%" ], "$default_state_border_visible": false, "$hover_state_border_visible": false, "$pressed_state_border_visible": false, "$button_image_size": [ "100%", "100%" ], "$button_content": "pause.originx_pause_camera",
                "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless" } },
              { "tooltip_trigger@pause.icon_button_tooltip_trigger": { "$tooltip_text": "key.screenshot" } } ] } },
              { "gamepad@pause.take_screenshot_gamepad_button_with_tooltip": { "anchor_from": "left_middle", "anchor_to": "left_middle" } } ] } } ] } },
          { "paused@pause.pause_announcement_panel_green": { "ignored": "(not $pause_menu_icon_settings_layout)" } }
        ] } } ]
  },

  "originx_pause_player": {
    "type": "stack_panel", "orientation": "vertical", "size": [ "50% - 75px", "100%c" ], "anchor_from": "right_middle", "anchor_to": "right_middle",
    "controls": [
      { "doll": { "type": "panel", "size": [ "100%", "100%c" ], "controls": [ { "viewer_panel@pause.skin_viewer_panel": { "tts_ignore_count": true } } ] } },
      { "gap": { "type": "panel", "size": [ "100%", 5 ] } },
      { "change_profile": { "type": "stack_panel", "size": [ "100%", "100%c" ], "bindings": [ { "binding_name": "#can_change_skin", "binding_name_override": "#enabled" } ], "controls": [
        { "dressing_room": { "type": "panel", "size": [ "100%", 22 ], "bindings": [ { "binding_name": "#dressing_room_button_visible", "binding_name_override": "#visible" } ], "controls": [ { "dressing_room_button@pause.dressing_room_button": {
              "size": [ 100, "100%" ], "max_size": [ "100%", "100%" ], "anchor_from": "center", "anchor_to": "center", "offset": [ 0, 0 ],
              "$button_state_panel": "common_buttons.new_ui_button_panel", "$anchor": "center", "$button_offset": [ 0, 0 ], "$button_pressed_offset": [ 0, 1 ], "$button_text_max_size": [ "100%", 10 ],
              "$border_visible": false, "$button_image_size": [ "100%", "100%" ], "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless", "$default_text_color": [ 0.87, 0.91, 0.98 ] } } ] } },
        { "dressing_room_gamepad": { "type": "input_panel", "size": [ "100%", "100%c" ], "bindings": [ { "binding_name": "#dressing_room_controller_button_visible", "binding_name_override": "#visible" } ],
              "button_mappings": [ { "from_button_id": "button.controller_select", "to_button_id": "button.to_profile_or_skins_screen", "mapping_type": "global", "scope": "controller" } ],
              "controls": [ { "dressing_room_button_gamepad@pause.dressing_room_button_gamepad": {} } ] } },
        { "profile": { "type": "input_panel", "size": [ "100%", "100%c" ], "bindings": [ { "binding_name": "#profile_button_b_visible", "binding_name_override": "#visible" } ],
              "button_mappings": [ { "from_button_id": "button.controller_select", "to_button_id": "button.menu_profile", "mapping_type": "global", "scope": "controller" } ],
              "controls": [ { "profile_button@pause.profile_button": { "$focus_id": "profile_button" } } ] } } ] } }
    ]
  },

  "originx_pause_corner": {
    "type": "stack_panel", "orientation": "horizontal", "size": [ "100%c", "100%c" ], "anchor_from": "top_right", "anchor_to": "top_right", "offset": [ -5, 5 ],
    "controls": [
      { "paused@pause.pause_announcement_panel_grey": { "ignored": "$pause_menu_icon_settings_layout" } },
      { "social": {
        "type": "panel", "size": [ "100%c", "100%c" ], "$focus_id": "friendsdrawer_button", "bindings": [ { "binding_name": "#friends_drawer_button_visible", "binding_name_override": "#visible", "binding_type": "global" } ],
        "controls": [
          { "friendsdrawer_button@friendsbutton.button_base": {
              "focus_change_up": "profile_button", "focus_change_right": "FOCUS_OVERRIDE_STOP", "anchor_from": "top_right", "anchor_to": "top_right", "$context": "ingame",
              "$button_state_panel": "start.originx_home_fitting_panel", "$button_content": "friendsbutton.friendsdrawer_hover_button_content",
              "$default_button_texture": "textures/ui/mainbanners_transparency", "$hover_button_texture": "textures/ui/coin_button_borderless", "$pressed_button_texture": "textures/ui/coin_button_borderless", "$default_text_color": [ 0.87, 0.91, 0.98 ],
              "bindings": [ { "binding_name": "#friends_drawer_button_focus_override", "binding_name_override": "#focus_change_down" } ] } },
          { "friendsdrawer_button_badge@friendsbutton.social_notification_icon_panel": { "layer": 12 } },
          { "friends_drawer_ftue_popup_wrapper": { "type": "panel", "size": [ 0, 0 ], "anchor_from": "top_right", "anchor_to": "top_right", "allow_clipping": false,
              "controls": [ { "friends_drawer_ftue_popup@friendsbutton.friends_drawer_popup": { "offset": [ -100, 28 ], "focus_enabled": false } } ] } }
        ] } }
    ]
  }
})JSON";
}

} // namespace PauseLook
