#include "../client/OptionsSync.h"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
using namespace MyClientOptionsSync;
int main() {
    assert(IsKeyLine("keyboard_type_0_key.attack:-99"));
    assert(IsKeyLine("ctrl_sensitivity2_mouse:0.5"));
    assert(!IsKeyLine("gfx_viewdistance:128"));
    assert(!IsKeyLine("keyboard_type_0_key.attack"));
    int n = 0;
    const std::string src = "gfx_viewdistance:64\nkeyboard_type_0_key.jump:32\nctrl_sensitivity2_mouse:0.9\n";
    const std::string dst = "gfx_viewdistance:128\r\nkeyboard_type_0_key.jump:65\r\n";
    const std::string out = Merge(src, dst, n);
    assert(n == 2);
    assert(out == "gfx_viewdistance:128\r\nkeyboard_type_0_key.jump:32\r\nctrl_sensitivity2_mouse:0.9\r\n");
    assert(Merge(src, out, n) == out && n == 0);
    assert(Merge("gfx_x:1\n", dst, n) == dst && n == 0);
    // The files: the key lines go from the newest options.txt into the other accounts', and the newest stays the newest
    // (the HUD, and the next start, take the newest for the folder the game uses).
    namespace fs = std::filesystem;
    const fs::path users = fs::temp_directory_path() / "myclient_options_sync" / "Users";
    fs::remove_all(users.parent_path());
    const auto file = [&](const char* id) { return users / id / "games" / "com.mojang" / "minecraftpe" / "options.txt"; };
    const auto read = [](const fs::path& f) { std::ifstream in(f, std::ios::binary); std::ostringstream ss; ss << in.rdbuf(); return ss.str(); };
    const auto now = fs::file_time_type::clock::now();
    int hours = 1;
    for (const char* id : {"111", "222", "333"}) {
        fs::create_directories(file(id).parent_path());
        std::ofstream(file(id), std::ios::binary) << (std::string(id) == "111" ? src : dst);
        fs::last_write_time(file(id), now - std::chrono::hours(hours++));
    }
    fs::create_directories(users / "Shared");
    const auto before = fs::last_write_time(file("222"));
    const Result first = SyncFolders(users);
    assert(first.folders == 3 && first.keys == 2 && first.files == 2 && first.lines == 4 && first.newest == "111");
    assert(read(file("222")) == out && read(file("333")) == out && read(file("111")) == src);
    assert(read(file("222").replace_filename("options.txt.keys-backup")) == dst);
    assert(fs::last_write_time(file("222")) == before && fs::last_write_time(file("222")) < fs::last_write_time(file("111")));
    const Result again = SyncFolders(users);
    assert(again.newest == "111" && again.files == 0 && again.lines == 0);
    fs::remove_all(users.parent_path());
    assert(SyncFolders(users).folders == 0);
    return 0;
}
