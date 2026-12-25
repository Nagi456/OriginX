#pragma once
#include <algorithm>

namespace ClosetLayout {
inline int CapeSlot(int cape) { return cape == 2 ? 1 : cape == 1 ? 2 : cape; }
struct Card { float x, width; };
inline Card CapeCard(float left, float right, int cape, int count = 9)
{
    const float available = std::max(0.f, right - left);
    const float margin = std::min(20.f, available / 8);
    const float gap = std::min(10.f, available / 20);
    const float width = (available - 2 * margin - (count - 1) * gap) / count;
    return {left + margin + CapeSlot(cape) * (width + gap), width};
}
struct GridCard { float x, y, width, height; };
inline constexpr float CapeGridTop = 160.f, VisibilityTop = 424.f;
inline GridCard CapeGrid(float left, float right, float top, int slot)
{
    constexpr int columns = 5;
    constexpr float height = 124.f, rowGap = 8.f;
    const auto card = CapeCard(left, right, CapeSlot(slot % columns), columns);
    return {card.x, top + (slot / columns) * (height + rowGap), card.width, height};
}
}
