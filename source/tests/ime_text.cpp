// The text shown after a box's typed text while Japanese input converts (ImeText.h).
#include "ImeText.h"
#include <cassert>
#include <cstdio>

int main()
{
    using MyClientIme::Tail;
    // Not typing in this box: nothing, even while something converts elsewhere.
    assert(Tail(L"にほんご", false, true).empty());
    // Typing: the text being converted, then the caret when it blinks on.
    assert(Tail(L"にほんご", true, true) == L"にほんご|");
    assert(Tail(L"にほんご", true, false) == L"にほんご");
    assert(Tail(L"", true, true) == L"|");
    assert(Tail(L"", true, false).empty());

    // A confirmed word goes into the box as typed characters: control characters are dropped.
    assert(MyClientIme::Typed(L"日本語") == L"日本語");
    assert(MyClientIme::Typed(L"a\rb\nc\x7f") == L"abc");
    std::puts("PASS: Japanese input text");
}
