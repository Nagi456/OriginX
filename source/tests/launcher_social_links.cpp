// Home's four links, bottom right (author, 2026-12-30: look A; Discord, YouTube, X, TikTok).
#undef NDEBUG
#include "../launcher/SocialLinks.h"
#include <cassert>
#include <cstdio>
#include <set>
#include <string>
int main()
{
    using namespace SocialLinks;
    static_assert(kCount == 4);
    assert(std::wstring(kLinks[0].url) == L"https://discord.gg/dMGJFnD2dd");
    assert(std::wstring(kLinks[1].url) == L"https://www.youtube.com/@nagi4099");
    assert(std::wstring(kLinks[2].url) == L"https://x.com/Aoiaoi456789");
    assert(std::wstring(kLinks[3].url) == L"https://www.tiktok.com/@sakusan456456");
    // In the launcher's own units (1164 x 750): in a row, inside the window, clear of the update bar (352..812, 682..732).
    for (int i = 0; i < kCount; ++i)
    {
        const Place p = At(i);
        assert(p.x > 812 + 20 && p.x + kSize <= 1164 - 20 && p.y > 680 && p.y + kSize <= 750 - 14);
        assert(i == 0 || p.x >= At(i - 1).x + kSize + 8);
        assert(Hit(p.x + kSize / 2, p.y + kSize / 2) == i);
    }
    assert(Hit(At(0).x - 1, At(0).y + 5) == -1 && Hit(At(0).x + kSize + 2, At(0).y + 5) == -1 && Hit(600, 700) == -1);
    std::set<std::string> shapes;
    for (int i = 0; i < kCount; ++i)
        for (int size : {14, 19, 23, 46})
        {
            const auto m = Mask(i, size);
            assert(m.size() == size_t(size) * size);
            int ink = 0, soft = 0; for (auto v : m) { ink += v; soft += v && v != 255; }
            assert(ink > 255 * size * size / 5 && ink < 255 * size * size * 9 / 10 && soft > 4);   // a shape with smooth edges
            if (size == 46) shapes.insert(std::string(m.begin(), m.end()));
        }
    assert(shapes.size() == 4);
    const auto tube = Mask(1, 48);   // YouTube: the play sign in the middle is a hole
    assert(tube[24 * 48 + 23] == 0 && tube[24 * 48 + 5] == 255);
    assert(Mask(0, 0).empty() && Mask(9, 20).empty());
    std::puts("launcher social links ok");
}
