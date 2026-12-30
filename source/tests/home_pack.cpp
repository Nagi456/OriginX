// Home Screen in the client pack: written and taken out by the HUD (LitePack.h), and put in place by the DLL before the
// game reads its packs (EarlyPack.h), so that the first title screen is already ours.
#include "../EarlyPack.h"
#include <cassert>
#include <chrono>
#include <iostream>
#include <iterator>

namespace fs = std::filesystem;
static std::string Read(const fs::path& p) { return TexturePacks::ReadFile(p); }

static LitePack::Options Home(const std::string& skyId)
{
    LitePack::Options o = LitePack::NothingOn();
    o.homeScreen = true;
    o.homeMark = "mark-bytes";
    o.homeSkyId = skyId;
    if (!skyId.empty()) for (size_t i = 0; i < 6; ++i) o.homeSky[i] = skyId + std::to_string(i);
    return o;
}

int main()
{
    const fs::path base = fs::temp_directory_path() / "originx_home_pack_test";
    fs::remove_all(base);
    const fs::path local = base / "local", made = LitePack::GeneratedPackRoot(local) / "OriginX_Lite";
    const fs::path ui = made / "textures/ui", art = ui;
    const std::string play_ = std::string(HomeLook::kPlay) + ".png", mark_ = std::string(HomeLook::kMark) + ".png";

    // Written: the screen, its pictures with their stretching, the logo, and the blurred background.
    assert(LitePack::Write(made, Home("forest")));
    assert(Read(made / "ui/start_screen.json") == HomeLook::Json(false));   // pictures without the dark in them: the screen paints it
    {
        const fs::path dark = made.parent_path() / "dark_check";
        assert(LitePack::Write(dark, Home("v3-forest")) && Read(dark / "ui/start_screen.json") == HomeLook::Json(true));
        fs::remove_all(dark);
    }
    for (const auto& [name, p] : HomeLook::Pictures()) {
        assert(Read(art / (std::string(name) + ".png")).rfind("\x89PNG", 0) == 0);
        assert(Read(art / (std::string(name) + ".json")) == HomeLook::Slices());
    }
    assert(Read(art / play_).rfind("\x89PNG", 0) == 0 && Read(art / mark_) == "mark-bytes");
    for (int i = 0; i < 6; ++i) assert(Read(ui / ("panorama_" + std::to_string(i) + ".png")) == "forest" + std::to_string(i));
    // The version follows the background, or the game would keep the old one.
    const int none = LitePack::ContentVersion(LitePack::NothingOn());
    assert(LitePack::ContentVersion(Home("forest")) != none && LitePack::ContentVersion(Home("forest")) != LitePack::ContentVersion(Home("desert")));
    // Another pack's background replaces it; one that could not be read leaves the game's own, never the last pack's.
    assert(LitePack::Write(made, Home("desert")) && Read(ui / "panorama_5.png") == "desert5");
    assert(LitePack::Write(made, Home("")) && !fs::exists(ui / "panorama_0.png") && fs::exists(made / "ui/start_screen.json"));
    // The game may be reading the files at this moment, and a picture it cannot read is drawn pink. The same content again:
    // not one file is touched. Other content: whoever has the old file open still reads all of it.
    {
        LitePack::Options o = Home("forest");
        o.noCrit = true; o.critParticles = {"minecraft:critical_hit_emitter"};
        assert(LitePack::Write(made, o));
        const auto old = fs::file_time_type::clock::now() - std::chrono::hours(2);
        std::vector<fs::path> files;
        for (const auto& e : fs::recursive_directory_iterator(made)) if (e.is_regular_file()) files.push_back(e.path());
        assert(files.size() == 18);
        for (const auto& f : files) fs::last_write_time(f, old);
        assert(LitePack::Write(made, o));
        for (const auto& f : files) assert(fs::last_write_time(f) == old);
        std::ifstream reading(ui / "panorama_2.png", std::ios::binary);
        assert(reading.peek() == 'f' && reading.seekg(0));
        std::ifstream second(ui / "panorama_4.png", std::ios::binary);   // opened, nothing read yet
        assert(LitePack::Write(made, Home("desert")));
        assert(std::string(std::istreambuf_iterator<char>(second), {}) == "forest4");
        assert(Read(ui / "panorama_4.png") == "desert4" && !fs::exists(made / "particles/myclient_minecraft_critical_hit_emitter.json"));
        for (const auto& e : fs::recursive_directory_iterator(made)) assert(e.path().extension() != ".tmp");
    }
    // Off: the screen and the background are gone. The screen's own pictures stay: a game in a world still has the old
    // screen until it can read its packs again, and shows it on the way back to the title.
    assert(LitePack::Write(made, Home("forest")) && LitePack::Write(made, LitePack::NothingOn()));
    assert(!fs::exists(made / "ui/start_screen.json") && fs::exists(art / play_) && !fs::exists(ui / "panorama_0.png"));

    // The pause screen in the same look (its own switch on Home Screen's page): written with its pictures, and only with Home Screen on.
    {
        LitePack::Options o = Home("forest");
        assert(!fs::exists(made / "ui/pause_screen.json"));
        o.pauseScreen = true;
        assert(LitePack::Write(made, o) && Read(made / "ui/pause_screen.json") == PauseLook::Json());
        for (const auto& [name, p] : PauseLook::Pictures()) assert(Read(made / "textures/ui/originx_home" / (std::string(name) + ".png")).rfind("\x89PNG", 0) == 0);
        assert(LitePack::ContentVersion(o) != LitePack::ContentVersion(Home("forest")));
        o.homeScreen = false;
        assert(LitePack::ContentVersion(o) == none);
        assert(LitePack::Write(made, o) && !fs::exists(made / "ui/pause_screen.json") && fs::exists(made / "textures/ui/originx_home/pause_cup.png"));
    }

    // Before the game starts. Two accounts; the game last said it uses the second one, whose pack list has two packs.
    const fs::path users = base / "Minecraft Bedrock/Users", one = users / "1/games/com.mojang", two = users / "2/games/com.mojang", shared = users / "Shared/games/com.mojang";
    const std::string list = "[{\"pack_id\":\"aaaaaaaa-0000-4000-8000-000000000001\",\"subpack\":\"six\",\"version\":[1,2,3]},"
                             "{\"pack_id\":\"aaaaaaaa-0000-4000-8000-000000000002\",\"version\":[1,0,0]}]";
    for (const auto& root : {one, two}) {
        assert(LitePack::WriteFile(root / "minecraftpe/options.txt", "x:1"));
        assert(LitePack::WriteFile(root / "minecraftpe/global_resource_packs.json", list));
    }
    fs::create_directories(shared / "resource_packs");
    const std::vector<fs::path> roots{one, two, shared};
    const fs::path file = two / "minecraftpe/global_resource_packs.json";
    const auto note = MyClientGameFolder::NoteFile(local);

    // Off: nothing is touched.
    assert(MyClientGameFolder::Write(note, file.string()));
    auto r = EarlyPack::Place(local, roots);
    assert(!r.wanted && !r.placed && Read(file) == list && !fs::exists(two / "resource_packs"));
    assert(!EarlyPack::Wanted(local) && !EarlyPack::Wanted({}));

    // On, but the game never said which folder it uses: hands off.
    assert(LitePack::Write(made, Home("forest")));
    fs::remove(note);
    assert(EarlyPack::Wanted(local));   // the PLAY page asks this each time it opens (PlayPage.cpp)
    r = EarlyPack::Place(local, roots);
    assert(r.wanted && !r.placed && Read(file) == list && Read(one / "minecraftpe/global_resource_packs.json") == list);

    // On: the pack is copied next to the list and into Shared, and stands above the player's packs, which keep their order.
    assert(MyClientGameFolder::Write(note, file.string()));
    assert(LitePack::WriteFile(two / "resource_packs/OriginX_Lite/ui/old.json", "left over"));
    r = EarlyPack::Place(local, roots);
    assert(r.wanted && r.placed && r.error.empty());
    for (const auto& root : {two, shared}) {
        const fs::path copy = root / "resource_packs/OriginX_Lite";
        assert(Read(copy / "ui/start_screen.json") == HomeLook::Json(false) && Read(copy / "manifest.json") == Read(made / "manifest.json"));
        assert(Read(copy / "textures/ui/panorama_3.png") == "forest3" && !fs::exists(copy / "ui/old.json"));
    }
    auto stack = TexturePacks::ParseEntries(Read(file));
    assert(stack.size() == 3 && stack[0].uuid == LitePack::kPackUuid);
    assert(stack[1].json.find("\"subpack\":\"six\"") != std::string::npos && stack[2].uuid == "aaaaaaaa-0000-4000-8000-000000000002");
    assert(Read(one / "minecraftpe/global_resource_packs.json") == list);
    // Again (the HUD had no chance to take it out): still one entry.
    assert(EarlyPack::Place(local, roots).placed);
    stack = TexturePacks::ParseEntries(Read(file));
    assert(stack.size() == 3 && stack[0].uuid == LitePack::kPackUuid);

    // With the marks: they are put in place too, so what the HUD writes at its start is the very same list, and the game has
    // nothing to read again (that reload took the player's doll off the title screen for seconds).
    assert(MarksPack::Write(local, true) && MarksPack::CommitRequest(local, true));
    r = EarlyPack::Place(local, roots);
    assert(r.placed && Read(two / "resource_packs/OriginX_Marks" / MarksPack::GlyphPath()) == MarksPack::Payload());
    assert(r.held.Still(local) && r.held.uuids == (std::vector<std::string>{LitePack::kPackUuid, MarksPack::Uuid}));
    TexturePacks::State hud = TexturePacks::Scan(roots, MyClientGameFolder::Read(note));
    std::vector<TexturePacks::Entry> own;
    for (const auto& e : hud.stack) if (e.uuid != LitePack::kPackUuid) own.push_back(e);
    TexturePacks::Pack ref;
    std::string error;
    const auto writeAsHud = [&](bool marks) {
        assert(TexturePacks::ParseManifest(Read(made / "manifest.json"), ref));
        assert(TexturePacks::WriteStack(hud, MarksPack::WithEntry(own, marks), error, &ref));
    };
    const auto before = fs::file_time_type::clock::now() - std::chrono::hours(1);
    fs::last_write_time(file, before);
    assert(LitePack::Write(made, Home("forest")));
    writeAsHud(true);
    assert(r.held.Still(local) && fs::last_write_time(file) == before);   // the same list is not even written
    // An update of OriginX with another look. The HUD of the version before made the pack; the DLL of this one makes it again
    // from the same settings before the game reads it. So this HUD then finds everything as it wants it: the author's log
    // (2026-12-28) had the HUD change the pack while the game was reading it, and the home screen's pictures went pink.
    {
        LitePack::Options o = Home("forest");
        o.clouds = false; o.pauseScreen = true; o.slotHighlight = true; o.noCrit = true; o.noShadows = true;
        o.critParticles = {"minecraft:critical_hit_emitter", "minecraft:crit_two"};
        o.potionParticles = {"minecraft:mobspell_emitter"};
        o.enchantedHit = "{\n  \"a\\b\": 1\r\n}";
        assert(LitePack::Write(made, o) && EarlyPack::Remember(local, o));
        const std::string now = Read(made / "manifest.json"), start = Read(made / "ui/start_screen.json"), play = Read(art / play_);
        // The same version again: not made again.
        r = EarlyPack::Place(local, roots);
        assert(r.placed && !r.renewed && Read(made / "manifest.json") == now);
        // As the version before left it: other numbers, another screen, a picture less, one that is gone since.
        const auto asBefore = [&] {
            assert(LitePack::WriteFile(made / "manifest.json", LitePack::Manifest(77)) && LitePack::WriteFile(made / "ui/start_screen.json", "old look"));
            fs::remove(art / play_);
            assert(LitePack::WriteFile(EarlyPack::OptionsFile(local), EarlyPack::Text(o, LitePack::Manifest(77))));
        };
        asBefore();
        // Up to test382 the pictures had names of their own: the logo, which only the HUD can make, is taken from there.
        fs::create_directories(ui / "originx_home");
        fs::rename(art / mark_, ui / "originx_home/mark.png");
        r = EarlyPack::Place(local, roots);
        assert(r.placed && r.renewed && r.error.empty() && Read(art / mark_) == "mark-bytes");
        // From test383 to test387 it was called greenCorner.
        asBefore();
        fs::remove_all(ui / "originx_home");
        fs::rename(art / mark_, ui / "greenCorner.png");
        r = EarlyPack::Place(local, roots);
        assert(r.placed && r.renewed && r.error.empty());
        for (const auto& folder : {made, two / "resource_packs/OriginX_Lite", shared / "resource_packs/OriginX_Lite"}) {
            assert(Read(folder / "manifest.json") == now && Read(folder / "ui/start_screen.json") == start);
            assert(Read(folder / "textures/ui" / play_) == play && Read(folder / "textures/ui" / mark_) == "mark-bytes");
            assert(Read(folder / "textures/ui/panorama_4.png") == "forest4" && fs::exists(folder / "ui/pause_screen.json") && fs::exists(folder / "ui/ui_common.json"));
            assert(fs::exists(folder / "particles/myclient_minecraft_crit_two.json") && fs::exists(folder / "textures/misc/shadow.png"));
            assert(Read(folder / "particles" / LitePack::ParticleFileName(LitePack::kEnchantedHitId)) == o.enchantedHit);
        }
        for (const auto& e : fs::directory_iterator(LitePack::GeneratedPackRoot(local))) assert(e.is_directory());   // the game reads that folder: packs only
        // The HUD's own write at its start then changes nothing at all.
        const auto old = fs::file_time_type::clock::now() - std::chrono::hours(3);
        fs::last_write_time(made / "manifest.json", old); fs::last_write_time(file, old);
        assert(LitePack::Write(made, o) && EarlyPack::Remember(local, o));
        writeAsHud(true);
        assert(r.held.Still(local) && fs::last_write_time(made / "manifest.json") == old && fs::last_write_time(file) == old);
        // Settings that do not belong to the made pack (an older OriginX wrote it since), broken or absent: placed as it is.
        const auto asItIs = [&] { r = EarlyPack::Place(local, roots); return r.placed && !r.renewed && Read(two / "resource_packs/OriginX_Lite/ui/start_screen.json") == "old look"; };
        asBefore(); assert(LitePack::WriteFile(made / "manifest.json", LitePack::Manifest(78)) && asItIs());
        asBefore(); assert(LitePack::WriteFile(EarlyPack::OptionsFile(local), "nonsense\n\nx") && asItIs());
        asBefore(); fs::remove(EarlyPack::OptionsFile(local)); assert(asItIs());
        // The logo or a background picture cannot be read back: better the old look than one without them.
        asBefore(); fs::remove(ui / "panorama_2.png"); assert(asItIs());
        assert(LitePack::Write(made, Home("forest")) && EarlyPack::Remember(local, Home("forest")));
        r = EarlyPack::Place(local, roots);
        assert(r.placed && !r.renewed);
    }
    // Anything else, and the game has to read them: another background, another list, nothing placed.
    assert(LitePack::Write(made, Home("desert")) && !r.held.Still(local));
    writeAsHud(true);
    assert(!r.held.Still(local));
    assert(LitePack::Write(made, Home("forest")));
    writeAsHud(false);
    assert(!r.held.Still(local));
    writeAsHud(true);
    assert(r.held.Still(local) && !EarlyPack::Held().Still(local));
    {   // the game saves its list again in its own way of writing: still the same packs
        const std::string text = Read(file);
        std::string spaced;
        for (const char c : text) { spaced += c; if (c == ':' || c == ',' || c == '{' || c == '[') spaced += "\n   "; }
        assert(spaced != text && LitePack::WriteFile(file, spaced) && r.held.Still(local));
        std::string other = spaced;   // ...and another choice inside a pack is another list
        other.replace(other.find("\"six\""), 5, "\"few\"");
        assert(LitePack::WriteFile(file, other) && !r.held.Still(local));
        assert(LitePack::WriteFile(file, text) && r.held.Still(local));
    }
    {   // whoever is reading the list keeps the whole old one
        std::ifstream reading(file, std::ios::binary);
        const std::string whole = Read(file);
        writeAsHud(false);
        assert(std::string(std::istreambuf_iterator<char>(reading), {}) == whole && Read(file) != whole);
    }
    fs::remove_all(base);
    std::cout << "home_pack ok\n";
}
