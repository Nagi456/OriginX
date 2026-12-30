// Part of MyClient.cpp (included once, inside it): Auto Jump / Sneak / Sprint, Death Coordinates, Potion Effects,
// FOV Changer, Paper Doll, Fog Color and Freelook on the HUD's side (test335). What the game does: client/PlayerTools.cpp.

bool OnTheHive()
{
    MyClientTabList::Shared tab{};
    if (MinecraftDataProvider::GetTabList(tab) && tab.hive) return true;
    std::string host;
    int port = 0;
    return MinecraftDataProvider::GetPingTarget(host, port) && MyClientParty::HiveDomain(host);
}

// ------------------------- Potion Effects ------------------
// The game's own pictures, frame, words and letters (from its files, so a texture pack's show too).
int effectsHudW = 200, effectsHudH = 60;
HudElement effectsHudShown{};   // where it was drawn: moved into the window when its words would run off the edge
std::wstring EffectWords(uint32_t id)
{
    BlockDetailsNames& names = BlockNames();   // the game's language file, read once in the background
    ScanBlockNames(MinecraftDataProvider::GameTextureDirectory(), false);
    if (const char* key = MyClientTools::EffectLangKey(id))
    {
        std::lock_guard guard(names.mutex);
        if (const auto it = names.lang.find(key); it != names.lang.end())
            if (const size_t start = it->second.find_first_not_of(' '); start != std::string::npos) return Utf8ToWide(it->second.substr(start));
    }
    const char* known = MyClientTools::EffectName(id);
    return known ? Utf8ToWide(known) : L"Effect " + std::to_wstring(id);
}
void DrawPotionEffects(HDC hdc)
{
    if (!potionEffectsEnabled) return;
    MyClientFeatures::Effects e{};
    std::vector<MyClientFeatures::Effect> list;
    if (MinecraftDataProvider::GetEffects(e)) list.assign(e.list, e.list + e.count);
    if (list.empty() && hudEditMode) list = {{1, 1, 90 * 20}, {5, 0, 8 * 20}, {16, 0, -1}};
    if (list.empty()) return;

    // In the game's own pixels: a 24 pixel frame with the 18 pixel picture in it, a 9 pixel line of text.
    const float s = potionEffectsHud.scale, unit = 2.0f * s;
    const auto px = [unit](int n) { return (int)std::lround(n * unit); };
    const int pad = px(3), row = px(25), line = px(9);
    struct Line { const char* icon; std::wstring name, time; bool ending; };
    std::vector<Line> lines;
    int textW = 0;
    for (const auto& effect : list)
    {
        Line add{MyClientTools::EffectIcon(effect.id), L"", potionEffectsTime ? MyClientTools::TimeText(effect.ticks) : L"",
                 potionEffectsWarn && MyClientTools::EndingSoon(effect.ticks)};
        if (potionEffectsName || !add.icon) add.name = EffectWords(effect.id);
        if (const auto level = MyClientTools::LevelText(effect.level); !level.empty()) add.name += (add.name.empty() ? L"" : L" ") + level;
        for (const auto* text : {&add.name, &add.time})
            textW = std::max(textW, DrawJavaChatLine(hdc, *text, 0, 0, INT_MAX, line, unit, 255, false));
        lines.push_back(std::move(add));
    }
    const int w = 2 * pad + px(24) + (textW ? px(4) + textW : 0), h = 2 * pad + row * (int)lines.size() - px(1);
    effectsHudW = (int)std::ceil(w / s);
    effectsHudH = (int)std::ceil(h / s);
    RECT window{};
    if (!overlayWindow || !GetClientRect(overlayWindow, &window)) window = {};
    const int x = MyClientTools::InsideWindow(potionEffectsHud.x, w, window.right), y = MyClientTools::InsideWindow(potionEffectsHud.y, h, window.bottom);
    effectsHudShown = {x, y, s};
    if (HudMinecraftLook()) DrawTooltipBox(hdc, HudElementId::PotionEffects, x, y, w, h, std::max(1, px(1)));
    else DrawHudBox(hdc, HudElementId::PotionEffects, x, y, w, h, HudRadius(s), RGB(20,20,20));
    const std::wstring gameDir = MinecraftDataProvider::GameTextureDirectory();
    const auto& packs = ActiveTexturePacks();
    const auto inked = [hdc, line, unit](const std::wstring& text, int tx, int ty, COLORREF color)
    { DrawJavaChatLine(hdc, text, tx, ty, INT_MAX, line, unit, 255, true, color); };
    for (size_t i = 0; i < lines.size(); i++)
    {
        const auto& at = lines[i];
        const int left = x + pad, top = y + pad + row * (int)i, tx = left + px(28);
        if (const auto* frame = HudIcons().Get(gameDir, packs, "hud_mob_effect_background")) ItemIcons::Draw(hdc, *frame, left, top, px(24));
        if (at.icon)
            if (const auto* icon = HudIcons().Get(gameDir, packs, at.icon)) ItemIcons::Draw(hdc, *icon, left + px(3), top + px(3), px(18));
        const COLORREF ending = RGB(255,85,85);   // the game's own red
        const bool two = !at.name.empty() && !at.time.empty();
        if (!at.name.empty())
            inked(at.name, tx, top + px(two ? 3 : 8), at.ending ? ending : HudColor(HudElementId::PotionEffects, HudText, RGB(255,255,255)));
        if (!at.time.empty())
            inked(at.time, tx, top + px(two ? 13 : 8), at.ending ? ending : HudColor(HudElementId::PotionEffects, HudText, RGB(170,170,170)));
    }
    if (hudEditMode && selectedHud == HudElementId::PotionEffects) DrawOutline(hdc, x, y, w, h, RGB(80,180,255));
}

// ------------------------- Inventory HUD -------------------
// The three rows of the inventory without opening it (author's picture, 2026-12-23): the game's item pictures in dark cells.
// In the game's own pixels: 16 a cell, 2 between the cells and round them.
constexpr int kInventoryHudUnitsW = 164, kInventoryHudUnitsH = 56;
constexpr int kInventoryHudW = 2 * kInventoryHudUnitsW, kInventoryHudH = 2 * kInventoryHudUnitsH;
void DrawInventoryHud(HDC hdc)
{
    if (!inventoryHudEnabled) return;
    namespace Inv = MyClientInventoryHud;
    Inv::Slot slots[Inv::Slots]{};
    const bool known = MinecraftDataProvider::GetInventoryHud(slots);
    if (hudEditMode && std::none_of(std::begin(slots), std::end(slots), [](const Inv::Slot& s) { return s.count != 0; }))
    {
        // While the HUD is edited, and on the module's page: something to see.
        slots[0] = Inv::MakeSlot("diamond_pickaxe", 0, 1, true, 500, 1561);
        slots[1] = Inv::MakeSlot("cobblestone", 0, 64, false, 0, 0);
        slots[2] = Inv::MakeSlot("arrow", 0, 28, false, 0, 0);
        slots[4] = Inv::MakeSlot("golden_apple", 0, 8, false, 0, 0);
        slots[12] = Inv::MakeSlot("oak_planks", 0, 32, false, 0, 0);
        slots[17] = Inv::MakeSlot("potion", 21, 1, false, 0, 0);
        slots[20] = Inv::MakeSlot("ender_pearl", 0, 16, false, 0, 0);
    }
    else if (!known) return;

    HudElement& place = inventoryHudPlace;
    const float unit = 2.0f * place.scale;
    const auto px = [unit](int n) { return (int)std::lround(n * unit); };
    const int w = px(kInventoryHudUnitsW), h = px(kInventoryHudUnitsH);
    if (place.y < 0)
    {
        RECT client{};
        if (overlayWindow) GetClientRect(overlayWindow, &client);
        // The bottom left corner; above Java Chat's place when that is on.
        place.y = std::max(8, (int)client.bottom - h - (javaChatEnabled ? 60 + JavaChatHeight + 8 : 8));
    }
    const int x = place.x, y = place.y;
    const HudElementId id = HudElementId::InventoryHud;
    const COLORREF own = HudOwnBoxSwatch(id);
    DrawHudBox(hdc, id, x, y, w, h, 0, own);
    if (HudBoxOn(id) && inventoryHudLines)
    {
        // The gaps between the cells: the cell colour, darker and less see-through.
        const COLORREF line = MixRgb(HudColor(id, HudBox, own), RGB(1,1,1), 60);
        const uint8_t alpha = HudSeeThrough(id) ? 205 : 255;
        for (int c = 0; c <= Inv::Columns; c++) HudSmoothBox(hdc, x + px(18 * c), y, px(18 * c + 2) - px(18 * c), h, 0, line, alpha);
        for (int r = 0; r <= Inv::Rows; r++) HudSmoothBox(hdc, x, y + px(18 * r), w, px(18 * r + 2) - px(18 * r), 0, line, alpha);
    }
    const COLORREF ink = HudColor(id, HudText, RGB(255,255,255));
    const auto fill = [hdc](int left, int top, int right, int bottom, COLORREF color)
    {
        const RECT r{left, top, right, bottom};
        HBRUSH brush = CreateSolidBrush(color);
        FillRect(hdc, &r, brush);
        DeleteObject(brush);
    };
    for (int i = 0; i < Inv::Slots; i++)
    {
        const Inv::Slot& s = slots[i];
        if (!s.count) continue;
        const int gx = 18 * (i % Inv::Columns) + 2, gy = 18 * (i / Inv::Columns) + 2;
        DrawStack(hdc, s.name, s.count, (s.flags & Inv::Glint) != 0, x + px(gx), y + px(gy), unit, ink, ink);
        if (const int lit = Inv::BarPixels(s); lit >= 0)
        {
            // The game's wear bar: 13 x 2 pixels, black, with the coloured line on top.
            const uint32_t rgb = Inv::BarRgb(s);
            fill(x + px(gx + 2), y + px(gy + 13), x + px(gx + 15), y + px(gy + 15), RGB(0,0,0));
            if (lit > 0) fill(x + px(gx + 2), y + px(gy + 13), x + px(gx + 2 + lit), y + px(gy + 14), RGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255));
        }
    }
    if (hudEditMode && selectedHud == id) DrawOutline(hdc, x, y, w, h, RGB(80,180,255));
}

// ------------------------- Paper Doll ----------------------
// The game draws the doll; the HUD only says where. Its box is shown while the HUD is edited.
constexpr int kDollW = 98, kDollH = 150;
void DrawPaperDollBox(HDC hdc)
{
    if (!paperDollEnabled || !hudEditMode) return;
    const float s = paperDollHud.scale;
    const int w = (int)(kDollW * s), h = (int)(kDollH * s);
    DrawOutline(hdc, paperDollHud.x, paperDollHud.y, w, h, selectedHud == HudElementId::PaperDoll ? RGB(80,180,255) : RGB(150,160,185));
    if (HudMinecraftLook())
    {
        const float unit = std::max(1.0f, std::floor(1.8f * s));   // whole pixels, and no wider than the box
        GameText(hdc, paperDollHud.x + (w - GameTextWidth(hdc, L"Paper Doll", unit)) / 2, paperDollHud.y + h - (int)(20 * s), L"Paper Doll", RGB(255,255,255), unit);
    }
    else
        DrawTextCentered(hdc, paperDollHud.x, paperDollHud.y + h - (int)(20 * s), w, (int)(18 * s), L"Paper Doll", RGB(255,255,255), std::max(10, (int)(13 * s)));
}

// ------------------------- what the DLL is asked for -------
// Freelook's key is held (or, with Toggle, pressed once for on and once for off).
bool FreelookWanted()
{
    static bool previous = false, toggled = false;
    const bool playing = freelookEnabled && !menuOpen && !hudEditMode && !waitingForShortcut && gameActive && shortcuts.freelook != 0 &&
                         shortcuts.freelook != shortcuts.menuKey && GameOwnsKeyboard() && MinecraftDataProvider::IsInWorld();
    const bool down = playing && IsKeyDown(shortcuts.freelook);
    if (!playing) toggled = false;
    else if (down && !previous) toggled = !toggled;
    previous = down;
    return playing && (freelookToggle ? toggled : down) && !OnTheHive();
}
COLORREF FogColorNow()
{
    return fogColorIndex >= kHudInkCount ? HsvToRgb(fogColorHsv) : kHudInks[std::clamp(fogColorIndex, 0, kHudInkCount - 1)];
}
void SendPlayerTools()
{
    using namespace MyClientTools;
    MyClientFeatures::Tools t{};
    if (autoJumpEnabled) t.flags |= AutoJump;
    if (autoSneakEnabled && (!autoSneakToggle || !OnTheHive())) t.flags |= autoSneakToggle ? SneakSwitch : AutoSneak;
    if (autoSprintEnabled) t.flags |= autoSprintMode == 1 && !menuOpen && !hudEditMode ? SprintRun : SprintHold;
    if (fovEnabled) t.flags |= FovOn | (fovSteady ? FovSteady : 0u);
    if (fogColorEnabled) t.flags |= FogOn;   // also with Optimization's "No fog": the DLL brings the fog back
    if (FreelookWanted()) t.flags |= FreelookOn;
    if (cameraTiltEnabled && !OnTheHive()) t.flags |= TiltOn;
    if (connectedGlassEnabled) t.flags |= GlassJoined;
    if (cpsLimiterEnabled && (cpsLimitLeft > 0 || cpsLimitRight > 0)) t.flags |= ClicksLimited;
    t.extras = PackExtras(cameraTiltWalk, cameraTiltElytra, cpsLimitLeft, cpsLimitRight);
    if (potionEffectsEnabled) t.flags |= EffectsWanted;
    if (deathCoordsEnabled) t.flags |= DeathChat;
    if (!Lang::English()) t.flags |= JapaneseText;
    t.fov = (float)fovValue;
    const COLORREF fog = FogColorNow();
    t.fogRgb = ((uint32_t)GetRValue(fog) << 16) | ((uint32_t)GetGValue(fog) << 8) | GetBValue(fog);
    t.fogDensity = fogDensity / 100.0f;
    RECT area{};
    if (paperDollEnabled && overlayWindow && GetClientRect(overlayWindow, &area) && area.right > 0 && area.bottom > 0)
    {
        t.flags |= DollOn | (paperDollAlways || hudEditMode ? DollAlways : 0u);
        const float w = kDollW * paperDollHud.scale, h = kDollH * paperDollHud.scale;
        t.dollX = (paperDollHud.x + w / 2) / area.right;
        t.dollY = (paperDollHud.y + h / 2) / area.bottom;
        t.dollHeight = h / area.bottom;
    }
    MinecraftDataProvider::SetTools(t);
}
