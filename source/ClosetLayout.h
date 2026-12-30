#pragma once

// The Skins page's Cape tab in panel units (GlassLayout). Left: the card with the player seen from behind, wearing the
// cape. Right: the capes, five in a row, and the three switches under them (author 2026-12-29, look A).
// Drawing and the click handler use the same rectangles.
namespace ClosetLayout {
inline int CapeSlot(int cape) { return cape == 2 ? 1 : cape == 1 ? 2 : cape; }
struct Card { float x, y, width, height; };
inline constexpr float Top = 132, DollWidth = 282, DollHeight = 525;
inline Card DollCard(float left) { return {left, Top, DollWidth, DollHeight}; }
inline Card DollModel(float left) { return {left + 10, Top + 14, DollWidth - 20, 412}; }
inline Card DollHint(float left) { return {left, Top + 430, DollWidth, 16}; }
inline Card DollName(float left) { return {left, Top + 456, DollWidth, 28}; }
inline Card DollState(float left) { return {left, Top + 486, DollWidth, 20}; }

inline constexpr int Columns = 5;
inline Card CapeTile(float left, float right, int slot)
{
    constexpr float gap = 10, height = 192;
    const float x = left + DollWidth + 20, width = (right - x - (Columns - 1) * gap) / Columns;
    return {x + (slot % Columns) * (width + gap), Top + (slot / Columns) * (height + gap), width, height};
}
// Inside a tile: the cape (10 x 16), its name and its state.
inline Card CapeFace(const Card& tile) { return {tile.x + (tile.width - 85) / 2, tile.y + 11, 85, 136}; }
inline Card TileName(const Card& tile) { return {tile.x, tile.y + 151, tile.width, 18}; }
inline Card TileState(const Card& tile) { return {tile.x, tile.y + 170, tile.width, 15}; }

inline Card SwitchRow(float left, float right, int row)
{
    const float x = left + DollWidth + 20;
    return {x, Top + 418 + row * 36.f, right - x, 32};
}
}
