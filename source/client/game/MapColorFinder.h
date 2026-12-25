#pragma once
// BlockType::mMapColor on a game build whose offset is not known (2026-12-12).
//
// 26.70.3 changed BlockType: the fields from about 0x130 moved 0x10 further, and the 16 bytes at 26.62's mMapColor
// (0x168) now hold other fields, so the minimap read them as colours and drew every block blue. The colour is looked
// for instead: a few common blocks have a known map colour, and the one offset where all of them hold their colour
// (four floats, alpha 1) is the field. Two blocks of different colours have to agree before it is used.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <vector>

namespace MyClientGame::MapColorFinder {

struct Ref { std::string_view name; std::uint8_t r, g, b; };

// The game's map colours (the same palette as the map item): stone, dirt, sand, and blocks that share them.
inline constexpr Ref kRefs[] = {
    {"minecraft:stone", 112, 112, 112},     {"minecraft:cobblestone", 112, 112, 112}, {"minecraft:andesite", 112, 112, 112},
    {"minecraft:gravel", 112, 112, 112},    {"minecraft:dirt", 151, 109, 77},        {"minecraft:coarse_dirt", 151, 109, 77},
    {"minecraft:sand", 247, 233, 163},      {"minecraft:sandstone", 247, 233, 163},  {"minecraft:end_stone", 247, 233, 163},
    {"minecraft:netherrack", 112, 2, 0},    {"minecraft:oak_planks", 143, 119, 72},  {"minecraft:clay", 164, 168, 184},
};

// The range of BlockType searched (the colour was at 0x168 up to 26.62.1).
inline constexpr unsigned kFrom = 0x10, kTo = 0x300;

inline const Ref* RefOf(std::string_view name)
{
    for (const auto& ref : kRefs)
        if (ref.name == name) return &ref;
    return nullptr;
}

// Four floats at p are the reference's colour (within 2/255) with alpha 1.
inline bool Matches(const std::byte* p, const Ref& ref)
{
    float c[4];
    std::memcpy(c, p, sizeof c);
    auto near = [](float v, std::uint8_t want) { return v >= (want - 2) / 255.f && v <= (want + 2) / 255.f; };
    return near(c[0], ref.r) && near(c[1], ref.g) && near(c[2], ref.b) && c[3] > 0.99f && c[3] < 1.01f;
}

class Finder {
public:
    // The offset once found, else -1.
    int Found() const { return found_; }

    // One block type: its id and its first kTo bytes (readable). Reference blocks narrow the candidates; the result
    // is kept once two references of different colours agree on a single offset.
    int Feed(std::string_view name, const std::byte* type)
    {
        if (found_ >= 0 || !type) return found_;
        const Ref* ref = RefOf(name);
        if (!ref) return found_;
        for (auto seen : names_)
            if (seen == ref->name) return found_;
        std::vector<unsigned> here;
        for (unsigned at = kFrom; at + 16 <= kTo; at += 4)
            if (Matches(type + at, *ref)) here.push_back(at);
        if (names_.empty())
            candidates_ = here;
        else
        {
            std::vector<unsigned> both;
            for (unsigned at : candidates_)
                for (unsigned other : here)
                    if (at == other) both.push_back(at);
            candidates_ = both;
        }
        if (candidates_.empty())
        {
            // No common offset (a reference whose colour is not the one listed): start again from this block.
            names_.clear();
            colours_.clear();
            candidates_ = here;
            if (here.empty()) return found_;
        }
        names_.push_back(ref->name);
        const std::uint32_t colour = (ref->r << 16) | (ref->g << 8) | ref->b;
        bool newColour = true;
        for (auto c : colours_) newColour &= c != colour;
        if (newColour) colours_.push_back(colour);
        if (candidates_.size() == 1 && colours_.size() >= 2) found_ = static_cast<int>(candidates_.front());
        return found_;
    }

    std::size_t Candidates() const { return candidates_.size(); }

private:
    int found_ = -1;
    std::vector<unsigned> candidates_;
    std::vector<std::string_view> names_;
    std::vector<std::uint32_t> colours_;
};

}  // namespace MyClientGame::MapColorFinder
