// Home Screen's pictures whichever pack the game reads them from (HomePictures.h): what is ours, and what is given for it.
#include "../HomePictures.h"
#include <cassert>
#include <iostream>

namespace fs = std::filesystem;

int main()
{
    // Our pictures with their stretching files, the logo, and the background's six.
    for (const char* name : {HomeLook::kPlay, HomeLook::kPlayHover, HomeLook::kButton, HomeLook::kButtonHover}) {
        const std::string n = name;
        assert(HomePictures::File("textures/ui/" + n + ".png") == n + ".png" && HomePictures::File("textures/ui/" + n + ".json") == n + ".json");
        assert(HomePictures::File("textures/ui/" + n).empty() && HomePictures::File("textures/ui/" + n + ".tga").empty() && HomePictures::File("textures/ui/x" + n + ".png").empty());
    }
    const std::string mark = std::string(HomeLook::kMark) + ".png";
    assert(HomePictures::File("textures/ui/" + mark) == mark && HomePictures::File("textures\\ui\\" + mark) == mark);
    assert(HomePictures::File("textures/ui/panorama_0.png") == "panorama_0.png" && HomePictures::File("textures/ui/panorama_5.png") == "panorama_5.png");
    for (const char* other : {"", "textures/ui/", "textures/ui/panorama_6.png", "textures/ui/panorama_overlay.png", "textures/ui/panorama_0.json", "textures/ui/heart.png",
                              "textures/ui/../ui/panorama_0.png", "ui/start_screen.json", "textures/blocks/stone.png", "panorama_0.png"})
        assert(HomePictures::File(other).empty());

    const fs::path local = fs::temp_directory_path() / "originx_home_pictures_test";
    fs::remove_all(local);
    const std::string play = "textures/ui/" + std::string(HomeLook::kPlay);
    assert(HomePictures::Give(local, play + ".png", "game").empty());   // no pack made yet
    LitePack::Options o = LitePack::NothingOn();
    o.homeScreen = true; o.homeMark = "logo"; o.homeSkyId = "forest";
    for (auto& sky : o.homeSky) sky = "blurred";
    const fs::path made = EarlyPack::MadePack(local);
    assert(LitePack::Write(made, o) && EarlyPack::Wanted(local));
    // Read from another pack (the game's own, or one below ours): ours is given instead.
    assert(HomePictures::Give(local, play + ".png", "game").rfind("\x89PNG", 0) == 0 && HomePictures::Give(local, play + ".json", "game") == HomeLook::Slices());
    assert(HomePictures::Give(local, "textures/ui/" + mark, "game") == "logo" && HomePictures::Give(local, "textures/ui/panorama_3.png", "game") == "blurred");
    // Read from our own pack: nothing to do. Other files: not ours.
    assert(HomePictures::Give(local, "textures/ui/" + mark, "logo").empty() && HomePictures::Give(local, "textures/ui/heart.png", "game").empty());
    // A background that is left to the game stays the game's.
    o.homeSkyId.clear();
    assert(LitePack::Write(made, o) && HomePictures::Give(local, "textures/ui/panorama_3.png", "game").empty() && !HomePictures::Give(local, "textures/ui/" + mark, "game").empty());
    // Home Screen off: the game's own, everywhere.
    assert(LitePack::Write(made, LitePack::NothingOn()) && HomePictures::Give(local, play + ".png", "game").empty() && HomePictures::Give(local, "textures/ui/" + mark, "game").empty());
    fs::remove_all(local);
    std::cout << "home_pictures ok\n";
}
