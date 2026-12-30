#!/usr/bin/env python3
"""Checks the Home Screen's and pause screen's JSON (HomeLook.h, PauseLook.h) against the game's own UI files for every supported version.

Usage (from source/):
    g++ -std=c++17 -I. tests/home_look.cpp -o /tmp/home_look
    g++ -std=c++17 -I. tests/pause_look.cpp -o /tmp/pause_look
    python3 tools/check_home_ui.py /tmp/home_look /tmp/pause_look

For each tag of Mojang/bedrock-samples it reports what our JSON uses and that version does not have: controls
(`start.X`, `pause.X`, `common_buttons.X`, ...), bindings (#x) and variables ($x). It also works out the variables each of our
buttons ends up with and reports text that would not be centred. Exit status 1 when anything is wrong.
"""
import json
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

from check_float_ui import TAGS, fetch

FILES = {"start": "start_screen.json", "pause": "pause_screen.json", "common": "ui_common.json", "common_buttons": "ui_template_buttons.json",
         "friendsbutton": "ui_friendsbutton.json"}


def table(docs):
    """'ns.name' -> (its base or None, the control)"""
    out = {}
    for ns, doc in docs.items():
        for key, control in doc.items():
            if key == "namespace":
                continue
            name, _, base = key.partition("@")
            out[f"{ns}.{name}"] = (base if not base or "." in base else f"{ns}.{base}", control)
    return out


def variables(ref, controls):
    """The $variables a control sets, its bases' first; `|default` only fills a gap."""
    base, control = controls.get(ref, ("", {}))
    out = variables(base, controls) if base else {}
    return merge(out, control)


def merge(out, control):
    out = dict(out)
    for key, value in control.items():
        if key.startswith("$"):
            name, _, default = key.partition("|")
            if not default or name not in out:
                out[name] = value
    return out


def buttons(node, scope=None):
    """Every (instance name, base, the instance, the variables around it) in our JSON."""
    scope = scope or {}
    for entry in node.get("controls", []):
        for key, control in entry.items():
            name, _, base = key.partition("@")
            inner = merge(scope, control)
            if base:
                yield name, base, control, scope
            yield from buttons(control, inner)


def check(tag, ours_text, ours):
    """ours: {namespace: our file}; ours_text: the text of all of them"""
    with ThreadPoolExecutor(6) as pool:
        docs = dict(zip([*FILES, "globals"], pool.map(lambda f: fetch(tag, f), [*FILES.values(), "_global_variables.json"])))
    everything = json.dumps(docs)
    globals_ = docs.pop("globals")
    game = table(docs)
    ours_table = table(ours)
    controls = {**game, **ours_table}
    problems = []
    for ref in sorted(set(re.findall(r"\b((?:%s)\.[a-z0-9_]+)\b" % "|".join(FILES), ours_text))):
        if ref not in controls:
            problems.append(f"no control {ref}")
    for name in sorted(set(re.findall(r"#[a-z0-9_]+", ours_text)) - {"#visible"}):
        if name not in everything:
            problems.append(f"no binding {name}")
    for name in sorted(set(re.findall(r"\$[a-z0-9_]+", ours_text))):
        if not re.search(re.escape(name) + r"\b", everything):
            problems.append(f"no variable {name}")
    for key, control in ((k, v) for doc in ours.values() for k, v in doc.items() if k != "namespace"):
        for name, base, instance, scope in buttons(control, merge({}, control)):
            if not (name.endswith(("_button", "_primary")) or name == "button") or name.startswith(("friendsdrawer", "buy_game", "xbl", "store_error", "disabled", "profile_button")) \
                    or base == "friendsbutton.button_base":
                continue
            v = merge({**scope, **variables(base, controls)}, instance)
            if v.get("$anchor", "center") != "center" or v.get("$button_offset", [0, 0]) != [0, 0]:
                problems.append(f"{name}: text not centred ($anchor {v.get('$anchor')}, $button_offset {v.get('$button_offset')})")
            if v.get("$button_state_panel") != "common_buttons.new_ui_button_panel":
                problems.append(f"{name}: drawn by {v.get('$button_state_panel')}, not the fixed-size panel")
            kind = v.get("$button_type_panel")
            if kind not in ("common_buttons.button_content_panel", "common_buttons.new_ui_binding_button_label"):
                problems.append(f"{name}: content panel {kind}")
    return problems


def main():
    texts = [subprocess.run([tool, "--dump"], capture_output=True, text=True, check=True).stdout for tool in sys.argv[1:]]
    ours = {doc["namespace"]: doc for doc in map(json.loads, texts)}
    ours_text = "\n".join(texts)
    bad = False
    for tag in TAGS:
        problems = check(tag, ours_text, ours)
        bad |= bool(problems)
        print(tag, "OK" if not problems else "\n  " + "\n  ".join(problems))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
