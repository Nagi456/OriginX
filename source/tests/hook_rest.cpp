// HookRest.h (test366): a hook of a busy game function rests while its feature has not been used for a minute.
#include "../HookRest.h"

#include <cassert>
#include <iostream>

int main()
{
    using MyClientHook::HookRest;
    using Do = HookRest::Do;
    HookRest h;
    assert(h.Next(false, 0) == Do::Nothing);              // never put in: nothing to take out
    assert(h.Next(true, 100) == Do::Nothing);             // put in by its own code when first used
    h.Installed();
    assert(h.Next(true, 200) == Do::Nothing);
    assert(h.Next(false, 1000) == Do::Nothing);           // just hidden
    assert(h.Next(false, 1000 + HookRest::kRestAfterMs - 1) == Do::Nothing);
    assert(h.Next(false, 1000 + HookRest::kRestAfterMs) == Do::Disable);
    assert(h.Next(false, 900000) == Do::Nothing);         // once
    assert(h.Next(true, 900100) == Do::Enable);           // used again: back at once
    assert(h.Next(true, 900200) == Do::Nothing);
    assert(h.Next(false, 901000) == Do::Nothing);         // shown and hidden again: the minute starts anew
    assert(h.Next(true, 930000) == Do::Nothing);
    assert(h.Next(false, 940000) == Do::Nothing);
    assert(h.Next(false, 940000 + HookRest::kRestAfterMs) == Do::Disable);
    std::cout << "hook rest: ok\n";
}
