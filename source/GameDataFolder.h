#pragma once
// Which data folder the running game uses (...\Users\<id>\games\com.mojang). The game says it itself, as the place of
// its list of global packs (ResourcePackPaths::getGlobalResourcePacksPath); the DLL notes the answer for the HUD in
// %LOCALAPPDATA%\MyClient\game-pack-list.txt. The newest options.txt, which decided alone before, is only a guess: our
// copy of the key settings (client/OptionsSync.h) and other clients write into the folders of every account
// (2026-12-23: packs were switched in the list of an account the game was not using).
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace MyClientGameFolder {
namespace fs = std::filesystem;

inline fs::path FromUtf8(const std::string& text)
{
#ifdef __cpp_char8_t
    return fs::path(std::u8string(text.begin(), text.end()));
#else
    return fs::u8path(text);
#endif
}

inline fs::path NoteFile(const fs::path& localAppData)
{
    return localAppData.empty() ? fs::path() : localAppData / "MyClient" / "game-pack-list.txt";
}

// ".../games/com.mojang/minecraftpe/global_resource_packs.json" -> ".../games/com.mojang"; empty = no such path.
inline fs::path RootOf(const std::string& list)
{
    fs::path path = FromUtf8(list);
    if (!path.has_root_directory() || path.filename() != "global_resource_packs.json" ||
        path.parent_path().filename() != "minecraftpe") return {};
    path = path.parent_path().parent_path().lexically_normal();
    return path.make_preferred();
}

inline bool Write(const fs::path& note, const std::string& list)
{
    if (note.empty()) return false;
    std::error_code ec;
    fs::create_directories(note.parent_path(), ec);
    std::ofstream out(note, std::ios::binary | std::ios::trunc);
    out << list;
    return static_cast<bool>(out.flush());
}

struct Folder {
    fs::path root;            // empty = not known
    fs::file_time_type at{};  // when the game said so
};
inline Folder Read(const fs::path& note)
{
    Folder out;
    std::ifstream in(note, std::ios::binary);
    if (!in) return out;
    std::ostringstream text;
    text << in.rdbuf();
    std::error_code ec, timeEc;
    const fs::path root = RootOf(text.str());
    const auto at = fs::last_write_time(note, timeEc);
    if (!root.empty() && !timeEc && fs::is_directory(root, ec)) out = {root, at};
    return out;
}

inline bool Same(const fs::path& a, const fs::path& b)
{
    std::error_code ec;
    return a == b || (!a.empty() && !b.empty() && fs::equivalent(a, b, ec));
}
}  // namespace MyClientGameFolder
