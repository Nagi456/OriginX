#include "../ShulkerChannel.h"
#include <cassert>
#include <cstring>
using namespace MyClientShulker;
int main() {
    assert(IsShulkerBox("minecraft:undyed_shulker_box") && IsShulkerBox("minecraft:red_shulker_box"));
    assert(!IsShulkerBox("minecraft:chest") && !IsShulkerBox("minecraft:shulker_shell"));
    Collector c;
    assert(c.Begin("minecraft:blue_shulker_box"));
    c.Add("minecraft:diamond", 10); c.Add("minecraft:diamond", 5); c.Add("minecraft:stick", 64);
    const auto& r = c.Result();
    assert(r.boxCount == 1 && std::strcmp(r.boxes[0].name, "blue_shulker_box") == 0);
    assert(r.boxes[0].used == 3 && r.boxes[0].typeCount == 2);
    assert(std::strcmp(r.boxes[0].items[0].name, "diamond") == 0 && r.boxes[0].items[0].count == 15);
    // More distinct types than fit: extras are dropped but still counted as used slots.
    Collector d; d.Begin("minecraft:shulker_box");
    char n[16];
    for (int i = 0; i < 20; i++) { std::snprintf(n, sizeof n, "minecraft:i%d", i); d.Add(n, 1); }
    assert(d.Result().boxes[0].typeCount == MaxTypes && d.Result().boxes[0].used == 20 && d.Valid());
    // Box limit and invalid counts.
    Collector e; for (uint32_t i = 0; i < MaxBoxes; i++) assert(e.Begin("minecraft:shulker_box"));
    assert(!e.Begin("minecraft:shulker_box") && e.Result().boxCount == MaxBoxes);
    e.Add("minecraft:stick", 1);   // ignored: no current box
    Collector f; f.Begin("minecraft:shulker_box"); f.Add("", 3); assert(!f.Valid());
    Collector g; g.Begin("minecraft:shulker_box"); g.Add("minecraft:stick", 300); assert(!g.Valid());
    Shared s{}; s.magic = Magic; s.version = Version; s.size = sizeof(Shared); s.pid = 7;
    assert(Valid(s, 7) && !Valid(s, 8));
    assert(Fresh(1000, 1500) && !Fresh(0, 1500) && !Fresh(1000, 4000));
    // Hover popup header: own magic, so a list snapshot never passes as a hover one.
    Hover h{}; h.magic = HoverMagic; h.version = HoverVersion; h.size = sizeof(Hover); h.pid = 7;
    assert(Valid(h, 7) && !Valid(h, 8));
    h.magic = Magic; assert(!Valid(h, 7));
    assert(HoverFresh(1000, 1200) && !HoverFresh(0, 1200) && !HoverFresh(1000, 1400) && !HoverFresh(1500, 1200));
    // v2 hover: one entry per slot, a taken slot keeps its first stack, bad entries are refused.
    HoverBox b{};
    assert(PutSlot(b, 0, "minecraft:deepslate", 64) && PutSlot(b, 26, "minecraft:light_gray_stained_glass_pane", 3));
    assert(PutSlot(b, 0, "minecraft:stone", 1) && std::strcmp(b.slots[0].name, "deepslate") == 0 && b.slots[0].count == 64);
    assert(std::strcmp(b.slots[26].name, "light_gray_stained_glass_pane") == 0 && b.used == 2);
    assert(PutSlot(b, 5, "minecraft:stick", 0) && b.used == 2);   // empty entry: nothing to place
    assert(!PutSlot(b, 27, "minecraft:stick", 1) && !PutSlot(b, -1, "minecraft:stick", 1));
    assert(!PutSlot(b, 3, "", 1) && !PutSlot(b, 3, "minecraft:stick", 256));
    // Enchantment glint: one bit per slot in `glint` (0 from a DLL that predates it).
    HoverBox gb{};
    assert(PutSlot(gb, 2, "minecraft:diamond_sword", 1, true) && PutSlot(gb, 3, "minecraft:diamond_sword", 1));
    assert(Glints(gb, 2) && !Glints(gb, 3));
    assert(PutSlot(gb, 26, "minecraft:stick", 1, true) && Glints(gb, 26));
    assert(PutSlot(gb, 2, "minecraft:stone", 1) && Glints(gb, 2));          // the slot keeps its first stack and its glint
    assert(PutSlot(gb, 4, "minecraft:stone", 1, false) && PutSlot(gb, 4, "minecraft:stone", 1, true) && !Glints(gb, 4));
    assert(PutSlot(gb, 7, "minecraft:stick", 0, true) && !Glints(gb, 7));   // empty entry: no glint either
    assert(!Glints(gb, 27) && !Glints(gb, -1));
    // Items the game always draws with the glint, enchanted or not.
    assert(AlwaysGlints("minecraft:enchanted_golden_apple") && AlwaysGlints("experience_bottle") &&
           AlwaysGlints("minecraft:nether_star") && AlwaysGlints("minecraft:enchanted_book"));
    assert(!AlwaysGlints("minecraft:golden_apple") && !AlwaysGlints("minecraft:book") && !AlwaysGlints(""));
    assert(PutSlot(gb, 8, "minecraft:nether_star", 1) && Glints(gb, 8));
    // The popup's GUI pixel: the game's own GUI scale (x100) when the DLL sent one, else 2 x the HUD scale.
    assert(GuiPixel(300, 1.0f) == 3 && GuiPixel(400, 1.0f) == 4 && GuiPixel(250, 1.0f) == 3 && GuiPixel(240, 1.0f) == 2);
    assert(GuiPixel(0, 1.0f) == 2 && GuiPixel(0, 1.5f) == 3 && GuiPixel(0, 0.1f) == 1);
    assert(GuiPixel(50, 1.0f) == 2 && GuiPixel(5000, 1.0f) == 2);           // nonsense from the game: fallback
    // The HUD is not DPI aware: at 125% Windows stretches its pixels by 1.25, so the game's 5 is 4 HUD pixels
    // (author 2026-11-29, 26.62.1 at 125%: the popup's slots were 1.25x the game's).
    assert(GuiPixel(500, 1.0f, 1.25f) == 4 && GuiPixel(400, 1.0f, 2.0f) == 2 && GuiPixel(300, 1.0f, 1.5f) == 2);
    assert(GuiPixel(100, 1.0f, 2.0f) == 1 && GuiPixel(500, 1.0f, 0.0f) == 5 && GuiPixel(500, 1.0f, 9.0f) == 5);   // bad scale: ignored
    assert(GuiPixel(0, 1.0f, 1.25f) == 2);                                  // the HUD's own size is already in HUD pixels
    // Where the popup goes: where the game's tooltip would, right of the cursor and 12 GUI pixels up; to the left
    // when it does not fit, and kept inside the window.
    { const auto o = PopupOrigin(100, 300, 400, 160, 2, 1536, 864); assert(o.x == 124 && o.y == 276); }
    { const auto o = PopupOrigin(1300, 300, 400, 160, 2, 1536, 864); assert(o.x == 1300 - 24 - 400 && o.y == 276); }
    { const auto o = PopupOrigin(100, 5, 400, 160, 2, 1536, 864); assert(o.y == 0); }
    { const auto o = PopupOrigin(100, 850, 400, 160, 2, 1536, 864); assert(o.y == 864 - 160); }
    { const auto o = PopupOrigin(300, 300, 1000, 160, 2, 1100, 864); assert(o.x == 0); }   // fits on neither side
    // Leaving a slot ends the popup only for the slot it shows: moving straight to the next slot can report the new
    // slot's hover before the old one's unhover (author 2026-11-29: the popup sometimes did not react).
    assert(UnhoverEnds("inventory_items", 5, "inventory_items", 5));
    assert(!UnhoverEnds("inventory_items", 6, "inventory_items", 5));
    assert(!UnhoverEnds("hotbar_items", 5, "inventory_items", 5));
    assert(UnhoverEnds("inventory_items", 5, "", -1));   // the game named no slot: as before, the popup ends
    // The game's tooltip is switched off only while the popup is up, and switched back on by us once it is gone
    // (author 2026-11-29: after one preview no item showed its tooltip again). One we did not switch off stays.
    assert(TooltipAction(true, false) == Tooltip::Hide && TooltipAction(true, true) == Tooltip::Hide);
    assert(TooltipAction(false, true) == Tooltip::Restore);
    assert(TooltipAction(false, false) == Tooltip::Leave);
    // Tipped arrows are all "arrow" with the potion in the data value (potion id + 1); the popup and the list name
    // them by their own texture so they can be told apart (author 2026-11-29). Plain arrows and other items: as is.
    assert(ItemIconId("minecraft:arrow", 0) == "minecraft:arrow");
    assert(ItemIconId("minecraft:arrow", 26) == "minecraft:tipped_arrow_poison");        // poison (25)
    assert(ItemIconId("minecraft:arrow", 22) == "minecraft:tipped_arrow_healing");       // healing (21)
    assert(ItemIconId("minecraft:arrow", 15) == "minecraft:tipped_arrow_swift");         // swiftness (14)
    assert(ItemIconId("minecraft:arrow", 43) == "minecraft:tipped_arrow_slow");          // strong slowness (42)
    assert(ItemIconId("minecraft:arrow", 37) == "minecraft:tipped_arrow_wither");        // decay (36)
    assert(ItemIconId("minecraft:arrow", 44) == "minecraft:tipped_arrow_windCharged");   // wind charged (43)
    assert(ItemIconId("minecraft:arrow", 47) == "minecraft:tipped_arrow_infested");      // infested (46)
    assert(ItemIconId("minecraft:arrow", 1) == "minecraft:tipped_arrow");                // water: no effect
    assert(ItemIconId("minecraft:arrow", 999) == "minecraft:tipped_arrow");              // unknown: the plain tipped one
    assert(ItemIconId("minecraft:stick", 26) == "minecraft:stick");
    assert(ItemIconId("arrow", 26) == "tipped_arrow_poison");
    // The popup's colours: the dye mixed into the GUI grey, also for channels below the grey (purple's red was
    // an unsigned wrap that drew the panel green).
    assert(MixRgb(0x8932B8, 0xC6, 0.30f) == 0xB49AC2u);
    assert(MixRgb(0x000000, 0xC6, 1.0f) == 0x000000u && MixRgb(0xFFFFFF, 0xC6, 0.0f) == 0xC6C6C6u);
    assert(MixRgb(0x8932B8, 0xFF, 0.15f) == 0xEDE0F4u);
#ifdef _WIN32
    // The hover channel carries the scale beside the box; hiding the popup clears it.
    HoverChannel producer;
    const DWORD pid = 0x7FFF0000u | (GetCurrentProcessId() & 0xFFFF);
    assert(producer.Open(pid, true));
    assert(producer.Publish(pid, gb, true, 1234, 300));
    assert(producer.Data()->guiScale100 == 300 && producer.Data()->box.glint == gb.glint && producer.Data()->at == 1234);
    assert(producer.Publish(pid, gb, false, 0));
    assert(producer.Data()->guiScale100 == 0 && producer.Data()->box.glint == 0 && producer.Data()->active == 0);
#endif
    return 0;
}
