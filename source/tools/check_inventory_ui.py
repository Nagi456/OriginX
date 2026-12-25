#!/usr/bin/env python3
"""Checks Custom Inventory's JSON (InventoryLook.h) against the game's own UI files for every supported version.

Usage (from source/):
    g++ -std=c++17 -I. tests/inventory_look.cpp -o /tmp/inventory_look
    python3 tools/check_inventory_ui.py /tmp/inventory_look

For each tag of Mojang/bedrock-samples:
  * the screen we change exists under exactly the same name and base, and takes the variables we set,
  * nothing else of the game's is replaced (the crafting table shares its controls),
  * every `crafting.X` / `common.X` we use is defined,
  * the parts we copied are still what the game has, and its inventory has no slot collection that ours lost.
Prints OK per tag, exit status 1 when anything is wrong.
"""
import json
import re
import subprocess
import sys

from check_float_ui import TAGS, fetch, names, refs

CHANGED = ["inventory_screen@crafting.inventory_screen_base"]
# A control only newer versions have: ours is what stays of it in the older ones.
FILLED_IN = {"hide_armor_control"}
SCREEN = {"$screen_content", "$screen_bg_content", "$screen_background_alpha"}
# ours: the game's control it is a copy of, and the names that differ in it.
COPIES = {
    "originx_inventory_content": ("recipe_inventory_screen_content", {"originx_player_inventory": "player_inventory"}),
    "originx_cells": ("container_cell_images", {"originx_cell_classic": "cell_image_classic", "originx_cell_normal": "cell_image_normal"}),
}
# The pieces of the game's player_inventory: ours has a place for each.
PIECES = ["common_panel", "inventory_panel_top_half", "inventory_panel_bottom_half", "hotbar_grid"]


def by_name(doc):
    return {k.split("@")[0]: v for k, v in doc.items() if k != "namespace"}


def collections(value):
    return set(re.findall(r"\"(?:collection_name|\$item_collection_name)\": \"([a-z_]+)\"", json.dumps(value)))


def closure(tables, space, name, seen=None):
    """Slot collections of a control and of everything of the inventory's and the common file inside it."""
    seen = seen if seen is not None else set()
    if (space, name) in seen or name not in tables[space]:
        return set()
    seen.add((space, name))
    found = collections(tables[space][name])
    text = json.dumps(tables[space][name])
    for other in tables:
        for r in refs(text, other):
            found |= closure(tables, other, r, seen)
    for r in set(re.findall(r"@([a-z_0-9]+)\"", text)):
        found |= closure(tables, space, r, seen)
    return found


def check(tag, text, ours):
    problems = []
    vanilla = fetch(tag, "inventory_screen.json")
    common_file = fetch(tag, "ui_common.json")
    v, o, c = by_name(vanilla), by_name(ours), by_name(common_file)
    for k in CHANGED:
        if k not in vanilla or k not in ours:
            problems.append(f"{k} is not the game's name any more")
    for k in sorted(set(o) & set(v) - {k.split("@")[0] for k in CHANGED} - FILLED_IN):
        problems.append(f"{k} is replaced: the crafting table's screen may use it")
    for r in sorted(refs(text, "common") - names(common_file)):
        problems.append(f"common.{r} is not defined")
    for r in sorted(refs(text, "crafting") - names(vanilla) - names(ours)):
        problems.append(f"crafting.{r} is not defined")
    if set(o["inventory_screen"]) != SCREEN or not SCREEN <= set(v["inventory_screen"]):
        problems.append(f"inventory_screen sets {sorted(v['inventory_screen'])}")
    for k in SCREEN - {"$screen_content"}:
        if o["inventory_screen"].get(k) != v["inventory_screen"].get(k):
            problems.append(f"inventory_screen's {k} is {v['inventory_screen'].get(k)}")
    if v["inventory_screen"].get("$screen_content") != "crafting.recipe_inventory_screen_content":
        problems.append("inventory_screen shows another content now")
    for mine, (theirs, renamed) in COPIES.items():
        same = json.dumps(o[mine])
        for ours_name, game_name in renamed.items():
            same = same.replace(f"crafting.{ours_name}\"", f"crafting.{game_name}\"")
        if json.loads(same) != v[theirs]:
            problems.append(f"{theirs} is not what {mine} was copied from any more")
    pieces = [next(iter(control)).split("@")[0] for control in v["player_inventory"]["controls"]]
    if pieces != PIECES:
        problems.append(f"player_inventory is made of {pieces} now")
    tables = {"crafting": v, "common": c}
    merged = {"crafting": {**v, **o}, "common": c}
    theirs = closure(tables, "crafting", "player_inventory") | closure(tables, "crafting", "survival_panel_top_half")
    lost = theirs - closure(merged, "crafting", "originx_player_inventory")
    if lost or len(theirs) < 6:
        problems.append(f"originx_player_inventory lost {sorted(lost)} of {sorted(theirs)}")
    return problems


def main():
    binary = sys.argv[1] if len(sys.argv) > 1 else "/tmp/inventory_look"
    text = subprocess.run([binary, "--dump"], check=True, capture_output=True, text=True).stdout
    ours = json.loads(text)
    bad = False
    for tag in TAGS:
        problems = check(tag, text, ours)
        bad = bad or bool(problems)
        print(f"{tag}: {'NG' if problems else 'OK'}")
        for p in problems:
            print(f"  {p}")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
