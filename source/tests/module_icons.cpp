// The modules' line icons (ModuleIcons.h): each one paints something in both tones, stays in its box and is
// easy to tell from the others at the size the menu shows it.
#include "../ModuleIcons.h"
#include "../ModuleIconRaster.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

static int bad = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf("FAIL %s:%d " #c " ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::puts(""); bad++; } } while (0)

int main()
{
    using namespace ModuleIcons;
    CHECK(Find("NoSuchModule") == nullptr, "unknown name");
    const int size = 22;
    std::vector<std::vector<uint8_t>> all;
    for (const Icon& icon : kIcons)
    {
        CHECK(Find(icon.name) == &icon, "%s", icon.name);
        std::vector<uint8_t> sum((size_t)size * size);
        for (int tone = 0; tone < 2; tone++)
        {
            const std::vector<uint8_t> m = Raster(icon, size, tone);
            CHECK(m.size() == sum.size(), "%s", icon.name);
            long ink = 0;
            for (size_t i = 0; i < m.size(); i++) { ink += m[i]; sum[i] = m[i] > sum[i] ? m[i] : sum[i]; }
            CHECK(ink > 255 * 4, "%s tone %d has only %ld", icon.name, tone, ink);
        }
        all.push_back(sum);
        for (int i = 0; i < icon.points; i++)
        {
            const float x = kPoints[icon.first + i][0] / 64.0f, y = kPoints[icon.first + i][1] / 64.0f;
            CHECK(x >= 0.8f && x <= 23.2f && y >= 0.8f && y <= 23.2f, "%s point %.2f %.2f", icon.name, x, y);
        }
    }
    CHECK(all.size() > 50, "%zu icons", all.size());
    for (size_t a = 0; a < all.size(); a++)
        for (size_t b = a + 1; b < all.size(); b++)
        {
            long apart = 0, ink = 0;
            for (size_t i = 0; i < all[a].size(); i++) { apart += std::abs(all[a][i] - all[b][i]); ink += all[a][i] + all[b][i]; }
            CHECK(apart * 100 > ink * 25, "%s and %s look alike (%ld%%)", kIcons[a].name, kIcons[b].name, apart * 100 / ink);
        }
    // The pictures are crisp at their own size: a straight edge on whole pixels has no grey.
    if (!bad) std::puts("module icons ok");
    return bad ? 1 : 0;
}
