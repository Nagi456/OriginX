#pragma once
// Replay editor effects (2026-12-01, docs/superpowers/specs/2026-12-01-replay-editor-timeline-design.md part 5): the
// colour (normal, black and white, sepia), brightness, saturation and vignette of an Effect item. The same arithmetic
// runs on the CPU for the exported frames (Apply) and in the compositor's preview shader (kPreviewShaderFx), so the
// preview shows what the video will. Plain C++17, tested by tests/replay_effects.cpp.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace MyClientReplayFx {

enum Color : uint32_t { Normal = 0, BlackWhite = 1, Sepia = 2 };

struct Params {
    uint32_t color = Normal;
    float brightness = 0.f;   // added, -0.4..0.4
    float saturation = 1.f;   // 0 grey .. 2
    float vignette = 0.f;     // 0..1, how dark the corners get
    bool Active() const { return color != Normal || brightness != 0.f || saturation != 1.f || vignette > 0.f; }
};

// Keeps only values the editor offers (anything else: no effect).
inline Params Sane(Params p) {
    if (p.color > Sepia) p.color = Normal;
    if (!(p.brightness >= -0.4f && p.brightness <= 0.4f)) p.brightness = 0.f;
    if (!(p.saturation >= 0.f && p.saturation <= 2.f)) p.saturation = 1.f;
    if (!(p.vignette >= 0.f && p.vignette <= 1.f)) p.vignette = 0.f;
    return p;
}

// One pixel, 0..1 each; u, v: where it is in the picture (0..1).
inline void Pixel(float& r, float& g, float& b, float u, float v, const Params& p) {
    const float y = 0.299f * r + 0.587f * g + 0.114f * b;
    r = y + (r - y) * p.saturation; g = y + (g - y) * p.saturation; b = y + (b - y) * p.saturation;
    if (p.color == BlackWhite) { r = g = b = y; }
    else if (p.color == Sepia) { r = y * 1.12f + 0.04f; g = y * 0.90f + 0.02f; b = y * 0.65f; }
    r += p.brightness; g += p.brightness; b += p.brightness;
    if (p.vignette > 0.f) {
        const float dx = u * 2.f - 1.f, dy = v * 2.f - 1.f;
        const float d = std::clamp((std::sqrt(dx * dx + dy * dy) - 0.5f) / 0.9f, 0.f, 1.f);
        const float k = 1.f - p.vignette * d * d;
        r *= k; g *= k; b *= k;
    }
    r = std::clamp(r, 0.f, 1.f); g = std::clamp(g, 0.f, 1.f); b = std::clamp(b, 0.f, 1.f);
}

// A BGRA picture in place (pitch in pixels); alpha is kept.
inline void Apply(uint32_t* bgra, int width, int height, int pitch, const Params& p) {
    if (!p.Active() || width <= 0 || height <= 0) return;
    for (int y = 0; y < height; ++y) {
        uint32_t* row = bgra + static_cast<size_t>(y) * pitch;
        const float v = (y + 0.5f) / height;
        for (int x = 0; x < width; ++x) {
            const uint32_t px = row[x];
            float b = (px & 0xFF) / 255.f, g = ((px >> 8) & 0xFF) / 255.f, r = ((px >> 16) & 0xFF) / 255.f;
            Pixel(r, g, b, (x + 0.5f) / width, v, p);
            const auto byte = [](float c) { return static_cast<uint32_t>(c * 255.f + 0.5f); };
            row[x] = (px & 0xFF000000u) | (byte(r) << 16) | (byte(g) << 8) | byte(b);
        }
    }
}

// The same as Pixel, for the compositor (root constants b0: color, brightness, saturation, vignette).
constexpr const char* kPreviewShaderFx = R"(
cbuffer Fx : register(b0) { uint fxColor; float fxBrightness; float fxSaturation; float fxVignette; };
float4 psfx(PsIn i) : SV_Target {
    float4 c = picture.Sample(linearClamp, i.uv);
    float y = dot(c.rgb, float3(0.299, 0.587, 0.114));
    float3 o = y + (c.rgb - y) * fxSaturation;
    if (fxColor == 1) o = float3(y, y, y);
    else if (fxColor == 2) o = float3(y * 1.12 + 0.04, y * 0.90 + 0.02, y * 0.65);
    o += fxBrightness;
    if (fxVignette > 0) {
        float2 d2 = i.uv * 2 - 1;
        float d = saturate((length(d2) - 0.5) / 0.9);
        o *= 1 - fxVignette * d * d;
    }
    return float4(saturate(o), c.a);
}
)";

} // namespace MyClientReplayFx
