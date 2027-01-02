// The game's font picture, cut into letters. 26.71 draws them in squares 12 high instead of 8: "Replays" came out as pieces of
// other letters (author's picture, 2026-12-30).
#undef NDEBUG
#include "../PixelFont.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <string>
// A stand-in alphabet: every letter and digit is 7 rows, its own pattern under a full top line; g, j, p, q, y reach one lower.
static int Row(int c, int row)
{
    const bool low = c >= 'a' && c <= 'z', tail = std::string("gjpqy").find(char(c)) != std::string::npos;
    if (low && row < 2) return 0;
    if (row == 7) return tail ? 0x1f : 0;
    return row == (low ? 2 : 0) ? 0x1f : ((c * 7 + row * 11) & 0x1f) | 1;
}
static std::vector<uint32_t> Sheet(int w, int h, int pitch, int top, int dot)
{
    std::vector<uint32_t> px(size_t(w) * h);
    for (int c = 33; c < 127; ++c) if (std::isalnum(c))
        for (int r = 0; r < 8; ++r) for (int x = 0; x < 5; ++x) if (Row(c, r) >> x & 1)
            for (int i = 0; i < dot * dot; ++i)
                px.at(size_t((c / 16 * pitch + top + r) * dot + i / dot) * w + (c % 16 * 8 + x) * dot + i % dot) = 0xffffffff;
    return px;
}
int main()
{
    using namespace PixelFont;
    struct { int w, h, pitch, top; } sheets[] = {{128, 128, 8, 0}, {256, 256, 8, 0}, {1024, 1024, 8, 0}, {128, 128, 12, 3}, {256, 256, 12, 3}, {128, 192, 12, 3}, {512, 768, 12, 3}};
    for (const auto& s : sheets)
    {
        const auto px = Sheet(s.w, s.h, s.pitch, s.top, s.w / 128);
        const Layout l = Find(px.data(), s.w, s.h);
        assert(l.pitch == s.pitch && l.top == s.top);
        const auto letters = Read(px.data(), s.w, s.h, l);
        for (int c = 33; c < 127; ++c) if (std::isalnum(c))
            for (int r = 0; r < 8; ++r) assert(letters[c].rows[r] == Row(c, r));
        assert(letters['A'].width == 5 && letters['!'].width == 0);
    }
    // not a font picture: nothing to read, and nothing read outside it
    const std::vector<uint32_t> none(128 * 128);
    assert(Find(none.data(), 128, 128).pitch == 8 && Read(none.data(), 128, 128, {8, 0})['A'].width == 0);
    assert(!Find(none.data(), 128, 100).pitch && !Find(none.data(), 100, 100).pitch && !Find(none.data(), 0, 0).pitch && !Find(nullptr, 128, 128).pitch);
    // The Hive starts its lines with U+00BB: the game draws a filled arrow there (read off the author's picture, 2027-01-01).
    const Letter* arrow = Mark(0xbb); const Letter* back = Mark(0xab);
    assert(arrow && back && arrow->width == 6 && back->width == 6 && !Mark('a') && !Mark(0x3042));
    const char* rows[8] = {"......", "####..", ".####.", "..####", ".####.", "####..", "......", "......"};
    for (int y = 0; y < 8; ++y) for (int x = 0; x < 6; ++x) {
        assert((arrow->rows[y] >> x & 1) == (rows[y][x] == '#'));
        assert((back->rows[y] >> (5 - x) & 1) == (rows[y][x] == '#'));
    }
    std::puts("pixel font ok");
}
