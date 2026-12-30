#pragma once
// Home Screen's pictures, whichever pack the game reads them from. For a moment after the start the game has our title screen but
// reads its pictures without our pack: pink stand-ins up to test382, the game's own grey boxes and green corner from test383 on
// (author 2026-12-29). They stand under names the game has pictures of itself, so it asks its own pack for them then; the DLL
// (client/PackFiles.cpp) answers with ours from the pack OriginX made. The game's files stay as they are.
#include "EarlyPack.h"
#include <cstring>
#include <string>
#include <string_view>

namespace HomePictures {
namespace fs = std::filesystem;

// The file's name when a path inside a pack is one of ours; empty = not ours. The game asks for thousands of files at a start.
inline std::string File(std::string_view path)
{
    constexpr std::string_view folder = "textures/ui/", sky = "panorama_";
    if (path.size() <= folder.size() || path.size() > 64) return {};
    for (size_t i = 0; i < folder.size(); ++i) if (path[i] != folder[i] && !(folder[i] == '/' && path[i] == '\\')) return {};
    const std::string_view file = path.substr(folder.size());
    const size_t dot = file.rfind('.');
    if (dot == file.npos) return {};
    const std::string_view name = file.substr(0, dot), kind = file.substr(dot);
    if (kind == ".png") {
        if (name == HomeLook::kMark) return std::string(file);
        if (name.size() == sky.size() + 1 && name.substr(0, sky.size()) == sky && name.back() >= '0' && name.back() <= '5') return std::string(file);
    } else if (kind != ".json") return {};
    for (const char* box : {HomeLook::kPlay, HomeLook::kPlayHover, HomeLook::kButton, HomeLook::kButtonHover}) if (name == box) return std::string(file);
    return {};
}

// What the game gets instead of what it read (got). Empty = that stays: not ours, Home Screen is off, or it read ours already.
inline std::string Give(const fs::path& local, std::string_view path, std::string_view got)
{
    const std::string file = File(path);
    if (file.empty() || !EarlyPack::Wanted(local)) return {};
    std::string ours = TexturePacks::ReadFile(EarlyPack::MadePack(local) / "textures" / "ui" / file);
    if (ours == got) ours.clear();
    return ours;
}
} // namespace HomePictures
