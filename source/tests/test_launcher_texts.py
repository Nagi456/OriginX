"""What the launcher says is for players: no names of parts only its makers know (author, 2026-12-29: 「Levilanime無しっていう分いる？」)."""
import re
import unittest
from pathlib import Path

LAUNCHER = Path(__file__).resolve().parent.parent / "launcher"
STRING = re.compile(r'"((?:[^"\\]|\\.)*)"')
MAKERS_WORDS = re.compile(r"\bDLLs?\b|DLL|LeviLamina|PreLoader|LoadLibrary|注入|\binject", re.I)
SHOWN = re.compile(r"Lang::T\(|\b(?:title|sub) = L\"")


def shown():
    """(place, text) of every string a player can read: both languages of Lang::T and the big lines of the Home page."""
    for path in sorted([*LAUNCHER.glob("*.cpp"), *LAUNCHER.glob("*.h")]):
        for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            if line.lstrip().startswith("//"):
                continue
            for start in SHOWN.finditer(line):
                call = line[start.start():]
                for text in STRING.findall(call)[: 2 if call.startswith("Lang::T") else 1]:
                    yield f"{path.name}:{number}", text


class LauncherTexts(unittest.TestCase):
    def test_finds_the_texts(self):
        self.assertGreater(len(list(shown())), 400)

    def test_no_makers_words(self):
        self.assertEqual([], [f"{place} {text}" for place, text in shown() if MAKERS_WORDS.search(text)])


if __name__ == "__main__":
    unittest.main()


def test_a_failure_is_shown_as_one():
    """Launcher 72 reworded the failure line, and the word list no longer took it for an error: grey, not red."""
    code = (Path(__file__).resolve().parent.parent / 'launcher/MyClientLauncher.cpp').read_text(encoding='utf-8')
    lines = [line for line in code.splitlines() if 'うまくいきませんでした:' in line]
    assert lines and all(line.strip().startswith('ShowError(') for line in lines)
    assert '選んだファイルが合っているか' not in ''.join(lines)   # said after every failure, whatever it was


def test_home_names_the_button_and_hides_the_folder():
    """Author, 2027-01-01: the found game was told as a long folder with the Windows user name, and a button of an old version."""
    code = (Path(__file__).resolve().parent.parent / 'launcher/MyClientLauncher.cpp').read_text(encoding='utf-8')
    texts = '\n'.join(line for line in code.splitlines() if not line.strip().startswith('//') and 'L"' in line)
    assert '適用して起動' not in texts and 'Apply & Launch\\"' not in texts
    found = code[code.index('bool FindInstalledGame(bool quiet)\n{'):]
    assert 'candidate.wstring()' not in found[:found.index('\n}\n')]
