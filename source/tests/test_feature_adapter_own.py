"""Unit 4d of leaving LeviLamina: FeatureAdapter.cpp part by part without the SDK's types (design: "単位 4d").

4d-1 is the start of the file up to the replay camera section: input, focus, screens, the Ore UI route, texture packs,
the live texture apply and name tags. Its game calls are in client/game/GameCalls.h, ClientSlots.h, NameTags.h and
PackRead.h, each checked against the SDK by layout_check and tools/build_client.py.

4d-2 is the middle, up to the replay packets: the replay camera, the frame, the HUD cost, FOV, Block Outline, the
camera, actor rendering, chunks and sky, Hit Effect, Block Animation and Left Hand. Its renderer reads are in
client/game/DrawView.h, the actor's movement, level and particles in client/game/WorldTypes.h.

4d-3 is the end: the replay packets, Combo Counter, joining a replay, Nick, Full Bright's
light builders, Render Distance's setting, armor and the title version text. Its types are in client/game/PeerTypes.h,
ScreenBinding.h, GameOptions.h, RenderFields.h (LightDataPtr) and Inventory.h (MaxDamage); tests/layout_check_late.h.
Schematic (4c-2 was its test) has a file of its own, client/Schematic.cpp, with its reads in client/game/SchemView.h
(tests/layout_check_schem.h). FeatureAdapter.cpp has no mc/ include left."""
import os
import re
import shutil
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "client/FeatureAdapter.cpp"
PART1_END = "// ---- Replay camera path"
PART3_START = "// ---- Replay packets and Combo Counter"


def code_only(text):
    return re.sub(r'"(?:\\.|[^"\\])*"|//[^\n]*|/\*.*?\*/', "", text, flags=re.S)


def row(table, group, name):
    match = re.search(rf"MYCLIENT_{group}_LAYOUT\({name}, ([^)]*)\)", table)
    return [value.strip() for value in match.group(1).split(",")][:4] if match else None   # the columns with headers (26.70.3, the fifth, is matched by hand)


class FeatureAdapterPart1(unittest.TestCase):
    def setUp(self):
        self.text = SOURCE.read_text()
        self.part1 = code_only(self.text[:self.text.index(PART1_END)])
        self.part2 = code_only(self.text[self.text.index(PART1_END):self.text.index(PART3_START)])
        self.part3 = code_only(self.text[self.text.index(PART3_START):])
        self.schematic = code_only((ROOT / "client/Schematic.cpp").read_text(encoding="utf-8"))
        self.table = (ROOT / "client/game/Layouts.inc").read_text()

    def test_part1_hooks_stand_on_gates(self):
        hooks = re.findall(r"MYCLIENT_TYPE_INSTANCE_HOOK\(\s*(\w+),\s*MyClientHook::Priority::Normal,\s*(\w+),", self.part1)
        self.assertGreaterEqual(len(hooks), 14)
        for hook, base in hooks:
            self.assertTrue(base.endswith("Gate"), f"{hook} stands on {base}")

    def test_part1_calls_no_sdk_member(self):
        for call in ("getLocalPlayer()", "getMinecraftGame_DEPRECATED()", ".getResourcePackManager()", "getResourceContentManager()",
                     "getResourceLoadManager()", "getResourcePacksByUUID", "refreshPacksAsync()", "->getStatus()",
                     "schedulePopScreenWithExpectedNames", "getLevelData()", ".mLevelStack", ".mGlobalStack", ".mPack.",
                     "mNameTags", "->getPosition()", "mce::UUID", "Core::Path", "PackType::", "PackOrigin::"):
            self.assertNotIn(call, self.part1, call)

    def test_client_slots_name_their_types(self):
        slots = (ROOT / "client/ClientSlots.h").read_text()
        self.assertNotIn("decltype", slots)
        self.assertNotIn('#include "mc/', slots)
        for header in ("GameCalls.h", "NameTags.h", "PackRead.h", "RouterView.h"):
            self.assertNotIn('#include "mc/', (ROOT / "client/game" / header).read_text(), header)

    def test_new_rows_are_checked(self):
        build = (ROOT / "tools/build_client.py").read_text()
        for name in re.findall(r"MYCLIENT_CALL_LAYOUT\((\w+),", self.table):
            if name.endswith(("Slot", "Manager", "Count", "Initialized", "Sources", "Uuid", "Path", "Async", "Packs",
                              "Factory", "Directory", "Status", "Expected")) and name not in ("RepoSources", "CompositeSources",
                                                                                              "SourcesPackSource"):
                self.assertIn(f'("CALL", "{name}",', build, name)
        checks = (ROOT / "tests/layout_check_game_calls.h").read_text()
        for name in ("RepoSources", "SourcesPackSource", "CompositeSources", "DirectoryDiscovered", "InvalidPackSize",
                     "LevelDataExperiments"):
            self.assertIn(f"Calls::{name}[build]", checks, name)
        self.assertEqual(row(self.table, "CALL", "AsyncInfoOffset"), ["0", "0", "24", "24"])
        self.assertIn('("Bedrock::Threading::IAsyncResult<void>", "Bedrock::Threading::IAsyncInfo", ("CALL", "AsyncInfoOffset"))', build)
        names = (ROOT / "tests/layout_check_name_tags.h").read_text()
        for name in re.findall(r"MYCLIENT_NAMETAG_LAYOUT\((\w+),", self.table):
            self.assertIn(f"Own::{name}[build]", names, name)
        check = (ROOT / "tests/layout_check.cpp").read_text()
        for header in ("layout_check_game_calls.h", "layout_check_name_tags.h"):
            self.assertIn(f'#include "{header}"', check)

    def test_async_status_uses_the_versions_base_offset(self):
        calls = (ROOT / "client/game/GameCalls.h").read_text()
        body = calls[calls.index("inline int StatusOf("):]
        self.assertIn("AsyncInfoOffset[ClientLayout::VersionIndex]", body[:body.index("\n}\n")])

    def test_part2_hooks_stand_on_gates(self):
        hooks = re.findall(r"MYCLIENT_TYPE_INSTANCE_HOOK\(\s*(\w+),\s*MyClientHook::Priority::Normal,\s*(\w+),", self.part2)
        self.assertGreaterEqual(len(hooks), 23)
        for hook, base in hooks:
            self.assertTrue(base.endswith("Gate") or base == "ItemInHandPass", f"{hook} stands on {base}")

    def test_part2_calls_no_sdk_member(self):
        for call in ("ResolveMember<", "getPosition()", "getRotation()", "getLevel()", "getLocalPlayer()", "hasCategory(",
                     "mBuiltInComponents", "mPrimaryClient", "mClientInstance", "mCameraPos", "mRenderChunkShared",
                     "mScreenContext", "mImpl", "currentShaderColor", "isDrawingUI", "isDrawingFirstPersonObjects",
                     "MatrixStack->", "glm::", "mce::Color", "ItemContextFlags", "ParticleType::",
                     "optional_ref<", ".addParticle(", ".spawnParticleEffect(", ".addTerrainParticleEffect(", "mce::RenderMaterialInfo"):
            self.assertNotIn(call, self.part2, call)
        self.assertIsNone(re.search(r"(?<!::)\bBrightness \w+\)", self.part2))   # the game's Brightness by value

    def test_part2_rows_are_checked(self):
        checks = (ROOT / "tests/layout_check_draw.h").read_text()
        for name in re.findall(r"MYCLIENT_DRAW_LAYOUT\((\w+),", self.table):
            if name != "ScreenMesh":
                self.assertIn(f"Draw::{name}[build]", checks, name)
        for name in ("StatePrevious", "StateDelta", "RotationPrevious", "ActorLevel"):
            self.assertIn(f"Map::{name}[build]", checks, name)
        build = (ROOT / "tools/build_client.py").read_text()
        for name in ("SpawnParticleEffectSlot", "AddParticleSlot", "AddTerrainParticleSlot"):
            self.assertIn(f'("MAP", "{name}",', build, name)
        self.assertIn('("ScreenContext", "mce::MeshContext", ("DRAW", "ScreenMesh"))', build)
        self.assertIn('("ClientInstance", "IClientInstance", None)', build)
        self.assertIn('("Level", "ILevel", None)', build)
        self.assertEqual(row(self.table, "DRAW", "ScreenMesh"), ["16", "16", "16", "16"])
        self.assertIn('#include "layout_check_draw.h"', (ROOT / "tests/layout_check.cpp").read_text())
        self.assertNotIn('#include "mc/', (ROOT / "client/game/DrawView.h").read_text())

    def test_part3_hooks_stand_on_gates(self):
        hooks = re.findall(r"MYCLIENT_TYPE_INSTANCE_HOOK\(\s*(\w+),\s*MyClientHook::Priority::\w+,\s*(\w+),", self.part3)
        self.assertGreaterEqual(len(hooks), 11)
        for hook, base in hooks:
            self.assertTrue(base.endswith("Gate") or base == "ReplayGameArguments", f"{hook} stands on {base}")

    def test_part3_calls_no_sdk_member(self):
        for call in ("NetworkPeer::", "->requestLeaveGame(", "BaseLightTextureImageBuilder,",
                     "std::unique_ptr<BaseLightData>", "IntOption::", "->VALUE_MIN", "->mValue", "mPossibleValues", "mSaveTag",
                     "getIfValid(", ".loadOptionsFromString(", "->load(", "OptionID", ".mCount", ".mItem", "getMaxDamage()",
                     "brstd::", "static_cast<const Actor*>", " uint "):
            self.assertNotIn(call, self.part3, call)
        for name in ("Compressibility", "StringHash"):   # the SDK's, not Peer:: or Ui::
            self.assertIsNone(re.search(rf"(?<!::)\b{name}\b", self.part3), name)

    def test_part3_rows_are_checked(self):
        build = (ROOT / "tools/build_client.py").read_text()
        self.assertIn('("CLIENT", "RequestLeaveGame",', build)
        self.assertIn('("INVENTORY", "ItemMaxDamage",', build)
        for name in ("FindSlot", "LoadFromStringSlot", "OptionLoadSlot", "OptionLoadMapSlot"):
            self.assertIn(f'("OPTION", "{name}",', build, name)
        self.assertIn('("IntOption", "Option", None)', build)
        checks = (ROOT / "tests/layout_check_late.h").read_text()
        for name in ("OptionImpl", "ImplSaveTag", "ImplLock", "IntMax", "IntMin", "IntValue", "IntClamp", "IntChoices"):
            self.assertIn(f"Options::{name}[build]", checks, name)
        self.assertIn('#include "layout_check_late.h"', (ROOT / "tests/layout_check.cpp").read_text())
        for header in ("PeerTypes.h", "ScreenBinding.h", "GameOptions.h", "Inventory.h", "RenderFields.h"):
            self.assertNotIn('#include "mc/', (ROOT / "client/game" / header).read_text(), header)

    def test_no_sdk_include_is_left(self):
        self.assertNotIn('#include "mc/', self.text)

    def test_schematic_has_no_test_file_left(self):
        for gone in ("schematic_spike", "SchemMode", "SchemGrid"):
            self.assertNotIn(gone, self.text, gone)
            self.assertNotIn(gone, self.schematic, gone)

    def test_schematic_is_told_of_everything_that_changes(self):
        self.assertIn("MyClientSchematicView::Frame(screen);", self.text)
        self.assertIn("MyClientSchematicView::Poll(now);", self.text)
        self.assertIn("MyClientSchematicView::TexturesChanged();", self.text)
        self.assertIn("MyClientSchematicView::LeftWorld();", (ROOT / "client/MyClientData.cpp").read_text(encoding="utf-8"))
        self.assertIn('"client/Schematic.cpp"', (ROOT / "tools/build_client.py").read_text(encoding="utf-8"))

    def test_schematic_hooks_stand_on_gates(self):
        hooks = re.findall(r"MYCLIENT_TYPE_INSTANCE_HOOK\(\s*(\w+),\s*MyClientHook::Priority::\w+,\s*(\w+),", self.schematic)
        self.assertEqual([hook for hook, _ in hooks], ["SchemBlockEntitiesHook"])
        for hook, base in hooks:
            self.assertTrue(base.endswith("Gate"), f"{hook} stands on {base}")

    def test_schematic_calls_no_sdk_member(self):
        for call in ("glm::", "mce::Mesh const&", "sizeof(mce::Mesh)", "sizeof(::", ".tessellator", "mBlockTessellator",
                     "mMeshData", "mApplyTransform", "mTransformMatrix", "mAtlasTexture", "mClientTexture", "constantBuffers",
                     "entityConstantBuffer", "CHANGE_COLOR", "mItemInHandRenderer", "mScreenContext", "isDrawingUI",
                     "getPosition()", "ItemContextFlags", "dragon::RenderMetadata)", "Tessellator*", "Tessellator&", " uint "):
            self.assertNotIn(call, self.schematic, call)

    def test_schematic_rows_are_checked(self):
        view = (ROOT / "client/game/SchemView.h").read_text()
        self.assertNotIn('#include "mc/', view)
        checks = (ROOT / "tests/layout_check_schem.h").read_text()
        names = re.findall(r"inline constexpr std::size_t (k\w+) =", view)
        self.assertGreaterEqual(len(names), 20)
        for name in names:
            self.assertIn(f"Schem::{name}", checks, name)
        self.assertIn('#include "layout_check_schem.h"', (ROOT / "tests/layout_check.cpp").read_text())

    def test_parts_compile_without_the_sdk(self):
        """FeatureAdapter.cpp compiles with no mc/ include of its own (units 4c-2 and 4d)."""
        compiler = shutil.which("clang-cl") or (Path.home() / ".cache/myclient-cloud/bin/clang-cl")
        sdk = ROOT / "build/client-sdk"
        msvc = Path.home() / ".cache/myclient-cloud/msvc"
        if not Path(compiler).exists() or not sdk.exists() or not msvc.exists() or os.environ.get("MYCLIENT_SKIP_SLOW"):
            self.skipTest("needs the cloud toolchain and the 26.51.1 SDK")
        sys.path.insert(0, str(ROOT / "tools"))
        from prepare_client_sdk import load_lock
        lock = load_lock("26.51.1")
        probe = ROOT / "client/_test_part1.cpp"
        probe.write_text(re.sub(r'^#include "mc/.*$', "// removed", self.text, flags=re.M))
        try:
            flags = ["--target=x86_64-pc-windows-msvc", "/nologo", "/std:c++20", "/MD", "/EHsc", "/utf-8", "/D_HAS_CXX23=1",
                     "/D_ITERATOR_DEBUG_LEVEL=0", "/DLL_PLAT_C", "/DNOMINMAX", "/DWIN32_LEAN_AND_MEAN", "/D_CRT_SECURE_NO_WARNINGS",
                     "/DFMT_HEADER_ONLY", "/DMYCLIENT_BRIDGE_BUILD", "/DLLAPI=", '/DMYCLIENT_GAME_VERSION="1.26.51"',
                     '/DMYCLIENT_LOADER_VERSION="x"', '/DMYCLIENT_RELEASE="test"', "/I" + str(ROOT), "/DMYCLIENT_STANDALONE=1",
                     "/DENTT_PACKED_PAGE=128", "/DENTT_SPARSE_PAGE=2048", "/DENTT_NO_MIXIN", "-fsyntax-only", "-ferror-limit=0",
                     "/D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH"]
            for path in [msvc / "crt/include", *[msvc / "sdk/include" / n for n in ("ucrt", "um", "shared", "winrt")]]:
                flags += ["-imsvc", str(path)]
            for path in [sdk / "levilamina/src-client", sdk / "levilamina/src", sdk / "aliases",
                         *[sdk / "headers" / h["name"] / h["include"] for h in lock["headers"]]]:
                flags += ["-imsvc", str(path)]
            result = subprocess.run([str(compiler), *flags, str(probe)], capture_output=True, text=True)
        finally:
            probe.unlink()
        errors = [f"{m[1]}: {m[2]}" for m in re.finditer(r"_test_part1\.cpp\((\d+),\d+\): error: (.*)", result.stdout + result.stderr)]
        self.assertEqual(errors, [])
        self.assertEqual(result.returncode, 0, (result.stdout + result.stderr)[-2000:])


if __name__ == "__main__":
    unittest.main()
