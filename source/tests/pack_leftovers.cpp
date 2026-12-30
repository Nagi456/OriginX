// OriginX's packs leave the game's list when the HUD, which takes them out as the game closes, is gone before the game
// (PackLeftovers.h): the PC shut down with the game open, or OriginX closed by force.
#include "PackLeftovers.h"
#include "EarlyPack.h"
#include <cassert>
#include <iostream>
namespace fs = std::filesystem;

static void Put(const fs::path& file, const std::string& text)
{
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}
static std::string Entry(const std::string& id) { return "{\"pack_id\":\"" + id + "\",\"subpack\":\"six\",\"version\":[1,2,3]}"; }

static void watch()
{
    using Leftovers::HudWatch;
    // The HUD comes up some seconds after the game and stays: never gone.
    HudWatch a(0);
    for (uint64_t t = 0; t < 600000; t += 1000) assert(!a.Gone(t >= 8000, t));
    // Seen, then gone: after a short wait (a restart of the HUD is not "gone"), and for as long as it stays away.
    HudWatch b(0);
    assert(!b.Gone(true, 10000));
    assert(!b.Gone(false, 11000) && !b.Gone(false, 13000));
    assert(b.Gone(false, 14000) && b.Gone(false, 60000));
    assert(!b.Gone(true, 61000) && !b.Gone(false, 62000) && b.Gone(false, 65000));
    // It never came (blocked, crashed at its start): the game had two minutes.
    HudWatch c(5000);
    assert(!c.Gone(false, 5000) && !c.Gone(false, 124000));
    assert(c.Gone(false, 125000));
}

static void list()
{
    const fs::path base = fs::temp_directory_path() / "originx_pack_leftovers";
    fs::remove_all(base);
    const fs::path local = base / "Local", users = base / "Users";
    const fs::path mine = users / "1" / "games" / "com.mojang", other = users / "2" / "games" / "com.mojang";
    const fs::path file = mine / "minecraftpe" / "global_resource_packs.json", otherFile = other / "minecraftpe" / "global_resource_packs.json";
    const std::string own = "aaaaaaaa-0000-4000-8000-000000000001", second = "bbbbbbbb-0000-4000-8000-000000000002";
    const std::string all = "[" + Entry(LitePack::kPackUuid) + "," + Entry(MarksPack::Uuid) + "," + Entry(FloatPack::Uuid) + "," + Entry(JavaChatPack::Uuid) + "," +
                            Entry(HomeBrandPack::Uuid) + "," + Entry(own) + "," + Entry(second) + "]";
    for (const auto& root : {mine, other}) Put(root / "minecraftpe" / "options.txt", "a:1\n");
    Put(file, all);
    Put(otherFile, all);

    // The game has not said which folder it uses: nothing is touched.
    assert(!Leftovers::TakeOut(local) && TexturePacks::ReadFile(file) == all);

    assert(MyClientGameFolder::Write(MyClientGameFolder::NoteFile(local), file.string()));
    assert(Leftovers::TakeOut(local));
    const auto left = TexturePacks::ParseEntries(TexturePacks::ReadFile(file));
    assert(left.size() == 2 && left[0].uuid == own && left[1].uuid == second);   // the player's own packs, in their order
    assert(left[0].json.find("\"subpack\":\"six\"") != std::string::npos);     // and as chosen
    assert(TexturePacks::ReadFile(otherFile) == all);                            // another account's list is not ours to change

    // Nothing of ours in it: the file is not written again.
    const std::string before = TexturePacks::ReadFile(file);
    const auto at = fs::last_write_time(file);
    assert(!Leftovers::TakeOut(local) && TexturePacks::ReadFile(file) == before && fs::last_write_time(file) == at);

    // The next start with OriginX puts the pack back.
    LitePack::Options o;
    o.homeScreen = true;
    assert(LitePack::Write(LitePack::GeneratedPackRoot(local) / "OriginX_Lite", o));
    assert(EarlyPack::Place(local, {mine, other}).placed);
    assert(TexturePacks::ParseEntries(TexturePacks::ReadFile(file)).size() == 3);
    assert(Leftovers::TakeOut(local) && TexturePacks::ParseEntries(TexturePacks::ReadFile(file)).size() == 2);
    fs::remove_all(base);
}

int main()
{
    watch();
    list();
    std::cout << "pack_leftovers: all passed\n";
}
