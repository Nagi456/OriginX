#pragma once
// The title screen's background (the game's CubemapBackgroundResources): six panorama pictures, the one picture joined from
// them, and textures/ui/panorama_overlay, a clear picture drawn over the whole screen.
// When the packs are read again the game empties every texture in place, and its background goes on holding the empty ones:
// the renderer draws a texture without a picture in magenta, the overlay over the whole screen (the author's pink first home
// screen, 2026-12-27; found in the code of all six games). A background that holds nothing is asked for again by the game
// itself: black until the pictures are there, then the fade it always has.
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace MyClientGame::TitleSky {
#define MYCLIENT_SKY_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_SKY_LAYOUT

struct Held { std::shared_ptr<void> data, name; };   // mce::TexturePtr: a texture's data (shared with the game's list) and its name
struct Shape { size_t images, joined, overlay, resource; };
constexpr Shape ShapeOf(unsigned build) { return {SkyImages[build], SkyJoined[build], SkyOverlay[build], TextureResource[build]}; }

// The game's own question before it takes a texture up (TextureGroup): its resource is there, and made.
inline bool Made(const Held& held, const Shape& s)
{
    const auto* resource = *reinterpret_cast<const uint8_t* const*>(static_cast<const std::byte*>(held.data.get()) + s.resource);
    return resource && (resource[0x12] & 1);
}

// The game could not read a picture's file and made its magenta stand-in instead (bit 0-5: the six, bit 6: the overlay).
// After the resource: mIsMissingTexture (0 = yes), then the load state (1 and 4 = still on its way), the same in all six games.
inline unsigned StandIns(const std::byte* sky, const Shape& s)
{
    const auto standIn = [&](const Held& held) {
        if (!held.data || !Made(held, s)) return false;
        const auto* told = static_cast<const uint8_t*>(held.data.get()) + s.resource + 0x50;
        return told[0] == 0 && !(told[1] & 5);
    };
    unsigned found = 0;
    const auto& images = *reinterpret_cast<const std::array<Held, 6>*>(sky + s.images);
    for (unsigned i = 0; i < images.size(); ++i) found |= unsigned{standIn(images[i])} << i;
    return found | unsigned{standIn(*reinterpret_cast<const Held*>(sky + s.overlay))} << 6;
}

// Lets go of what has lost its picture; how many had. The six go together, with the picture joined from them.
inline int LetGo(std::byte* sky, const Shape& s)
{
    int lost = 0;
    auto& images = *reinterpret_cast<std::array<Held, 6>*>(sky + s.images);
    for (const auto& image : images) lost += image.data && !Made(image, s);
    if (lost) {
        for (auto& image : images) image = {};
        reinterpret_cast<std::shared_ptr<void>*>(sky + s.joined)->reset();
    }
    if (auto& overlay = *reinterpret_cast<Held*>(sky + s.overlay); overlay.data && !Made(overlay, s)) {
        overlay = {};
        ++lost;
    }
    return lost;
}
}  // namespace MyClientGame::TitleSky
