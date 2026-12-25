#pragma once
// Full Bright with Vibrant Visuals (test194, 2026-12-07).
//
// Vibrant Visuals does not read the light map the BaseLightTextureImageBuilder hooks boost (test191: the base builder
// ran and was boosted, the world stayed dark). Its deferred renderer gets night vision from a per-frame function
// (26.51.1 0x4712190, sigs.json FullbrightFrameLighting) that asks the player for effect 16 (night vision) through the
// effect lookup (0x1A27800, sigs.json MobEffectLookup): "on" when the lookup returns a slot, the scale from the slot's
// duration (+4; -1 = endless gives 1.0). It then hands {on, scale, ...} to the FrameBuilder.
// While Full Bright is wanted, the lookup returns an endless night vision slot to that one function (a thread-local
// flag is set around it); every other caller, and every other effect id, gets the game's answer.
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace MyClientGame::Fullbright {
constexpr uint32_t kNightVision = 16;      // MobEffect id of night_vision
constexpr size_t kEffectSlotSize = 0x90;   // the lookup indexes 0x90-byte slots
constexpr size_t kIdAt = 0, kDurationAt = 4;

// A night vision slot that never runs out (static, read only by the frame function).
inline const unsigned char* EndlessNightVision()
{
    static const auto* slot = [] {
        static unsigned char bytes[kEffectSlotSize]{};
        const uint32_t id = kNightVision;
        const int32_t duration = -1;
        std::memcpy(bytes + kIdAt, &id, sizeof(id));
        std::memcpy(bytes + kDurationAt, &duration, sizeof(duration));
        return bytes;
    }();
    return slot;
}

inline bool ShouldReplace(bool insideFrameLighting, bool wanted, uint32_t id)
{
    return insideFrameLighting && wanted && id == kNightVision;
}
} // namespace MyClientGame::Fullbright
