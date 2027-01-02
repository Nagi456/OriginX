"""Rules every module keeps, so that a new one cannot miss them.

- What is drawn over the game is in the game's letters when Settings says "HUD style: Minecraft" (2026-12-26 author decision).
- Every module has a key of its own, which is saved and works.
- Every colour choice also has one's own colour.
- No HUD part starts over another one.
"""
import re
import unittest
from pathlib import Path

SOURCE = Path(__file__).resolve().parents[1]
FILES = ['MyClient.cpp', 'HudLook.h', 'PlayerToolsUi.h', 'BlockDetailsHud.h', 'DebugScreen.h', 'SchematicUi.h', 'MapHud.h']
CODE = {name: (SOURCE / name).read_text(encoding='utf-8') for name in FILES}
MAIN = CODE['MyClient.cpp']
# Java Chat is always in the game's letters; the outline has no words.
# DrawStack: an item's picture and its count.
LETTERS = re.compile(r'DrawStack\(|HudMinecraftLook\(\)|HudPen |GameText\(|DrawJavaChatLine\(|DrawHudLines\(')
NO_WORDS = {'DrawBlockOutline', 'WaypointHud::DrawOnMinimap'}


def body(name):
    """The function's text, from any of the files."""
    short = name.split('::')[-1]
    for text in CODE.values():
        for found in re.finditer(r'^(?:void|bool) ' + short + r'\([^;{]*\)\s*\{', text, re.M):
            return text[found.start():text.index('\n}', found.start())]
    raise AssertionError(f'{name} not found')


def function(start):
    at = MAIN.index(start)
    return MAIN[at:MAIN.index('\n}', at)]


class HudRulesTest(unittest.TestCase):
    def test_letters_of_the_game(self):
        drawn = re.findall(r'\b((?:\w+::)?Draw\w+)\((?:hdc|dc)', body('DrawHud'))
        self.assertGreater(len(drawn), 20)
        drawn += ['DrawDebugScreen', 'PaintShulkerPopup', 'DrawItemCounterBox', 'DrawOnScreenWith', 'DrawHudText']
        drawn.remove('WaypointHud::DrawOnScreen')   # its words: DrawOnScreenWith
        for name in drawn:
            with self.subTest(name):
                if name not in NO_WORDS:
                    self.assertTrue(LETTERS.search(body(name)), 'not in the letters of the game')

    def test_every_module_has_a_working_key(self):
        modules = re.findall(r'DetailFeature::(\w+)', MAIN[MAIN.index('kFeatureList['):].split('};')[0])
        self.assertGreater(len(modules), 50)
        keys = function('int* GetShortcutPtr(')
        targets = function('int* KeyTargetOf(')
        saved = function('void WriteConfig(')
        for module in modules:
            with self.subTest(module):
                found = re.search(r'case DetailFeature::' + module + r':[^;]*?return &(?:shortcuts\.)?(\w+);', keys)
                self.assertTrue(found or f'DetailFeature::{module}' in targets, 'no key')
                if found and f'shortcuts.{found[1]}' in keys:
                    self.assertTrue(f'shortcuts.{found[1]}' in saved, 'its key is not saved')
        for name in re.findall(r'\bint (\w+(?: = [^,;]+)?(?:, \w+(?: = [^,;]+)?)*);', MAIN[MAIN.index('struct ShortcutSettings'):].split('\n};')[0]):
            for key in re.findall(r'(\w+)(?: = [^,]+)?(?:,|$)', name):
                with self.subTest(key):
                    self.assertGreaterEqual(MAIN.count(f'shortcuts.{key}'), 3, 'saved, read and used')

    def test_one_way_to_the_hud_editor(self):
        """The row that opens HUD Edit is added in one place, for the parts that can be moved there."""
        self.assertEqual(MAIN.count('L"Position and size"'), 1)
        movable = function('HudElementId GetHudAt(')
        for module, element in (('Minimap', 'Minimap'), ('PackDisplay', 'PackDisplay'), ('PaperDoll', 'PaperDoll'), ('TabList', 'TabList')):
            self.assertIn(f'HudElementId::{element}', movable, module)
        self.assertNotIn('ShulkerPreview', movable)

    def test_background_before_text(self):
        """DrawHudBorder clears what is inside the frame, so the chat's lines have to come after it."""
        chat = function('void DrawJavaChat(')
        self.assertLess(chat.index('DrawHudBorder('), chat.index('DrawJavaChatLine('))

    def test_one_name_for_the_state_row(self):
        for name in ('State', 'Now', 'Map status'):
            self.assertNotIn(f'InfoSetting(L"{name}"', MAIN)

    def test_own_colour_everywhere(self):
        self.assertNotRegex(MAIN, r'\bPaletteSetting\(')

    def test_first_places(self):
        # The sizes at 100 % in the Minecraft look, frame included, with the usual words in them.
        size = {'keystrokes': (130, 169), 'cps': (116, 16), 'armor': (178, 66), 'arrows': (162, 40), 'fps': (120, 38), 'resources': (180, 124),
                'combo': (165, 34), 'dayTimer': (150, 34), 'ping': (120, 34), 'coordinates': (230, 58), 'timer': (190, 34), 'paperDoll': (98, 150),
                'featureList': (192, 34), 'blockDetails': (300, 62), 'tabList': (276, 200), 'potionEffects': (180, 260), 'packDisplay': (218, 120)}
        frame = {'armor': (10, 8), 'arrows': (10, 8), 'resources': (10, 8)}
        block = MAIN[MAIN.index('struct HudPlaces'):].split('\n};')[0]
        at = {name: (int(x), int(y)) for name, x, y in re.findall(r'(\w+)\{(-?\d+), (-?\d+), 1\.0f\}', block)}
        self.assertEqual(set(at) - set(size), {'shulker', 'hiveStats', 'minimap', 'javaChat', 'inventory'})
        box = {}
        for name, (w, h) in size.items():
            fx, fy = frame.get(name, (0, 0))
            box[name] = (at[name][0] - fx, at[name][1] - fy, at[name][0] - fx + w, at[name][1] - fy + h)
        box['minimap'] = (1920 - 192 - 20, 20, 1900, 20 + 192 + 40)
        box['javaChat'] = (12, 1080 - 200 - 60, 432, 1020)
        names = sorted(box)
        for i, a in enumerate(names):
            for b in names[i + 1:]:
                with self.subTest(a + ' / ' + b):
                    p, q = box[a], box[b]
                    self.assertFalse(p[0] < q[2] and q[0] < p[2] and p[1] < q[3] and q[1] < p[3], (p, q))

    def test_keystrokes_mouse_buttons(self):
        """LMB and RMB with the clicks per second (author, 2026-12-28): on, with a switch, saved, kept by presets, and counted in the
        size HUD Edit takes the module by."""
        self.assertRegex(MAIN, r'bool keystrokesMouse = true;')
        page = MAIN[MAIN.index('case DetailFeature::Keystrokes:\n        rows.push_back'):][:260]
        self.assertIn('keystrokesMouse)', page)
        self.assertIn('file << L"KEYSTROKES " << keystrokesMouse', MAIN)
        self.assertIn('key == L"KEYSTROKES"', MAIN)
        self.assertIn('{"KEYSTROKES", {}}', (SOURCE / 'Presets.h').read_text(encoding='utf-8'))
        self.assertIn('hit(HudElementId::Keystrokes, keystrokesHud, 130, keystrokesMouse ? 169 : 116)', MAIN)


    def test_mouse_hook_never_waits_for_the_drawing_loop(self):
        """While a low-level mouse hook is in, Windows holds every mouse event on the PC until the hook's thread looks at it. In the
        drawing loop that was up to 16 ms each (measured: 0.4 ms without, 15.7 ms with; author 2026-12-28, the home screen)."""
        users = [f.name for f in SOURCE.glob('*.*') if f.suffix in ('.h', '.cpp') and 'SetWindowsHookEx' in f.read_text(encoding='utf-8')]
        self.assertEqual(users, ['MouseHookThread.h'])
        # On the home screen only close to the Replays button.
        self.assertIn('mouseHook.Want(zoomActive || worldMapWheel || (homeReplayHookWanted && overlayCursor && homeReplayInput.Near(', MAIN)


if __name__ == '__main__':
    unittest.main()


def test_the_editor_gets_the_wheel_and_the_hover_through_the_catcher():
    """2027-01-01, author: 「え大きさはホイールで変更したかったな　なんか角うごかさないとできないやんこれ」. Over a part's see-through
    pixels (all of JAVA Chat) Windows gives the mouse to the catcher window behind; what it does not hand on is lost."""
    source = (SOURCE / "MyClient.cpp").read_text(encoding="utf-8")
    start = source.index("LRESULT CALLBACK CatcherProc(")
    catcher = source[start:source.index("\n}\n", start)]
    for message in ("WM_LBUTTONDOWN", "WM_LBUTTONUP", "WM_MOUSEMOVE", "WM_MOUSEWHEEL", "WM_SETCURSOR"):
        assert message in catcher, message
