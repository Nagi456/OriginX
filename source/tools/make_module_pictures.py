#!/usr/bin/env python3
"""ModulePictures.h from tools/module_pictures.py. `--check` only says whether the header is up to date."""
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import module_pictures as drawings

OUT = Path(__file__).resolve().parent.parent / "ModulePictures.h"
LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+*"


def header():
    names = sorted(set(drawings.ART) | set(drawings.GAME))
    layers, colours, pictures = [], [], []
    for name in names:
        game = drawings.GAME.get(name, [])
        pixels = drawings.ART[name].p if name in drawings.ART else {}
        palette = sorted(set(pixels.values()))
        if len(palette) > len(LETTERS):
            sys.exit(f"{name}: {len(palette)} colours, at most {len(LETTERS)}")
        first_layer, first_colour = len(layers), len(colours)
        layers += [f'    {{"{item}", {x}, {y}, {size}}},' for item, x, y, size in game]
        colours += [f"0x{a:02X}{r:02X}{g:02X}{b:02X}" for r, g, b, a in palette]
        letter = {colour: LETTERS[i] for i, colour in enumerate(palette)}
        rows = ["".join(letter[pixels[(x, y)]] if (x, y) in pixels else "." for x in range(32)) for y in range(32)] if pixels else []
        art = "\n".join(f'     "{row}"' for row in rows) if rows else "     nullptr"
        pictures.append(f'    {{"{name}", {first_layer}, {len(game)}, {first_colour},\n{art}}},')
    colour_rows = "\n".join("    " + ", ".join(colours[i:i + 10]) + "," for i in range(0, len(colours), 10))
    listed = " \\\n".join(f"    X({name}, {i})" for i, name in enumerate(names))
    return f"""// Made by tools/make_module_pictures.py from tools/module_pictures.py: do not edit.
// The modules' pictures in the menu, on a {drawings.W} x {drawings.H} grid: the game's own pictures (kLayers, read from the player's
// Minecraft while it runs) and our pixels over them. Drawn by ModulePictureLook.h.
#pragma once
#include <cstdint>

namespace ModulePictures
{{
struct Layer {{ const char* item; int8_t x, y; uint8_t size; }};
// art: 32 rows of 32 letters, '.' = nothing, else a colour of kColours counted from firstColour (Look::Index). Null = no own pixels.
struct Picture {{ const char* name; uint16_t firstLayer, layers, firstColour; const char* art; }};   // name = the DetailFeature's

inline constexpr Layer kLayers[] = {{
{chr(10).join(layers)}
}};
inline constexpr uint32_t kColours[] = {{   // ARGB
{colour_rows}
}};
inline constexpr Picture kPictures[] = {{
{chr(10).join(pictures)}
}};
}}  // namespace ModulePictures

// X(DetailFeature's name, index in kPictures)
#define MODULE_PICTURE_LIST(X) \\
{listed}
"""


if __name__ == "__main__":
    text = header()
    if "--check" in sys.argv:
        if not OUT.exists() or OUT.read_text(encoding="utf-8") != text:
            sys.exit("ModulePictures.h is out of date: run tools/make_module_pictures.py")
    else:
        OUT.write_text(text, encoding="utf-8", newline="\n")
