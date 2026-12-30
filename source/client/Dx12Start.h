#pragma once
// Back to DirectX 12 (author, 2026-12-26: another client leaves the game in DirectX 11, and only downloading Minecraft
// again brought DirectX 12 and Vibrant Visuals back). The game asks for DirectX 12 by itself (bgfx: Direct3D 12 RTX,
// then Direct3D 12) and falls back to DirectX 11 in two cases, both read from the 26.51.1 game:
//   * the saved option graphics_api (0 = Default) names another one;
//   * d3d12.dll cannot be loaded or used. The game loads it by its bare name, so a file of that name in the game's own
//     folder is taken instead of Windows' one.
// This part has no Windows calls: tests/dx12_start.cpp. Standalone.cpp runs it before the game's own start.
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace MyClientDx12 {
// options.txt with graphics_api back at 0. was = the number it had, or -1 without a (readable) line.
inline std::string DefaultApi(const std::string& text, int& was)
{
    was = -1;
    const std::string name = "graphics_api:";
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        if (text.compare(at, name.size(), name) == 0) {
            const size_t from = at + name.size();
            size_t to = from;
            while (to < end && std::isdigit(static_cast<unsigned char>(text[to]))) to++;
            const bool whole = to > from && to - from < 5 && (to == end || text[to] == '\r');
            if (!whole) return text;
            was = std::stoi(text.substr(from, to - from));
            return was ? text.substr(0, from) + "0" + text.substr(to) : text;
        }
        at = end + 1;
    }
    return text;
}

// Every account's options.txt under ...\Minecraft Bedrock\Users. A changed one is kept first as options.txt.dx12-backup
// and keeps its time (the newest one is the one the game wrote last: OptionsSync.h).
struct ApiResult { int files = 0, reset = 0, was = -1; };
inline ApiResult ResetApi(const std::filesystem::path& users)
{
    namespace fs = std::filesystem;
    ApiResult out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(users, ec)) {
        const fs::path f = e.path() / "games" / "com.mojang" / "minecraftpe" / "options.txt";
        std::error_code fileEc;
        if (!fs::is_regular_file(f, fileEc)) continue;
        out.files++;
        std::string text;
        {
            std::ifstream in(f, std::ios::binary);
            std::ostringstream ss;
            ss << in.rdbuf();
            if (!in) continue;
            text = ss.str();
        }
        int was = -1;
        const std::string wanted = DefaultApi(text, was);
        if (was > out.was) out.was = was;
        if (wanted == text) continue;
        const auto written = fs::last_write_time(f, fileEc);
        if (fileEc) continue;
        fs::copy_file(f, fs::path(f).replace_filename("options.txt.dx12-backup"), fs::copy_options::overwrite_existing, fileEc);
        if (fileEc) continue;
        std::ofstream to(f, std::ios::binary | std::ios::trunc);
        to << wanted;
        to.close();
        if (to) out.reset++;
        fs::last_write_time(f, written, fileEc);
    }
    return out;
}

// The DLLs in the game's folder that Windows has too (lower case, sorted): each is loaded instead of Windows' one.
inline std::vector<std::string> Standins(const std::filesystem::path& game, const std::filesystem::path& windows)
{
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(game, ec)) {
        std::string name;
        for (const auto c : e.path().filename().u8string()) name += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        std::error_code fileEc;
        if (name.size() > 4 && name.compare(name.size() - 4, 4, ".dll") == 0 && fs::exists(windows / name, fileEc)) out.push_back(name);
    }
    std::sort(out.begin(), out.end());
    return out;
}

// A d3d12.dll in the game's own folder. The game does not come with one.
inline bool Blocked(const std::filesystem::path& game)
{
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(game, ec)) {
        std::string name;
        for (const auto c : e.path().filename().u8string()) name += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (name == "d3d12.dll") return true;
    }
    return false;
}
} // namespace MyClientDx12
