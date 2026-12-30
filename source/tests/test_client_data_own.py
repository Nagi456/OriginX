"""Unit 5c of leaving LeviLamina: MyClientData.cpp includes no SDK header; its world types, player list, NBT reads and
game calls are MyClient's own (client/game/WorldTypes.h, NbtRead.h, LevelRead.h), each checked by layout_check."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# The SDK's names MyClientData.cpp used before (own ones are qualified: World::, Nbt::, LevelRead::).
SDK_NAMES = ("AABB", "ActorType", "ShapeType", "mce::", "Tag::", "ListTag", "StringTag", "ByteTag", "ShortTag",
             "CompoundTagVariant", "PlayerListEntry>", "LocalPlayer&")


def code_only(text):
    """The source without string literals and comments (mangled names and notes may still name the game's types)."""
    return re.sub(r'"(?:\\.|[^"\\])*"|//[^\n]*|/\*.*?\*/', "", text, flags=re.S)


def row(table, group, name):
    match = re.search(rf"MYCLIENT_{group}_LAYOUT\({name}, ([^)]*)\)", table)
    return [value.strip() for value in match.group(1).split(",")][:4] if match else None   # the columns with headers (26.70.3, the fifth, is matched by hand)


class ClientDataOwn(unittest.TestCase):
    def setUp(self):
        self.source = (ROOT / "client/MyClientData.cpp").read_text()
        self.code = code_only(self.source)
        self.table = (ROOT / "client/game/Layouts.inc").read_text()

    def test_no_sdk_header(self):
        self.assertNotIn('#include "mc/', self.source)
        for header in ("WorldTypes.h", "NbtRead.h", "LevelRead.h"):
            self.assertNotIn('#include "mc/', (ROOT / "client/game" / header).read_text(), header)

    def test_no_sdk_type_in_code(self):
        for name in SDK_NAMES:
            self.assertNotRegex(self.code, r"(?<![\w:])" + re.escape(name), name)

    def test_no_member_function_pointer(self):
        # A member pointer to an incomplete class has no known size: game functions are plain function pointers.
        self.assertNotRegex(self.code, r"\(\s*\w+::\*\s*\)")
        self.assertNotRegex(self.code, r"->\*|\.\*\w")

    def test_hooks_stand_on_empty_types(self):
        for hook, gate in (("PlayerUpdateSkinHook", "PlayerGate"), ("LevelTickHook", "ClientLevelGate"),
                           ("LevelExitHook", "ClientInstanceInnerGate")):
            self.assertRegex(self.code, rf"MYCLIENT_TYPE_INSTANCE_HOOK\({hook}, MyClientHook::Priority::Normal, {gate},")
            self.assertRegex(self.code, rf"struct {gate} \{{\}};")

    def test_new_rows_are_checked(self):
        self.assertEqual(row(self.table, "LEVEL", "PlayerListEntrySize"), ["168", "168", "200", "200"])
        self.assertEqual(row(self.table, "HIT", "ResultSize"), ["136"] * 4)
        self.assertEqual(row(self.table, "HIT", "EntityOffset"), ["0x38"] * 4)
        self.assertEqual(row(self.table, "MAP", "ClipSlot"), ["51"] * 4)
        self.assertEqual(row(self.table, "NBT", "TagIdSlot"), ["5"] * 4)
        world = (ROOT / "tests/layout_check_world.h").read_text()
        for name in ("ResultSize[build]", "EntityOffset[build]", "TypeOffset[build]", "kItemEntity", "kCollisionShape",
                     "kHitTile", "kHitEntity", "sizeof(LevelRead::ListEntry) == sizeof(PlayerListEntry)"):
            self.assertIn(name, world, name)
        nbt = (ROOT / "tests/layout_check_nbt.h").read_text()
        self.assertIn("AlternativesMatch", nbt)
        check = (ROOT / "tests/layout_check.cpp").read_text()
        self.assertIn('#include "layout_check_world.h"', check)
        self.assertIn('#include "layout_check_nbt.h"', check)
        build = (ROOT / "tools/build_client.py").read_text()
        self.assertIn('("MAP", "ClipSlot", "IBlockSource", "clip")', build)
        self.assertIn('("NBT", "TagIdSlot", "Tag", "getId")', build)

    def test_player_list_hash_is_the_sdks(self):
        own = (ROOT / "client/game/LevelRead.h").read_text()
        self.assertIn("return id.a ^ (522133279 * id.b);", own)
        headers = sorted(ROOT.glob("build/client-sdk*/levilamina/src/mc/platform/UUID.h"))
        if not headers:
            self.skipTest("no SDK here")
        for header in headers:
            self.assertIn("return id.a ^ (522133279 * id.b);", header.read_text(), header)

    def test_clip_gives_back_the_weak_ref(self):
        world = (ROOT / "client/game/WorldTypes.h").read_text()
        body = world[world.index("inline bool ClipHits("):]
        body = body[:body.index("\n}\n")]
        self.assertIn("std::destroy_at(reinterpret_cast<std::weak_ptr<void>*>(made + Layout::EntityOffset[index]))", body)
        self.assertIn("ClipHits(", self.code)


if __name__ == "__main__":
    unittest.main()
