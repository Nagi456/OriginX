"""The block texture table reload (BlockGraphics::reloadBlockTextures) is found per game build in
client/FeatureAdapter.cpp (kBlockTextureReload). A build without a row reloads the atlas but not the table, so after
a texture pack switch every block is drawn from the wrong part of the new atlas (26.62.1, 2026-12-08: blue and purple
blocks everywhere). Each build the DLL supports and that has the separate function needs a row."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "client/FeatureAdapter.cpp"

# Builds whose game has reloadBlockTextures as its own function: 26.51.1, 26.60.5, 26.62.1 (game images, by the
# string "blocks.json" and the caller passing the pack manager and &levelData + experiments offset).
EXPECTED = {
    0x6AA482FD: (0x601CBA0, 0x158),
    0x6AD79EE4: (0x68037D0, 0x160),
    0x6AEA437E: (0x68043D0, 0x160),
}


def rows():
    text = SOURCE.read_text(encoding="utf-8")
    table = text[text.index("kBlockTextureReload[] = {"):]
    table = table[:table.index("};")]
    found = {}
    for m in re.finditer(r"\{0x([0-9A-F]+)u,\s*(?:0x[0-9A-F]+|0)u,\s*0x([0-9A-F]+)u,\s*0x([0-9A-F]+),\s*\{([^}]*)\}", table):
        head = [int(b, 16) for b in re.findall(r"0x([0-9A-F]{2})", m.group(4))]
        found[int(m.group(1), 16)] = (int(m.group(2), 16), int(m.group(3), 16), head)
    return found


class BlockTextureReloadRows(unittest.TestCase):
    def test_every_build_with_the_function_has_its_row(self):
        found = rows()
        for timestamp, (rva, experiments) in EXPECTED.items():
            with self.subTest(timestamp=hex(timestamp)):
                self.assertIn(timestamp, found)
                self.assertEqual(found[timestamp][:2], (rva, experiments))
                self.assertEqual(len(found[timestamp][2]), 24)


if __name__ == "__main__":
    unittest.main()
