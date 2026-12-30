// 2026-12-30: the recorded player stood there without its armour: a server tells you about your own as window 120 only.
#undef NDEBUG
#include "../ReplayArmor.h"
#include <cassert>
#include <cstdio>
#include <string>
int main()
{
    const auto bytes = [](const char* hex) { std::string s; for (; hex[0]; hex += 2) { unsigned v = 0; std::sscanf(hex, "%2x", &v); s.push_back(char(v)); } return s; };
    const std::string none(8, '\0');
    const std::string legs = bytes("5e01010000018a01003affff010a0000090400656e63680a01000000020200696411000203006c766c0a0000010b00556e627265616b61626c6501000000000000000000");
    ReplayArmor a;
    assert(a.Packet(7).empty());                                              // nothing known: nothing said
    assert(!a.Record(bytes("317701") + none + std::string(10, '\0')));        // the other hand's window
    assert(!a.Record(bytes("317805") + none + none + none + none + none + std::string(10, '\0')));   // no armour is what it looks like already
    assert(a.Record(bytes("3278020000") + legs));                             // one slot, from the author's game
    assert(a.Packet(7) == std::string("\x20\x07") + none + none + legs + none + none);
    assert(!a.Record(bytes("3278020000") + legs));                            // the same again
    assert(!a.Record((bytes("3278010000") + legs).substr(0, 40)));            // cut off
    assert(!a.Record(bytes("3278090000") + legs));                            // no such place
    assert(!a.Record(bytes("3200020000") + legs));                            // the hotbar
    assert(a.Record(bytes("317804") + legs + none + none + none + std::string(10, '\0')));
    assert(a.Packet(300) == std::string("\x20\xac\x02") + legs + none + none + none + none);
    assert(a.Record(bytes("317804") + none + none + none + none + std::string(10, '\0')) && a.Packet(1) == std::string("\x20\x01") + std::string(40, '\0'));
    a.Clear(); assert(a.Packet(7).empty());
    std::puts("replay armor ok");
}
