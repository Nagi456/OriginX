#pragma once
// Before the DLL is injected into a Minecraft that is already running (attach), the launcher checks that game
// against the versions the package's DLL was made for (release-checklist 2026-11-20, required item 3).
// The package carries mods/MyClientData/supported.json, written by tools/package_update.py from tools/sigs.json:
//   {"schemaVersion":1,"gameVersion":"26.51.1",
//    "images":[{"fileVersion":"1.26.51.1","timestamp":"0x6AA482FD","imageSizes":["0x12C01000","0x12C0C000"]}]}
// The running game's image is read from its memory (the Store exe on disk may not be readable): the PE header's
// TimeDateStamp and SizeOfImage, and the file version in its version resource (VS_FIXEDFILEINFO). All three must
// match one row; anything else is "not supported" and nothing is injected. The DLL's own check stays as it is.
// Pure logic (tests/launcher_image_check.cpp): memory is read through a callback.
#include "../Lang.h"
#include "GameImage.h"
#include "GameVersions.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace MyClientLauncher {

struct SupportedImage { std::string fileVersion; uint32_t timestamp = 0; std::vector<uint32_t> imageSizes; };
struct SupportedImages { std::string gameVersion; std::vector<SupportedImage> images; };

inline uint32_t ParseHex32(const Json& value)
{
    if (!value.is_string()) throw std::runtime_error("not a hex string");
    const std::string text = value.get<std::string>();
    if (text.size() < 3 || text.size() > 10 || text.compare(0, 2, "0x") != 0 ||
        text.find_first_not_of("0123456789abcdefABCDEF", 2) != std::string::npos)
        throw std::runtime_error("not a hex string");
    return static_cast<uint32_t>(std::stoul(text.substr(2), nullptr, 16));
}

inline SupportedImages ParseSupportedImages(const Json& doc)
{
    try
    {
        if (!doc.is_object() || doc.at("schemaVersion") != 1) throw std::runtime_error("");
        SupportedImages table;
        table.gameVersion = doc.at("gameVersion").get<std::string>();
        for (const auto& row : doc.at("images"))
        {
            SupportedImage image;
            image.fileVersion = row.at("fileVersion").get<std::string>();
            image.timestamp = ParseHex32(row.at("timestamp"));
            for (const auto& size : row.at("imageSizes")) image.imageSizes.push_back(ParseHex32(size));
            if (VersionId(image.fileVersion).empty() || image.imageSizes.empty()) throw std::runtime_error("");
            table.images.push_back(std::move(image));
        }
        if (table.images.empty()) throw std::runtime_error("");
        return table;
    }
    catch (const std::exception&)
    {
        throw std::runtime_error(Lang::T("対応版の表（supported.json）の形式が不正です。", "The supported version table (supported.json) is invalid."));
    }
}

// The row the running game matches, or the reason it does not (shown with "this version is not supported").
inline bool ImageSupported(const GameImage& image, const SupportedImages& table, std::string& why)
{
    const std::string id = VersionId(image.fileVersion);
    if (id.empty()) { why = "no file version"; return false; }
    for (const auto& row : table.images)
    {
        if (VersionId(row.fileVersion) != id) continue;
        if (row.timestamp != image.timestamp) { why = "file version " + id + ", other build (TimeDateStamp)"; return false; }
        for (const uint32_t size : row.imageSizes)
            if (size == image.sizeOfImage) return true;
        why = "file version " + id + ", other build (SizeOfImage)";
        return false;
    }
    why = "file version " + id;
    return false;
}

inline std::string Hex32(uint32_t value)
{
    char text[11];
    std::snprintf(text, sizeof text, "0x%08X", value);
    return text;
}

// The message shown instead of injecting (UTF-8).
inline std::string UnsupportedGameMessage(const GameImage* image, const std::string& gameVersion, const std::string& why)
{
    std::string detail = why;
    if (image) detail += " / TimeDateStamp " + Hex32(image->timestamp) + " / SizeOfImage " + Hex32(image->sizeOfImage);
    return Lang::T("この版は未対応です。起動中の Minecraft は、この OriginX（", "This version is not supported. The running Minecraft is not the one this OriginX (") +
           gameVersion + Lang::T(" 用）が対応している版ではないため、読み込みませんでした（", ") supports, so it was not loaded (") + detail + Lang::T("）", ")");
}

} // namespace MyClientLauncher
