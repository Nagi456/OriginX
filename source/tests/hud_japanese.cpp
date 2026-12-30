// The HUD's Japanese state texts (HudJapanese.h).
#include "HudJapanese.h"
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
    }
    assert(Note(L"Waiting for the game", true) == L"ゲームを待っています");
    assert(Note(L"Waiting for the game", false) == L"Waiting for the game");
    assert(Note(L"Not on this version", true) == L"この版では使えません");
    assert(Note(L"Something new", true) == L"Something new");   // no entry: the English text
    std::puts("PASS: HUD Japanese texts");
}
