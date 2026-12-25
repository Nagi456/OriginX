#pragma once
// Schematic ghost (test193, 2026-12-07): half see-through blocks through the ItemInHand material's MatColor.
//
// The held-item path (ItemInHandRenderer::renderObject) draws with the RenderDragon material ItemInHandTextured
// whatever MaterialPtr it is given; its Transparent pass writes alpha = texture alpha x MatColor.w. The game never
// sets MatColor there (it stays at the material's default (1, 1, 1, 1)). The command executor (26.51.1 0x5EABA60)
// sets ChangeColor from the command's CHANGE_COLOR copy through the vec4 uniform setter (sigs.json SchemUniformSet,
// 0x52F2180). Our draws mark CHANGE_COLOR (red one step above 1.0, alpha = the wanted alpha); the hooked setter sees the
// mark on ChangeColor and writes MatColor = (1, 1, 1, alpha) and ChangeColor = (1, 1, 1, 1) instead, for those draws.
//
// The material instance (the setter's first argument): +0x30 the uniform list, 16-byte entries
// [description*, u16 offset of the value, ...], the description's name hash at +0x28; +0x3A the entry count (u16).
#include <cstdint>
#include <cstring>
#include <string_view>

namespace MyClientGame::SchemGhost {
// The name hash the uniform list uses (FNV-1a 64: xor, then multiply).
constexpr uint64_t UniformHash(std::string_view name)
{
    uint64_t hash = 0xCBF29CE484222325ull;
    for (char c : name) hash = (hash ^ static_cast<unsigned char>(c)) * 0x100000001B3ull;
    return hash;
}
constexpr uint64_t kChangeColor = UniformHash("ChangeColor");
constexpr uint64_t kMatColor = UniformHash("MatColor");
constexpr size_t kListAt = 0x30, kCountAt = 0x3A, kEntrySize = 16, kHashAt = 0x28;
constexpr uint32_t kMarkBits = 0x3F800001u;   // 1.0f and one step: never a colour the game sets

// The hash of entry `index` of a uniform list, 0 when out of range or empty.
inline uint64_t HashAt(const unsigned char* list, size_t count, size_t index)
{
    if (!list || index >= count) return 0;
    const unsigned char* desc = nullptr;
    std::memcpy(&desc, list + index * kEntrySize, sizeof(desc));
    if (!desc) return 0;
    uint64_t hash = 0;
    std::memcpy(&hash, desc + kHashAt, sizeof(hash));
    return hash;
}

// The index of the uniform with this hash, -1 when the list has none.
inline int FindUniform(const unsigned char* list, size_t count, uint64_t hash)
{
    for (size_t i = 0; i < count; ++i)
        if (HashAt(list, count, i) == hash) return static_cast<int>(i);
    return -1;
}

// CHANGE_COLOR for a ghost draw: marked red, white otherwise, the wanted alpha.
inline void MarkedChangeColor(float alpha, float out[4])
{
    std::memcpy(&out[0], &kMarkBits, sizeof(float));
    out[1] = 1.f; out[2] = 1.f; out[3] = alpha;
}

// test196: the ghost's light. ItemInHandTextured's vertex shader lights with TileLightColor.rgb x a face factor
// (0.45 + 0.275 x (1 + normal.y x TileLightColor.w) - 0.1 x normal.x^2 + 0.1 x normal.z^2 + 0.35 x OverlayColor.w).
// Our draws come after renderBlockEntities, so both still held what the last block entity was drawn with, and the
// ghost changed brightness as different ones came into view. Ours: white tile light (w kept), no overlay.
inline void SteadyTileLight(const float in[4], float out[4])
{
    out[0] = 1.f; out[1] = 1.f; out[2] = 1.f; out[3] = in[3];
}
inline void NoOverlay(float value[4])
{
    value[0] = value[1] = value[2] = value[3] = 0.f;
}

inline bool IsMarked(const float* value)
{
    if (!value) return false;
    uint32_t bits = 0;
    std::memcpy(&bits, value, sizeof(bits));
    return bits == kMarkBits;
}
} // namespace MyClientGame::SchemGhost
