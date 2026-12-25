"""Every explanation written in MyClient.cpp has a Japanese entry in HudJapanese.h."""
import re
import unittest
from pathlib import Path

SOURCE = Path(__file__).resolve().parents[1]


def notes(text):
    found = set()
    for m in re.finditer(r'(?:Switch|Choice|Info|Slider|Key|Color|Button|Radio|Text)Setting\(\s*(?:L"[^"]*"|[^,()]+)\s*,\s*L"((?:[^"\\]|\\.)*)"', text):
        found.add(m.group(1))
    for m in re.finditer(r'\.note\s*=\s*(?:[^;]*?\?\s*)?L"((?:[^"\\]|\\.)*)"(?:\s*:\s*L"((?:[^"\\]|\\.)*)")?', text):
        found.update(x for x in m.groups() if x)
    body = re.search(r'FeatureDescription\(DetailFeature f\)(.*?)\n}\n', text, re.S)
    found.update(re.findall(r'return L"((?:[^"\\]|\\.)*)"', body.group(1)))
    # Pieces joined with other text at run time ("Types line " + n) are not whole notes.
    return {n for n in found if re.search('[A-Za-z]', n) and not n.endswith(' ') and not n.endswith('(error ') and n != '|'}


class HudJapaneseTest(unittest.TestCase):
    def test_every_note_has_japanese(self):
        hud = (SOURCE / 'MyClient.cpp').read_text(encoding='utf-8')
        table = (SOURCE / 'HudJapanese.h').read_text(encoding='utf-8')
        keys = set(re.findall(r'\{L"((?:[^"\\]|\\.)*)",\s*\n?\s*L"', table))
        missing = sorted(notes(hud) - keys)
        self.assertEqual(missing, [], 'add these to HudJapanese.h')


if __name__ == '__main__':
    unittest.main()
