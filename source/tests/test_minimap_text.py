"""Minimap coordinates (2026-12-07): smoothed text mixes with the overlay's colour key (magenta) and looks pink, so
they are drawn with DrawTextOutlined: no smoothing, a black 1-pixel outline, white text."""
from pathlib import Path
import re
import unittest

SRC = (Path(__file__).resolve().parent.parent / 'MyClient.cpp').read_text(encoding='utf-8')


class MinimapText(unittest.TestCase):
    def test_outlined_helper_draws_without_smoothing(self):
        body = SRC[SRC.index('void DrawTextOutlined('):SRC.index('void DrawMinimap(HDC dc){')]
        self.assertIn('NONANTIALIASED_QUALITY', body)
        self.assertIn('RGB(0,0,0)', body)

    def test_coordinates_are_never_smoothed(self):
        """Classic look: the outlined helper, white. Minecraft look: the game's pixel letters, white."""
        body = SRC[SRC.index('void DrawMinimap(HDC dc){'):]
        body = body[:body.index('\n}\n')]
        self.assertRegex(body, r'DrawTextOutlined\(dc,[^;]*pz,RGB\(255,255,255\)')
        self.assertRegex(body, r'DrawTextOutlined\(dc,[^;]*other,')
        self.assertRegex(body, r'line\(px[^;]*pz,[^;]*RGB\(255,255,255\)\);')
        self.assertIn('GameText(dc,', body)
        self.assertNotIn('DrawTextSimple(', body)


if __name__ == '__main__':
    unittest.main()
