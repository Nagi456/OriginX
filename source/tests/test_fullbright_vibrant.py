"""Full Bright with Vibrant Visuals (test194): the frame's night vision for the deferred renderer
(client/FullbrightEffect.h, tests/fullbright_effect.cpp).

test191 showed the light-map builders are not what Vibrant Visuals reads: the base builder ran and was boosted, the
second one never ran, and the world stayed dark. The deferred renderer gets night vision from a per-frame function
(26.51.1 0x4712190, sigs.json FullbrightFrameLighting) that asks the player for the night vision effect (id 16) through
the effect lookup (0x1A27800, sigs.json MobEffectLookup) and hands {on, scale, ...} to the FrameBuilder. While Full
Bright is on, that one function is shown an endless night vision effect; every other caller of the lookup is not."""
from pathlib import Path
import json
import re
import shutil
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
IMAGE = Path('/home/user/dumps/2651/Minecraft.Windows-1.26.51-6AA482FD.image')
FRAME_SYMBOL = 'MyClient::FrameLighting(deferred night vision)'
LOOKUP_SYMBOL = 'MyClient::GetMobEffect(actor, effect id)'


def rel32(img, at):
    return at + 5 + int.from_bytes(img[at + 1:at + 5], 'little', signed=True)


@unittest.skipUnless(shutil.which('g++'), 'C++ compiler required')
class FullbrightVibrant(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.temp.name) / 'fullbright_effect'
        subprocess.run(['g++', '-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror', '-I', str(HERE.parent),
                        str(HERE / 'fullbright_effect.cpp'), '-o', str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def test_unit(self):
        self.assertIn('PASS', subprocess.check_output([str(self.exe)], text=True))

    def test_sigs_rows(self):
        sigs = json.loads((HERE.parent / 'tools' / 'sigs.json').read_text(encoding='utf-8'))['signatures']
        rows = {s['symbols'][0]: s['builds'].get('1.26.51.1', {}) for s in sigs}
        self.assertEqual(rows[FRAME_SYMBOL]['rva'], '0x4712190')
        self.assertEqual(rows[LOOKUP_SYMBOL]['rva'], '0x1A27800')

    def test_every_supported_version_has_both(self):
        # 2026-12-07: found in 26.60.5 / 26.45.1 / 26.62.1 by tools/findsig.py (CONFIRMED, same instructions).
        doc = json.loads((HERE.parent / 'tools' / 'sigs.json').read_text(encoding='utf-8'))
        rows = {s['symbols'][0]: s['builds'] for s in doc['signatures']}
        expected = {
            FRAME_SYMBOL: {'1.26.51.1': '0x4712190', '1.26.60.5': '0x53E5F40', '1.26.45.1': '0x31E3E10', '1.26.62.1': '0x53E62B0'},
            LOOKUP_SYMBOL: {'1.26.51.1': '0x1A27800', '1.26.60.5': '0xBD1190', '1.26.45.1': '0x18F72F0', '1.26.62.1': '0xBD11A0'},
        }
        for symbol, builds in expected.items():
            for version, rva in builds.items():
                self.assertEqual(rows[symbol].get(version, {}).get('rva'), rva, f'{symbol} {version}')

    @unittest.skipUnless(IMAGE.exists(), 'the 26.51.1 image is not on this machine')
    def test_frame_lighting_asks_for_night_vision(self):
        img = IMAGE.read_bytes()
        # the frame function is called once, from the frame set-up
        self.assertEqual(img[0x4689819], 0xE8)
        self.assertEqual(rel32(img, 0x4689819), 0x4712190)
        # it looks up effect 16 (night vision) twice: "is it on" and "how strong"
        for at in (0x471230A, 0x4712455):
            self.assertEqual(img[at:at + 5], bytes.fromhex('ba10000000'))
            self.assertEqual(rel32(img, at + 5), 0x1A27800)
        # the duration is read at +4 of what the lookup returns; -1 (endless) gives the full scale
        self.assertEqual(img[0x4712483:0x4712486], bytes.fromhex('8b4b04'))
        self.assertEqual(img[0x47124B6:0x47124B9], bytes.fromhex('83f9ff'))
        # on / scale go to the frame's lighting record
        self.assertEqual(img[0x4712548:0x471254C], bytes.fromhex('44886534'))
        self.assertEqual(img[0x471254C:0x4712551], bytes.fromhex('f30f114538'))

    @unittest.skipUnless(IMAGE.exists(), 'the 26.51.1 image is not on this machine')
    def test_lookup_returns_the_slot_of_the_id(self):
        img = IMAGE.read_bytes()
        # 0x90-byte effect slots, indexed by the id in edx
        self.assertEqual(img[0x1A27900:0x1A27902], bytes.fromhex('89d1'))
        self.assertEqual(img[0x1A27907:0x1A2790F], bytes.fromhex('488d0cc948c1e104'))

    def test_used_by_full_bright(self):
        text = (HERE.parent / 'client' / 'FeatureAdapter.cpp').read_text(encoding='utf-8')
        self.assertIn('FrameLightingHook::hook()', text)
        self.assertIn('MobEffectHook::hook()', text)
        self.assertIsNotNone(re.search(r'EndlessNightVision\(', text))


if __name__ == '__main__':
    unittest.main()
