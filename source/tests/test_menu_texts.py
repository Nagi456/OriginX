"""The texts of the menu's settings rows.

2026-12-17 author decision: a row has no explanation under it, only what is true now (a state, an error) or why it
does not work. And whatever a row shows at run time is there in Japanese too.
"""
import re
import unittest
from pathlib import Path

SOURCE = Path(__file__).resolve().parents[1]
TEXT = r'L"((?:[^"\\]|\\.)*)"'
WORD = re.compile('[A-Za-z]{2}')
JAPANESE = re.compile('[ぁ-んァ-ヶ一-龥]')
# Fixed notes that say why something does not work.
WARNINGS = {
    'This Minecraft version cannot do it',
    'Back when you leave',
    'Its rules forbid it. Back when you leave',
    'Both effects are off',
    'On servers this works as Hold W',
    'Off on The Hive (its rules). Back when you leave',
    "Unavailable for now: Hive's stats API needs a key",
}
# Names and units, the same in both languages.
SAME = {' ms', ' FPS', ' FPS (', 'Real ', '%02u:%02u   %.1f MB'}


def arguments(text, i):
    """The arguments of a call as text; i is just after its opening bracket."""
    depth, start, out, quote = 0, i, [], None
    while True:
        c = text[i]
        if quote:
            if c == '\\':
                i += 1
            elif c == quote:
                quote = None
        elif c == '"' or (c == "'" and not text[i - 1].isalnum()):
            quote = c
        elif c in '([{':
            depth += 1
        elif c in ')]}':
            if depth == 0:
                return out + [text[start:i]]
            depth -= 1
        elif c == ',' and depth == 0:
            out.append(text[start:i])
            start = i + 1
        i += 1


def outside_lang(text):
    """The text without what is inside Lang::T( ... ): that has its Japanese beside it."""
    while (at := text.find('Lang::T(')) >= 0:
        inside = arguments(text, at + 8)
        text = text[:at] + text[at + 8 + len(','.join(inside)) + 1:]
    return text


class MenuTextsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        hud = (SOURCE / 'MyClient.cpp').read_text(encoding='utf-8')
        cls.hud = re.sub(r'//[^\n]*', '', hud)
        a = cls.hud.index('GlassSetting SwitchSetting(')
        cls.rows = cls.hud[a:cls.hud.index('void ClampGlassRowScroll(', a)]
        table = (SOURCE / 'HudJapanese.h').read_text(encoding='utf-8')
        cls.known = set(re.findall(r'\{' + TEXT + r',\s*L"', table))

    def test_no_fixed_explanations(self):
        found = set()
        for m in re.finditer(r'\b(?:InfoSetting|HiveOffRow)\(', self.rows):
            args = arguments(self.rows, m.end())
            if len(args) > 1 and not args[1].lstrip().startswith('['):   # a lambda is the state itself
                found.update(re.findall(TEXT, outside_lang(args[1])))
        for m in re.finditer(r'\.note\s*=\s*([^;]*);', self.rows):
            found.update(re.findall(TEXT, outside_lang(m.group(1))))
        fixed = sorted(t for t in found - WARNINGS if WORD.search(t))
        self.assertEqual(fixed, [], 'a settings row explains itself: drop the text (or show a state)')

    def test_run_time_texts_have_japanese(self):
        found = set()
        for m in re.finditer(r'\bInfoSetting\(', self.rows):
            for arg in arguments(self.rows, m.end())[1:]:
                found.update(re.findall(TEXT, outside_lang(arg)))
        for m in re.finditer(r'\b(?:texStatus|presetStatus|liteStatus|processTweakStatus|commandHotkeyStatus|closetStatus)\s*=\s*([^;]*);', self.hud):
            found.update(re.findall(TEXT, outside_lang(m.group(1))))
        party = (SOURCE / 'MinecraftDataProvider.cpp').read_text(encoding='utf-8')
        found.update(re.findall(TEXT, party[(a := party.index('const wchar_t* GetPartyStatusText()')):party.index('\n}\n', a)]))
        language = (SOURCE / 'GameLanguage.h').read_text(encoding='utf-8')
        found.update(re.findall(TEXT, language[(a := language.index('const wchar_t* StateNote(')):language.index('\n}\n', a)]))
        missing = sorted(t for t in found - self.known - SAME if WORD.search(t) and not JAPANESE.search(t))
        self.assertEqual(missing, [], 'add these to HudJapanese.h, or write them with Lang::T')

    def test_no_unused_entries(self):
        code = ''.join(p.read_text(encoding='utf-8') for p in [*SOURCE.glob('*.h'), *SOURCE.glob('*.cpp')] if p.name != 'HudJapanese.h')
        self.assertEqual(sorted(t for t in self.known if f'"{t}"' not in code), [], 'nothing says these any more')


if __name__ == '__main__':
    unittest.main()
