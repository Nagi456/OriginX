// A game started with OriginX reads a pack list of its own (GameList.h): OriginX's packs are never in the list that every
// client reads, so another client cannot show OriginX's screens, whenever it starts and however OriginX's game ended.
#include "EarlyPack.h"
#include "GameList.h"
#include <cassert>
#include <iostream>
#include <thread>
namespace fs = std::filesystem;

static void Put(const fs::path& file, const std::string& text)
{
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}
static std::string Entry(const std::string& id) { return "{\"pack_id\":\"" + id + "\",\"subpack\":\"six\",\"version\":[1,2,3]}"; }
static const std::string first = "aaaaaaaa-0000-4000-8000-000000000001", second = "bbbbbbbb-0000-4000-8000-000000000002";
static std::string Ids(const fs::path& file)   // L = OriginX Lite, m = Marks, 1 and 2 = the player's
{
    std::string out;
    for (const auto& e : TexturePacks::ParseEntries(TexturePacks::ReadFile(file)))
        out += e.uuid == LitePack::kPackUuid ? 'L' : e.uuid == MarksPack::Uuid ? 'm' : e.uuid == first ? '1' : e.uuid == second ? '2' : '?';
    return out;
}
static void Later(const fs::path& file) { fs::last_write_time(file, fs::last_write_time(file) + std::chrono::seconds(2)); }   // a write the clock can tell apart

int main()
{
    const fs::path base = fs::temp_directory_path() / "originx_game_list";
    fs::remove_all(base);
    const fs::path local = base / "Local", root = base / "Users" / "1" / "games" / "com.mojang", players = root / "minecraftpe" / "global_resource_packs.json";
    const std::string mine = "[" + Entry(first) + "," + Entry(second) + "]";
    Put(root / "minecraftpe" / "options.txt", "a:1\n");
    Put(players, mine);
    const auto alive = [](uint32_t pid) { return pid == 77 || pid == 88; };

    // Beside the players' list, one for each game.
    const fs::path own = GameList::Own(players, 77);
    assert(own.parent_path() == players.parent_path() && own != players && own != GameList::Own(players, 88));

    {   // made from the player's list; what an older OriginX left in that one goes
        Put(players, "[" + Entry(LitePack::kPackUuid) + "," + Entry(first) + "," + Entry(MarksPack::Uuid) + "," + Entry(second) + "]");
        Put(GameList::Own(players, 5), "[]");     // of a game that is long gone
        Put(GameList::Own(players, 88), "[]");    // of one that runs
        Put(own, "[]");                           // of an earlier game with the same number
        Put(players.parent_path() / "originx_packs_mine.json", "x");   // not one of ours
        assert(GameList::Begin(players, 77, alive));
        assert(Ids(own) == "12" && Ids(players) == "12");
        assert(!fs::exists(GameList::Own(players, 5)) && fs::exists(GameList::Own(players, 88)) && fs::exists(players.parent_path() / "originx_packs_mine.json"));
        assert(TexturePacks::ReadFile(players).find("\"subpack\":\"six\"") != std::string::npos);
        // Nothing of ours in it: the player's file is not written.
        const auto at = fs::last_write_time(players);
        Later(players);
        assert(GameList::Begin(players, 77, alive) && fs::last_write_time(players) != at && Ids(players) == "12");
    }
    {   // no list yet (a new player), and a folder that is not there
        const fs::path fresh = base / "Users" / "3" / "games" / "com.mojang" / "minecraftpe" / "global_resource_packs.json";
        assert(!GameList::Begin(fresh, 77, alive) && !fs::exists(fresh.parent_path()));
        fs::create_directories(fresh.parent_path());
        assert(GameList::Begin(fresh, 77, alive) && !fs::exists(fresh) && Ids(GameList::Own(fresh, 77)).empty());
    }
    {   // the first title screen: OriginX's pack is in the game's own list, the player's stays as it is
        LitePack::Options o;
        o.homeScreen = true;
        assert(LitePack::Write(LitePack::GeneratedPackRoot(local) / "OriginX_Lite", o));
        assert(MyClientGameFolder::Write(MyClientGameFolder::NoteFile(local), players.string()));
        Put(players, mine);
        const auto placed = EarlyPack::Place(local, {root}, 77, alive);
        assert(placed.placed && Ids(own) == "L12" && TexturePacks::ReadFile(players) == mine);
        assert(placed.held.file == own && placed.held.Still(local));
        // The HUD finds the game's list, and writes there.
        TexturePacks::State state = TexturePacks::Scan({root});
        assert(!GameList::Use(state, 88 + 1) && state.globalFile == players && state.playersFile.empty());   // a game without one
        assert(GameList::Use(state, 77) && state.globalFile == own && state.playersFile == players && state.stack.size() == 3);
        assert(!GameList::Use(state, 77));   // used already
        std::string error;
        assert(TexturePacks::WriteStack(state, MarksPack::WithEntry(state.stack, true), error) && Ids(own).size() == 4 && TexturePacks::ReadFile(players) == mine);
        for (const auto& e : fs::directory_iterator(players.parent_path())) assert(e.path().filename().string() != own.filename().string() + ".myclient-backup");   // only the player's list has a first state to keep
        // Without a list of its own (the game's function was not found) everything is as before.
        assert(EarlyPack::Place(local, {root}).placed && Ids(players) == "L12");
        Put(players, mine);
    }
    {   // what the player changes in the game's settings reaches their list, without OriginX's packs
        GameList::Follow follow;
        assert(!follow.Tick(own, players));
        Put(own, "[" + Entry(LitePack::kPackUuid) + "," + Entry(second) + "]"); Later(own);
        assert(follow.Tick(own, players) && Ids(players) == "2");
        assert(!follow.Tick(own, players));
        // OriginX's own packs come and go: nothing the player chose, so a change another client made meanwhile stays.
        Put(players, mine);
        Put(own, "[" + Entry(MarksPack::Uuid) + "," + Entry(LitePack::kPackUuid) + "," + Entry(second) + "]"); Later(own); Later(own);
        assert(!follow.Tick(own, players) && TexturePacks::ReadFile(players) == mine);
        // Half a file (the game is writing it) is not taken for a choice.
        Put(own, "[" + Entry(first)); Later(own); Later(own); Later(own);
        assert(!follow.Tick(own, players) && TexturePacks::ReadFile(players) == mine);
        Put(own, "[" + Entry(first) + "]\n"); Later(own); Later(own); Later(own); Later(own);
        assert(follow.Tick(own, players) && Ids(players) == "1");
        // All packs off is a choice too.
        Put(own, "[]"); for (int i = 0; i < 5; ++i) Later(own);
        assert(follow.Tick(own, players) && Ids(players).empty());
        fs::remove(own);
        assert(!follow.Tick(own, players));
    }
    fs::remove_all(base);
    std::cout << "game_list: all passed\n";
}
