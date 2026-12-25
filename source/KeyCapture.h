#pragma once
// What a pressed key does while a keybind row waits for one ("Press a key...").

namespace KeyCapture
{
// The key to store, or -1 to refuse the key (a module may not take a reserved key).
// Esc, Delete and Backspace clear the keybind (2026-12-09, author: Esc clears, it no longer cancels);
// the menu key goes back to G, since the menu could not be opened without one.
inline int Result(int vk, bool menuKey, bool reserved)
{
    if (vk == 0x1B || vk == 0x2E || vk == 0x08)   // VK_ESCAPE, VK_DELETE, VK_BACK
        return menuKey ? 'G' : 0;
    if (!menuKey && reserved)
        return -1;
    return vk;
}
}
