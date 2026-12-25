"""Unit 5b of leaving LeviLamina: the skin code uses MyClient's own skin objects (client/game/SkinObjects.h)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SDK_SKIN_TYPES = ("SerializedSkinImpl", "SerializedSkinRef", "PlayerSkinPacket", "NetworkIdentifier", "SkinImages",
                  "PaperDollPlayerSkinInfo", "TrustedSkinFlag", "AnimatedImageData", "SerializedPersonaPieceHandle",
                  "mce::Image", "mce::Blob", "Json::Value", "SharedTypes::persona", "MinEngineVersion")


def code_only(text):
    """The source without string literals and comments (mangled names and notes may still name the game's types)."""
    return re.sub(r'"(?:\\.|[^"\\])*"|//[^\n]*|/\*.*?\*/', "", text, flags=re.S)


class SkinObjectsOwn(unittest.TestCase):
    def test_skin_objects_have_no_sdk_header(self):
        text = (ROOT / "client/game/SkinObjects.h").read_text()
        self.assertNotIn('#include "mc/', text)

    def test_client_data_uses_no_sdk_skin_type(self):
        code = code_only((ROOT / "client/MyClientData.cpp").read_text())
        for name in SDK_SKIN_TYPES:
            self.assertNotRegex(code, r"(?<![\w:])" + re.escape(name) + r"\b", name)

    def test_playfab_id_is_still_copied_before_26_60(self):
        # A member check on the old SDK type would now be false everywhere and copy nothing.
        code = code_only((ROOT / "client/MyClientData.cpp").read_text())
        body = code[code.index("void CopyPlayFabId("):]
        body = body[:body.index("}\n") + 1]
        self.assertIn("Skin::PlayFabId(to)", body)
        self.assertIn("*Skin::PlayFabId(from)", body)
        table = (ROOT / "client/game/Layouts.inc").read_text()
        self.assertRegex(table, r"MYCLIENT_SKIN_LAYOUT\(PlayFabId, 0x20, 0x20, Absent, Absent, Absent\)")

    def test_levilamina_parts_are_gone(self):
        self.assertFalse((ROOT / "client/LeviLaminaParts.cpp").exists())
        self.assertNotIn("LeviLaminaParts.cpp", (ROOT / "tools/build_client.py").read_text())

    def test_skin_layout_is_checked(self):
        check = (ROOT / "tests/layout_check.cpp").read_text()
        self.assertIn('#include "layout_check_skin.h"', check)
        skin = (ROOT / "tests/layout_check_skin.h").read_text()
        self.assertIn('#include "../client/game/SkinObjects.h"', skin)
        table = (ROOT / "client/game/Layouts.inc").read_text()
        rows = set(re.findall(r"MYCLIENT_SKIN_LAYOUT\((\w+),", table))
        objects = (ROOT / "client/game/SkinObjects.h").read_text()
        used = set(re.findall(r"SkinView::([A-Z]\w*)", objects)) - {"Absent", "Row"}
        used |= set(re.findall(r"MYCLIENT_SKIN_FIELD\(\w+, [\w:<>]+, (\w+)\)", objects)) - {"Row"}
        self.assertTrue(used <= rows, used - rows)
        for row in rows:
            self.assertIn("Layout::" + row + "[", skin, row)


if __name__ == "__main__":
    unittest.main()
