// sigs (client/GameSigs.h, generated from tools/sigs.json): the tables are complete and the pattern work is right.
#include "../client/GameSigs.h"
#include "../client/GameRva.h"
#include <cassert>
#include <cstdio>
#include <cstring>

int main()
{
    using namespace GameSigs;
    const int b45 = FindBuild(0x6A8378BAu, 0x12888000u);
    assert(b45 >= 0 && FindBuild(0x6A8378BAu, 0x12889000u) == -1);
    size_t entries45 = 0, fatal45 = 0;
    for (const Sig& s : kSigs) {
        const At* at = AtFor(s.index, b45);
        entries45 += at != nullptr;
        if (s.fatal) { assert(at); ++fatal45; }
        if (std::strcmp(s.name, "?$onLevelExit@ClientInstance@@QEAAXXZ") == 0)
            assert(at && at->rva == 0xD54BE0u);
        if (std::strcmp(s.name, "AtlasReloadedHook") == 0) assert(!at); // insufficient evidence stays unavailable
    }
    assert(entries45 == 109 && fatal45 == 3);   // Includes OutlineDrawHook and the hooks findsig placed on 26.45 (Closet, name tags, shulker, replay, ...).
    assert(SameGameVersion("1.26.45.1", "1.26.45"));
    const int b62 = FindBuild(0x6AEA437Eu, 0x1383D000u);
    assert(b62 >= 0 && FindBuild(0x6AEA437Eu, 0x1383E000u) == -1);
    size_t entries62 = 0, fatal62 = 0;
    for (const Sig& s : kSigs) {
        const At* at = AtFor(s.index, b62);
        entries62 += at != nullptr;
        if (s.fatal) { assert(at); ++fatal62; }
        if (std::strcmp(s.name, "PlayerUpdateSkinHook") == 0)
            assert(at && Newest(s.index) != at);   // 26.70.3 is newer
        if (std::strcmp(s.name, "TessColorFloatHook") == 0 || std::strcmp(s.name, "LiveInGameHook") == 0)
            assert(at); // confirmed by hand: callers / vtable slot (2026-11-23)
    }
    assert(entries62 == 118 && fatal62 == 3);
    // 26.70.3 (2026-12-09): the fatal ones, and what findsig and a second hand-checked evidence placed.
    const int b70 = FindBuild(0x6AFF85C6u, 0x149C6000u);
    assert(b70 >= 0);
    size_t entries70 = 0, fatal70 = 0;
    for (const Sig& s : kSigs) {
        const At* at = AtFor(s.index, b70);
        entries70 += at != nullptr;
        if (s.fatal) { assert(at); ++fatal70; }
        if (std::strcmp(s.name, "NameTagHook") == 0) assert(at && at->rva == 0x1BDA600u);   // found by hand (2026-12-09)
        if (std::strcmp(s.name, "PlayerUpdateSkinHook") == 0) assert(at && Newest(s.index) != at);   // 26.71.1 is newer
        // 26.51.1's pattern of this one finds another function here (0x3672B0); this is entry 16 of the level renderer's table.
        if (std::strcmp(s.name, "SchemBlockEntities") == 0) assert(at && at->rva == 0x5CF22A0u);
    }
    assert(entries70 == 114 && fatal70 == 3);
    // 26.71.1 (2026-12-18): every 26.70.3 signature again (88 CONFIRMED by findsig, 4 with a hand-checked second evidence).
    const int b71 = FindBuild(0x6B1C57C1u, 0x149EE000u);
    assert(b71 >= 0 && b71 != b70);
    size_t entries71 = 0, fatal71 = 0;
    for (const Sig& s : kSigs) {
        const At* at = AtFor(s.index, b71);
        entries71 += at != nullptr;
        if (s.fatal) { assert(at); ++fatal71; }
        if (std::strcmp(s.name, "NameTagHook") == 0) assert(at && at->rva == 0x1BFF620u);   // 26.70.3 + 0x25020, like its neighbours
        if (std::strcmp(s.name, "PlayerUpdateSkinHook") == 0) assert(at && Newest(s.index) == at);
        assert((AtFor(s.index, b70) != nullptr) == (at != nullptr));   // the same set as 26.70.3
    }
    assert(entries71 == 114 && fatal71 == 3);
    assert(kBuildCount >= 2 && kSigCount >= 80);
    const int b51 = FindBuild(0x6AA482FDu, 0x12C0C000u), b60 = FindBuild(0x6AD79EE4u, 0x13846000u);
    assert(b51 >= 0 && b60 >= 0 && b51 != b60 && FindBuild(0x6AA482FDu, 1) == -1 && FindBuild(0, 0) == -1);
    // every build of sigs.json is a build of the address table, and the other way round
    for (const Build& b : kBuilds) assert(GameRva::FindExe(b.timestamp, b.imageSize) == b.index && GameRva::FindExe(b.timestamp, b.imageSizeEdited) == b.index);
    assert(FindBuild(0x6AA482FDu, 0x12C01000u) == b51 && FindBuild(0x6AD79EE4u, 0x1383B000u) == b60);   // standalone: the exe as shipped
    size_t fatal = 0;
    for (const Sig& s : kSigs)
    {
        assert(s.name && *s.name && s.purpose && *s.purpose && s.breaks && *s.breaks && s.lastUpdated && *s.lastUpdated);
        fatal += s.fatal;
        bool any = false;
        for (const Build& b : kBuilds)
            if (const At* at = AtFor(s.index, b.index))
            {
                any = true;
                std::vector<int> p;
                assert(ParsePattern(at->pattern, p) && p.size() >= 3);
                // the address table has this signature at the same RVA for that build
                bool inTable = false;
                for (const GameRva::Row& row : GameRva::kRows)
                    if (row.exe == b.index && std::strcmp(row.label, s.name) == 0) { inTable = row.rva == at->rva; }
                assert(inTable);
            }
        assert(any && Newest(s.index));
    }
    assert(fatal >= 3);   // the frame, the world tick and the world exit: without them MyClient cannot run
    uint32_t value = 0;
    assert(OffsetFor("MinecraftGame.ResourcePackListener", b51, value) && value == 0xC0);
    assert(OffsetFor("MinecraftGame.ResourcePackListener", b60, value) && value == 0xB8);
    assert(OffsetFor("MinecraftGame.ResourcePackListener", b62, value) && value == 0xB8);
    assert(!OffsetFor("MinecraftGame.ResourcePackListener", b45, value)); // not inferred from another version
    assert(!OffsetFor("MinecraftGame.ResourcePackListener", -1, value) && !OffsetFor("nothing", b51, value));

    // patterns
    std::vector<int> p;
    assert(ParsePattern("48 8B ?? 05", p) && p == (std::vector<int>{0x48, 0x8B, -1, 0x05}));
    assert(ParsePattern("e8 ? ? ? ? c3", p) && p.size() == 6 && p[1] == -1);
    assert(!ParsePattern("48 8G", p) && p.empty());
    assert(!ParsePattern("488B", p) && !ParsePattern("", p) && !ParsePattern(nullptr, p));
    const uint8_t code[] = {0x90, 0x48, 0x8B, 0x11, 0x05, 0x90, 0x48, 0x8B, 0x22, 0x05, 0x48, 0x8B, 0x33, 0x06};
    ParsePattern("48 8B ?? 05", p);
    assert(MatchAt(code + 1, sizeof code - 1, p) && !MatchAt(code + 10, 4, p) && !MatchAt(code + 11, 3, p));
    auto hits = Scan(code, sizeof code, p, 4);
    assert((hits == std::vector<size_t>{1, 6}));
    assert(Scan(code, sizeof code, p, 1).size() == 1);
    ParsePattern("48 8B ?? 06", p);
    assert((Scan(code, sizeof code, p) == std::vector<size_t>{10}));
    ParsePattern("?? ?? 8B 33 06", p);
    assert((Scan(code, sizeof code, p) == std::vector<size_t>{9}));
    ParsePattern("8B 33 06 00", p);   // runs past the end
    assert(Scan(code, sizeof code, p).empty());
    {   // hooked by another module first: the 5-byte jump is not compared, the rest must match
        ParsePattern("48 89 5C 24 08 57 48 83 EC 20 48 8B", p);
        uint8_t fn[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B};
        bool hooked = true;
        assert(MatchAtMaybeHooked(fn, sizeof fn, p, hooked) && !hooked);
        fn[0] = 0xE9; fn[1] = 0x11; fn[2] = 0x22; fn[3] = 0x33; fn[4] = 0x44;
        assert(MatchAtMaybeHooked(fn, sizeof fn, p, hooked) && hooked);
        fn[7] = 0x00;
        assert(!MatchAtMaybeHooked(fn, sizeof fn, p, hooked) && !hooked);
        fn[7] = 0x83; fn[0] = 0xCC;
        assert(!MatchAtMaybeHooked(fn, sizeof fn, p, hooked));
    }
    assert(SameGameVersion("1.26.51.1", "1.26.51") && SameGameVersion("1.26.51", "1.26.51"));
    assert(!SameGameVersion("1.26.510.0", "1.26.51") && !SameGameVersion("1.26.60.5", "1.26.51"));
    assert(!SameGameVersion("1.26.5", "1.26.51") && !SameGameVersion("1.26.51.1", "") && !SameGameVersion(nullptr, "1.26.51"));
    const std::string line = ReportLine("NG", kSigs[0], "rva 0x10", "48 8B");
    assert(line.rfind("NG\t", 0) == 0 && line.find(kSigs[0].name) != std::string::npos);
    std::printf("game_sigs ok (%zu signatures, %zu fatal, %zu builds)\n", kSigCount, fatal, kBuildCount);
    return 0;
}
