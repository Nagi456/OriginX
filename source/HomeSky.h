#pragma once
// Home Screen's background, from the pictures to the finished PNGs: finds the six panorama pictures the game would show,
// blurs them (HomeBackdrop.h) and keeps the result on the PC (%LOCALAPPDATA%\MyClient\home-sky). The kept one is used while
// the same files are there, and at the start of the HUD, when the game's folder is not known yet.
#include "HomeBackdrop.h"
#include "LitePack.h"
#include "TexturePacks.h"
#include <algorithm>
#include <functional>
#include <map>
#include <mutex>

namespace HomeSky {
namespace fs = std::filesystem;

struct Sky { std::string id; std::array<std::string, 6> png; };   // id: names the files it was made from; empty = none
using Files = std::array<fs::path, 6>;
using Decode = std::function<bool(const fs::path&, HomeBackdrop::Face&)>;   // a picture file as kWork x kWork pixels

// The game's own packs that can hold the pictures, in its order: vanilla_<version> from the newest down, then vanilla.
// resourcePacks: the game's data\resource_packs ("" while unknown).
inline std::vector<fs::path> GamePacks(const fs::path& resourcePacks)
{
    std::vector<std::pair<std::vector<int>, fs::path>> found;
    std::error_code ec;
    for (fs::directory_iterator it(resourcePacks, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().u8string();
        std::vector<int> version;
        if (name != "vanilla") {
            if (name.rfind("vanilla_", 0) != 0) continue;
            int part = -1;
            bool plain = true;
            for (const char c : name.substr(8) + ".") {
                if (c >= '0' && c <= '9') part = std::min((part < 0 ? 0 : part) * 10 + (c - '0'), 99999);
                else if (c == '.' && part >= 0) { version.push_back(part); part = -1; }
                else plain = false;
            }
            if (!plain) continue;
        }
        found.emplace_back(version, it->path());
    }
    std::sort(found.rbegin(), found.rend());
    std::vector<fs::path> packs;
    for (auto& f : found) packs.push_back(std::move(f.second));
    return packs;
}

// The files that can be picture i, in the game's order: pack by pack from the top, and in a pack .tga first.
// packs: the active packs' folders, highest first, then the game's own.
inline std::vector<fs::path> Candidates(const std::vector<fs::path>& packs, size_t i)
{
    std::vector<fs::path> files;
    std::error_code ec;
    for (const auto& folder : packs)
        for (const char* ext : {".tga", ".png", ".jpg", ".jpeg"}) {
            const fs::path file = folder / "textures" / "ui" / ("panorama_" + std::to_string(i) + ext);
            if (fs::is_regular_file(file, ec)) { files.push_back(file); break; }
        }
    return files;
}

// The six pictures the game shows; "" for a missing one.
inline Files Find(const std::vector<fs::path>& packs)
{
    Files files;
    for (size_t i = 0; i < files.size(); ++i)
        if (const auto all = Candidates(packs, i); !all.empty()) files[i] = all.front();
    return files;
}

// What a picture holds, as a number; 0 = it cannot be read. Read once, and again when the file changed.
inline uint32_t Content(const fs::path& file)
{
    struct Known { uintmax_t size = 0; fs::file_time_type at{}; uint32_t content = 0; };
    static std::mutex lock;
    static std::map<fs::path, Known> known;
    std::error_code ec;
    const auto size = fs::file_size(file, ec);
    if (ec) return 0;
    const auto at = fs::last_write_time(file, ec);
    if (ec) return 0;
    std::lock_guard<std::mutex> hold(lock);
    auto& k = known[file];
    if (!k.content || k.size != size || k.at != at) {
        const std::string bytes = TexturePacks::ReadFile(file);
        if (bytes.empty() || bytes.size() != size) { known.erase(file); return 0; }
        k = {size, at, std::max<uint32_t>(1, LitePack::Crc32(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size()))};
    }
    return k.content;
}

// "" while a picture is missing. Follows what the pictures hold and the way they are blurred, not where they lie: the HUD
// first has the game's folder and, some seconds later, the DLL's copy of the same pictures.
inline std::string Id(const Files& files)
{
    std::string key = "blur3";
    for (const auto& file : files) {
        const uint32_t content = file.empty() ? 0 : Content(file);
        if (!content) return {};
        key += "|" + std::to_string(content);
    }
    char text[32];
    std::snprintf(text, sizeof(text), "v3-%08x-%zu", static_cast<unsigned>(LitePack::Crc32(reinterpret_cast<const uint8_t*>(key.data()), key.size())), key.size());
    return text;
}

inline Sky Load(const fs::path& kept)
{
    Sky sky;
    sky.id = TexturePacks::ReadFile(kept / "id.txt");
    for (size_t i = 0; i < sky.png.size(); ++i) {
        sky.png[i] = TexturePacks::ReadFile(kept / (std::to_string(i) + ".png"));
        if (sky.id.empty() || sky.png[i].rfind("\x89PNG", 0) != 0) return {};
    }
    return sky;
}

inline Sky Get(const std::vector<fs::path>& packs, const fs::path& kept, const Decode& decode)
{
    const Files files = Find(packs);
    const std::string id = Id(files);
    Sky sky = Load(kept);
    if (id.empty() || sky.id == id) return sky;   // no answer yet (the game's own pictures are not copied yet): the last one stays
    HomeBackdrop::Faces faces;
    for (size_t i = 0; i < files.size(); ++i) {
        const auto readable = [&](const fs::path& file) {
            return decode(file, faces[i]) && faces[i].size() == static_cast<size_t>(HomeBackdrop::kWork) * HomeBackdrop::kWork;
        };
        const auto all = Candidates(packs, i);   // a picture that cannot be read: the next pack's
        if (std::none_of(all.begin(), all.end(), readable)) return {};
    }
    const HomeBackdrop::Faces blurred = HomeBackdrop::Darken(HomeBackdrop::Blur(faces));
    LitePack::Remove(kept / "id.txt");   // first out, last in: a half-written one never counts
    bool ok = true;
    for (size_t i = 0; i < blurred.size(); ++i) {
        sky.png[i] = LitePack::RgbaPng(HomeBackdrop::kSide, HomeBackdrop::kSide, blurred[i]);
        ok = LitePack::WriteFile(kept / (std::to_string(i) + ".png"), sky.png[i]) && ok;
    }
    sky.id = id;
    if (ok) LitePack::WriteFile(kept / "id.txt", id);
    return sky;
}

}  // namespace HomeSky
