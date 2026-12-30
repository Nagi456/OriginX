// Back to DirectX 12 before the game starts (client/Dx12Start.h): what other clients leave behind to force DirectX 11.
#include "../client/Dx12Start.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace MyClientDx12;
namespace fs = std::filesystem;

int main()
{
    // The saved graphics API goes back to the game's default (0); every other line and the line ends stay.
    int was = -1;
    assert(DefaultApi("gfx_vsync:0\r\ngraphics_api:1\r\nfov:70\r\n", was) == "gfx_vsync:0\r\ngraphics_api:0\r\nfov:70\r\n" && was == 1);
    assert(DefaultApi("graphics_api:3", was) == "graphics_api:0" && was == 3);
    for (const char* same : {"gfx_vsync:0\ngraphics_api:0\nfov:70\n", "gfx_vsync:0\n", "", "x_graphics_api:1\n", "graphics_api_x:1\n", "graphics_api:\n", "graphics_api:abc\n"})
        assert(DefaultApi(same, was) == same && was <= 0);
    assert(DefaultApi("graphics_api:0\n", was) == "graphics_api:0\n" && was == 0);
    assert(DefaultApi("fov:70\n", was) == "fov:70\n" && was == -1);

    const fs::path root = fs::temp_directory_path() / "myclient_dx12_start";
    fs::remove_all(root);
    const auto write = [](const fs::path& f, const std::string& text) { fs::create_directories(f.parent_path()); std::ofstream(f, std::ios::binary) << text; };
    const auto read = [](const fs::path& f) { std::ifstream in(f, std::ios::binary); std::ostringstream ss; ss << in.rdbuf(); return ss.str(); };

    // Every account's options.txt, with a copy kept and its time unchanged (the newest one is the one the game uses).
    const fs::path users = root / "Users";
    const auto file = [&](const char* id) { return users / id / "games" / "com.mojang" / "minecraftpe" / "options.txt"; };
    write(file("111"), "graphics_api:1\nfov:70\n");
    write(file("222"), "graphics_api:0\nfov:80\n");
    fs::create_directories(users / "Shared");
    const auto old = fs::file_time_type::clock::now() - std::chrono::hours(5);
    fs::last_write_time(file("111"), old);
    const ApiResult r = ResetApi(users);
    assert(r.files == 2 && r.reset == 1 && r.was == 1);
    assert(read(file("111")) == "graphics_api:0\nfov:70\n" && read(file("222")) == "graphics_api:0\nfov:80\n");
    assert(read(file("111").replace_filename("options.txt.dx12-backup")) == "graphics_api:1\nfov:70\n");
    assert(!fs::exists(file("222").replace_filename("options.txt.dx12-backup")));
    assert(fs::last_write_time(file("111")) == old);
    const ApiResult again = ResetApi(users);
    assert(again.files == 2 && again.reset == 0);
    assert(ResetApi(root / "none").files == 0);

    // Files in the game's folder that stand in the way of Windows' own ones.
    const fs::path game = root / "game", windows = root / "System32";
    for (const char* n : {"d3d12.dll", "dxgi.dll", "vcruntime140.dll"}) write(windows / n, "windows");
    write(game / "Minecraft.Windows.exe", "exe");
    write(game / "fmod.dll", "game");
    write(game / "vcruntime140.dll", "game");
    assert(!Blocked(game));
    assert(Standins(game, windows) == std::vector<std::string>{"vcruntime140.dll"});
    write(game / "D3D12.dll", "");
    assert(Blocked(game));
    assert((Standins(game, windows) == std::vector<std::string>{"d3d12.dll", "vcruntime140.dll"}));
    assert(!Blocked(root / "none") && Standins(root / "none", windows).empty());
    fs::remove_all(root);
    std::puts("dx12 start ok");
}
