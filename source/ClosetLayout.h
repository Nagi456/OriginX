#pragma once

// The Skins page's Cape tab in panel units (GlassLayout). Left: the card with the player seen from behind, wearing the
// cape. Right: the capes as a fan with small ones under it (author 2026-12-31, look D), and the three switches.
// Drawing and the click handler use the same rectangles.
namespace ClosetLayout {
// None, the capes every member may wear (Member, then 9..12), Founder (1), then the others as numbered.
inline int CapeSlot(int cape) { return cape == 0 ? 0 : cape == 2 ? 1 : cape >= 9 ? cape - 7 : cape == 1 ? 6 : cape + 4; }
struct Card { float x, y, width, height; };
inline constexpr float Top = 132, DollWidth = 282, DollHeight = 525;
inline Card DollCard(float left) { return {left, Top, DollWidth, DollHeight}; }
inline Card DollModel(float left) { return {left + 10, Top + 14, DollWidth - 20, 412}; }
inline Card DollHint(float left) { return {left, Top + 430, DollWidth, 16}; }
inline Card DollName(float left) { return {left, Top + 456, DollWidth, 28}; }
inline Card DollState(float left) { return {left, Top + 486, DollWidth, 20}; }

// The capes: a fan of large ones (CapeFan.h) round (FanMiddle, FanCentre), the middle one's name, and small ones under it,
// those for everyone and those of a role in two groups.
inline constexpr int Capes = 13, FreeCapes = 6;
inline constexpr float FanCentre = Top + 114, ThumbHeight = 66, ThumbTop = Top + 295, ThumbBottom = ThumbTop + ThumbHeight + 9;
inline int SlotCape(int slot) { return slot == 0 ? 0 : slot == 1 ? 2 : slot < FreeCapes ? slot + 7 : slot == 6 ? 1 : slot - 4; }
inline float FanMiddle(float left, float right) { return (left + DollWidth + 20 + right) / 2; }
inline Card FanName(float left, float right) { return {FanMiddle(left, right) - 120, Top + 233, 240, 28}; }
inline Card Thumb(float left, float right, int slot)
{
    constexpr float gap = 5, between = 18, width = ThumbHeight / 1.6f;
    const float x = left + DollWidth + 20, spare = (right - x - Capes * width - (Capes - 2) * gap - between) / (Capes - 2);
    return {x + slot * (width + gap + spare) + (slot >= FreeCapes ? between - gap - spare : 0), ThumbTop, width, ThumbHeight};
}
inline Card GroupTitle(float left, float right, int group) { return {Thumb(left, right, group ? FreeCapes : 0).x, Top + 269, 200, 16}; }

inline Card SwitchRow(float left, float right, int row)
{
    const float x = left + DollWidth + 20;
    return {x, Top + 418 + row * 36.f, right - x, 32};
}
}
