#pragma once
// Motion Blur (HUD + DLL): each shown picture is mixed with the previous one, faded by time so the trail looks the same
// at any FPS. See docs/superpowers/specs/2026-12-16-motion-blur-design.md.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace MyClientMotionBlur {
enum Strength : uint32_t { Low = 0, Normal = 1, High = 2 };

inline double TauMs(uint32_t strength) {
    switch (strength) {
        case Low: return 8;
        case High: return 22;
        default: return 14;
    }
}
// How much of the previous picture stays (0 = none). A gap over 100 ms (stall, menu) starts afresh.
inline float BlendFactor(double dtMs, uint32_t strength, bool hasHistory) {
    if (!hasHistory || dtMs <= 0 || dtMs > 100) return 0.0f;
    return static_cast<float>(std::exp(-dtMs / TauMs(strength)));
}
inline bool HistoryUsable(uint32_t histW, uint32_t histH, uint32_t histFmt, uint32_t w, uint32_t h, uint32_t fmt) {
    return histW && histH && histW == w && histH == h && histFmt == fmt;
}
// Blur only while playing in a world with no screen open: menus, chat and inventories are not smeared.
inline bool Active(bool enabled, bool inWorld, bool gameScreenOpen, bool chatOpen) {
    return enabled && inWorld && !gameScreenOpen && !chatOpen;
}
// Channel value (Shared::motionBlur): bit 0 on, bits 1-2 strength.
inline uint32_t Encode(bool on, uint32_t strength) { return on ? (1u | (std::min(strength, 2u) << 1)) : 0u; }
inline bool On(uint32_t v) { return (v & 1u) != 0; }
inline uint32_t StrengthOf(uint32_t v) { return std::min((v >> 1) & 3u, 2u); }
}  // namespace MyClientMotionBlur
