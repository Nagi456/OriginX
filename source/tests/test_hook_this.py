"""The pointer a hooked game function is given is not always the start of the object. A function that belongs to a second
base class (ClientInstance::onLevelExit, MinecraftGame::onAppFocusLost) gets the place of that base inside the object, and
steps back from it in its first instructions. Read as the whole object, its table is another one: from test341 to test362
leaving any world with a skin or cape of the Closet on called _purecall there and ended the game at once (2026-12-26)."""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# lea reg, [reg - n] from anything but the stack's rbp, or add rcx, -n; n of one byte or four. (The -8 of the C++ library's
# big blocks is not one.)
STEPS_BACK = re.compile(r"48 8D (?:[4-7][0-3679ABEF] [89A-E][0-9A-F]|[89AB][0-3679ABEF] [0-9A-F]{2} FF FF FF)(?= |$)"
                        r"|48 (?:83 C1 [89A-E][0-9A-F]|81 C1 [0-9A-F]{2} FF FF FF)(?= |$)")


def steps_back(pattern):
    return bool(STEPS_BACK.search(pattern))


def hooks():
    """(hook, the game's name of the function, its body) of every hook in the DLL."""
    for file in sorted((ROOT / "client").glob("*.cpp")):
        text = file.read_text(encoding="utf-8")
        names = dict(re.findall(r'constexpr const char\s?\*\s?(\w+)\s*=\s*"([^"]+)"', text))
        for start in re.finditer(r"^MYCLIENT_(?:TYPE_)?INSTANCE_HOOK\((\w+),(.*?)\n\{(.*?)^\}", text, re.S | re.M):
            head = start.group(2)
            symbol = re.search(r'Symbol\{"([^"]+)"\}|Target\(\s*(?:"([^"]+)"|(\w+))\s*\)', head)
            if symbol: yield start.group(1), symbol.group(1) or symbol.group(2) or names.get(symbol.group(3), ""), start.group(3)


class HookThis(unittest.TestCase):
    def setUp(self):
        sigs = json.loads((ROOT / "tools/sigs.json").read_text(encoding="utf-8"))["signatures"]
        self.second = {symbol for sig in sigs for symbol in [sig["name"], *sig.get("symbols", [])]
                       if any(steps_back(build.get("pattern", "")) for build in sig["builds"].values())}

    def test_the_known_ones_are_seen(self):
        for name in ("?$onLevelExit@ClientInstance@@QEAAXXZ", "?onAppFocusLost@MinecraftGame@@UEAAXXZ",
                     "?onFullPackStackInvalid@MinecraftGame@@UEAA_NXZ"):
            self.assertIn(name, self.second)
        self.assertLess(len(self.second), 15, sorted(self.second))   # not every function (a hook and its symbol are two names)

    def test_the_pointer_is_not_read_as_the_object(self):
        seen = 0
        for hook, symbol, body in hooks():
            if symbol not in self.second: continue
            seen += 1
            for kind in re.findall(r"reinterpret_cast<\s*([\w:]+)\s*(?:const)?\s*[&*]\s*>\(\s*\*?\s*this\s*\)", body):
                self.assertIn("Listener", kind, f"{hook}: `this` is a second base of the object, not a {kind}")
        self.assertGreaterEqual(seen, 3)


if __name__ == "__main__":
    unittest.main()
