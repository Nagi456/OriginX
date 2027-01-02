"""Places found by hand for one game build each: every supported build needs its row, or the feature is silently off there.
2027-01-01: 26.71.1 had no kOwnTagSkip row, so your own name tag never showed on it; and 26.70.3 and 26.71.1 had no
kBlockTextureReload row, so a pack reload in a world left the blocks with the wrong pictures there."""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ADAPTER = (ROOT / "client/FeatureAdapter.cpp").read_text(encoding="utf-8")


def builds():
    text = (ROOT / "client/GameSigs.inc").read_text(encoding="utf-8")
    return {m[2].lower(): m[1] for m in re.finditer(r'MYCLIENT_SIG_BUILD\(\d+, "([^"]+)", (0x[0-9A-Fa-f]+)u', text)}


def rows(table):
    body = ADAPTER.split(f"constexpr {table}[] = {{", 1)[1].split("\n};", 1)[0]
    return {m.lower() for m in re.findall(r"^ *\{(0x[0-9A-Fa-f]+)u,", body, re.M)}


def test_every_build_has_its_row():
    known = builds()
    assert len(known) >= 6
    for table in ("OwnTagSkip kOwnTagSkip", "NameTagActorList kNameTagActorList"):
        missing = [name for stamp, name in known.items() if stamp not in rows(table)]
        assert not missing, f"{table}: no row for {missing}"


def test_every_build_reloads_its_block_picture_table():
    # 26.45.1 has no function of its own for this (only initBlocks reads "blocks.json")
    missing = [name for stamp, name in builds().items()
               if stamp not in rows("BlockTextureReload kBlockTextureReload") and not name.startswith("1.26.45")]
    assert not missing, f"kBlockTextureReload: no row for {missing}"


def test_every_hand_found_table_is_checked_here():
    found = set(re.findall(r"constexpr (\w+ k\w+)\[\] = \{\n(?: *//[^\n]*\n)* *\{0x6[0-9A-Fa-f]{7}u,", ADAPTER))
    assert found == {"OwnTagSkip kOwnTagSkip", "NameTagActorList kNameTagActorList", "BlockTextureReload kBlockTextureReload"}


def test_every_build_can_look_up_a_pack():
    """2027-01-01: 26.70 and 26.71 were not in the list, so JAVA Chat hid the game's chat there and never showed its own."""
    policy = (ROOT / "RepositoryVirtualPolicy.h").read_text(encoding="utf-8")
    checked = set(re.findall(r'version == "(1\.26\.\d+)"', policy))
    missing = [name for name in builds().values() if name.rsplit(".", 1)[0] not in checked]
    assert not missing, f"RepositoryVirtualPolicy: not checked {missing}"


def test_a_pack_entry_is_read_as_26_70_lays_it_out():
    # read from _composeFullStack of both images: entries 0x120 apart, the pack at +0xF8 (26.62: 0x128 and 0x100)
    text = (ROOT / "client/game/Layouts.inc").read_text(encoding="utf-8")
    column = {m[1]: int(m[2].split(",")[4], 16) for m in re.finditer(r"MYCLIENT_PACK_LAYOUT\((\w+), ([^)]*)\)", text) if "Absent" not in m[2]}
    assert (column["PackInstanceSize"], column["PackPointer"], column["SubpackIndex"]) == (0x120, 0xF8, 0x118)


def test_java_chat_reads_the_message_list_where_26_70_keeps_it():
    # 26.70.3 and 26.71.1 have no SDK headers to check against (they borrow 26.62's). Read from the game's own code that
    # puts a message in the list (26.70.3 0x1C0C0C0, 26.71.1 0x1C310E0): begin at +0x178, end at +0x180, one message
    # 0x118 bytes (26.62: +0x150, +0x158, 0x110), the text at +0x90 and the filtered text at +0xB0 as before.
    text = (ROOT / "client/game/Layouts.inc").read_text(encoding="utf-8")
    want = {"Messages": (0x150, 0x178), "MessageSize": (0x110, 0x118), "FullString": (0x90, 0x90), "FilteredFullString": (0xB0, 0xB0)}
    for name, (older, newest) in want.items():
        row = re.search(r"MYCLIENT_GUI_LAYOUT\(%s,([^)]*)\)" % name, text).group(1)
        values = [int(v, 0) for v in row.split(",")]
        assert values == [older] * 4 + [newest], name
