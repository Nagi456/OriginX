// The FPS limit's line of the settings file (FpsLimitSetting.h).
#include "../FpsLimitSetting.h"
#include <cassert>
#include <cstdio>
#include <sstream>

static FpsLimitSetting Read(const wchar_t* line)
{
    std::wistringstream in(line);
    FpsLimitSetting s;
    s.Read(in);
    return s;
}

int main()
{
    assert(!FpsLimitSetting{}.on && FpsLimitSetting{}.code == 6);   // Optimization goes above the screen's rate (author 2027-01-02)
    // Files from before: on at the screen's rate was the first value of everybody, nobody's choice.
    assert(!Read(L"1 6").on && Read(L"1 6").code == 6);
    // Anything else was chosen and stays.
    assert(Read(L"1 2").on && Read(L"1 2").code == 2);
    assert(!Read(L"0 3").on && Read(L"0 3").code == 3);
    // From now on the screen's rate can be chosen and is kept.
    for (const FpsLimitSetting s : {FpsLimitSetting{true, 6}, FpsLimitSetting{false, 6}, FpsLimitSetting{true, 1}}) {
        std::wostringstream out;
        s.Write(out);
        const FpsLimitSetting back = Read(out.str().c_str());
        assert(back.on == s.on && back.code == s.code);
    }
    assert(Read(L"1 99 1").code == 6 && Read(L"1 0 1").code == 1);
    assert(!Read(L"").on && !Read(L"x y").on);   // a broken line changes nothing
    std::puts("ok fps_limit_setting");
}
