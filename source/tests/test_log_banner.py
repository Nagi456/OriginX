"""The big OriginX letters at the top of the DLL's own log (client/LogBanner.h, tests/log_banner.cpp)."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent


@unittest.skipUnless(shutil.which('g++'), 'C++ compiler required')
class LogBanner(unittest.TestCase):
    def test_banner(self):
        with tempfile.TemporaryDirectory() as temp:
            exe = Path(temp) / 'log_banner'
            subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-I', str(HERE.parent),
                            str(HERE / 'log_banner.cpp'), '-o', str(exe)], check=True)
            self.assertIn('PASS', subprocess.check_output([str(exe)], text=True))

    def test_written_when_the_log_opens(self):
        text = (HERE.parent / 'client' / 'Log.cpp').read_text(encoding='utf-8')
        opening = text[text.index('void Open()'):text.index('} // namespace')]
        self.assertIn('BannerLines(MyClientRelease::Tag(), MYCLIENT_GAME_VERSION)', opening)


if __name__ == '__main__':
    unittest.main()
