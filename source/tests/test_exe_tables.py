"""Places found by hand for one game build each: every supported build needs its row, or the feature is silently off there.
2027-01-01: 26.71.1 had no kOwnTagSkip row, so your own name tag never showed on it."""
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
    return {m.lower() for m in re.findall(r"\{(0x[0-9A-Fa-f]+)u,", body)}


def test_every_build_has_its_row():
    known = builds()
    assert len(known) >= 6
    for table in ("OwnTagSkip kOwnTagSkip", "NameTagActorList kNameTagActorList"):
        missing = [name for stamp, name in known.items() if stamp not in rows(table)]
        assert not missing, f"{table}: no row for {missing}"
