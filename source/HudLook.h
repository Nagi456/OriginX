// The look of the HUD modules (author, 2026-12-26: "B"), part of MyClient.cpp. "Minecraft": the game's own letters in the dark box
// with the purple frame its item descriptions have. "Classic": smooth letters in a round box, as before test360. Settings, "HUD style".
// Block Details has only the first one. Sizes are in the game's own pixels; one is 2 screen pixels at 100 %.

const ItemIcons::Image& JavaChatFont();
int DrawJavaChatLine(HDC dc, std::wstring_view line, int x, int y, int right, int height, float scale, uint8_t alpha, bool draw = true, COLORREF base = RGB(255,255,255), bool italic = false, bool shaded = true);

constexpr COLORREF kTooltipGround = RGB(16,0,16), kTooltipFrame = RGB(42,10,94);
constexpr uint8_t kTooltipAlpha = 238;

// The box itself: the ground with its corners cut off, and a thin frame one pixel in.
void DrawTooltipShape(HDC hdc, int x, int y, int w, int h, int dot, COLORREF ground, COLORREF frame, uint8_t alpha, uint8_t frameAlpha = 255)
{
    HudSmoothBox(hdc, x + dot, y, w - 2 * dot, dot, 0, ground, alpha);
    HudSmoothBox(hdc, x, y + dot, dot, h - 2 * dot, 0, ground, alpha);
    HudSmoothBox(hdc, x + w - dot, y + dot, dot, h - 2 * dot, 0, ground, alpha);
    HudSmoothBox(hdc, x + dot, y + h - dot, w - 2 * dot, dot, 0, ground, alpha);
    const int left = x + dot, top = y + dot, iw = w - 2 * dot, ih = h - 2 * dot;
    HudSmoothBox(hdc, left, top, iw, dot, 0, frame, frameAlpha);
    HudSmoothBox(hdc, left, top + ih - dot, iw, dot, 0, frame, frameAlpha);
    HudSmoothBox(hdc, left, top + dot, dot, ih - 2 * dot, 0, frame, frameAlpha);
    HudSmoothBox(hdc, left + iw - dot, top + dot, dot, ih - 2 * dot, 0, frame, frameAlpha);
    HudSmoothBox(hdc, left + dot, top + dot, iw - 2 * dot, ih - 2 * dot, 0, ground, alpha);
}
// The same as the Background of module `id`: `box` / `see` are its choice (the counters keep their own).
void DrawTooltipBox(HDC hdc, HudElementId id, int x, int y, int w, int h, int dot, bool box, bool see)
{
    if (box)
        DrawTooltipShape(hdc, x, y, w, h, dot, HudColor(id, HudBox, kTooltipGround), HudColor(id, HudBorder, kTooltipFrame), see ? kHudBoxAlpha : kTooltipAlpha);
    else if (HudFrameOnly(id)) DrawHudBorder(hdc, id, x, y, w, h, 0);
    else HudSmoothBox(hdc, x, y, w, h, 0, kHudClear, 0);
}
void DrawTooltipBox(HDC hdc, HudElementId id, int x, int y, int w, int h, int dot)
{
    DrawTooltipBox(hdc, id, x, y, w, h, dot, HudBoxOn(id), HudSeeThrough(id));
}

// The sizes of one module at its scale.
struct HudPen
{
    HDC hdc;
    HudElementId id;
    float unit;
    HudPen(HDC dc, HudElementId module, float scale) : hdc(dc), id(module), unit(2.0f * scale) {}
    int px(float n) const { return (int)std::lround(n * unit); }
    int dot() const { return std::max(1, (int)std::lround(unit)); }
    // From the first lit pixel to the last.
    int width(const std::wstring& text) const { return text.empty() ? 0 : DrawJavaChatLine(hdc, text, 0, 0, INT_MAX, px(9), unit, 255, false) - px(1); }
    // Returns where the next word starts.
    int write(const std::wstring& text, int x, int y, COLORREF color) const
    {
        const bool was = inkTracking;
        inkTracking = was || HudInk(id);   // letters the pixel font does not have (Japanese) are smooth ones
        const int end = DrawJavaChatLine(hdc, text, x, y, INT_MAX, px(9), unit, 255, true, color);
        inkTracking = was;
        return end;
    }
};

// Words in the game's letters that belong to no movable module (a waypoint's name, the minimap's place, a popup): one game pixel is
// `unit` screen pixels, the letters are 7 high.
int GameTextWidth(HDC hdc, const std::wstring& text, float unit)
{
    return text.empty() ? 0 : DrawJavaChatLine(hdc, text, 0, 0, INT_MAX, 0, unit, 255, false) - std::max(1, (int)unit);
}
void GameText(HDC hdc, int x, int y, const std::wstring& text, COLORREF color, float unit, bool shaded)
{
    const bool was = inkTracking;
    inkTracking = !previewGround.on;   // letters the pixel font does not have (Japanese) are smooth ones, over the bare game too
    DrawJavaChatLine(hdc, text, x, y, INT_MAX, (int)std::lround(9 * unit), unit, 255, true, color, false, shaded);
    inkTracking = was;
}

// Where a module was last drawn, in window pixels, frame included: its box fits its words, and is moved into the window when it would
// run off the edge. For HUD Edit's mouse and outline. The module's own place (HudElement) is `inX`, `inY` from its corner.
struct HudPlace { int x = 0, y = 0, w = 0, h = 0, inX = 0, inY = 0, style = -1; };
HudPlace hudPlaces[kHudLookCount];
const HudPlace* HudPlaceOf(HudElementId id)
{
    if ((int)id <= 0 || (int)id >= kHudLookCount || hudPlaces[(int)id].w <= 0 || hudPlaces[(int)id].style != hudStyle) return nullptr;
    return &hudPlaces[(int)id];
}
const HudPlace& NoteHud(HudElementId id, int x, int y, int w, int h, int inX, int inY)
{
    return hudPlaces[(int)id] = {x, y, w, h, inX, inY, hudStyle};
}
// A module that is several boxes: the first one starts its place, the others make it larger.
void NoteHudPart(HudElementId id, const HudElement& at, int x, int y, int w, int h, bool first)
{
    const HudPlace was = hudPlaces[(int)id];
    if (first || !HudPlaceOf(id)) { NoteHud(id, x, y, w, h, at.x - x, at.y - y); return; }
    const int left = std::min(was.x, x), top = std::min(was.y, y);
    NoteHud(id, left, top, std::max(was.x + was.w, x + w) - left, std::max(was.y + was.h, y + h) - top, at.x - left, at.y - top);
}
// The place for a box of w x h of the module at `at`, noted for HudPlaceOf. inX, inY: how far its frame is outside the module's place.
HudPlace PlaceHud(HudElementId id, const HudElement& at, int w, int h, int inX = 0, int inY = 0)
{
    RECT window{};
    if (!overlayWindow || !GetClientRect(overlayWindow, &window)) window = {};
    return NoteHud(id, MyClientTools::InsideWindow(at.x - inX, w, window.right), MyClientTools::InsideWindow(at.y - inY, h, window.bottom), w, h, inX, inY);
}
void OutlineHud(HDC hdc, HudElementId id)
{
    const HudPlace& p = hudPlaces[(int)id];
    if (hudEditMode && selectedHud == id) DrawOutline(hdc, p.x, p.y, p.w, p.h, RGB(80,180,255));
}

// A module that is lines of words. `hidden`: keeps its place without being seen (the Timer blinks).
struct HudWord { std::wstring text; COLORREF color; bool hidden = false; };
using HudLine = std::vector<HudWord>;
constexpr int kHudPad = 5, kHudLineStep = 10;   // the letters are 7 high
void DrawHudLines(HDC hdc, HudElementId id, const HudElement& at, const std::vector<HudLine>& lines, int leastWidth = 0)
{
    const HudPen pen(hdc, id, at.scale);
    int words = pen.px(leastWidth);
    for (const HudLine& line : lines)
    {
        int w = 0;
        for (const HudWord& word : line) w += pen.width(word.text) + pen.px(1);
        words = std::max(words, w - pen.px(1));
    }
    // Straight over the game (CPS Counter), the words start at the module's own place.
    const int pad = HudBoxOn(id) || HudFrameOnly(id) || id != HudElementId::CPS ? pen.px(kHudPad) : 0;
    const HudPlace box = PlaceHud(id, at, words + 2 * pad, 2 * pad + pen.px((float)(kHudLineStep * (int)lines.size() - 3)));
    DrawTooltipBox(hdc, id, box.x, box.y, box.w, box.h, pen.dot());
    for (size_t i = 0; i < lines.size(); i++)
    {
        int x = box.x + pad;
        const int y = box.y + pad + pen.px((float)(kHudLineStep * (int)i));
        for (const HudWord& word : lines[i])
            x = word.hidden ? x + pen.width(word.text) + pen.px(1) : pen.write(word.text, x, y, word.color);
    }
    OutlineHud(hdc, id);
}

// The Arrow and Resource Counters: an item's picture and its words in each row, one box round all of them.
struct HudCounterRow { const char* item; std::wstring words; COLORREF color; };
const ItemIcons::Icon* HudItemPicture(const std::string& item, int size);
void HudIconDiag(const std::wstring& gameDir, const std::string& item, const ItemIcons::Icon* found);
void DrawHudCounters(HDC hdc, HudElementId id, const HudElement& at, const std::vector<HudCounterRow>& rows, bool box, bool see)
{
    const HudPen pen(hdc, id, at.scale);
    const int icon = std::max(8, pen.px(12)), step = icon + pen.px(2), gap = pen.px(4);
    std::vector<const ItemIcons::Icon*> pictures;
    int wide = 0;
    for (const auto& row : rows)
    {
        pictures.push_back(HudItemPicture(row.item, icon));
        HudIconDiag(MinecraftDataProvider::GameTextureDirectory(), row.item, pictures.back());
        wide = std::max(wide, (pictures.back() ? icon + gap : 0) + pen.width(row.words));
    }
    const int padX = pen.px(5), padY = pen.px(4);
    const HudPlace p = PlaceHud(id, at, wide + 2 * padX, step * (int)rows.size() - pen.px(2) + 2 * padY, padX, padY);
    DrawTooltipBox(hdc, id, p.x, p.y, p.w, p.h, pen.dot(), box, see);
    const int left = p.x + padX, top = p.y + padY;
    for (size_t i = 0; i < rows.size(); i++)
    {
        const int y = top + step * (int)i;
        if (pictures[i]) ItemIcons::Draw(hdc, *pictures[i], left, y, icon);
        pen.write(rows[i].words, pictures[i] ? left + icon + gap : left, y + (icon - pen.px(7)) / 2, rows[i].color);
    }
    OutlineHud(hdc, id);
}
