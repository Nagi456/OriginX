#!/usr/bin/env python3
"""Makes the two tables the map needs from Mojang's bedrock-samples (https://github.com/Mojang/bedrock-samples).

BlockTable.inc  every block name, one number each (its place in the list + 1). The numbers are saved in map files, so
                names are only ever added at the end; a name that left the game keeps its place.
BiomeLook.inc   grass, leaf, dry leaf and water colour of every biome of BiomeTable.h, in that order.

Usage: python3 tools/make_map_tables.py <bedrock-samples folder>   (run in source/)
Only names and colours are taken: no picture of the game is shipped, the HUD reads those from the player's own game.
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def names(samples: Path, before: list[str]) -> list[str]:
    data = json.loads((samples / 'metadata/vanilladata_modules/mojang-blocks.json').read_text(encoding='utf-8'))
    now = sorted({item['name'].removeprefix('minecraft:') for item in data['data_items']})
    known = set(before)
    return before + [name for name in now if name not in known]


def read_names(path: Path) -> list[str]:
    return re.findall(r'^"([a-z0-9_.:]+)",$', path.read_text(encoding='utf-8'), re.M) if path.exists() else []


def biome_look(samples: Path, ids: list[str]) -> list[tuple[int, int, int, int]]:
    from PIL import Image
    maps: dict[str, object] = {}

    def from_map(name: str, temperature: float, downfall: float) -> int:
        image = maps.setdefault(name, Image.open(samples / f'resource_pack/textures/colormap/{name}.png').convert('RGB'))
        t = min(1.0, max(0.0, temperature))
        d = min(1.0, max(0.0, downfall)) * t
        r, g, b = image.getpixel((min(image.width - 1, int((1 - t) * (image.width - 1))),
                                  min(image.height - 1, int((1 - d) * (image.height - 1)))))
        return r << 16 | g << 8 | b

    out = []
    for biome in ids:
        server = samples / f'behavior_pack/biomes/{biome}.biome.json'
        client = samples / f'resource_pack/biomes/{biome}.client_biome.json'
        strip = lambda p: json.loads(re.sub(r'^\s*//.*$', '', p.read_text(encoding='utf-8-sig'), flags=re.M))
        climate = strip(server)['minecraft:biome']['components'].get('minecraft:climate', {}) if server.exists() else {}
        parts = strip(client)['minecraft:client_biome']['components'] if client.exists() else {}
        t, d = climate.get('temperature', 0.8), climate.get('downfall', 0.4)

        def colour(part: str, default_map: str) -> int:
            value = parts.get(part, {}).get('color')
            if isinstance(value, str):
                return int(value.lstrip('#')[-6:], 16)
            return from_map(value['color_map'] if isinstance(value, dict) else default_map, t, d)

        water = parts.get('minecraft:water_appearance', {}).get('surface_color', '#44AFF5')
        out.append((colour('minecraft:grass_appearance', 'grass'), colour('minecraft:foliage_appearance', 'foliage'),
                    colour('minecraft:dry_foliage_color', 'dry_foliage'), int(water.lstrip('#')[-6:], 16)))
    return out


def main() -> None:
    samples = Path(sys.argv[1])
    table = ROOT / 'BlockTable.inc'
    blocks = names(samples, read_names(table))
    table.write_text('// Made by tools/make_map_tables.py. Numbers are saved in map files: names are only added at the end.\n' +
                     ''.join(f'"{name}",\n' for name in blocks), encoding='utf-8')
    ids = re.findall(r'\{"([a-z_]+)",L"', (ROOT / 'BiomeTable.h').read_text(encoding='utf-8'))
    look = biome_look(samples, ids)
    (ROOT / 'BiomeLook.inc').write_text(
        '// Made by tools/make_map_tables.py: {grass, leaves, dry leaves, water} of each biome, in the order of BiomeTable.h.\n' +
        ''.join('{' + ','.join(f'0x{c:06x}' for c in row) + '},   // ' + biome + '\n' for biome, row in zip(ids, look)), encoding='utf-8')
    print(len(blocks), 'blocks,', len(ids), 'biomes')


if __name__ == '__main__':
    main()
