#pragma once
// 2026-12-09 (26.70 version update): every game vtable slot the DLL calls is read through SlotEntry, so one run on a
// known game build can report which vtable and which function each layout slot reached ("Layout probe:" log lines,
// set up by MyClientStart::Load). With no game headers for a new build, those vtables are what the slots of the new
// build are matched against (docs/version-update.md). Null in the tests: then this is only table[slot].
namespace MyClientGame {
inline void (*vtableProbe)(void* const* table, unsigned slot) = nullptr;
inline void* SlotEntry(void* const* table, unsigned slot)
{
    if (vtableProbe) vtableProbe(table, slot);
    return table[slot];
}
}  // namespace MyClientGame
