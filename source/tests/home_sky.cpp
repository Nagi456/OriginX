// Home Screen: which panorama pictures the background is made from, and the finished background kept on disk.
#include "../HomeSky.h"
#include <cassert>
#include <iostream>

namespace fs = std::filesystem;

int main()
{
    const fs::path base = fs::temp_directory_path() / "originx_home_sky_test";
    fs::remove_all(base);
    const fs::path mine = base / "mine", other = base / "other", game = base / "game", kept = base / "kept";
    const auto put = [](const fs::path& pack, int i, const char* ext, const std::string& data) {
        assert(LitePack::WriteFile(pack / "textures/ui" / ("panorama_" + std::to_string(i) + ext), data));
    };
    for (int i = 0; i < 6; ++i) put(game, i, ".png", "20");
    put(mine, 0, ".png", "40"); put(other, 0, ".png", "60"); put(other, 1, ".jpg", "80");

    // The game's own packs: the newest version's first, "vanilla" itself last; its other packs are not for the title screen.
    const fs::path all = base / "resource_packs";
    for (const char* name : {"vanilla", "vanilla_1.9.0", "vanilla_1.26.50", "vanilla_1.26.0", "editor", "vanilla_vr"}) put(all / name, 0, ".png", "1");
    const auto own = HomeSky::GamePacks(all);
    assert(own.size() == 4 && own[0].filename() == "vanilla_1.26.50" && own[1].filename() == "vanilla_1.26.0" && own[2].filename() == "vanilla_1.9.0" && own[3].filename() == "vanilla");
    assert(HomeSky::GamePacks(base / "none").empty() && HomeSky::GamePacks({}).empty());

    // Picture by picture, the highest pack that has it, like the game; the game's own last.
    auto files = HomeSky::Find({mine, other, game});
    assert(files[0].parent_path() == mine / "textures/ui" && files[1].extension() == ".jpg" && files[2].parent_path() == game / "textures/ui");
    // The same pack has both: the game looks for .tga first (26.51: .tga .png .jpg .jpeg).
    put(other, 5, ".png", "1"); put(other, 5, ".tga", "2");
    assert(HomeSky::Find({mine, other, game})[5].extension() == ".tga");
    fs::remove(other / "textures/ui/panorama_5.png"); fs::remove(other / "textures/ui/panorama_5.tga");
    // The game's folder is not known yet: no answer unless the packs have all six.
    assert(HomeSky::Id(HomeSky::Find({mine, other})).empty());
    const std::string id = HomeSky::Id(files);
    {   // the same pictures in another folder (the DLL's copy of the game's own, ready some seconds after the title screen)
        // are the same background: the home screen was read again for them (author, 2027-01-01)
        HomeSky::Files moved;
        const fs::path there = fs::temp_directory_path() / "originx_home_sky_moved";
        fs::remove_all(there); fs::create_directories(there);
        for (size_t i = 0; i < files.size(); ++i) { moved[i] = there / files[i].filename(); fs::copy_file(files[i], moved[i]); }
        assert(HomeSky::Id(moved) == id);
        // another picture of the same size is another background
        const std::string one = TexturePacks::ReadFile(moved[2]);
        std::string changed = one; changed.back() = static_cast<char>(changed.back() ^ 1);
        LitePack::WriteFile(moved[2], changed);
        fs::last_write_time(moved[2], fs::last_write_time(moved[2]) + std::chrono::seconds(5));
        assert(HomeSky::Id(moved) != id);
        fs::remove_all(there);
    }
    assert(!id.empty() && HomeSky::Id(files) == id && HomeSky::Id(HomeSky::Find({other, game})) != id);
    put(mine, 0, ".png", "a changed picture");
    assert(HomeSky::Id(files) != id);
    put(mine, 0, ".png", "40");

    int decoded = 0;
    bool readable = true;
    const HomeSky::Decode decode = [&](const fs::path& file, HomeBackdrop::Face& out) {   // the file's text is its grey
        ++decoded;
        const std::string text = TexturePacks::ReadFile(file);
        if (text == "bad") return false;
        const uint32_t v = static_cast<uint32_t>(std::stoi(text));
        out.assign(static_cast<size_t>(HomeBackdrop::kWork) * HomeBackdrop::kWork, 0xFF000000u | v << 16 | v << 8 | v);
        return readable;
    };
    // Nothing kept and nothing known: no background.
    HomeSky::Sky sky = HomeSky::Get({mine, other}, kept, decode);
    assert(sky.id.empty() && sky.png[0].empty() && !decoded);
    // Made once, then taken from the disk while the same files are there, also by the next start.
    sky = HomeSky::Get({mine, other, game}, kept, decode);
    const std::string made = sky.id;
    assert(HomeLook::DarkSky(made));
    assert(!made.empty() && decoded == 6);
    for (const auto& png : sky.png) assert(png.rfind("\x89PNG", 0) == 0);
    const auto again = HomeSky::Get({mine, other, game}, kept, decode);
    assert(again.id == made && again.png == sky.png && decoded == 6);
    // test371: the DLL's copy of the game's pictures is not there yet (a new game version), or the game's folder is not
    // known at the start: a picture is missing, and the background from the last time stays.
    const auto waiting = HomeSky::Get({mine, other}, kept, decode);
    assert(waiting.id == made && waiting.png == sky.png && decoded == 6);
    // Another pack: made anew. Pictures that cannot be read at all: none, and the kept one is not shown for them.
    const auto second = HomeSky::Get({other, game}, kept, decode);
    assert(second.id != made && second.png != sky.png && decoded == 12);
    readable = false;
    assert(HomeSky::Get({mine, game}, kept, decode).id.empty());
    readable = true;
    // One picture a pack has cannot be read: the next pack's (here the game's) is used for it, not nothing at all.
    put(mine, 3, ".png", "bad");
    const auto patched = HomeSky::Get({mine, other, game}, base / "kept2", decode);
    assert(!patched.id.empty() && patched.png[3] == sky.png[3] && patched.id != made);
    fs::remove(mine / "textures/ui/panorama_3.png");
    // A damaged kept background is not used.
    readable = true;
    fs::remove(kept / "3.png");
    decoded = 0;
    assert(HomeSky::Get({other, game}, kept, decode).id == second.id && decoded == 6);

    // Pictures of any size are brought to the working size.
    const auto fit = HomeBackdrop::Fit(2, 2, {0xFFFF0000, 0xFFFF0000, 0xFFFF0000, 0xFFFF0000});
    assert(fit.size() == static_cast<size_t>(HomeBackdrop::kWork) * HomeBackdrop::kWork && fit.front() == 0xFFFF0000 && fit.back() == 0xFFFF0000);
    fs::remove_all(base);
    std::cout << "home_sky ok\n";
}
