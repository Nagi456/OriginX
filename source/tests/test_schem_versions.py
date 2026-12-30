"""Schematic on every supported game: the offsets client/game/SchemView.h gives each build against the values read from
that build's own code (2026-12-25, docs/version-update.md "設計図"), and every game function client/Schematic.cpp asks
for in tools/sigs.json for each build."""
import json
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILDS = ("1.26.45.1", "1.26.51.1", "1.26.60.5", "1.26.62.1", "1.26.70.3", "1.26.71.1")

# name: one value for all, or one for each build
READ = {
    "kScreenTessellator": (0xB8, 0xB8, 0xB0, 0xB0, 0xB0, 0xB0),
    "kContextItems": 0x50,
    "kItemsBlockTessellator": (0x190, 0x190, 0x198, 0x198, 0x50, 0x50),
    "kMeshConstantBuffers": 0x10,
    "kRendererAtlas": (0x1C0, 0x1C0, 0x1D0, 0x1D0, 0x1D0, 0x1D0),
    "kTessApplyTransform": (0x200, 0x210, 0x210, 0x210, 0x210, 0x210),
    "kTessVoidBeginEnd": (0x245, 0x255, 0x255, 0x255, 0x255, 0x255),
    "kTessCount": (0x288, 0x298, 0x298, 0x298, 0x298, 0x298),
    "kTessNextNormal": (0x168, 0x178, 0x178, 0x178, 0x178, 0x178),
    "kTessNextUv": (0x17C, 0x18C, 0x18C, 0x18C, 0x18C, 0x18C),
    "kTessNextColor": (0x1A0, 0x1B0, 0x1B0, 0x1B0, 0x1B0, 0x1B0),
    "kTessOffset": (0x1BC, 0x1CC, 0x1CC, 0x1CC, 0x1CC, 0x1CC),
    "kTessScale": (0x1C8, 0x1D8, 0x1D8, 0x1D8, 0x1D8, 0x1D8),
    "kTessTessellating": (0x290, 0x2A0, 0x2A0, 0x2A0, 0x2A0, 0x2A0),
    "kDataBox": 0x128,
    "kDataUvBox": (0, 0x140, 0x140, 0x140, 0x140, 0x140),   # 26.45 has none: 0
    "kDataFieldEnabled": (0x140, 0x150, 0x150, 0x150, 0x150, 0x150),
    "kMeshSize": (0x268, 0x278, 0x260, 0x260, 0x260, 0x260),
    "kCallScale": (0x270, 0x280, 0x268, 0x268, 0x268, 0x268),
    "kCallTexture": (0x278, 0x288, 0x270, 0x270, 0x270, 0x270),
    "kCallColour": (0x299, 0x2A9, 0x291, 0x291, 0x291, 0x291),
    "kCallBlend": (0x29B, 0x2AB, 0x293, 0x293, 0x293, 0x293),
    "kCallSize": (0x2A0, 0x2B0, 0x298, 0x298, 0x298, 0x298),
    "kBuffersActor + Schem::kActorChangeColor": 0xF0,
    "kBuffersActor + Schem::kActorOverlay": 0xD0,
    "kBuffersActor + Schem::kActorTileLight": 0xD8,
    "kBlockSerializationId": (0xF0, 0xF0, 0xF0, 0xF0, 0xF8, 0xF8),
    "kBuilderSize": 0x479E0,
    "kRegionLastChunkPos": (0x88, 0xB8, 0xB8, 0xB8, 0xB8, 0xB8),
    "kRegionLastChunk": (0x90, 0xC0, 0xC0, 0xC0, 0xC0, 0xC0),
    "kRegionBrightness": (0xB8, 0xE8, 0xE8, 0xE8, 0xE8, 0xE8),
    "kRegionTableRva": (0xE7EF3A0, 0xE8554E0, 0xF188A20, 0xF189A10, 0x1045F510, 0x10487740),
    "kRegionSlots": (66, 73, 66, 66, 67, 67),
    "kUniformByName": (0, 0, 0, 0, 1, 1),
    "kSlotGetBlock": 2,
    "kSlotGetBlockEntity": 3,
    "kSlotGetExtraBlock": 4,
    "kSlotGetChunkAt": (40, 40, 40, 40, 41, 41),
    # CompoundTag, StringTag, IntTag, ByteTag
    "kTagTables[0]": (0xE825B50, 0xE821430, 0xF152DB0, 0xF153DA0, 0x1044F710, 0x10477940),
    "kTagTables[1]": (0xE818580, 0xE821860, 0xF1531F0, 0xF1541E0, 0x10376ED0, 0x1039F100),
    "kTagTables[2]": (0xE818520, 0xE821610, 0xF152F90, 0xF153F80, 0x10376E70, 0x1039F0A0),
    "kTagTables[3]": (0xE818460, 0xE8213D0, 0xF152D50, 0xF153D40, 0x10376DB0, 0x1039EFE0),
    "kExe": (0, 1, 2, 3, 4, 5),
}


class SchemVersions(unittest.TestCase):
    def test_offsets_of_every_build(self):
        compiler = shutil.which("g++") or shutil.which("clang++")
        self.assertTrue(compiler, "a host C++ compiler")
        for i, build in enumerate(BUILDS):
            lines = ['#include "client/game/SchemView.h"', "namespace Schem = MyClientGame::Schem;"]
            for name, value in READ.items():
                want = value[i] if isinstance(value, tuple) else value
                lines.append(f'static_assert(Schem::{name} == {want:#x}, "{name}");')
            with tempfile.TemporaryDirectory() as folder:
                file = Path(folder) / "check.cpp"
                file.write_text("\n".join(lines) + "\n")
                game = build.rsplit(".", 1)[0]
                run = subprocess.run([compiler, "-std=c++20", "-fsyntax-only", f"-I{ROOT}", f'-DMYCLIENT_GAME_VERSION="{game}"', str(file)],
                                     capture_output=True, text=True)
            wrong = re.findall(r"static assertion failed: ([^\n]+)", run.stderr)
            self.assertEqual((run.returncode, wrong), (0, []), f"{build}\n{run.stderr[:1500]}")

    def test_functions_of_every_build(self):
        doc = json.loads((ROOT / "tools/sigs.json").read_text(encoding="utf-8"))
        known = {symbol: s for s in doc["signatures"] for symbol in s["symbols"]}
        code = (ROOT / "client/Schematic.cpp").read_text(encoding="utf-8")
        asked = set(re.findall(r'ResolveFunction<\w+>\(\s*"([^"]+)"', code)) | set(re.findall(r'constexpr const char\* \w+Symbol = "([^"]+)"', code))
        self.assertGreaterEqual(len(asked), 14)
        for symbol in sorted(asked):
            self.assertIn(symbol, known)
            missing = [b for b in BUILDS if b not in known[symbol]["builds"]]
            self.assertEqual(missing, [], known[symbol]["name"])


if __name__ == "__main__":
    unittest.main()
