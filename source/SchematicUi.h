// Part of MyClient.cpp (included once, inside it, with the glass pages): Schematic on the HUD's side. Left the files of
// %LOCALAPPDATA%\MyClient\schematics, right the chosen file and, while it is shown, where it stands (design 2026-11-17 §7.1,
// 7.2). The game's side is client/Schematic.cpp: it reads the file itself, only its path and place go over.

namespace SchematicUi {
namespace Files = MyClientSchematic;

std::filesystem::path Root() { return TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA") / L"MyClient" / L"schematics"; }
std::filesystem::path PlacesFile() { return TexturePacks::EnvPath("LOCALAPPDATA", L"LOCALAPPDATA") / L"MyClient" / L"schematic-places.txt"; }

// ---- The folder and the chosen file, read on a thread of their own ----
struct Info {
    std::wstring key;
    std::filesystem::file_time_type changed{};
    Files::Error error = Files::Error::None;
    int sx = 0, sy = 0, sz = 0;
    std::uint64_t blocks = 0;
    std::shared_ptr<const std::vector<Files::Materials::Row>> materials;
    std::wstring date;
    bool Read() const { return !key.empty(); }
};
struct Reader {
    std::mutex mutex;
    std::condition_variable wake;
    bool started = false;
    std::optional<std::vector<std::wstring>> askFolder;
    std::optional<std::pair<std::wstring, std::filesystem::file_time_type>> askFile;
    // answers
    std::vector<std::wstring> folder;
    std::shared_ptr<const std::vector<Files::Listed>> list;
    Info info;
};
Reader& TheReader() { static Reader& reader = *new Reader; return reader; }   // never destroyed: its thread runs until the end

Info ReadInfo(const std::wstring& key, std::filesystem::file_time_type changed)
{
    Info out;
    out.key = key;
    out.changed = changed;
    const std::filesystem::path file = Root() / key;
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &data))
    {
        SYSTEMTIME utc{}, local{};
        if (FileTimeToSystemTime(&data.ftLastWriteTime, &utc) && SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local))
        {
            wchar_t text[32];
            swprintf(text, 32, L"%04d-%02d-%02d %02d:%02d", local.wYear, local.wMonth, local.wDay, local.wHour, local.wMinute);
            out.date = text;
        }
    }
    try
    {
        std::error_code failed;
        const auto size = std::filesystem::file_size(file, failed);
        if (failed) { out.error = Files::Error::NoFile; return out; }
        if (size > Files::MaxFile) { out.error = Files::Error::TooBig; return out; }
        std::vector<uint8_t> bytes((size_t)size);
        std::ifstream in(file, std::ios::binary);
        if (!in.read(reinterpret_cast<char*>(bytes.data()), (std::streamsize)bytes.size())) { out.error = Files::Error::NoFile; return out; }
        Files::Structure_ what;
        out.error = Files::Parse(bytes.data(), bytes.size(), what);
        if (out.error == Files::Error::None)
        {
            out.sx = what.sx; out.sy = what.sy; out.sz = what.sz;
            out.blocks = what.Blocks();
            out.materials = std::make_shared<const std::vector<Files::Materials::Row>>(Files::Materials::List(what));
        }
    }
    catch (...) { out.error = Files::Error::Broken; }
    return out;
}
void Work()
{
    Reader& r = TheReader();
    std::unique_lock<std::mutex> lock(r.mutex);
    for (;;)
    {
        r.wake.wait(lock, [&] { return r.askFolder || r.askFile; });
        if (r.askFolder)
        {
            const std::vector<std::wstring> folder = std::move(*r.askFolder);
            r.askFolder.reset();
            lock.unlock();
            std::shared_ptr<const std::vector<Files::Listed>> list;
            try { list = std::make_shared<const std::vector<Files::Listed>>(Files::ListFolder(Root() / Files::Join(folder, L""))); } catch (...) {}
            lock.lock();
            r.folder = folder;
            r.list = std::move(list);
        }
        else
        {
            const auto file = std::move(*r.askFile);
            r.askFile.reset();
            lock.unlock();
            Info info = ReadInfo(file.first, file.second);
            lock.lock();
            r.info = std::move(info);
        }
        if (overlayWindow) InvalidateRect(overlayWindow, nullptr, FALSE);
    }
}
void Wake(Reader& r)
{
    if (!r.started) { r.started = true; std::thread(Work).detach(); }
    r.wake.notify_all();
}

// ---- What is chosen, shown and typed ----
enum class Box { None, X, Y, Z, Search };
std::vector<std::wstring> folder;   // the one listed
std::wstring search, selected, shown, typed;   // selected / shown: keys ("farms/one.mcstructure"), shown empty = nothing
Box box = Box::None;
bool typedFresh = false;            // the number box still holds the old number: the first key replaces it
int scroll = 0;
uint32_t load = 0;
bool needPlace = false;             // shown, but the player's feet are not known yet
Info info, shownInfo;
Files::Places places;
ULONGLONG listedAt = 0;
MyClientSchematic::Status game{};
bool gameSays = false;

void SavePlaces() { ConfigSaver().Post(PlacesFile().wstring(), places.Text()); }
std::string Key(const std::wstring& file) { return WideToUtf8(file); }
Files::Place PlaceNow() { const Files::Place* p = places.Get(Key(shown)); return p ? *p : Files::Place{}; }
void SetPlace(const Files::Place& place) { places.Set(Key(shown), place); SavePlaces(); InvalidateRect(overlayWindow, nullptr, FALSE); }

// The places kept, and the schematic that was shown when the client closed (once, before anything else here).
void Restore()
{
    static bool done = false;
    if (done) return;
    done = true;
    std::ifstream in(PlacesFile(), std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    places.Read(text.str());
    if (!schematicShown) return;
    const std::wstring last = Utf8ToWide(places.Last());
    if (!Files::Inside(last)) { schematicShown = false; return; }
    shown = last;
    load = Files::NextLoad(load, GetTickCount64());
}
void Show(const std::wstring& file)
{
    if (file.empty()) return;
    Restore();
    shown = file;
    load = Files::NextLoad(load, GetTickCount64());
    if (info.key == file) shownInfo = info;
    if (const Files::Place* kept = places.Get(Key(file))) { needPlace = false; const Files::Place place = *kept; SetPlace(place); }   // now the last used
    else needPlace = true;   // your feet, as soon as the game says where they are (Tick)
    schematicShown = !needPlace;
    schematicEnabled = true;
    SaveConfig();
}
void Hide()
{
    shown.clear();
    needPlace = schematicShown = false;
    SaveConfig();
}
void MoveToPlayer()
{
    if (shown.empty() || !gameSays || !game.inWorld) return;
    SetPlace(Files::Place{game.feetX, game.feetY, game.feetZ, PlaceNow().mirror});
    needPlace = false;
    if (!schematicShown) { schematicShown = true; SaveConfig(); }
}

// Every pass of the main loop.
void Tick()
{
    if (!schematicEnabled) { gameSays = false; return; }
    Restore();
    gameSays = MinecraftDataProvider::GetSchematic(game);
    if (!shown.empty() && needPlace) MoveToPlayer();
    MyClientSchematic::Request want{};
    if (!shown.empty() && !needPlace && MyClientSchematic::SetPath(want, (Root() / shown).wstring()))
    {
        const Files::Place place = PlaceNow();
        want.load = load;
        want.x = place.x; want.y = place.y; want.z = place.z;
        want.mirror = (uint32_t)place.mirror;
        want.layerOnly = schematicLayer;
        want.opacity = (uint32_t)schematicOpacity;
    }
    MinecraftDataProvider::SetSchematic(want);
}

// ---- Typing (the search box and X / Y / Z) ----
bool Typing() { return box != Box::None; }
int* Axis(Files::Place& p, Box b) { return b == Box::X ? &p.x : b == Box::Y ? &p.y : b == Box::Z ? &p.z : nullptr; }
void StopTyping(bool keep = true)
{
    if (box != Box::None && box != Box::Search && keep && !shown.empty())
    {
        Files::Place place = PlaceNow();
        if (int v = 0; Files::Number(typed, v) && v != *Axis(place, box)) { *Axis(place, box) = v; SetPlace(place); needPlace = false; }
    }
    box = Box::None;
    typed.clear();
}
void StartTyping(Box b)
{
    StopTyping();
    box = b;
    if (b == Box::Search) return;
    Files::Place place = PlaceNow();
    typed = std::to_wstring(*Axis(place, b));
    typedFresh = true;
}
void KeyDown(int vk)
{
    if (vk == VK_RETURN) StopTyping();
    else if (vk == VK_ESCAPE) StopTyping(false);
    else if (vk == VK_TAB && box != Box::Search) StartTyping(box == Box::X ? Box::Y : box == Box::Y ? Box::Z : Box::X);
}
void Char(wchar_t c)
{
    if (box == Box::Search)
    {
        if (c == L'\b') { if (!search.empty()) search.pop_back(); }
        else if (c >= 32 && c != 127 && search.size() < 40) search.push_back(c);
        scroll = 0;
        return;
    }
    if (c == L'\b') { if (typedFresh) typed.clear(); else if (!typed.empty()) typed.pop_back(); typedFresh = false; return; }
    if (!((c >= L'0' && c <= L'9') || c == L'-')) return;
    if (typedFresh) typed.clear();
    typedFresh = false;
    if (c == L'-' ? typed.empty() : typed.size() < 9) typed.push_back(c);
}

// ---- The page: under its key and opacity rows, down to the bottom ----
constexpr float kRowH = 34, kRowGap = 4, kLineH = 32;
struct Parts {
    RECT files, up, search, open, list, foot, panel;
    RECT load, status, axis[3], less[3], more[3], move, mirror[3], layer[2], materials, materialsKey, close;
};
Parts PartsOf(const GlassLayout& g, const RECT& row)
{
    Parts p{};
    const int pad = g.L(12), h = g.L(kLineH), gap = g.L(8), top = row.top + pad, bottom = row.bottom - pad;
    const int split = row.right - pad - g.L(340);
    p.files = RECT{row.left + pad, top, split - g.L(14), bottom};
    p.up = RECT{p.files.left, top, p.files.left + h, top + h};
    p.open = RECT{p.files.right - g.L(112), top, p.files.right, top + h};
    p.search = RECT{p.up.right + gap, top, p.open.left - gap, top + h};
    p.foot = RECT{p.files.left, bottom - g.L(20), p.files.right, bottom};
    p.list = RECT{p.files.left, top + h + gap, p.files.right, p.foot.top - g.L(4)};
    p.panel = RECT{split, top, row.right - pad, bottom};

    const int x0 = p.panel.left + g.L(16), x1 = p.panel.right - g.L(16), step = h + g.L(6);
    int y = p.panel.top + g.L(122);
    p.load = RECT{x0, y, x1, y + h};
    p.status = RECT{x0, y, x1, y + g.L(20)};
    y += g.L(30);
    for (int i = 0; i < 3; i++, y += step)
    {
        p.more[i] = RECT{x1 - h, y, x1, y + h};
        p.less[i] = RECT{p.more[i].left - g.L(6) - h, y, p.more[i].left - g.L(6), y + h};
        p.axis[i] = RECT{x0 + g.L(24), y, p.less[i].left - g.L(6), y + h};
    }
    p.move = RECT{x0, y, x1, y + h};
    y += step + g.L(4);
    // `n` buttons of one width from the labels to the right edge.
    const auto across = [&](RECT* out, int n)
    {
        const int from = x0 + g.L(76), between = g.L(6), w = (x1 - from - (n - 1) * between) / n;
        for (int i = 0; i < n; i++) out[i] = RECT{from + i * (w + between), y, i == n - 1 ? x1 : from + i * (w + between) + w, y + h};
    };
    across(p.mirror, 3);
    y += step;
    across(p.layer, 2);
    y += step + g.L(4);
    const int third = (x1 - x0 - 2 * g.L(6)) / 3;
    p.materials = RECT{x0, y, x0 + third, y + h};
    p.materialsKey = RECT{p.materials.right + g.L(6), y, p.materials.right + g.L(6) + third, y + h};
    p.close = RECT{p.materialsKey.right + g.L(6), y, x1, y + h};
    return p;
}
int RowsShown(const GlassLayout& g, const RECT& list) { return std::max(1, (int)(list.bottom - list.top + g.L(kRowGap)) / g.L(kRowH + kRowGap)); }
RECT RowRect(const GlassLayout& g, const RECT& list, int i) { const int y = list.top + i * g.L(kRowH + kRowGap); return RECT{list.left, y, list.right, y + g.L(kRowH)}; }

// The list as it is now (the folder's, narrowed by the search), and what the reader has for the chosen file.
bool listReady = false;
std::vector<Files::Listed> Now()
{
    Restore();
    if (selected.empty() && !shown.empty()) { selected = shown; folder = Files::FolderOf(shown); }
    Reader& r = TheReader();
    std::shared_ptr<const std::vector<Files::Listed>> list;
    const ULONGLONG now = GetTickCount64();
    {
        std::lock_guard<std::mutex> guard(r.mutex);
        if (r.folder == folder) list = r.list;
        if (r.info.Read() && r.info.key == selected) info = r.info;
        if (!list || now - listedAt > 1500)   // files put in the folder show up by themselves
        {
            if (!r.askFolder || *r.askFolder != folder) { r.askFolder = folder; Wake(r); }
            listedAt = now;
        }
        if (list && !selected.empty() && Files::FolderOf(selected) == folder)
            for (const Files::Listed& e : *list)
                if (!e.folder && Files::Join(folder, e.file) == selected && (info.key != selected || info.changed != e.changed))
                {
                    static std::wstring asked;
                    static std::filesystem::file_time_type askedChanged{};
                    if (asked == selected && askedChanged == e.changed) break;   // on its way
                    asked = selected;
                    askedChanged = e.changed;
                    r.askFile = std::make_pair(selected, e.changed);
                    Wake(r);
                }
    }
    if (info.key != selected) info = Info{};
    if (info.Read() && info.key == shown) shownInfo = info;
    listReady = list != nullptr;
    std::vector<Files::Listed> out = list ? Files::Matching(*list, search) : std::vector<Files::Listed>{};
    return out;
}

void DrawFolder(HDC hdc, float cx, float cy, float u, COLORREF color)
{
    const std::vector<float> xs{cx - 0.44f * u, cx - 0.12f * u, cx - 0.02f * u, cx + 0.44f * u, cx + 0.44f * u, cx - 0.44f * u};
    const std::vector<float> ys{cy - 0.34f * u, cy - 0.34f * u, cy - 0.2f * u, cy - 0.2f * u, cy + 0.34f * u, cy + 0.34f * u};
    HomeStroke(hdc, xs, ys, true, std::max(1.5f, u * 0.09f), color);
}

void DrawChevronSide(HDC hdc, int cx, int cy, COLORREF color, int size)   // "<"
{
    const float s = (float)size, x = (float)cx, y = (float)cy;
    HomeStroke(hdc, {x + s * 0.5f, x - s * 0.5f, x + s * 0.5f}, {y - s, y, y + s}, false, std::max(1.5f, s * 0.36f), color);
}

// The line under the file's facts while it is shown: how far the game is.
std::wstring StatusLine(int& tone)
{
    const bool ja = !Lang::English();
    const auto say = [&](const wchar_t* text) { return HudJapanese::Note(text, ja); };
    using Phase = MyClientSchematic::Phase;
    tone = 2;
    if (!gameSays) return say(L"Waiting for the game");
    switch ((Phase)game.phase)
    {
    case Phase::Unsupported: tone = 3; return say(L"Only on 26.51 for now");
    case Phase::Stopped: tone = 3; return say(L"Stopped after an error: restart the game to use it again");
    case Phase::Failed: tone = 3; return say(Utf8ToWide(Files::ErrorText((Files::Error)game.error)).c_str());
    default: break;
    }
    if (needPlace || !game.inWorld) return say(L"Shows when you are in a world");
    if (shownInfo.sx > 0)
    {
        const int away = Files::BlocksAway(PlaceNow(), shownInfo.sx, shownInfo.sy, shownInfo.sz, game.feetX, game.feetY, game.feetZ);
        if (away > 64) return Files::Commas((uint64_t)away) + (ja ? L" ブロック離れています" : L" blocks away from you");
    }
    if ((Phase)game.phase == Phase::Shown && game.load == load) { tone = 1; return say(L"Shown"); }
    std::wstring line = say(L"Getting ready");
    if ((Phase)game.phase == Phase::Building && game.sections) line += L"  " + std::to_wstring(std::min(99u, game.built * 100 / game.sections)) + L"%";
    return line;
}

void DrawPanel(HDC hdc, const GlassLayout& g, const GlassColors& c, const Parts& p)
{
    GlassBox(hdc, p.panel, g.L(10), c.panel, c.panelA);
    const int x = p.panel.left + g.L(16), right = p.panel.right - g.L(16), small = std::max(11, g.L(11.5f)), name = std::max(13, g.L(15));
    if (selected.empty())
    {
        FontStyle semi(FW_SEMIBOLD);
        DrawTextCentered(hdc, p.panel.left, p.panel.top, p.panel.right - p.panel.left, p.panel.bottom - p.panel.top,
                         HudJapanese::Note(L"Choose a file on the left", !Lang::English()), c.muted, small);
        return;
    }
    {
        FontStyle bold(FW_BOLD);
        DrawTextSimple(hdc, x, p.panel.top + g.L(12), TexFit(hdc, std::filesystem::path(Files::LeafOf(selected)).stem().wstring(), name, right - x), c.text, name);
    }
    FontStyle semi(FW_SEMIBOLD);
    const bool reading = !info.Read(), bad = !reading && info.error != Files::Error::None;
    const auto fact = [&](int i, const wchar_t* what, const std::wstring& value)
    {
        const int y = p.panel.top + g.L(38) + i * g.L(19);
        DrawTextSimple(hdc, x, y, what, c.muted, small);
        DrawTextSimple(hdc, right - TextWidth(hdc, value, small), y, value, c.text, small);
    };
    const std::wstring none = L"—";
    fact(0, L"Size", reading || bad ? none : std::to_wstring(info.sx) + L" × " + std::to_wstring(info.sy) + L" × " + std::to_wstring(info.sz));
    fact(1, L"Blocks", reading || bad ? none : Files::Commas(info.blocks));
    fact(2, L"Volume", reading || bad ? none : Files::Commas((uint64_t)info.sx * info.sy * info.sz));
    fact(3, L"Date", reading ? none : info.date);
    if (selected != shown)
    {
        if (bad)
            DrawTextSimple(hdc, x, p.load.top + g.L(2), TexFit(hdc, HudJapanese::Note(Utf8ToWide(Files::ErrorText(info.error)), !Lang::English()), small, right - x), GlassTone(3, c), small);
        else
            DrawGlassSmallButton(hdc, g, p.load, L"Load", true, c);
        return;
    }

    int tone = 0;
    const std::wstring line = StatusLine(tone);
    DrawTextSimple(hdc, x, (p.status.top + p.status.bottom) / 2 - TextMiddle(hdc, small), TexFit(hdc, line, small, right - x), GlassTone(tone, c), small);

    Files::Place place = PlaceNow();
    static const wchar_t* const names[3] = {L"X", L"Y", L"Z"};
    for (int i = 0; i < 3; i++)
    {
        const RECT r = p.axis[i];
        const Box b = (Box)((int)Box::X + i);
        const int mid = (r.top + r.bottom) / 2;
        {
            FontStyle bold(FW_BOLD);
            DrawTextSimple(hdc, x, mid - TextMiddle(hdc, name), names[i], c.muted, name);
        }
        const bool typing = box == b;
        if (typing) GlassRingBox(hdc, r, g.L(8), c.chip, c.chipA, GlassAccent(), 255, std::max(1, g.L(1.2f)), OverlayAlpha::AllRound);
        else GlassBox(hdc, r, g.L(8), c.chip, c.chipA);
        const std::wstring value = typing ? typed : needPlace ? none : std::to_wstring(*Axis(place, b));
        const bool caret = typing && !typedFresh && (GetTickCount64() / 500) % 2;
        if (typing && typedFresh && !value.empty())   // the old number: the first key replaces it
            GlassBox(hdc, RECT{r.left + g.L(8), mid - g.L(10), r.left + g.L(16) + TextWidth(hdc, value, small), mid + g.L(10)}, g.L(4), GlassAccent(), kGlassAccentAlpha);
        DrawTextSimple(hdc, r.left + g.L(12), mid - TextMiddle(hdc, small), caret ? value + L"|" : value, typing && typedFresh ? RGB(255,255,255) : c.text, small);
        DrawGlassSmallButton(hdc, g, p.less[i], L"−", false, c);
        DrawGlassSmallButton(hdc, g, p.more[i], L"+", false, c);
    }
    DrawGlassSmallButton(hdc, g, p.move, L"Move to me", false, c);
    static const wchar_t* const mirrors[3] = {L"None", L"X", L"Z"};
    static const wchar_t* const layers[2] = {L"All", L"My height"};
    const int label = std::max(11, g.L(12));
    DrawTextSimple(hdc, x, (p.mirror[0].top + p.mirror[0].bottom) / 2 - TextMiddle(hdc, label), L"Mirror", c.text, label);
    DrawTextSimple(hdc, x, (p.layer[0].top + p.layer[0].bottom) / 2 - TextMiddle(hdc, label), L"Layers", c.text, label);
    for (int i = 0; i < 3; i++) DrawGlassSmallButton(hdc, g, p.mirror[i], mirrors[i], place.mirror == i, c);
    for (int i = 0; i < 2; i++) DrawGlassSmallButton(hdc, g, p.layer[i], layers[i], schematicLayer == (i == 1), c);
    DrawGlassSmallButton(hdc, g, p.materials, L"Materials", true, c);
    const bool waiting = waitingForShortcut && shortcutFeature == DetailFeature::Schematic && shortcutSlot == 0;
    DrawGlassSmallButton(hdc, g, p.materialsKey, waiting ? L"Press a key..." : L"Key: " + KeyName(schematicMaterialsKey), waiting, c);
    DrawGlassSmallButton(hdc, g, p.close, L"Close", false, c);
}

// ---- The list of materials (design 2026-11-17 §7.3), over the whole page: what the shown schematic takes, how many of it are
// still to get (not placed yet and not carried), and how many are carried ----
enum class Column { Item, Need, Left, Have };
struct Material {
    std::string item;
    std::wstring name;
    int need = 0, placed = 0, have = 0, left = 0;
};
bool materialsOpen = false, openedByKey = false, sortUp = false;
Column sortBy = Column::Left;
int materialScroll = 0;

std::wstring MaterialName(const std::string& item)
{
    BlockDetailsNames& names = BlockNames();
    {
        std::lock_guard guard(names.mutex);
        for (const std::string& key : Files::Materials::NameKeys(item))
            if (const auto it = names.lang.find(key); it != names.lang.end() && !it->second.empty()) return Utf8ToWide(it->second);
    }
    return Utf8ToWide(BlockDetails::Pretty(item));
}
// The list as it is now; `all` counts every row, also the ones hidden.
struct Materials {
    std::vector<Material> rows;
    int kinds = 0, done = 0;
    long long need = 0, placed = 0;
};
Materials MaterialsNow()
{
    Materials out;
    if (shown.empty() || !shownInfo.materials) return out;
    ScanBlockNames(MinecraftDataProvider::GameTextureDirectory(), false);
    static std::vector<std::uint32_t> placed;
    static std::map<std::string, std::uint32_t> held;
    static uint32_t about = 0;
    if (about != load) { placed.clear(); about = load; }
    MinecraftDataProvider::GetSchematicCounts(load, placed, held);
    for (const auto& row : *shownInfo.materials)
    {
        Material m;
        m.item = row.item;
        m.need = row.need;
        m.placed = std::min(row.need, Files::Materials::Placed(row, placed));
        if (const auto it = held.find(row.item); it != held.end()) m.have = (int)std::min<std::uint32_t>(it->second, 9999999);
        m.left = Files::Materials::Left(m.need, m.placed, m.have);
        ++out.kinds;
        out.done += m.left == 0;
        out.need += m.need;
        out.placed += m.placed;
        if (schematicHideReady && m.left == 0) continue;
        m.name = MaterialName(m.item);
        out.rows.push_back(std::move(m));
    }
    const auto value = [](const Material& m) { return sortBy == Column::Need ? m.need : sortBy == Column::Have ? m.have : m.left; };
    std::stable_sort(out.rows.begin(), out.rows.end(), [&](const Material& a, const Material& b)
    {
        if (sortBy == Column::Item) return sortUp ? a.name < b.name : b.name < a.name;
        return sortUp ? value(a) < value(b) : value(b) < value(a);
    });
    return out;
}
struct MaterialParts { RECT back, title, hide, head[4], list, foot; };
MaterialParts MaterialPartsOf(const GlassLayout& g, const RECT& row)
{
    MaterialParts p{};
    const int pad = g.L(12), h = g.L(kLineH), left = row.left + pad, right = row.right - pad, top = row.top + pad, bottom = row.bottom - pad;
    p.back = RECT{left, top, left + h, top + h};
    p.hide = RECT{right - g.L(130), top, right, top + h};
    p.title = RECT{p.back.right + g.L(12), top, p.hide.left - g.L(12), top + h};
    const int head = top + h + g.L(8), column = g.L(104), numbers = right - g.L(14) - 3 * column;
    p.head[0] = RECT{left, head, numbers, head + g.L(24)};
    for (int i = 0; i < 3; i++) p.head[i + 1] = RECT{numbers + i * column, head, numbers + (i + 1) * column, head + g.L(24)};
    p.foot = RECT{left, bottom - g.L(20), right, bottom};
    p.list = RECT{left, head + g.L(28), right, p.foot.top - g.L(6)};
    return p;
}
void DrawMaterials(HDC hdc, const GlassRowCtx& ctx)
{
    const GlassLayout& g = ctx.g;
    const GlassColors& c = ctx.c;
    const MaterialParts p = MaterialPartsOf(g, ctx.row);
    const bool ja = !Lang::English();
    const int size = std::max(12, g.L(12.5f)), small = std::max(11, g.L(11));
    const Materials now = MaterialsNow();

    GlassBox(hdc, p.back, g.L(8), c.chip, c.chipA);
    DrawChevronSide(hdc, (p.back.left + p.back.right) / 2, (p.back.top + p.back.bottom) / 2, c.text, std::max(3, g.L(5)));
    {
        FontStyle bold(FW_BOLD);
        const int name = std::max(13, g.L(15)), mid = (p.title.top + p.title.bottom) / 2;
        const std::wstring title = L"Materials  ·  " + std::filesystem::path(Files::LeafOf(shown)).stem().wstring();
        DrawTextSimple(hdc, p.title.left, mid - TextMiddle(hdc, name), TexFit(hdc, title, name, p.title.right - p.title.left), c.text, name);
    }
    DrawGlassSmallButton(hdc, g, p.hide, L"Hide ready", schematicHideReady, c);

    static const wchar_t* const heads[4] = {L"Item", L"Need", L"To get", L"Have"};
    FontStyle semi(FW_SEMIBOLD);
    const int pad = g.L(14), arrow = std::max(2, g.L(3.5f));
    for (int i = 0; i < 4; i++)
    {
        const bool on = (int)sortBy == i;
        const RECT& r = p.head[i];
        const int mid = (r.top + r.bottom) / 2, w = TextWidth(hdc, heads[i], small), x = i ? r.right - w : r.left + pad;
        DrawTextSimple(hdc, x, mid - TextMiddle(hdc, small), heads[i], on ? GlassAccent() : c.muted, small);
        if (on) DrawChevron(hdc, i ? x - g.L(10) : x + w + g.L(10), mid, sortUp, GlassAccent(), arrow);
    }

    const int rows = RowsShown(g, p.list), most = std::max(0, (int)now.rows.size() - rows);
    materialScroll = std::clamp(materialScroll, 0, most);
    for (int i = 0; i < rows && materialScroll + i < (int)now.rows.size(); i++)
    {
        const Material& m = now.rows[materialScroll + i];
        const RECT r = RowRect(g, p.list, i);
        const int mid = (r.top + r.bottom) / 2, icon = g.L(22);
        GlassBox(hdc, r, g.L(8), c.panel, c.panelA);
        if (const auto* picture = HudItemPicture(m.item, icon)) ItemIcons::Draw(hdc, *picture, r.left + g.L(10), mid - icon / 2, icon);
        const int x = r.left + g.L(42);
        DrawTextSimple(hdc, x, mid - TextMiddle(hdc, size), TexFit(hdc, m.name, size, p.head[1].left - x), c.text, size);
        const int values[3] = {m.need, m.left, m.have};
        for (int k = 0; k < 3; k++)
        {
            const std::wstring text = Files::Commas((uint64_t)values[k]);
            const COLORREF color = k == 1 ? GlassTone(m.left ? 3 : 1, c) : k == 2 && !m.have ? c.muted : c.text;
            DrawTextSimple(hdc, p.head[k + 1].right - TextWidth(hdc, text, size), mid - TextMiddle(hdc, size), text, color, size);
        }
    }
    DrawTexListBar(hdc, g, c, p.list, materialScroll, most);
    if (now.rows.empty())
        DrawTextCentered(hdc, p.list.left, p.list.top, p.list.right - p.list.left, g.L(90),
                         HudJapanese::Note(now.kinds ? L"You have everything" : L"Getting ready", ja), now.kinds ? GlassTone(1, c) : c.muted, size);

    const int mid = (p.foot.top + p.foot.bottom) / 2 - TextMiddle(hdc, small);
    const std::wstring done = Files::Commas((uint64_t)now.placed) + L" / " + Files::Commas((uint64_t)now.need) + (ja ? L" 設置済み（" : L" placed (") +
                              std::to_wstring(now.need ? now.placed * 100 / now.need : 0) + (ja ? L"%）" : L"%)");
    const std::wstring kinds = std::to_wstring(now.done) + L" / " + std::to_wstring(now.kinds) + (ja ? L" 種類が揃いました" : L" items ready");
    DrawTextSimple(hdc, p.foot.left + g.L(4), mid, kinds + L"  ·  " + done, c.muted, small);
    int x = p.foot.right - g.L(4);
    const auto count = [&](std::uint32_t n, const wchar_t* en, const wchar_t* jp, COLORREF color)
    {
        if (!n) return;
        const std::wstring text = (ja ? jp : en) + std::to_wstring(n);
        x -= TextWidth(hdc, text, small);
        DrawTextSimple(hdc, x, mid, text, color, small);
        x -= g.L(14);
    };
    if (gameSays && game.load == load) { count(game.turned, L"Turned: ", L"向き違い：", RGB(255,214,24)); count(game.wrong, L"Wrong: ", L"違うブロック：", RGB(255,84,72)); }
}
bool ClickMaterials(const GlassRowCtx& ctx, int mx, int my)
{
    const MaterialParts p = MaterialPartsOf(ctx.g, ctx.row);
    if (ContainsPoint(p.back, mx, my)) materialsOpen = openedByKey = false;
    if (ContainsPoint(p.hide, mx, my)) { schematicHideReady = !schematicHideReady; materialScroll = 0; SaveConfig(); }
    for (int i = 0; i < 4; i++)
        if (ContainsPoint(p.head[i], mx, my))
        {
            const Column to = (Column)i;
            sortUp = sortBy == to ? !sortUp : to == Column::Item;   // numbers start with the most, names with A
            sortBy = to;
            materialScroll = 0;
        }
    return true;
}

bool MaterialsShown() { return materialsOpen && !shown.empty(); }
void Draw(HDC hdc, const GlassRowCtx& ctx)
{
    if (MaterialsShown()) { Now(); DrawMaterials(hdc, ctx); return; }   // Now: keeps the shown file's facts read
    const GlassLayout& g = ctx.g;
    const GlassColors& c = ctx.c;
    const Parts p = PartsOf(g, ctx.row);
    const std::vector<Files::Listed> list = Now();
    const bool ja = !Lang::English();
    const int size = std::max(12, g.L(12.5f)), small = std::max(11, g.L(10.5f));

    GlassBox(hdc, p.up, g.L(8), c.chip, c.chipA);
    DrawChevron(hdc, (p.up.left + p.up.right) / 2, (p.up.top + p.up.bottom) / 2, true, folder.empty() ? c.muted : c.text, std::max(3, g.L(5)));
    {
        const RECT r = p.search;
        const bool on = box == Box::Search;
        GlassRingBox(hdc, r, g.L(8), c.chip, c.chipA, on ? GlassAccent() : c.line, 255, std::max(1, g.L(1)), OverlayAlpha::AllRound);
        const int mid = (r.top + r.bottom) / 2, x = r.left + g.L(34);
        DrawSearchIcon(hdc, r.left + g.L(17), (float)mid, (float)g.L(13), on ? GlassAccent() : c.muted);
        FontStyle semi(FW_SEMIBOLD);
        const std::wstring where = L"schematics/" + Files::Join(folder, L"");
        if (search.empty() && !on) DrawTextSimple(hdc, x, mid - TextMiddle(hdc, size), TexFit(hdc, where, size, r.right - x - g.L(8)), c.muted, size);
        else DrawTextSimple(hdc, x, mid - TextMiddle(hdc, size), search + ImeTail(on, (GetTickCount64() / 500) % 2), c.text, size);
        if (on) imeAnchor = {x + TextWidth(hdc, search + imeComposing, size), r.bottom + g.L(4)};
    }
    DrawGlassSmallButton(hdc, g, p.open, L"Open folder", false, c);

    const int rows = RowsShown(g, p.list), most = std::max(0, (int)list.size() - rows);
    scroll = std::clamp(scroll, 0, most);
    for (int i = 0; i < rows && scroll + i < (int)list.size(); i++)
    {
        const Files::Listed& e = list[scroll + i];
        const RECT r = RowRect(g, p.list, i);
        const std::wstring key = Files::Join(folder, e.file);
        const bool chosen = !e.folder && key == selected, isShown = !e.folder && key == shown;
        GlassBox(hdc, r, g.L(8), chosen ? c.sel : c.panel, chosen ? c.selA : c.panelA);
        const float cx = (float)(r.left + g.L(20)), cy = (r.top + r.bottom) / 2.0f;
        if (e.folder) DrawFolder(hdc, cx, cy, (float)g.L(17), GlassAccent());
        else DrawModuleGlyph(hdc, DetailFeature::Schematic, cx, cy, (float)g.L(17), isShown ? GlassAccent() : c.muted);
        int right = r.right - g.L(12);
        FontStyle semi(FW_SEMIBOLD);
        if (isShown)
        {
            const std::wstring mark = L"Shown";
            right -= TextWidth(hdc, mark, small);
            DrawTextSimple(hdc, right, (int)cy - TextMiddle(hdc, small), mark, GlassAccent(), small);
            right -= g.L(8);
        }
        DrawTextSimple(hdc, r.left + g.L(38), (int)cy - TextMiddle(hdc, size), TexFit(hdc, e.name, size, right - r.left - g.L(38)), c.text, size);
    }
    DrawTexListBar(hdc, g, c, p.list, scroll, most);
    FontStyle semi(FW_SEMIBOLD);
    if (listReady && list.empty())
    {
        const RECT& r = p.list;
        const std::wstring none = HudJapanese::Note(search.empty() ? L"No .mcstructure files here" : L"Nothing with that name", ja);
        DrawTextCentered(hdc, r.left, r.top, r.right - r.left, g.L(80), none, c.muted, size);
        if (search.empty())
            DrawTextCentered(hdc, r.left, r.top + g.L(24), r.right - r.left, g.L(80), HudJapanese::Note(L"Put them in with Open folder", ja), c.muted, small);
    }

    // Under the list: what of the shown schematic does not show as it is.
    std::wstring note;
    if (gameSays && !shown.empty() && selected == shown && game.load == load)
    {
        const auto add = [&](std::wstring text) { note += (note.empty() ? L"" : L"  ·  ") + text; };
        if (game.unknown) add((ja ? L"この版に無いブロック：" : L"Not in this version: ") + std::to_wstring(game.unknown));
        if (game.standIns) add((ja ? L"ガラスで表示：" : L"Shown as glass: ") + std::to_wstring(game.standIns));
        if (game.full) add(HudJapanese::Note(L"Too big to show at once: only the nearest part", ja));
        if (game.wrong) add((ja ? L"違うブロック：" : L"Wrong: ") + std::to_wstring(game.wrong));
        if (game.turned) add((ja ? L"向き違い：" : L"Turned: ") + std::to_wstring(game.turned));
    }
    if (!note.empty())
        DrawTextSimple(hdc, p.foot.left + g.L(4), (p.foot.top + p.foot.bottom) / 2 - TextMiddle(hdc, small), TexFit(hdc, note, small, p.foot.right - p.foot.left - g.L(4)), GlassTone(2, c), small);
    DrawPanel(hdc, g, c, p);
}

bool Click(HWND hwnd, const GlassRowCtx& ctx, int mx, int my, bool right)
{
    if (MaterialsShown()) return !right && ClickMaterials(ctx, mx, my);
    const GlassLayout& g = ctx.g;
    const Parts p = PartsOf(g, ctx.row);
    const bool panel = !shown.empty() && selected == shown;   // the buttons of the shown file are there
    if (right)   // a right-click takes the key away, as on every key
    {
        if (!panel || !ContainsPoint(p.materialsKey, mx, my)) return false;
        schematicMaterialsKey = 0;
        SaveConfig();
        return true;
    }
    const auto hit = [&](const RECT& r) { return ContainsPoint(r, mx, my); };
    if (hit(p.search)) { StartTyping(Box::Search); SetFocus(hwnd); return true; }
    if (hit(p.up))
    {
        if (!folder.empty()) { folder.pop_back(); search.clear(); scroll = 0; }
        return true;
    }
    if (hit(p.open))
    {
        std::error_code ec;
        const std::filesystem::path where = Root() / Files::Join(folder, L"");
        std::filesystem::create_directories(where, ec);
        ShellExecuteW(nullptr, L"open", where.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return true;
    }
    if (hit(p.list))
    {
        const std::vector<Files::Listed> list = Now();
        for (int i = 0; i < RowsShown(g, p.list) && scroll + i < (int)list.size(); i++)
        {
            if (!hit(RowRect(g, p.list, i))) continue;
            const Files::Listed& e = list[scroll + i];
            if (e.folder) { folder.push_back(e.file); search.clear(); scroll = 0; }
            else selected = Files::Join(folder, e.file);
            break;
        }
        return true;
    }
    if (selected.empty() || !hit(p.panel)) return true;
    if (selected != shown)
    {
        if (hit(p.load) && info.Read() && info.error == Files::Error::None) Show(selected);
        return true;
    }
    if (hit(p.move)) { MoveToPlayer(); return true; }
    if (hit(p.materials)) { StopTyping(); materialsOpen = true; materialScroll = 0; return true; }
    if (hit(p.materialsKey))   // the key that opens the list; the next key pressed becomes it
    {
        StopTyping();
        waitingForShortcut = true;
        SetFocus(hwnd);
        shortcutFeature = DetailFeature::Schematic;
        shortcutSlot = 0;
        return true;
    }
    if (hit(p.close)) { Hide(); return true; }
    for (int i = 0; i < 2; i++) if (hit(p.layer[i])) { schematicLayer = i == 1; SaveConfig(); return true; }
    if (needPlace) return true;   // it stands nowhere yet
    Files::Place place = PlaceNow();
    for (int i = 0; i < 3; i++)
    {
        const Box b = (Box)((int)Box::X + i);
        if (hit(p.axis[i])) { StartTyping(b); SetFocus(hwnd); return true; }
        if (hit(p.less[i]) || hit(p.more[i])) { *Axis(place, b) += hit(p.more[i]) ? 1 : -1; SetPlace(place); return true; }
        if (hit(p.mirror[i])) { place.mirror = i; SetPlace(place); return true; }
    }
    return true;
}

bool Wheel(const GlassLayout& g, const RECT& row, int mx, int my, int steps)
{
    if (MaterialsShown())
    {
        if (!ContainsPoint(MaterialPartsOf(g, row).list, mx, my)) return false;
        materialScroll = std::max(0, materialScroll - steps * 2);   // the drawing keeps it inside
        return true;
    }
    const Parts p = PartsOf(g, row);
    if (!ContainsPoint(p.files, mx, my)) return false;
    scroll = std::clamp(scroll - steps * 2, 0, std::max(0, (int)Now().size() - RowsShown(g, p.list)));
    return true;
}

void Rows(std::vector<GlassSetting>& rows)
{
    if (!MaterialsShown()) rows.push_back(PercentSlider(L"Opacity", L"", schematicOpacity, 10, 100));   // the list takes the room
    GlassSetting s;
    s.kind = GlassRowKind::Custom;
    float used = 0;
    for (const auto& row : rows) used += GlassRowPitch(row);
    s.pitch = std::max(240.0f, kGlassRowBottom - GlassRowTop() - used - 0.5f);
    s.draw = [](HDC hdc, const GlassRowCtx& x) { Draw(hdc, x); };
    s.click = [](HWND hwnd, const GlassRowCtx& x, int mx, int my, bool right) { return Click(hwnd, x, mx, my, right); };
    rows.push_back(s);
}
}  // namespace SchematicUi
