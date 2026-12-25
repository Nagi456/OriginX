#pragma once
// Key bindings and mouse settings shared across the game's per-user data folders (user, 2026-12-19: switching the
// game version reset the keyboard settings; %APPDATA%\Minecraft Bedrock\Users holds one options.txt per numbered
// folder and the game can start using another one). Before the game reads its options, the key lines of the newest
// options.txt are copied into the others; every other line stays as it was.
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace MyClientOptionsSync {
inline bool IsKeyLine(const std::string& line)
{
    const auto colon = line.find(':');
    if (colon == std::string::npos) return false;
    const std::string name = line.substr(0, colon);
    return name.rfind("keyboard_type_", 0) == 0 || name.rfind("ctrl_sensitivity", 0) == 0 ||
           name.rfind("mouse_sensitivity", 0) == 0 || name == "ctrl_invertmouse";
}

inline std::vector<std::string> Lines(const std::string& text)
{
    std::vector<std::string> out;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        out.push_back(line);
        start = end + 1;
    }
    return out;
}

// target with every key line replaced by (or, when missing, added from) source's key lines. changed = lines that differ.
inline std::string Merge(const std::string& source, const std::string& target, int& changed)
{
    changed = 0;
    std::vector<std::string> keys;
    for (const auto& l : Lines(source)) if (IsKeyLine(l)) keys.push_back(l);
    if (keys.empty()) return target;
    auto name = [](const std::string& l) { return l.substr(0, l.find(':')); };
    std::vector<std::string> out = Lines(target);
    for (const auto& k : keys) {
        bool found = false;
        for (auto& l : out)
            if (IsKeyLine(l) && name(l) == name(k)) { if (l != k) { l = k; changed++; } found = true; break; }
        if (!found) { out.push_back(k); changed++; }
    }
    const bool crlf = target.find("\r\n") != std::string::npos;
    std::string text;
    for (const auto& l : out) text += l + (crlf ? "\r\n" : "\n");
    return text;
}

// Every account's options.txt under ...\Minecraft Bedrock\Users: the newest one's key lines go into the others, each
// kept first as options.txt.keys-backup. A changed file keeps its time: the newest one is still the one the game wrote,
// which the next start and the HUD go by (GameDataFolder.h).
struct Result { std::string newest; int keys = 0, folders = 0, files = 0, lines = 0; };
inline Result SyncFolders(const std::filesystem::path& users)
{
    namespace fs = std::filesystem;
    Result out;
    std::error_code ec;
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(users, ec)) {
        const fs::path f = e.path() / "games" / "com.mojang" / "minecraftpe" / "options.txt";
        std::error_code fileEc;
        if (fs::is_regular_file(f, fileEc)) files.push_back(f);
    }
    out.folders = static_cast<int>(files.size());
    if (files.size() < 2) return out;
    fs::path newest = files[0];
    for (const auto& f : files) if (fs::last_write_time(f, ec) > fs::last_write_time(newest, ec)) newest = f;
    const auto read = [](const fs::path& f) { std::ifstream in(f, std::ios::binary); std::ostringstream ss; ss << in.rdbuf(); return ss.str(); };
    out.newest = newest.parent_path().parent_path().parent_path().parent_path().filename().string();
    const std::string source = read(newest);
    for (const auto& l : Lines(source)) if (IsKeyLine(l)) out.keys++;
    for (const auto& f : files) {
        if (f == newest) continue;
        int changed = 0;
        const std::string merged = Merge(source, read(f), changed);
        if (!changed) continue;
        const auto written = fs::last_write_time(f, ec);
        if (ec) continue;
        fs::copy_file(f, fs::path(f).replace_filename("options.txt.keys-backup"), fs::copy_options::overwrite_existing, ec);
        if (ec) continue;
        std::ofstream to(f, std::ios::binary | std::ios::trunc);
        to << merged;
        to.close();
        if (to) { out.files++; out.lines += changed; }
        fs::last_write_time(f, written, ec);
    }
    return out;
}
} // namespace MyClientOptionsSync
