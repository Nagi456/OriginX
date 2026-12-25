"""Schematic ghost (test193): half see-through blocks through the ItemInHand material's MatColor
(client/SchemGhostUniform.h, tests/schem_ghost_uniform.cpp).

The held-item path draws with ItemInHandTextured, whose alpha is texture alpha x MatColor.w; the game never sets
MatColor there. Its command executor (26.51.1 0x5EABA60) sets ChangeColor from CHANGE_COLOR through the vec4 uniform
setter (sigs.json SchemUniformSet, 0x52F2180); our draws mark CHANGE_COLOR, and the hooked setter then writes
MatColor = (1, 1, 1, alpha) and ChangeColor = (1, 1, 1, 1) for those draws only."""
from pathlib import Path
import json
import re
import shutil
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
IMAGE = Path('/home/user/dumps/2651/Minecraft.Windows-1.26.51-6AA482FD.image')
SETTER_SYMBOL = 'MyClient::SetUniformVec4(dragon material instance)'


@unittest.skipUnless(shutil.which('g++'), 'C++ compiler required')
class SchemGhostUniform(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.temp.name) / 'schem_ghost_uniform'
        subprocess.run(['g++', '-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror', '-I', str(HERE.parent),
                        str(HERE / 'schem_ghost_uniform.cpp'), '-o', str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def test_unit(self):
        self.assertIn('PASS', subprocess.check_output([str(self.exe)], text=True))

    def test_sigs_row(self):
        sigs = json.loads((HERE.parent / 'tools' / 'sigs.json').read_text(encoding='utf-8'))['signatures']
        rows = {s['symbols'][0]: s['builds'].get('1.26.51.1', {}) for s in sigs}
        self.assertEqual(rows[SETTER_SYMBOL]['rva'], '0x52F2180')
        # test192's material swap is gone: it never changed what the held-item path draws with
        self.assertNotIn('MyClient::MaterialGroup(ItemInHandRenderer ctor, entity_alphablend)', rows)

    @unittest.skipUnless(IMAGE.exists(), 'the 26.51.1 image is not on this machine')
    def test_executor_sets_change_color_from_the_command(self):
        img = IMAGE.read_bytes()
        # the executor loads ChangeColor's hash from the table the static initializer fills (0x11E41DB8) ...
        at = 0x5EAC889
        self.assertEqual(img[at:at + 3], b'\x4c\x8b\x0d')
        self.assertEqual(at + 7 + int.from_bytes(img[at + 3:at + 7], 'little', signed=True), 0x11E41DB8)
        # ... which holds ChangeColor's hash (stored by movabs at 0x5FE2E7E) ...
        self.assertEqual(int.from_bytes(img[0x5FE2E80:0x5FE2E88], 'little'), 0x234E1FBE741B0790)
        # ... copies CHANGE_COLOR from command +0xB0, and calls the vec4 setter
        self.assertEqual(img[0x5EAC82B:0x5EAC834], bytes.fromhex('f3410f1080b0000000'))
        call = 0x5EAC8EC
        self.assertEqual(img[call], 0xE8)
        self.assertEqual(call + 5 + int.from_bytes(img[call + 1:call + 5], 'little', signed=True), 0x52F2180)

    def test_used_by_the_ghost(self):
        text = (HERE.parent / 'client' / 'Schematic.cpp').read_text(encoding='utf-8')
        self.assertTrue('SchemUniformHook::hook()' in text)
        self.assertTrue('MarkedChangeColor(' in text)
        self.assertIsNone(re.search(r'SchemGhostMaterial\(', text))
        # test196: the ghost draws with its own steady light, not what the last block entity left
        self.assertIn('SteadyTileLight(', text)
        self.assertIn('NoOverlay(', text)


if __name__ == '__main__':
    unittest.main()
