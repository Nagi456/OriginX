#include "../FloatTheme.h"
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <string>

using FloatTheme::Id;

static int Channel(uint32_t c, int shift) { return static_cast<int>((c >> shift) & 0xFF); }

static bool Near(uint32_t a, uint32_t b, int tolerance)
{
    for (int s : {0, 8, 16, 24})
        if (std::abs(Channel(a, s) - Channel(b, s)) > tolerance) return false;
    return true;
}

static uint32_t Mix(uint32_t a, uint32_t b)
{
    uint32_t out = 0;
    for (int s : {0, 8, 16, 24}) out |= static_cast<uint32_t>((Channel(a, s) + Channel(b, s) + 1) / 2) << s;
    return out;
}

int main()
{
    const int count = static_cast<int>(Id::Count);
    assert(count == 10);
    const char* names[] = {"Classic", "Classic Dark", "Sakura", "Ocean", "Amethyst",
                           "Ember", "Frost", "Glass", "Neon", "Aurora"};
    for (int i = 0; i < count; ++i) {
        const std::wstring n = FloatTheme::Name(static_cast<Id>(i));
        assert(n == std::wstring(names[i], names[i] + std::char_traits<char>::length(names[i])));
    }
    assert(FloatTheme::Clamp(-1) == Id::Sakura);
    assert(FloatTheme::Clamp(10) == Id::Sakura);
    assert(FloatTheme::Clamp(3) == Id::Ocean);

    for (int i = 0; i < count; ++i) {
        const Id t = static_cast<Id>(i);
        const FloatTheme::Style& st = FloatTheme::Of(t);

        // Panel: a nine-slice source at 4 px per UI unit with a whole number of UI units.
        const FloatTheme::Image p = FloatTheme::Panel(t);
        assert(p.w == p.h && p.w == 2 * p.slice + 4);
        assert(p.slice == (st.radius + 3) * 4);
        assert(p.rgba.size() == static_cast<size_t>(p.w) * p.h);
        const uint32_t centre = p.rgba[static_cast<size_t>(p.h / 2) * p.w + p.w / 2];
        assert(Near(centre, Mix(st.fillTop, st.fillBottom), 2));
        const uint32_t corner = p.rgba[0];
        if (st.radius >= 3) assert((corner >> 24) == 0);
        if (t == Id::Classic) assert((corner >> 24) == 0xFF);

        // Slot and its selected version: same size, the selected one carries an accent ring.
        const FloatTheme::Image s = FloatTheme::Slot(t);
        const FloatTheme::Image sel = FloatTheme::Selected(t);
        assert(s.w == 72 && s.h == 72 && sel.w == 72 && sel.h == 72);
        assert(s.rgba.size() == 72u * 72u && sel.rgba.size() == 72u * 72u);
        bool ringDiffers = false, hasAccent = false;
        for (int y = 0; y < 72; ++y)
            for (int x = 0; x < 72; ++x) {
                const size_t k = static_cast<size_t>(y) * 72 + x;
                const bool ring = x < 6 || y < 6 || x >= 66 || y >= 66;
                if (ring && sel.rgba[k] != s.rgba[k]) ringDiffers = true;
                if (Near(sel.rgba[k], st.accent, 2)) hasAccent = true;
            }
        assert(ringDiffers && hasAccent);
        // The middle of the slot stays the slot (the item sits there).
        assert(sel.rgba[36 * 72 + 36] == s.rgba[36 * 72 + 36]);

        // Decoration: only for themes that have one.
        const FloatTheme::Image d = FloatTheme::Decoration(t);
        if (st.deco == FloatTheme::Deco::None) assert(d.rgba.empty());
        else {
            assert(d.w == 64 && d.h == 64 && d.rgba.size() == 64u * 64u);
            bool any = false;
            for (uint32_t c : d.rgba) if ((c >> 24) != 0) any = true;
            assert(any);
        }
    }
    assert(FloatTheme::Decoration(Id::Classic).rgba.empty());
    assert(!FloatTheme::Decoration(Id::Sakura).rgba.empty());
    std::cout << "float_theme ok\n";
}
