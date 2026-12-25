// The HUD's Japanese explanations (HudJapanese.h).
#include "HudJapanese.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <set>
#include <string>

int main()
{
    using namespace HudJapanese;
    std::set<std::wstring_view> seen;
    for (const Entry& e : kEntries)
    {
        assert(!e.en.empty() && !e.ja.empty());
        assert(seen.insert(e.en).second);   // one entry per English text
        // The description's line break stays where the English one has it.
        assert(std::count(e.en.begin(), e.en.end(), L'|') == std::count(e.ja.begin(), e.ja.end(), L'|'));
    }
    assert(Note(L"Hold it to zoom. Right-click to reset", true) == L"押している間ズーム。右クリックで元に戻す");
    assert(Note(L"Hold it to zoom. Right-click to reset", false) == L"Hold it to zoom. Right-click to reset");
    assert(Note(L"Not on this version", true) == L"この版では使えません");
    assert(Note(L"Something new", true) == L"Something new");   // no entry: the English text
    std::puts("PASS: HUD Japanese explanations");
}
