#!/usr/bin/env python3
"""Checks the Floating Panels chest JSON against the game's own UI files for every supported version.

Usage (from source/):
    g++ -std=c++17 -I. tests/float_pack.cpp -o /tmp/float_pack
    python3 tools/check_float_ui.py /tmp/float_pack

For each tag of Mojang/bedrock-samples it downloads the vanilla UI files and reports:
  * every `common.X` / `chest.X` control our JSON references that the version does not define,
  * every vanilla screen in chest_screen.json that references a `chest.` control nobody defines,
  * the vanilla variables we rely on ($background_images, $dialog_background, #is_selected_slot, the panels'
    collection names) when the version no longer has them.
Prints OK per tag, exit status 1 when anything is missing.
"""
import json
import re
import subprocess
import sys
import urllib.request

TAGS = ["v1.26.40.05", "v1.26.50.4", "v1.26.60.5", "v1.26.70.3"]
RAW = "https://raw.githubusercontent.com/Mojang/bedrock-samples/{tag}/resource_pack/ui/{name}"


def strip_comments(s):
    out, i, n, in_str = [], 0, len(s), False
    while i < n:
        c = s[i]
        if in_str:
            out.append(c)
            if c == "\\":
                out.append(s[i + 1])
                i += 2
                continue
            if c == '"':
                in_str = False
            i += 1
            continue
        if c == '"':
            in_str = True
            out.append(c)
            i += 1
            continue
        if s.startswith("//", i):
            j = s.find("\n", i)
            i = n if j < 0 else j
            continue
        if s.startswith("/*", i):
            j = s.find("*/", i + 2)
            i = n if j < 0 else j + 2
            continue
        out.append(c)
        i += 1
    return re.sub(r",(\s*[}\]])", r"\1", "".join(out))


def fetch(tag, name):
    with urllib.request.urlopen(RAW.format(tag=tag, name=name), timeout=60) as r:
        return json.loads(strip_comments(r.read().decode("utf-8-sig")))


def names(doc):
    return {k.split("@")[0] for k in doc if k != "namespace"}


def refs(text, ns):
    return set(re.findall(r"\b" + ns + r"\.([A-Za-z0-9_]+)", text))


def check(tag, ours_text, ours):
    problems = []
    chest = fetch(tag, "chest_screen.json")
    common_files = ["ui_common.json"]
    try:
        defs = fetch(tag, "_ui_defs.json")
        common_files = sorted(set(common_files) | {f.split("/")[-1] for f in defs.get("ui_defs", []) if "common" in f})
    except Exception:
        pass
    common = {}
    for f in common_files:
        try:
            doc = fetch(tag, f)
        except Exception:
            continue
        if doc.get("namespace") == "common":
            common.update(doc)
    common_names, chest_names = names(common), names(chest) | names(ours)
    for r in sorted(refs(ours_text, "common")):
        if r not in common_names:
            problems.append(f"common.{r} is not defined")
    for r in sorted(refs(ours_text, "chest")):
        if r not in chest_names:
            problems.append(f"chest.{r} is not defined")
    vanilla_text = json.dumps(chest)
    for r in sorted(refs(vanilla_text, "chest")):
        if r not in chest_names:
            problems.append(f"vanilla chest_screen references chest.{r}, which is gone")

    def body(doc, name):
        for k, v in doc.items():
            if k.split("@")[0] == name:
                return json.dumps(v)
        return ""
    for control, needle in [("container_item", "$background_images|default"),
                            ("common_panel", "$dialog_background|default"),
                            ("cell_image_panel", "#is_selected_slot"),
                            ("hotbar_grid_template", "hotbar_items"),
                            ("inventory_panel", "inventory_items")]:
        if needle not in body(common, control):
            problems.append(f"common.{control} no longer uses {needle}")
    for control, needle in [("small_chest_grid", "container_items"), ("large_chest_grid", "container_items")]:
        if needle not in body(chest, control):
            problems.append(f"chest.{control} no longer uses {needle}")
    return problems


def main():
    binary = sys.argv[1] if len(sys.argv) > 1 else "/tmp/float_pack"
    ours_text = subprocess.run([binary, "--dump-chest"], check=True, capture_output=True, text=True).stdout
    ours = json.loads(ours_text)
    bad = False
    for tag in TAGS:
        problems = check(tag, ours_text, ours)
        if problems:
            bad = True
            print(f"{tag}: NG")
            for p in problems:
                print(f"  {p}")
        else:
            print(f"{tag}: OK")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
