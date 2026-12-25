"""Finding a derived class's override from the base vtable (client/VtableSibling.h, tests/vtable_sibling.cpp).

Full Bright under Vibrant Visuals: a second light builder overrides createBaseLightTextureData; the DLL finds it at
run time from the base function's vtable. With the game images on this machine, the search is also checked against
the overrides read by hand from the 26.51.1, 26.60.5 and 26.45.1 images (2026-12-07)."""
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
IMAGES = [
    # image, the base its pointers were made for, base createBaseLightTextureData RVA, expected override RVA
    ('/home/user/dumps/2651/Minecraft.Windows-1.26.51-6AA482FD.image', 0x7FF69CFB0000, 0x6618030, 0x692CD30),
    ('/home/user/dumps/2660/Minecraft.Windows-1.26.60-6AD79EE4.image', 0x7FF6FB530000, 0x5AECA80, 0x70FFC70),
    ('/home/user/dumps/2645/mapped.image', 0x140000000, 0x5AD8200, 0x69F61D0),
]


def sections(path):
    with open(path, 'rb') as f:
        head = f.read(0x1000)
    pe = struct.unpack_from('<I', head, 0x3C)[0]
    count = struct.unpack_from('<H', head, pe + 6)[0]
    optional = struct.unpack_from('<H', head, pe + 20)[0]
    out = {}
    for k in range(count):
        at = pe + 24 + optional + 40 * k
        name = head[at:at + 8].rstrip(b'\0').decode()
        size, rva = struct.unpack_from('<II', head, at + 8)
        out[name] = (rva, rva + size)
    return out


@unittest.skipUnless(shutil.which('g++'), 'C++ compiler required')
class VtableSibling(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        cls.exe = Path(cls.temp.name) / 'vtable_sibling'
        subprocess.run(['g++', '-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror', '-I', str(HERE.parent),
                        str(HERE / 'vtable_sibling.cpp'), '-o', str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def test_unit(self):
        self.assertIn('PASS', subprocess.check_output([str(self.exe)], text=True))

    def test_game_images(self):
        for path, base, create, expected in IMAGES:
            if not Path(path).exists():
                continue
            with self.subTest(image=Path(path).name):
                s = sections(path)
                text, rdata = s['.text'], s['.rdata']
                out = subprocess.check_output([str(self.exe), path, hex(base), hex(text[0]), hex(text[1]),
                                               hex(rdata[0]), hex(rdata[1]), hex(create)], text=True)
                self.assertEqual(int(out, 16), expected)

    def test_hooked_in_the_dll(self):
        text = (HERE.parent / 'client' / 'FeatureAdapter.cpp').read_text(encoding='utf-8')
        self.assertTrue('LightCreateOverrideHook::hook()' in text)
        self.assertTrue('SiblingOverride(' in text)


if __name__ == '__main__':
    unittest.main()
