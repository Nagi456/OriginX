// The game's pixel letters, read from its font picture (font/default8.png): 16 letters to a line, 8 dots wide each.
// Up to 26.6x a line is 8 dots high. 26.71 has 12: three empty ones above the letter (Java's sheet with accents is made the
// same way), read off the author's picture of a word cut the old way, 2026-12-30. The picture itself tells which it is, so a
// texture pack made for either works. No Windows here (tests/pixel_font.cpp).
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace PixelFont
{
struct Layout { int pitch = 0, top = 0; };                    // in dots; pitch 0 = not a font picture
struct Letter { uint8_t rows[8]{}; uint8_t width = 0; };      // bit x of rows[y] is lit

// The two arrow marks outside the first 128 letters, as the game draws them; nullptr = not one of them.
inline const Letter* Mark(uint32_t ch)
{
    static constexpr Letter right{{0, 0x0f, 0x1e, 0x3c, 0x1e, 0x0f, 0, 0}, 6}, left{{0, 0x3c, 0x1e, 0x0f, 0x1e, 0x3c, 0, 0}, 6};
    return ch == 0xbb ? &right : ch == 0xab ? &left : nullptr;
}

inline bool Lit(const uint32_t* bgra, int w, int h, int x, int y)   // in dots
{
    const int px = x * (w / 16) / 8, py = y * (w / 16) / 8;
    return px < w && py < h && bgra[size_t(py) * w + px] >> 24;
}
inline Layout Find(const uint32_t* bgra, int w, int h)
{
    if (!bgra || w < 16 || w % 16) return {};
    // Every letter and digit has its eight lines, and nothing beside them.
    bool tall = h >= w / 16 * 12;
    for (int c = '0'; tall && c <= 'z'; ++c)
    {
        if (!((c <= '9') || (c >= 'A' && c <= 'Z') || c >= 'a')) continue;
        bool inside = false;
        for (int y = 0; tall && y < 12; ++y)
            for (int x = 0; x < 8; ++x)
                if (Lit(bgra, w, h, c % 16 * 8 + x, c / 16 * 12 + y)) { if (y < 3 || y == 11) tall = false; else inside = true; }
        tall = tall && inside;
    }
    if (tall) return {12, 3};
    return w == h ? Layout{8, 0} : Layout{};
}
inline std::array<Letter, 128> Read(const uint32_t* bgra, int w, int h, Layout layout)
{
    std::array<Letter, 128> out{};
    if (!bgra || !layout.pitch) return out;
    for (int c = 0; c < 128; ++c)
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x)
                if (Lit(bgra, w, h, c % 16 * 8 + x, c / 16 * layout.pitch + layout.top + y))
                {
                    out[c].rows[y] |= uint8_t(1u << x);
                    out[c].width = std::max<uint8_t>(out[c].width, uint8_t(x + 1));
                }
    return out;
}
}
