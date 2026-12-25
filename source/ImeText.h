#pragma once
// Japanese input (IME) in the HUD's text boxes (user, 2026-11-30: typing Japanese in the preset name box was impossible:
// Windows' own conversion window opened at the screen's top-left and nothing reached the box). The HUD draws the text
// being converted itself, inside the box, and a confirmed word is typed into the box like keys.
#include <string>

namespace MyClientIme {
// What follows a box's typed text: the text being converted and the caret, only in the box being typed in.
inline std::wstring Tail(const std::wstring& composing, bool typingHere, bool caretOn)
{
    if (!typingHere) return {};
    return caretOn ? composing + L"|" : composing;
}

// A confirmed word, as the characters typed into the box (control characters dropped, as the boxes do for keys).
inline std::wstring Typed(const std::wstring& result)
{
    std::wstring out;
    for (wchar_t c : result)
        if (c >= 32 && c != 127) out.push_back(c);
    return out;
}
}  // namespace MyClientIme
