"""CPS Counter (2026-12-07 author's picture): one line "[CPS: 1 - 0]", white with a shadow, no box by default; a
switch hides the word "CPS" ("[1 - 0]"), saved as CPSLABEL."""
from pathlib import Path
import unittest

SRC = (Path(__file__).resolve().parent.parent / 'MyClient.cpp').read_text(encoding='utf-8')


class CpsLine(unittest.TestCase):
    def test_text(self):
        body = SRC[SRC.index('std::wstring CpsText()'):SRC.index('int CpsTextSize()')]
        self.assertIn('L"[CPS: " + counts + L"]"', body)
        self.assertIn('L"[" + counts + L"]"', body)
        self.assertIn('L" - "', body)

    def test_no_box_by_default_and_not_smoothed(self):
        self.assertIn('id != HudElementId::Armor && id != HudElementId::CPS', SRC)
        body = SRC[SRC.index('HFONT CpsFont('):SRC.index('void DrawCPS(HDC hdc)')]
        self.assertIn('NONANTIALIASED_QUALITY', body)

    def test_label_switch_is_saved(self):
        self.assertIn('file << L"CPSLABEL " << cpsLabel', SRC)
        self.assertIn('key == L"CPSLABEL"', SRC)
        self.assertIn('cpsLabel));', SRC[SRC.index('case DetailFeature::CPS:\n        rows.push_back(SwitchSetting'):][:200])

    def test_hit_test_uses_drawn_size(self):
        self.assertIn('CpsHudSize(dc)', SRC[SRC.index('if (cpsEnabled)\n    {\n        HDC dc'):][:300])


if __name__ == '__main__':
    unittest.main()
