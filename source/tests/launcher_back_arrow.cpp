// The arrow of the button that leads from Settings back to Home (author, 2026-12-30: look A).
#undef NDEBUG
#include "../launcher/BackArrow.h"
#include <cassert>
#include <cstdio>
int main()
{
    for (const int size : {14, 20, 25, 40})
    {
        const auto m = BackArrow::Mask(size);
        assert(m.size() == size_t(size) * size);
        int left = size, right = -1, top = size, bottom = -1, soft = 0;
        for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x)
        {
            const int v = m[size_t(y) * size + x];
            assert(v == m[size_t(size - 1 - y) * size + x]);                      // as high above the middle as below it
            soft += v && v != 255;
            if (v > 127) { left = std::min(left, x); right = std::max(right, x); top = std::min(top, y); bottom = std::max(bottom, y); }
        }
        assert(soft > 6 && left > 0 && right < size - 1 && top > 0 && bottom < size - 1);   // smooth, and nothing cut off
        assert(m[size_t(size / 2) * size + left] > 100 && m[size_t(size / 2) * size + right] < 60);   // the tip points left
        assert(bottom - top > right - left);
    }
    assert(BackArrow::Mask(0).empty() && BackArrow::Mask(-3).empty());
    std::puts("launcher back arrow ok");
}
