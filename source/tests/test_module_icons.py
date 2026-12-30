"""The modules' pictures in the menu and their line icons (shown when the game has no such picture): every module has its
own, and ModulePictures.h / ModuleIcons.h are what the tools make from the drawings."""
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import module_pictures  # noqa: E402

ICONS = json.loads((ROOT / "tools/module_icons.json").read_text(encoding="utf-8"))


def listed_features():
    source = (ROOT / "MyClient.cpp").read_text(encoding="utf-8")
    body = re.search(r"kFeatureList\[[^\]]*\]\s*=\s*\{(.*?)\};", source, re.S).group(1)
    return re.findall(r"DetailFeature::(\w+)", re.sub(r"//.*", "", body))


def test_every_module_in_the_list_has_an_icon():
    names = listed_features()
    assert len(names) > 50
    assert [n for n in names if n not in ICONS] == []


def test_no_icon_without_a_module():
    assert sorted(set(ICONS) - set(listed_features())) == []


def test_no_two_modules_share_an_icon():
    seen = {}
    for name, drawing in ICONS.items():
        assert drawing not in seen, f"{name} looks like {seen.get(drawing)}"
        seen[drawing] = name


def test_header_is_up_to_date():
    run = subprocess.run([sys.executable, str(ROOT / "tools/make_module_icons.py"), "--check"], capture_output=True, text=True)
    assert run.returncode == 0, run.stdout + run.stderr


def test_every_module_has_a_picture_of_its_own():
    pictured = set(module_pictures.ART) | set(module_pictures.GAME)
    assert sorted(set(listed_features()) - pictured) == [] and sorted(pictured - set(listed_features())) == []
    looks = {}
    for name in pictured:
        look = (tuple(map(tuple, module_pictures.GAME.get(name, []))),
                tuple(sorted(module_pictures.ART[name].p.items())) if name in module_pictures.ART else ())
        assert look != ((), ()), name
        assert look not in looks, f"{name} looks like {looks.get(look)}"
        looks[look] = name


def test_pictures_header_is_up_to_date():
    run = subprocess.run([sys.executable, str(ROOT / "tools/make_module_pictures.py"), "--check"], capture_output=True, text=True)
    assert run.returncode == 0, run.stdout + run.stderr


def test_no_picture_shows_more_than_a_stack():
    """Author, 2026-12-29: 「256とかありえないから64にしてほしい」"""
    drawings = (ROOT / "tools/module_pictures.py").read_text(encoding="utf-8")
    counts = [int(n) for n in re.findall(r"count\('(\d+)'\)", drawings)]
    assert counts and max(counts) <= 64
