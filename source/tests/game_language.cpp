#include "GameLanguage.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <set>
#include <string>
using namespace MyClientGameLanguage;
static_assert(std::size(kLanguages) == 29);
int main() {
    assert(Find("ja_JP") == 0);   // first in the list (user, 2026-11-30: 9th was too far down to find)
    assert(Find("en_US") == 1);
    assert(Find("uk_UA") == 28);
    assert(Find("xx_XX") == -1);
    assert(Find("") == -1);
    std::set<std::string> seen;
    for (const auto& l : kLanguages) {
        const std::string code = l.code;
        assert(code.size() == 5 && code[2] == '_');
        assert(seen.insert(code).second);
        assert(l.native && *l.native && l.english && *l.english);
    }
    assert(ValidCode("ja_JP"));
    assert(!ValidCode("ja-jp"));
    assert(!ValidCode(""));
    assert(QuickSwitchTarget("en_US", "ja_JP") == "ja_JP");
    assert(QuickSwitchTarget("ja_JP", "ja_JP") == "");
    assert(QuickSwitchTarget("ja_JP", "") == "");
    assert(QuickSwitchTarget("", "ja_JP") == "ja_JP");
    assert(QuickSwitchTarget("en_US", "xx_XX") == "");
    // A request is taken once per number, its code bounded to the 16-byte field.
    {
        char request[16] = "ja_JP"; uint32_t done = 0; std::string code;
        assert(TakeRequest(request, 1, done, code) && code == "ja_JP" && done == 1);
        assert(!TakeRequest(request, 1, done, code));            // the same number again: nothing
        char full[16]; for (char& c : full) c = 'a';             // no NUL: cut at 16, never read past
        assert(TakeRequest(full, 2, done, code) && code.size() == 16 && done == 2);
        assert(!TakeRequest(request, 0, done = 0, code));        // 0 = no request yet
    }
    {
        char out[16]; std::memset(out, 'x', sizeof out);
        CopyCode(out, "en_US"); assert(std::string(out) == "en_US");
        CopyCode(out, "abcdefghijklmnopqrstuvwxyz"); assert(std::strlen(out) == 15 && out[15] == 0);
    }
    // HUD: what the DLL's flags mean (0 unknown, 1 switchable, 2 not available, 3 last request refused).
    assert(HudState(false, 1u, false) == 0);
    assert(HudState(true, 0u, false) == 2);
    assert(HudState(true, 1u, false) == 1);
    assert(HudState(true, 3u, false) == 3);
    assert(HudState(true, 2u, false) == 2);
    assert(HudState(false, 0u, true) == 4);   // a DLL of another channel version (the game started before an update): restart
    assert(HudState(true, 3u, true) == 4);
    assert(CanSwitch(1) && CanSwitch(3) && !CanSwitch(0) && !CanSwitch(2) && !CanSwitch(4));
    assert(std::wstring(StateNote(0)) == L"Waiting for the game");
    assert(std::wstring(StateNote(2)) == L"Not available on this game version yet");
    assert(std::wstring(StateNote(4)) == L"Restart Minecraft to use this");
    assert(StateNote(1) == nullptr && StateNote(3) == nullptr);
    // HUD: a language asked for counts as the current one until the DLL says it ran that request (or 5 s pass), so a
    // second quick press of the Switch key goes back instead of finding nothing to switch to.
    assert(ShownLanguage("en_US", "ja_JP", 7, 6, 1000, 1500) == "ja_JP");   // asked, not run yet
    assert(ShownLanguage("ja_JP", "ja_JP", 7, 7, 1000, 1500) == "ja_JP");   // run
    assert(ShownLanguage("en_US", "ja_JP", 7, 7, 1000, 1500) == "en_US");   // run but the game kept en_US (refused)
    assert(ShownLanguage("en_US", "ja_JP", 7, 6, 1000, 6001) == "en_US");   // no answer in 5 s
    assert(ShownLanguage("en_US", "", 0, 0, 0, 1500) == "en_US");           // nothing asked
    assert(QuickSwitchTarget(ShownLanguage("en_US", "ja_JP", 7, 6, 1000, 1010), "en_US") == "en_US");
    // DLL: a switch counts only when the game reads back the language asked for (a code the game does not support is
    // kept out by the game itself, not only by the table above).
    assert(GameTook("ja_JP", "ja_JP"));
    assert(!GameTook("ja_JP", "en_US"));
    assert(!GameTook("ja_JP", ""));
    assert(!GameTook("", ""));
    // set threw / read-back threw / read back: only a set that threw or a read-back of another code is a refusal.
    assert(SwitchFailed(true, false, "ja_JP", ""));
    assert(!SwitchFailed(false, false, "ja_JP", "en_US"));   // the read-back threw: counts as switched
    assert(!SwitchFailed(false, true, "ja_JP", "ja_JP"));
    assert(SwitchFailed(false, true, "ja_JP", "en_US"));
    // HUD: one press followed until the game answers; the toast comes from the answer, not the press.
    {
        Press p;
        assert(Step(p, 0, 1u, 0) == PressStep::Idle);
        p = {"ja_JP", "en_GB", 1000, 0};
        assert(Step(p, 0, 1u, 1000) == PressStep::Send);       // not sent yet (the channel was busy): try again
        assert(Step(p, 0, 1u, 2000) == PressStep::Send);
        assert(Step(p, 0, 1u, 2001) == PressStep::Busy);       // still busy after 1 s: give up and say so
        p.seq = 7;
        assert(Step(p, 6, 1u, 1500) == PressStep::Wait);
        assert(Step(p, 7, 1u, 1500) == PressStep::Switched);
        assert(Step(p, 7, 3u, 1500) == PressStep::Refused);    // LangFailed with this request's number
        assert(Step(p, 6, 1u, 6001) == PressStep::NoAnswer);
        assert(Step(p, 7, 1u, 9000) == PressStep::Switched);   // the answer counts even when looked at late
        assert(Step(p, 0, 1u, 1500) == PressStep::Wait);       // a restarted DLL (numbers back to 0) is waited for
    }
    {
        // The game draws item counts in its pixel font, except in the languages it draws with its smooth font.
        assert(PixelDigits("en_US") && PixelDigits("de_DE") && PixelDigits("ru_RU"));
        assert(!PixelDigits("ja_JP") && !PixelDigits("ko_KR") && !PixelDigits("zh_CN") && !PixelDigits("zh_TW"));
        assert(!PixelDigits("") && !PixelDigits("xx_YY"));   // unknown (an older DLL): the HUD font as before
    }
    std::puts("PASS: game language table");
}
