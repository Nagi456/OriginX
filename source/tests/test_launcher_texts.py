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
