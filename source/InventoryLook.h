#pragma once
// Custom Inventory: the player's own inventory screen in separate pieces (armour column, doll without the black
// picture behind it, off hand, crafting table, items). Written by LitePack as ui/inventory_screen.json.
//
// A texture pack can bring an inventory of its own (test338: the author's did, and it won). The game merges the packs'
// files control by control, so nothing here leans on a control such a pack replaces: the screen shows a content of ours
// (originx_inventory_content, a copy of the game's recipe_inventory_screen_content with our player_inventory in it), and
// the panels and slots are pictures drawn here. Every slot keeps the game's collection, buttons and focus names.
//
// The crafting table's screen keeps the game's own controls. The copied parts are the same from 1.26.40 to 1.26.70
// (tools/check_inventory_ui.py checks every supported version).
#include <cstdint>
#include <initializer_list>
#include <utility>
#include <vector>

namespace InventoryLook {

struct Picture { int w = 0, h = 0; std::vector<uint32_t> px; };   // 0xAARRGGBB, one pixel per UI unit

namespace detail {
inline void Fill(Picture& p, int x0, int y0, int x1, int y1, uint32_t c)   // x1 / y1 not included
{
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) p.px[static_cast<size_t>(y * p.w + x)] = 0xFF000000u | c;
}
inline void Frame(Picture& p, int x0, int y0, int x1, int y1, uint32_t c)
{
    Fill(p, x0, y0, x1, y0 + 1, c); Fill(p, x0, y1 - 1, x1, y1, c);
    Fill(p, x0, y0, x0 + 1, y1, c); Fill(p, x1 - 1, y0, x1, y1, c);
}
} // namespace detail

// The crafting table seen from above: planks, and the darker top with its iron corners laid into them.
inline Picture Table()
{
    using namespace detail;
    Picture p{76, 76, std::vector<uint32_t>(76 * 76)};
    constexpr uint32_t wood[] = {0xB8945F, 0xAF8B56, 0xA27F4D, 0xC09C67};
    for (int y = 0; y < p.h; ++y)
        for (int x = 0; x < p.w; ++x) {
            const int plank = y / 8, row = y % 8, joint = plank % 2 ? 24 : 56;
            // Grain: runs of 3-6 pixels along the plank.
            const uint32_t h = static_cast<uint32_t>((x / (3 + (y * 7) % 4) + 1) * 73856093) ^ static_cast<uint32_t>((y + 1) * 19349663);
            uint32_t c = wood[(h >> 7) % 4];
            if (row == 7 || x == joint) c = 0x7A5C34;
            else if (row == 0) c = 0xC6A36E;
            Fill(p, x, y, x + 1, y + 1, c);
        }
    Frame(p, 0, 0, 76, 76, 0x261A0E);
    Fill(p, 1, 1, 75, 2, 0xCDAA6C); Fill(p, 1, 1, 2, 75, 0xCDAA6C);
    Fill(p, 1, 74, 75, 75, 0x684E2C); Fill(p, 74, 1, 75, 75, 0x684E2C);
    const int l = 5, t = 10, r = 61, b = 66;
    Fill(p, l, t, r, b, 0xAC683A);
    for (int y = t + 4; y < b - 2; y += 5)   // faint wear across the top
        for (int x = l + 3 + (y * 5) % 9; x < r - 5; x += 13) Fill(p, x, y, x + 4, y + 1, 0xA26035);
    Frame(p, l, t, r, b, 0x422816);
    Frame(p, l + 1, t + 1, r - 1, b - 1, 0xCB844E);
    const int corner[4][2] = {{l, t}, {r - 6, t}, {l, b - 6}, {r - 6, b - 6}};
    for (const auto& c : corner) { Fill(p, c[0], c[1], c[0] + 6, c[1] + 6, 0x624024); Frame(p, c[0], c[1], c[0] + 6, c[1] + 6, 0x422816); }
    return p;
}

// A light panel with round corners: a dark edge, light from the top left.
inline Picture Panel(int w, int h)
{
    using namespace detail;
    Picture p{w, h, std::vector<uint32_t>(static_cast<size_t>(w) * static_cast<size_t>(h))};
    Fill(p, 1, 1, w - 1, h - 1, 0xC6C6C6);
    Fill(p, 1, 1, w - 2, 3, 0xF4F4F4); Fill(p, 1, 1, 3, h - 2, 0xF4F4F4);
    Fill(p, 2, h - 3, w - 1, h - 1, 0x5B5B5B); Fill(p, w - 3, 2, w - 1, h - 1, 0x5B5B5B);
    Fill(p, 1, h - 3, 3, h - 1, 0xC6C6C6); Fill(p, w - 3, 1, w - 1, 3, 0xC6C6C6);
    Fill(p, 2, 0, w - 2, 1, 0x101010); Fill(p, 2, h - 1, w - 2, h, 0x101010);
    Fill(p, 0, 2, 1, h - 2, 0x101010); Fill(p, w - 1, 2, w, h - 2, 0x101010);
    for (const int x : {1, w - 2})
        for (const int y : {1, h - 2}) Fill(p, x, y, x + 1, y + 1, 0x101010);
    return p;
}

// An item slot in it.
inline Picture Slot()
{
    using namespace detail;
    Picture p{18, 18, std::vector<uint32_t>(18 * 18)};
    Fill(p, 0, 0, 18, 18, 0x8D8D8D);
    Fill(p, 0, 0, 17, 1, 0x3A3A3A); Fill(p, 0, 0, 1, 17, 0x3A3A3A);
    Fill(p, 1, 17, 18, 18, 0xF4F4F4); Fill(p, 17, 1, 18, 18, 0xF4F4F4);
    return p;
}

// A slot cut into the table.
inline Picture TableSlot()
{
    using namespace detail;
    Picture p{18, 18, std::vector<uint32_t>(18 * 18)};
    Fill(p, 0, 0, 18, 18, 0x6B442A);
    Fill(p, 0, 0, 18, 1, 0x2C1B0F); Fill(p, 0, 0, 1, 18, 0x2C1B0F);
    Fill(p, 1, 17, 18, 18, 0xC98550); Fill(p, 17, 1, 18, 18, 0xC98550);
    return p;
}

// Written as textures/ui/originx_inventory/<name>.png.
inline std::vector<std::pair<const char*, Picture>> Pictures()
{
    return {{"items", Panel(176, 86)}, {"armor", Panel(28, 82)}, {"offhand", Panel(26, 26)}, {"table", Table()}, {"slot", Slot()}, {"table_slot", TableSlot()}};
}

inline const char* Json()
{
    return R"JSON({
  "namespace": "crafting",

  "inventory_screen@crafting.inventory_screen_base": {
    "$screen_content": "crafting.originx_inventory_content",
    "$screen_bg_content": "common.screen_background",
    "$screen_background_alpha": 0.4
  },

  "originx_inventory_content": {
    "type": "panel",
    "controls": [
      {
        "content_stack_panel": {
          "type": "stack_panel", "size": [ 326, 166 ], "orientation": "horizontal",
          "controls": [
            {
              "recipe_book@crafting.recipe_book": {
                "size": [ "fill", "100%" ],
                "bindings": [ { "binding_type": "global", "binding_name": "(not #is_survival_layout)", "binding_name_override": "#visible" } ]
              }
            },
            {
              "center_fold@common.center_fold": {
                "size": [ 4, 166 ],
                "bindings": [ { "binding_type": "global", "binding_name": "#is_recipe_book_layout", "binding_name_override": "#visible" } ]
              }
            },
            {
              "survival_padding": {
                "type": "panel", "size": [ 75, "100%" ],
                "bindings": [ { "binding_type": "global", "binding_name": "#is_survival_layout", "binding_name_override": "#visible" } ]
              }
            },
            {
              "player_inventory@crafting.originx_player_inventory": {
                "bindings": [ { "binding_type": "global", "binding_name": "(not #is_creative_layout)", "binding_name_override": "#visible" } ]
              }
            },
            {
              "toolbar_anchor": {
                "type": "panel", "size": [ 0, "100%" ],
                "controls": [ { "toolbar_panel@crafting.toolbar_panel": { "anchor_from": "top_right", "anchor_to": "bottom_right" } } ]
              }
            }
          ]
        }
      },
      { "inventory_take_progress_icon_button@common.inventory_take_progress_icon_button": {} },
      { "inventory_selected_icon_button@common.inventory_selected_icon_button": {} },
      { "hold_icon@common.inventory_take_progress_icon_button": {} },
      {
        "controller_gamepad_helpers_stack_panel": {
          "type": "stack_panel", "anchor_from": "bottom_middle", "anchor_to": "bottom_middle",
          "controls": [
            { "container_gamepad_helpers_second_row@crafting.container_gamepad_helpers_second_row": {} },
            {
              "container_gamepad_helpers@common.container_gamepad_helpers": {
                "$helper_x_control": "crafting.inventory_x_gamepad_helper",
                "$helper_y_control": "crafting.inventory_y_gamepad_helper",
                "$helper_a_control": "crafting.inventory_a_gamepad_helper"
              }
            }
          ],
          "bindings": [ { "binding_name": "#gamepad_helper_visible", "binding_name_override": "#visible" } ]
        }
      },
      { "selected_item_details_factory@common.selected_item_details_factory": {} },
      { "item_lock_notification_factory@common.item_lock_notification_factory": {} },
      { "flying_item_renderer@common.flying_item_renderer": { "layer": 15 } }
    ]
  },

  "originx_player_inventory@common.root_panel": {
    "size": [ 176, 166 ], "anchor_from": "center", "anchor_to": "center", "layer": 4,
    "controls": [
      { "background@crafting.originx_inventory_background": { "layer": 1 } },
      { "inventory_panel_top_half@crafting.originx_inventory_top": { "layer": 2 } },
      {
        "inventory_grid": {
          "type": "grid", "layer": 2, "size": [ 162, 54 ], "anchor_from": "top_left", "anchor_to": "top_left", "offset": [ 7, 86 ],
          "grid_dimensions": [ 9, 3 ], "grid_item_template": "crafting.originx_inventory_item", "collection_name": "inventory_items"
        }
      },
      {
        "hotbar_grid": {
          "type": "grid", "layer": 2, "size": [ 162, 18 ], "anchor_from": "top_left", "anchor_to": "top_left", "offset": [ 7, 143 ],
          "grid_dimensions": [ 9, 1 ], "grid_item_template": "crafting.originx_hotbar_item", "collection_name": "hotbar_items"
        }
      }
    ]
  },
  "originx_inventory_item@common.container_item": {
    "$item_collection_name": "inventory_items", "$button_ref": "crafting.inventory_container_slot_button", "$background_images": "crafting.originx_cells"
  },
  "originx_hotbar_item@common.container_item": {
    "$item_collection_name": "hotbar_items", "$button_ref": "crafting.inventory_container_slot_button", "$background_images": "crafting.originx_cells"
  },

  "originx_cell_classic@crafting.cell_image_classic": { "texture": "textures/ui/originx_inventory/slot" },
  "originx_cell_normal@crafting.cell_image_normal": { "texture": "textures/ui/originx_inventory/slot" },
  "originx_cells": {
    "type": "panel", "$cell_images_binding_condition|default": "visible",
    "controls": [
      { "cell_classic@crafting.originx_cell_classic": {} },
      { "cell_normal@crafting.originx_cell_normal": {} },
      { "cell_invert@crafting.cell_image_invert": {} },
      { "cell_red@crafting.cell_image_red": {} },
      { "cell_selected@crafting.cell_image_selected": {} },
      { "cell_darkgrey@crafting.cell_image_darkgrey": {} }
    ],
    "bindings": [
      {
        "binding_name": "#container_item_background", "binding_type": "collection", "binding_collection_name": "$item_collection_name",
        "binding_condition": "$cell_images_binding_condition"
      }
    ]
  },
  "originx_worn_cell": {
    "type": "panel",
    "controls": [
      {
        "cell_image": {
          "type": "image", "texture": "textures/ui/originx_inventory/slot", "layer": 1, "visible": true,
          "bindings": [ { "binding_name": "(not #is_selected_slot)", "binding_name_override": "#visible", "binding_type": "collection", "binding_collection_name": "$item_collection_name" } ]
        }
      },
      {
        "cell_image_selected@common.cell_image_selected": {
          "visible": false,
          "bindings": [ { "binding_name": "#is_selected_slot", "binding_name_override": "#visible", "binding_type": "collection", "binding_collection_name": "$item_collection_name" } ]
        }
      }
    ]
  },

  "originx_inventory_piece": { "type": "image", "anchor_from": "top_left", "anchor_to": "top_left" },
  "originx_inventory_background": {
    "type": "panel",
    "controls": [
      { "items@crafting.originx_inventory_piece": { "texture": "textures/ui/originx_inventory/items", "size": [ 176, 86 ], "offset": [ 0, 80 ], "layer": 0 } },
      { "armor@crafting.originx_inventory_piece": { "texture": "textures/ui/originx_inventory/armor", "size": [ 28, 82 ], "offset": [ 2, 0 ], "layer": 1 } },
      { "offhand@crafting.originx_inventory_piece": { "texture": "textures/ui/originx_inventory/offhand", "size": [ 26, 26 ], "offset": [ 72, 58 ], "layer": 1 } },
      { "table@crafting.originx_inventory_piece": { "texture": "textures/ui/originx_inventory/table", "size": [ 76, 76 ], "offset": [ 100, 0 ], "layer": 1 } }
    ]
  },

  "originx_inventory_top": {
    "type": "panel", "size": [ "100%", "50%" ], "anchor_from": "top_left", "anchor_to": "top_left",
    "controls": [
      { "player_armor_panel@crafting.originx_armor_panel": {} },
      { "crafting_panel@crafting.originx_crafting_panel": {} }
    ]
  },

  "hide_armor_control": { "type": "panel", "size": [ 12, 10 ] },

  "originx_armor_panel": {
    "type": "panel", "size": [ 88, 83 ], "anchor_from": "top_left", "anchor_to": "top_left",
    "controls": [
      {
        "player_bg": {
          "type": "panel", "size": [ 52, 70 ], "layer": 2, "anchor_from": "top_left", "anchor_to": "top_left", "offset": [ 26, 8 ],
          "controls": [
            {
              "player_renderer_panel": {
                "type": "panel", "size": [ 30, 30 ], "offset": [ 0, -14 ],
                "controls": [
                  {
                    "player_renderer": {
                      "type": "custom", "renderer": "live_player_renderer", "property_bag": { "#look_at_cursor": true },
                      "animation_reset_name": "screen_animation_reset",
                      "anims": [
                        "@common.screen_exit_size_animation_push", "@common.screen_exit_size_animation_pop",
                        "@common.screen_entrance_size_animation_push", "@common.screen_entrance_size_animation_pop"
                      ],
                      "layer": 8, "anchor_from": "center", "anchor_to": "center"
                    }
                  }
                ]
              }
            },
            {
              "hide_armor_control@crafting.hide_armor_control": {
                "anchor_from": "bottom_left", "anchor_to": "bottom_left", "offset": [ 5, -1 ],
                "$focus_override_left": "armor_item_feet", "$focus_override_right": "offhand_items0"
              }
            }
          ]
        }
      },
      {
        "armor_grid": {
          "type": "grid", "layer": 1, "size": [ 18, 72 ], "anchor_from": "top_left", "anchor_to": "top_left", "offset": [ 7, 5 ],
          "grid_dimensions": [ 1, 4 ], "$item_collection_name": "armor_items", "collection_name": "$item_collection_name",
          "controls": [
            {
              "head_grid_item@common.container_item": {
                "grid_position": [ 0, 0 ], "$cell_overlay_ref": "crafting.armor_overlay_helmet",
                "$button_ref": "crafting.no_coalesce_container_slot_button", "$background_images": "crafting.originx_worn_cell",
                "$focus_id_binding_type": "none", "$focus_id": "armor_item_head",
                "$focus_override_right_binding_type": "none", "$focus_override_right": "crafting_input_top_left"
              }
            },
            {
              "chest_grid_item@common.container_item": {
                "grid_position": [ 0, 1 ], "$cell_overlay_ref": "crafting.armor_overlay_chest",
                "$button_ref": "crafting.no_coalesce_container_slot_button", "$background_images": "crafting.originx_worn_cell",
                "$focus_id_binding_type": "none", "$focus_id": "armor_item_chest",
                "$focus_override_right_binding_type": "none", "$focus_override_right": "crafting_input_top_left"
              }
            },
            {
              "legs_grid_item@common.container_item": {
                "grid_position": [ 0, 2 ], "$cell_overlay_ref": "crafting.armor_overlay_legs",
                "$button_ref": "crafting.no_coalesce_container_slot_button", "$background_images": "crafting.originx_worn_cell",
                "$focus_id_binding_type": "none", "$focus_id": "armor_item_legs",
                "$focus_override_right_binding_type": "none", "$focus_override_right": "crafting_input_mid_left"
              }
            },
            {
              "feet_grid_item@common.container_item": {
                "grid_position": [ 0, 3 ], "$cell_overlay_ref": "crafting.armor_image_feet",
                "$button_ref": "crafting.no_coalesce_container_slot_button", "$background_images": "crafting.originx_worn_cell",
                "$focus_id_binding_type": "none", "$focus_id": "armor_item_feet",
                "$focus_override_right_binding_type": "global", "$focus_override_right_binding_condition": "visible"
              }
            }
          ]
        }
      },
      {
        "offhand_grid": {
          "type": "grid", "layer": 1, "size": [ 18, 18 ], "anchor_from": "top_left", "anchor_to": "top_left", "offset": [ 76, 62 ],
          "grid_dimensions": [ 1, 1 ], "$item_collection_name": "offhand_items", "collection_name": "$item_collection_name",
          "controls": [
            {
              "offhand_grid_item@common.container_item": {
                "grid_position": [ 0, 0 ], "$cell_overlay_ref": "crafting.armor_overlay_shield",
                "$button_ref": "crafting.no_coalesce_container_slot_button", "$background_images": "crafting.originx_worn_cell",
                "$focus_override_left_binding_type": "global", "$focus_override_left_binding_condition": "visible"
              }
            }
          ]
        }
      }
    ]
  },

  "originx_table_cell_classic@crafting.cell_image_classic": { "texture": "textures/ui/originx_inventory/table_slot" },
  "originx_table_cell_normal@crafting.cell_image_normal": { "texture": "textures/ui/originx_inventory/table_slot" },
  "originx_table_cells@crafting.crafting_container_cell_images": {
    "controls": [
      { "cell_classic@crafting.originx_table_cell_classic": {} },
      { "cell_normal@crafting.originx_table_cell_normal": {} },
      { "cell_invert@crafting.cell_image_invert": {} },
      { "cell_red@crafting.cell_image_red": {} },
      { "cell_selected@crafting.cell_image_selected": {} },
      { "cell_darkgrey@crafting.cell_image_darkgrey": {} }
    ]
  },
  "originx_crafting_input@crafting.crafting_input_grid_item": { "$background_images": "crafting.originx_table_cells" },

  "originx_crafting_panel": {
    "type": "panel", "size": [ 88, 83 ], "anchor_from": "top_middle", "anchor_to": "top_left",
    "controls": [
      {
        "crafting_table@crafting.item_renderer": {
          "layer": 4, "anchor_from": "top_left", "anchor_to": "top_left", "offset": [ 69, 10 ],
          "property_bag": { "#item_id_aux": 3801088 },
          "bindings": [
            {
              "binding_type": "view", "source_control_name": "crafting_panel", "resolve_sibling_scope": true,
              "source_property_name": "(#needs_crafting_table)", "target_property_name": "#visible"
            }
          ]
        }
      },
      {
        "crafting_grid_2x2": {
          "type": "grid", "size": [ 36, 36 ], "anchor_from": "top_left", "anchor_to": "top_left", "offset": [ 27, 20 ],
          "grid_dimensions": [ 2, 2 ], "collection_name": "crafting_input_items",
          "controls": [
            {
              "crafting_input_item_top_left@crafting.originx_crafting_input": {
                "grid_position": [ 0, 0 ],
                "$focus_id_binding_type": "none", "$focus_id": "crafting_input_top_left",
                "$focus_override_left_binding_type": "none", "$focus_override_left": "armor_item_head"
              }
            },
            {
              "crafting_input_item_top_right@crafting.originx_crafting_input": {
                "grid_position": [ 1, 0 ],
                "$focus_id_binding_type": "none", "$focus_id": "crafting_input_top_right",
                "$focus_override_right_binding_type": "none", "$focus_override_right": "crafting_output_item"
              }
            },
            {
              "crafting_input_item_bot_left@crafting.originx_crafting_input": {
                "grid_position": [ 0, 1 ],
                "$focus_id_binding_type": "none", "$focus_id": "crafting_input_mid_left",
                "$focus_override_left_binding_type": "none", "$focus_override_left": "armor_item_legs"
              }
            },
            {
              "crafting_input_item_bot_right@crafting.originx_crafting_input": {
                "grid_position": [ 1, 1 ],
                "$focus_override_right_binding_type": "none", "$focus_override_right": "crafting_output_item"
              }
            }
          ]
        }
      },
      {
        "survival_crafting_output_grid": {
          "type": "grid", "size": [ 18, 18 ], "anchor_from": "top_left", "anchor_to": "top_left", "offset": [ 68, 29 ],
          "grid_dimensions": [ 1, 1 ], "collection_name": "crafting_output_items",
          "controls": [
            {
              "work_bench_output@crafting.inventory_container_item": {
                "$item_collection_name": "crafting_output_items",
                "$button_ref": "crafting.output_no_coalesce_container_slot_button",
                "$background_images": "crafting.originx_table_cells",
                "$item_renderer_binding_condition": "always", "$stack_count_binding_condition": "always",
                "$focus_id_binding_type": "none", "$focus_id": "crafting_output_item",
                "$focus_override_left_binding_type": "none", "$focus_override_left": "crafting_input_top_right",
                "$focus_override_up_binding_type": "none", "$focus_override_up": "help_button"
              }
            }
          ]
        }
      }
    ],
    "bindings": [ { "binding_name": "#needs_crafting_table", "binding_condition": "visible" } ]
  }
}
)JSON";
}

} // namespace InventoryLook
