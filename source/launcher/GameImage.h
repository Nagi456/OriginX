#pragma once
// What a running game's image says about itself: read from its memory (the Store exe on disk may not be readable), through a
// callback. Used by the launcher before it loads into a running game (GameImageCheck.h) and by the HUD (RunningGameVersion.h).
#include <cstdint>
#include <cstring>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace MyClientLauncher {

struct GameImage {
    uint32_t timestamp = 0, sizeOfImage = 0;
    std::string fileVersion;   // "1.26.5101.0" as the version resource spells it; empty when there is none
};

// Reads `size` bytes at `rva` from the start of the game's image; false when they cannot be read.
using ImageReader = std::function<bool(uint32_t rva, void* out, uint32_t size)>;

namespace ImageDetail {
template <class T> bool Read(const ImageReader& read, uint32_t rva, T& out) { return read(rva, &out, sizeof out); }

// The first entry of a resource directory, or the one with this id (0 = any). Returns the entry's raw offset field.
inline bool DirectoryEntry(const ImageReader& read, uint32_t base, uint32_t directory, uint32_t id, uint32_t& offset)
{
    uint16_t counts[2];   // named, id entries (at +12 of IMAGE_RESOURCE_DIRECTORY)
    if (!read(base + directory + 12, counts, sizeof counts)) return false;
    const uint32_t total = uint32_t(counts[0]) + counts[1];
    if (total > 4096) return false;
    for (uint32_t i = 0; i < total; ++i)
    {
        uint32_t entry[2];
        if (!read(base + directory + 16 + i * 8, entry, sizeof entry)) return false;
        if (entry[0] & 0x80000000u) continue;   // a named entry
        if (id == 0 || entry[0] == id) { offset = entry[1]; return true; }
    }
    return false;
}
} // namespace ImageDetail

// Header fields and file version of the image. nullopt when the image is not a readable x64 PE.
inline std::optional<GameImage> ReadGameImage(const ImageReader& read)
{
    using namespace ImageDetail;
    uint16_t mz = 0;
    uint32_t pe = 0;
    if (!Read(read, 0, mz) || mz != 0x5A4D || !Read(read, 0x3C, pe) || pe > 4096) return std::nullopt;
    uint32_t signature = 0;
    uint16_t machine = 0, optionalMagic = 0;
    GameImage image;
    if (!Read(read, pe, signature) || signature != 0x00004550 || !Read(read, pe + 4, machine) || machine != 0x8664 ||
        !Read(read, pe + 8, image.timestamp) || !Read(read, pe + 24, optionalMagic) || optionalMagic != 0x20B ||
        !Read(read, pe + 24 + 56, image.sizeOfImage))
        return std::nullopt;
    // PE32+ optional header: data directories start at +112; [2] is the resource directory.
    uint32_t resource[2] = {0, 0};
    uint32_t directories = 0;
    if (!Read(read, pe + 24 + 108, directories) || directories < 3 || !read(pe + 24 + 112 + 2 * 8, resource, sizeof resource))
        return image;
    const uint32_t base = resource[0];
    if (!base || !resource[1] || base >= image.sizeOfImage) return image;
    uint32_t type = 0, name = 0, language = 0;
    if (!DirectoryEntry(read, base, 0, 16 /* RT_VERSION */, type) || !(type & 0x80000000u)) return image;
    if (!DirectoryEntry(read, base, type & 0x7FFFFFFFu, 0, name) || !(name & 0x80000000u)) return image;
    if (!DirectoryEntry(read, base, name & 0x7FFFFFFFu, 0, language) || (language & 0x80000000u)) return image;
    uint32_t data[2];   // IMAGE_RESOURCE_DATA_ENTRY: rva, size
    if (!read(base + language, data, sizeof data) || data[1] < 92 || data[1] > 64 * 1024) return image;
    std::vector<unsigned char> block(data[1]);
    if (!read(data[0], block.data(), data[1])) return image;
    // VS_VERSIONINFO: "VS_VERSION_INFO" then VS_FIXEDFILEINFO, found by its signature on a 4-byte boundary.
    for (size_t at = 0; at + 52 <= block.size(); at += 4)
    {
        uint32_t magic;
        std::memcpy(&magic, block.data() + at, 4);
        if (magic != 0xFEEF04BDu) continue;
        uint32_t ms, ls;
        std::memcpy(&ms, block.data() + at + 8, 4);
        std::memcpy(&ls, block.data() + at + 12, 4);
        image.fileVersion = std::to_string(ms >> 16) + "." + std::to_string(ms & 0xFFFF) + "." + std::to_string(ls >> 16) + "." +
                            std::to_string(ls & 0xFFFF);
        break;
    }
    return image;
}
} // namespace MyClientLauncher
