"""Build the 26.51 LeviLamina mod with clang-cl and the MSVC C++ ABI."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess

from list_game_symbols import main as list_game_symbols
from make_sigs import main as make_sigs
from prepare_client_sdk import DEFAULT_GAME, REPO, default_sdk_root, load_lock, prepare


def release_tag():
    """The build's name in the DLL (client/ReleaseTag.h): ORIGINX_RELEASE such as r58-test130, else "dev"."""
    tag = os.environ.get("ORIGINX_RELEASE", "dev")
    if not re.fullmatch(r"dev|r[0-9]{1,4}(-test[0-9]{1,7})?", tag):
        raise SystemExit(f"ORIGINX_RELEASE must look like r58-test130 (got {tag!r})")
    return tag


# A version with no LeviLamina headers of its own compiles against the nearest one's headers. Its Layouts.inc column is
# its own (client/game/ClientInstance.h VersionIndex), matched by hand against the nearest version's code; the build's
# layout checks compare the nearest version's column with those headers (HeaderIndex). 26.70.3 (2026-12-09).
LAYOUT_COLUMN_OF = {"26.70.3": "26.62.1", "26.71.1": "26.62.1"}   # 26.71.1 reads the 26.70.3 column (2026-12-18)


def layout_game(game):
    return LAYOUT_COLUMN_OF.get(game, game)


def validate_build_mode(lock, standalone):
    if lock.get("layoutsFrom") and not standalone:
        raise ValueError("Borrowed SDK layouts require --standalone; there is no matching LeviLamina runtime for this game")


def check_client_vtable(dump, game):
    """Use the index listing, which excludes the MSVC RTTI entry."""
    columns = ("26.45.1", "26.51.1", "26.60.5", "26.62.1")
    column = columns.index(game)
    table = (REPO / "client/game/Layouts.inc").read_text(encoding="utf-8")
    checks = (
        ("MAP", "ClientRegionSlot", "IClientInstance", "getRegion"),
        ("MAP", "ClientGameSlot", "IClientInstance", "getMinecraftGame_DEPRECATED"),
        ("MAP", "InServerSlot", "IMinecraftGame", "isInServer"),
        ("MAP", "LevelDataSlot", "ILevel", "getLevelData"),
        ("MAP", "LevelIdSlot", "ILevel", "getLevelId"),
        ("MAP", "BlockSlot", "IConstBlockSource", "getBlock"),  # declared in the base; BlockSource keeps its slots
        ("MAP", "MinHeightSlot", "IBlockSource", "getMinHeight"),
        ("MAP", "AboveTopSolidBlockSlot", "IBlockSource", "getAboveTopSolidBlock"),
        ("MAP", "ClipSlot", "IBlockSource", "clip"),
        ("INVENTORY", "InventorySize", "Container", "getContainerSize"),
        ("INVENTORY", "InventoryItem", "Container", "getItem"),
        ("INVENTORY", "ModelSize", "ContainerModel", "getContainerSize"),
        ("INVENTORY", "ModelItem", "ContainerModel", "getItemStack"),
        ("INVENTORY", "ItemDescription", "Item", "buildDescriptionName"),
        ("INVENTORY", "ItemMaxDamage", "Item", "getMaxDamage"),
        ("LEVEL", "PlayerListSlot", "ILevel", "getPlayerList"),
        ("LEVEL", "ScoreboardSlot", "ILevel", "getScoreboard"),
        ("LEVEL", "TimeSlot", "ILevel", "getTime"),
        ("LEVEL", "HitResultSlot", "ILevel", "getHitResult"),
        ("LEVEL", "RuntimeActorsSlot", "ILevel", "getRuntimeActorList"),
        ("CLIENT", "LocalPlayer", "IClientInstance", "getLocalPlayer"),
        ("CLIENT", "GameConnectionInfo", "IClientInstance", "getGameConnectionInfo"),
        ("CLIENT", "RequestLeaveGame", "IClientInstance", "requestLeaveGame"),
        ("PARTY", "SenderInitializedByVersion", "PacketSender", "isInitialized"),
        ("PARTY", "SenderSendToServerByVersion", "PacketSender", "sendToServer"),
        ("PARTY", "PlayerIsAlive", "Actor", "isAlive"),
        ("PARTY", "PlayerXuid", "Player", "getXuid"),
        ("MAP", "InvisibleSlot", "Actor", "isInvisible"),
        ("MAP", "SpawnParticleEffectSlot", "ILevel", "spawnParticleEffect"),
        ("MAP", "AddParticleSlot", "ILevel", "addParticle"),
        ("MAP", "AddTerrainParticleSlot", "ILevel", "addTerrainParticleEffect"),
        ("LOOK", "CanDestroySpecialSlot", "Item", "canDestroySpecial"),
        ("OPTION", "ViewDistanceSlot", "IOptionRegistry", "getViewDistanceChunks"),
        ("OPTION", "LanguageSlot", "IOptionRegistry", "getLanguage"),
        ("OPTION", "SetLanguageSlot", "IOptionRegistry", "setLanguage"),
        ("OPTION", "ChooseLanguageSlot", "I18n", "chooseLanguage"),
        ("OPTION", "PerspectiveSlot", "IOptionRegistry", "getPlayerViewPerspective"),
        ("OPTION", "SetHideGuiSlot", "IOptionRegistry", "setHideGUI"),
        ("OPTION", "RenderCloudsSlot", "IOptionRegistry", "getRenderClouds"),
        ("OPTION", "SetRenderCloudsSlot", "IOptionRegistry", "setRenderClouds"),
        ("OPTION", "FindSlot", "IOptionRegistry", "getIfValid"),
        ("OPTION", "LoadFromStringSlot", "IOptionRegistry", "loadOptionsFromString"),
        ("OPTION", "OptionLoadSlot", "Option", "load"),
        ("OPTION", "OptionLoadMapSlot", "Option", "load"),
        ("DOLL", "ContextMarkDirtySlot", "IPaperDollUpdateContext", "markLocalPlayerAsDirty"),
        ("DOLL", "AnimationSetDirtySlot", "AnimationComponent", "setDirty"),
        ("DOLL", "ContextAnimationReadySlot", "IPaperDollUpdateContext", "isRequiredPlayerAnimationLoaded"),
        ("NBT", "TagIdSlot", "Tag", "getId"),
        ("CALL", "GameLoadManager", "IMinecraftGame", "getResourceLoadManager"),
        ("CALL", "GameClientCount", "IMinecraftGame", "getClientInstanceCount"),
        ("CALL", "GamePackManager", "IMinecraftGame", "getResourcePackManager"),
        ("CALL", "GameContentManager", "IMinecraftGame", "getResourceContentManager"),
        ("CALL", "GameTitleSky", "IMinecraftGame", "getCubemapBackgroundResources"),
        ("CALL", "ContentInitialized", "IContentManager", "isInitialized"),
        ("CALL", "ContentReloadSources", "IContentManager", "reloadSources"),
        ("CALL", "RepoPacksByUuid", "IResourcePackRepository", "getResourcePacksByUUID"),
        ("CALL", "RepoPacksPath", "IResourcePackRepository", "getResourcePacksPath"),
        ("CALL", "RepoDevPacksPath", "IResourcePackRepository", "getDevelopmentResourcePacksPath"),
        ("CALL", "RepoRefreshAsync", "IResourcePackRepository", "refreshPacksAsync"),
        ("CALL", "RepoReloadUserPacks", "IResourcePackRepository", "requestReloadUserPacks"),
        ("CALL", "RepoFactory", "IResourcePackRepository", "getPackSourceFactory"),
        ("CALL", "RepoInvalidPacks", "IResourcePackRepository", "getInvalidPacks"),
        ("CALL", "FactoryCreateDirectory", "PackSourceFactory", "createDirectoryPackSource"),
        ("CALL", "FactoryGetDirectory", "PackSourceFactory", "getDirectoryPackSource"),
        ("CALL", "AsyncStatus", "Bedrock::Threading::IAsyncInfo", "getStatus"),
        ("CALL", "ScenePopExpected", "ISceneStack", "schedulePopScreenWithExpectedNames"),
        ("CALL", "StackDeleteSlot", "ResourcePackStack", "~ResourcePackStack"),
    )
    for group, row, owner, method in checks:
        indices = re.search(rf"^VFTable indices for '{owner}'[^\n]*\n(.*?)(?=\n\s*\n|\Z)",
                            dump, re.MULTILINE | re.DOTALL)
        if row == "ContextAnimationReadySlot" and column >= 2:
            continue  # the newer runtime does not use this readiness check
        table_column = column
        if group == "DOLL" and column == 0 and row.startswith("Context"):
            table_column = 1  # 26.45 borrows 26.51 headers; its native context drops the readiness slot
        if row == "GameTitleSky" and column == 0:
            table_column = 1  # the same: one slot lower in 26.45's own table (Layouts.inc)
        values = re.search(rf"MYCLIENT_{group}_LAYOUT\({row},\s*(\d+|Absent),\s*(\d+|Absent),\s*(\d+|Absent),\s*(\d+|Absent),\s*(\d+|Absent)\)", table)
        signature = rf"^\s*(\d+) \| .*?::{method}\("
        if method in ("getScoreboard", "getLevelData"):
            signature += r"\)[ \t]*$"  # mutable overload
        if method == "getBlock":
            signature += r"[^,\n]*\) const"
        if method == "getAboveTopSolidBlock":
            signature += r"int, int, bool, bool\)"
        if method == "getIfValid":
            signature += r"::OptionID\)$"  # the mutable overload
        if method == "load":
            # the one for a single text, or the one for the lines of options.txt
            signature += r"::std::map<" if row == "OptionLoadMapSlot" else r"const ::std::string &\)"
        if method == "getInvalidPacks":
            signature += r"\) const$"  # the overload without a filter
        if method == "clip":
            signature += r"const ::Vec3 &, const ::Vec3 &, bool, ::ShapeType"  # not the ClipParameters overload
        actual = indices and re.search(signature, indices[1], re.MULTILINE)
        if not values or not actual or values[table_column + 1] != actual[1]:
            raise SystemExit(f"layout_check: {game} {owner}::{method}: SDK={actual[1] if actual else None}, table={values[table_column + 1] if values else None}")
        print(f"layout_check: {game} {owner}::{method} slot {actual[1]}")


# (derived, base, table row): the base must be at that offset of the derived class (tests/layout_bases.cpp) -- 0 when
# no row is named. An interface with no data member of its own cannot be checked with offsetof, so clang's record
# layout says it.
BASE_OFFSETS = (
    ("Bedrock::Threading::IAsyncResult<void>", "Bedrock::Threading::IAsyncInfo", ("CALL", "AsyncInfoOffset")),  # GameCalls.h
    ("BlockSource", "IBlockSource", None),                                                          # WorldTypes.h ClipHits, WorldMap.h
    ("ScreenContext", "mce::MeshContext", ("DRAW", "ScreenMesh")),                                  # DrawView.h MeshOf
    ("ClientInstance", "IClientInstance", None),                                                    # DrawView.h PrimaryClient, ClientOf
    ("Level", "ILevel", None),                                                                      # WorldTypes.h LevelOf, particles
    ("InputModeBoolOption", "Option", None),                                                        # GameOptions.h BoolValueOf(option, device)
    ("IntOption", "Option", None),                                                                  # GameOptions.h AsOption
)


def check_base_offsets(dump, game):
    columns = ("26.45.1", "26.51.1", "26.60.5", "26.62.1")
    table = (REPO / "client/game/Layouts.inc").read_text(encoding="utf-8")
    for derived, base, row in BASE_OFFSETS:
        expected = 0
        if row:
            values = re.search(rf"MYCLIENT_{row[0]}_LAYOUT\({row[1]},\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+),\s*(\w+)\)", table)
            expected = int(values[columns.index(game) + 1], 0) if values else None
        record = re.search(rf"^\s*0 \| (?:class|struct) {re.escape(derived)}\n(.*?)^\s*\| \[sizeof=", dump, re.MULTILINE | re.DOTALL)
        found = record and re.search(rf"^\s*(\d+) \|\s+(?:class|struct) {re.escape(base)} \((?:primary )?base\)", record[1], re.MULTILINE)
        if expected is None or not found or int(found[1]) != expected:
            raise SystemExit(f"layout_check: {game} {base} in {derived}: SDK={found[1] if found else None}, table={expected}")
        print(f"layout_check: {game} {base} at offset {expected} of {derived}")


def check_block_tool_bit(sdk, game):
    """BlockType::mRequiresCorrectToolForDrops is a bit-field (no offsetof): its index in the bool : 1 run after
    mRenderLayer must match the table's RequiresToolBit."""
    columns = ("26.45.1", "26.51.1", "26.60.5", "26.62.1")
    header = next(sdk.glob("**/src/mc/world/level/block/BlockType.h"), None)
    table = (REPO / "client/game/Layouts.inc").read_text(encoding="utf-8")
    row = re.search(r"MYCLIENT_LOOK_LAYOUT\(RequiresToolBit,\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+)\)", table)
    text = header.read_text(encoding="utf-8") if header else ""
    run = text[text.find("mRenderLayer;"):] if "mRenderLayer;" in text else ""
    bits = re.findall(r"^\s*bool\s+(\w+)\s*:\s*1;", run[:run.find("mLightBlock")], re.MULTILINE)
    actual = bits.index("mRequiresCorrectToolForDrops") if "mRequiresCorrectToolForDrops" in bits else None
    expected = int(row[columns.index(game) + 1]) if row else None
    if actual is None or actual != expected:
        raise SystemExit(f"layout_check: {game} BlockType::mRequiresCorrectToolForDrops bit: SDK={actual}, table={expected}")
    print(f"layout_check: {game} BlockType::mRequiresCorrectToolForDrops bit {actual}")


def build(args):
    lock = load_lock(args.game)
    standalone = getattr(args, "standalone", False)
    try:
        validate_build_mode(lock, standalone)
    except ValueError as error:
        raise SystemExit(str(error)) from None
    sdk = (args.sdk_root or default_sdk_root(args.game)).resolve()
    prepare(sdk, args.game)
    output = REPO / (("build/client" if args.game == DEFAULT_GAME else "build/client-" + args.game) +
                     ("-standalone" if standalone else ""))
    output.mkdir(parents=True, exist_ok=True)
    library = output / "LeviLamina.lib"
    if not standalone:
        runtime = sdk / "runtime/LeviLamina/LeviLamina.dll"
        exports = subprocess.check_output([args.readobj, "--coff-exports", str(runtime)], text=True)
        names = re.findall(r"^  Name: (.+)$", exports, re.MULTILINE)
        if len(names) < 200:
            raise RuntimeError("Unexpected LeviLamina export table")
        definitions = output / "LeviLamina.def"
        definitions.write_text("LIBRARY LeviLamina.dll\nEXPORTS\n" +
                               "".join("  " + name + "\n" for name in names))
        subprocess.run([args.dlltool, "-m", "i386:x86-64", "-d", str(definitions),
                        "-l", str(library)], check=True)

    flags = ["--target=x86_64-pc-windows-msvc", "/nologo", "/std:c++20", "/MD", "/EHsc",
             "/O2", "/DNDEBUG", "/W4", "/utf-8", "/D_HAS_CXX23=1", "/D_ITERATOR_DEBUG_LEVEL=0",
             "/DLL_PLAT_C", "/DENTT_PACKED_PAGE=128", "/DENTT_SPARSE_PAGE=2048", "/DENTT_NO_MIXIN",
             "/DNOMINMAX", "/DWIN32_LEAN_AND_MEAN", "/D_CRT_SECURE_NO_WARNINGS",
             "/DFMT_HEADER_ONLY", "/DMYCLIENT_BRIDGE_BUILD",
             # LeviLamina's own functions (LLAPI) as ordinary ones, not dllimport (the standalone DLL links none of them;
             # MyClient's own Blob and Image are in client/game/SkinObjects.h since unit 5b).
             "/DLLAPI=",
             '/DMYCLIENT_GAME_VERSION="' + lock["gameVersion"] + '"',
             '/DMYCLIENT_LOADER_VERSION="' + lock["loaderVersion"] + '"',
             '/DMYCLIENT_RELEASE="' + release_tag() + '"', "/I" + str(REPO)]
    if standalone:
        # Without LeviLamina at run time (client/Standalone.cpp): its headers are still the class layouts,
        # its DLL is not linked, and the import table is checked below.
        flags.append("/DMYCLIENT_STANDALONE=1")
    linkflags = []
    if args.msvc_root:
        msvc = args.msvc_root.resolve()
        for path in [msvc / "crt/include", *[msvc / "sdk/include" / n for n in ("ucrt", "um", "shared", "winrt")]]:
            flags += ["-imsvc", str(path)]
        for path in ("crt/lib/x86_64", "sdk/lib/um/x86_64", "sdk/lib/ucrt/x86_64"):
            linkflags += ["/libpath:" + str(msvc / path)]
    for path in [sdk / "levilamina/src-client", sdk / "levilamina/src", sdk / "aliases",
                 *[sdk / "headers" / h["name"] / h["include"] for h in lock["headers"]]]:
        # Third-party headers retain upstream compiler extensions/diagnostics.
        flags += ["-imsvc", str(path)]
    list_game_symbols(["--output", str(output / "GameSymbolList.inc")])
    flags += ["/I" + str(output)]
    # sigs: tools/sigs.json -> client/GameRvaTable.inc + client/GameSigs.inc (stops the build when sigs.json is wrong)
    if make_sigs([]) != 0:
        raise SystemExit("tools/sigs.json has problems (see above); fix it before building")
    sources = ["client/SignatureDump.cpp", "client/MyClientData.cpp", "client/FeatureAdapter.cpp", "client/PartyAdapter.cpp", "client/PlayerTools.cpp", "client/PlayPage.cpp", "client/PackFiles.cpp", "client/PackList.cpp", "client/PcPassCheck.cpp", "client/Schematic.cpp", "client/WorldLines.cpp", "client/HitboxWorld.cpp", "client/ChunkWorld.cpp", "client/GlassFaces.cpp", "client/BlockLook.cpp", "client/Compositor.cpp", "client/FrameGen.cpp", "client/FrameSampler.cpp", "client/MemoryOperators.cpp", "client/GameImageDump.cpp", "client/GameRva.cpp", "client/GameSigs.cpp", "client/HangWatch.cpp", "client/VideoExport.cpp", "client/OwnHook.cpp", "client/Log.cpp", "MyClientBridge.cpp",
               # MinHook (client/OwnHook.h), C
               "client/vendor/minhook/src/buffer.c", "client/vendor/minhook/src/hook.c",
               "client/vendor/minhook/src/trampoline.c", "client/vendor/minhook/src/hde/hde64.c"]
    sources.append("client/JavaChatAdapter.cpp")
    if standalone:
        sources.append("client/Standalone.cpp")
    objects = []
    failed = []
    for source in sources:
        obj = output / (Path(source).stem + ".obj")
        # every file is compiled and every error shown, so one CI run reports all of them
        if source.endswith(".c"):
            # C: the C++ switches do not apply; upstream warnings are not MyClient's
            source_flags = [f for f in flags if f not in ("/std:c++20", "/EHsc", "/W4", "/D_HAS_CXX23=1")] + ["/TC", "/W0"]
        else:
            source_flags = flags
        if subprocess.run([args.compiler, *source_flags, "-ferror-limit=0", "/c", str(REPO / source), "/Fo" + str(obj)]).returncode:
            failed.append(source)
        objects.append(str(obj))
    if failed:
        raise SystemExit("Compile failed: " + ", ".join(failed))
    # This translation unit compares the pinned SDK ABI and the local layouts.
    # Its object is intentionally excluded from the DLL link.
    layout = subprocess.run(
        [args.compiler, *flags, "-Xclang", "-fdump-vtable-layouts", "/c",
         str(REPO / "tests/layout_check.cpp"), "/Fo" + str(output / "layout_check.obj")],
        stdout=subprocess.PIPE, check=True,
    )
    (output / "layout_vtables.txt").write_bytes(layout.stdout)
    dump = layout.stdout.decode("utf-8", errors="replace")
    check_client_vtable(dump, layout_game(args.game))
    check_block_tool_bit(sdk, layout_game(args.game))
    bases = subprocess.run(
        [args.compiler, *flags, "-Xclang", "-fdump-record-layouts", "/c",
         str(REPO / "tests/layout_bases.cpp"), "/Fo" + str(output / "layout_bases.obj")],
        stdout=subprocess.PIPE, check=True,
    )
    check_base_offsets(bases.stdout.decode("utf-8", errors="replace"), layout_game(args.game))
    dll = output / "MyClientData.dll"
    subprocess.run([args.linker, "/nologo", "/dll", "/machine:x64", "/subsystem:windows",
                    "/dynamicbase", "/nxcompat", "/opt:ref", "/opt:icf", "/errorlimit:0",
                    "/out:" + str(dll), "/implib:" + str(output / "MyClientData.lib"), "/map:" + str(output / "MyClientData.map"),
                    *linkflags, *objects, *([] if standalone else [str(library)]), "kernel32.lib", "user32.lib", "advapi32.lib"], check=True)
    if standalone:
        imports = subprocess.check_output([args.readobj, "--coff-imports", str(dll)], text=True)
        libraries = re.findall(r"^\s*Name: (\S+\.dll)\s*$", imports, re.MULTILINE | re.IGNORECASE)
        if not libraries or any(name.lower() in ("levilamina.dll", "preloader.dll") for name in libraries):
            raise SystemExit("The standalone DLL still imports LeviLamina: " + ", ".join(libraries))
        print("Standalone: no LeviLamina import (" + ", ".join(sorted(set(libraries))) + ")")
    manifest = json.loads((REPO / "client/manifest.json").read_text())
    manifest.pop("dependencies", None)  # LeviLamina is not in the mod registry; see launcher/Install.h
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print("Built " + str(dll))
    print(f"Requires Minecraft {args.game} and LeviLamina Client {lock['loaderVersion']}. Runtime gameplay testing is separate.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", default=DEFAULT_GAME, help="game version to build for (see prepare_client_sdk.py --list)")
    parser.add_argument("--sdk-root", type=Path, default=None)
    parser.add_argument("--msvc-root", type=Path, help="xwin splat root on Linux; omit in a VS developer prompt")
    parser.add_argument("--standalone", action="store_true",
                        help="build the DLL that runs without LeviLamina (client/Standalone.cpp), into build/client*-standalone")
    parser.add_argument("--compiler", default="clang-cl")
    parser.add_argument("--linker", default="lld-link")
    parser.add_argument("--readobj", default="llvm-readobj")
    parser.add_argument("--dlltool", default="llvm-dlltool")
    build(parser.parse_args())
