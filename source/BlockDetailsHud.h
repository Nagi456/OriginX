// Block Details on the screen, in the look of Java's Jade (author, 2026-12-26: B): the game's own letters in the dark box with the
// purple frame its item descriptions have (HudLook.h). Part of MyClient.cpp. What it says: BlockDetails.h, BlockLook.h.
// Sizes are in the game's own pixels; one is 2 screen pixels at 100 %.

// A small picture of squares: '#' is lit.
template <size_t Rows>
void DrawPixelMark(HDC hdc, const char* const (&rows)[Rows], int x, int y, int dot, COLORREF color)
{
    for (int pass = 0; pass < 2; pass++)   // its shadow first, like the game's letters
    {
        SetDCBrushColor(hdc, pass == 0 ? RGB(GetRValue(color) / 4, GetGValue(color) / 4, GetBValue(color) / 4) : color);
        const int off = pass == 0 ? dot : 0;
        for (size_t row = 0; row < Rows; row++)
            for (int col = 0; rows[row][col]; col++)
            {
                if (rows[row][col] != '#') continue;
                const RECT r{x + col * dot + off, y + (int)row * dot + off, x + (col + 1) * dot + off, y + ((int)row + 1) * dot + off};
                FillRect(hdc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
            }
    }
}

int blockDetailsShownH = 52;   // of the last drawing at 100 %, for HUD Edit

void DrawBlockDetails(HDC hdc)
{
    if (!blockDetailsEnabled) return;
    if (!hudEditMode && !MinecraftDataProvider::IsInWorld()) return;
    BlockDetailsInfo info;
    if (!CurrentBlockDetails(info))
    {
        if (!hudEditMode) return;
        info = {};   // while the HUD is edited, and on the module's page: something to see
        info.id = "minecraft:iron_ore"; info.name = L"Iron Ore"; info.source = L"Minecraft";
        info.tool = BlockDetails::ToolFor("minecraft:is_pickaxe_item_destructible,minecraft:stone_tier_destructible"); info.verdict = 1;
        info.more.mining = 0.6f;
    }

    constexpr HudElementId id = HudElementId::BlockDetails;
    const float s = blockDetailsHud.scale, unit = 2.0f * s;
    const int dot = std::max(1, (int)std::lround(unit));
    const auto px = [unit](int n) { return (int)std::lround(n * unit); };
    const auto measure = [&](const std::wstring& text) { return text.empty() ? 0 : DrawJavaChatLine(hdc, text, 0, 0, INT_MAX, px(9), unit, 255, false) - px(1); };
    const auto write = [&](const std::wstring& text, int tx, int ty, COLORREF color, bool italic = false)
    { return DrawJavaChatLine(hdc, text, tx, ty, INT_MAX, px(9), unit, 255, true, color, italic); };
    const COLORREF nameInk = HudColor(id, HudText, RGB(255,255,255)), labelInk = HudColor(id, HudText, RGB(168,168,168));

    static SlotIcons::Cache icons;
    static uint64_t revision = 0;
    const std::wstring gameDir = MinecraftDataProvider::GameTextureDirectory();
    RefreshGameTextureCache(icons, revision);
    const auto& packs = ActiveTexturePacks();
    const auto& more = info.more;
    const bool mob = more.entity != 0;

    // What stands in the column of words, from the top.
    struct Row { std::wstring label, value; int height; };
    std::vector<Row> rows;
    for (const auto& line : BlockLook::Lines(info.id, more.states)) rows.push_back({Utf8ToWide(line.label) + L": ", Utf8ToWide(line.value), px(10)});
    const BlockLook::Hearts hearts = BlockLook::HeartsOf(more.health, more.maxHealth);
    const int heartCount = hearts.full + hearts.half + hearts.empty, heartRows = (heartCount + 9) / 10;
    const std::wstring healthText = hearts.asNumber ? std::to_wstring(more.health) + L"/" + std::to_wstring(more.maxHealth) : L"";
    const bool chest = more.chest != 0;
    const std::wstring kindsLeft = more.kindsLeft ? L"+" + std::to_wstring(more.kindsLeft) : L"";

    const std::string toolItem = blockDetailsTool && !mob ? BlockDetails::ToolItem(info.tool) : std::string{};
    int wordsW = std::max(measure(info.name), blockDetailsSource ? measure(info.source) + px(1) : 0), wordsH = px(10);
    for (const Row& row : rows)
    {
        wordsW = std::max(wordsW, measure(row.label + row.value));
        wordsH += row.height;
    }
    if (heartCount) { wordsW = std::max(wordsW, px(std::min(heartCount, 10) * 8 + 1)); wordsH += px(heartRows * 10 + 1); }
    if (hearts.asNumber) { wordsW = std::max(wordsW, px(11) + measure(healthText)); wordsH += px(11); }
    if (chest && more.items) { wordsW = std::max(wordsW, px(more.items * 18 + (more.kindsLeft ? 2 : 0)) + measure(kindsLeft)); wordsH += px(19); }
    else if (chest) { wordsW = std::max(wordsW, measure(L"Empty")); wordsH += px(10); }
    if (blockDetailsSource) wordsH += px(10);
    wordsH -= px(1);

    const int padX = px(7), padY = px(6), iconW = mob ? 0 : px(16) + px(5), toolW = toolItem.empty() ? 0 : px(8) + px(16);
    const int inside = std::max(wordsH, mob ? 0 : px(16));
    const int w = padX + iconW + wordsW + toolW + padX, h = padY + inside + padY;
    blockDetailsShownH = std::max(1, (int)std::ceil(h / s));
    const int areaW = std::max(1, (int)(kBlockDetailsAreaW * s));
    RECT window{};
    if (!overlayWindow || !GetClientRect(overlayWindow, &window)) window = {};
    const int x = MyClientTools::InsideWindow(blockDetailsHud.x + (areaW - w) / 2, w, window.right);   // a full chest is wider than its place
    const int y = MyClientTools::InsideWindow(blockDetailsHud.y, h, window.bottom);
    NoteHud(id, x, y, w, h, (w - areaW) / 2, 0);
    DrawTooltipBox(hdc, id, x, y, w, h, dot);

    if (!mob)
    {
        const int iconY = y + (h - px(16)) / 2;
        const ItemIcons::Icon* found = icons.Get(gameDir, packs, BlockLook::Picture(info.id), px(16));
        static size_t scanned = 0;
        WriteIconScan(icons, L"Block Details", scanned);
        if (found) ItemIcons::Draw(hdc, *found, x + padX, iconY, px(16));
        else HudSmoothBox(hdc, x + padX, iconY, px(16), px(16), 0, RGB(70,70,76), 255);
    }

    const int tx = x + padX + iconW;
    int ty = y + padY + (inside - wordsH) / 2;
    write(info.name, tx, ty, nameInk);
    ty += px(10);
    for (const Row& row : rows)
    {
        write(row.value, write(row.label, tx, ty, labelInk), ty, nameInk);
        ty += row.height;
    }
    if (heartCount || hearts.asNumber)
    {
        const auto picture = [&](const char* name, int hx, int hy)
        {
            const ItemIcons::Icon* found = HudIcons().Get(gameDir, packs, name);
            if (found) ItemIcons::Draw(hdc, *found, hx, hy, px(9));
            return found != nullptr;
        };
        for (int i = 0; i < heartCount; i++)
        {
            const int hx = tx + px(i % 10 * 8), hy = ty + px(i / 10 * 10);
            picture("heart_background", hx, hy);
            if (i < hearts.full) picture("heart", hx, hy);
            else if (i < hearts.full + hearts.half) picture("heart_half", hx, hy);
        }
        if (hearts.asNumber)
        {
            picture("heart_background", tx, ty);
            picture("heart", tx, ty);
            write(healthText, tx + px(11), ty + px(1), nameInk);
        }
        ty += hearts.asNumber ? px(11) : px(heartRows * 10 + 1);
    }
    if (chest && more.items)
    {
        for (int i = 0; i < more.items; i++)
            DrawStack(hdc, more.item[i].name, (int)more.item[i].count, false, tx + px(i * 18), ty, unit, RGB(200,200,200), RGB(255,255,255));
        if (!kindsLeft.empty()) write(kindsLeft, tx + px(more.items * 18 + 2), ty + px(8), labelInk);
        ty += px(19);
    }
    else if (chest)
    {
        write(L"Empty", tx, ty, labelInk);
        ty += px(10);
    }
    if (blockDetailsSource) write(info.source, tx, ty, HudColor(id, HudText, RGB(85,85,255)), true);

    if (!toolItem.empty())
    {
        const int toolX = x + w - padX - px(16), toolY = y + (h - px(16)) / 2;
        if (const ItemIcons::Icon* found = icons.Get(gameDir, packs, toolItem, px(16))) ItemIcons::Draw(hdc, *found, toolX, toolY, px(16));
        else write(Utf8ToWide(BlockDetails::ToolWord(info.tool.tool)).substr(0, 2), toolX, toolY + px(4), labelInk);
        // The mark for what you hold: green tick = it works, red cross = the block will not drop.
        static const char* const kTick[] = {"......#", ".....##", "#...##.", "##.##..", ".###...", "..#...."};
        static const char* const kCross[] = {"#...#", "##.##", ".###.", "##.##", "#...#"};
        if (info.verdict > 0) DrawPixelMark(hdc, kTick, toolX + px(9), toolY + px(10), dot, RGB(85,255,85));
        else if (info.verdict < 0) DrawPixelMark(hdc, kCross, toolX + px(10), toolY + px(10), dot, RGB(255,85,85));
    }
    if (more.mining > 0.f && !mob)
    {
        const RECT bar{x + 2 * dot, y + h - 3 * dot, x + 2 * dot + (int)std::lround((w - 4 * dot) * std::min(more.mining, 1.f)), y + h - 2 * dot};
        SetDCBrushColor(hdc, RGB(255,255,255));
        FillRect(hdc, &bar, (HBRUSH)GetStockObject(DC_BRUSH));
    }

    if (hudEditMode && selectedHud == id)
        OutlineHud(hdc, id);
}
