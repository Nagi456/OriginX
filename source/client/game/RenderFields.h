#pragma once

#include "ClientInstance.h"

#include <memory>

class BaseLightData;
class BlockPos;
class RenderChunkShared;
class ShaderColor;

namespace MyClientGame::RenderFields {
#define MYCLIENT_RENDER_FIELDS_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_RENDER_FIELDS_LAYOUT

// The std::unique_ptr<BaseLightData> a light builder returns, taken by the hooks without BaseLightData's definition:
// the same shape and passing as the game's (tests/layout_check_late.h), and every one is passed on to the caller, so
// this deleter is never asked to delete one.
struct KeepLightData {
    void operator()(BaseLightData*) const noexcept {}
};
using LightDataPtr = std::unique_ptr<BaseLightData, KeepLightData>;

// mce::Color (four floats; tests/layout_check_screen_render.h).
struct Rgba {
    float r, g, b, a;
};

// ShaderColor::color
inline Rgba& Color(ShaderColor& shader)
{
    auto* bytes = reinterpret_cast<std::byte*>(&shader);
    return *reinterpret_cast<Rgba*>(bytes + ShaderColorOffset[ClientLayout::VersionIndex]);
}

inline void MarkDirty(ShaderColor& shader)
{
    auto* bytes = reinterpret_cast<std::byte*>(&shader);
    *reinterpret_cast<bool*>(bytes + ShaderDirtyOffset[ClientLayout::VersionIndex]) = true;
}

inline const BlockPos& ChunkPosition(const RenderChunkShared& chunk)
{
    const auto* bytes = reinterpret_cast<const std::byte*>(&chunk);
    return *reinterpret_cast<const BlockPos*>(bytes + ChunkPositionOffset[ClientLayout::VersionIndex]);
}

inline bool& NightvisionActive(BaseLightData& light)
{
    auto* bytes = reinterpret_cast<std::byte*>(&light);
    return *reinterpret_cast<bool*>(bytes + NightvisionActiveOffset[ClientLayout::VersionIndex]);
}

inline float& NightvisionScale(BaseLightData& light)
{
    auto* bytes = reinterpret_cast<std::byte*>(&light);
    return *reinterpret_cast<float*>(bytes + NightvisionScaleOffset[ClientLayout::VersionIndex]);
}
}
