// PLAY screen in the home screen's look (PlayLook.h), layout as it is (look A, chosen by the author on 2026-12-28).
// and the Settings screen (look C, 2026-12-29: nothing shows through, every setting a box of its own).
// `--dump <folder>` writes what the DLL would answer, for looking at it on the game's own page in a browser.
#include "../HomeBackdrop.h"
#include "../PlayLook.h"
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <set>

static bool Has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }
static size_t Count(const std::string& text, const std::string& part)
{
    size_t n = 0;
    for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size())) n++;
    return n;
}

int main(int argc, char** argv)
{
    if (argc > 2 && std::strcmp(argv[1], "--dump") == 0) {
        const std::string to = std::string(argv[2]) + "/";
        std::ofstream(to + "head.html", std::ios::binary) << PlayLook::Head(true);
        for (const auto& p : PlayLook::Pictures()) std::ofstream(to + p.name + ".png", std::ios::binary) << PlayLook::Png(p.picture);
        std::ofstream(to + "state-on.png", std::ios::binary) << PlayLook::OwnFile("/hbui/originx/state-1.png", true)->bytes;
        std::ofstream(to + "state-off.png", std::ios::binary) << PlayLook::OwnFile("/hbui/originx/state-1.png", false)->bytes;
        return 0;
    }
    // Only the page with the PLAY screen: never the in-game page, a script or a picture.
    for (const char* u : {"ui://./hbui/index.html", "/hbui/index.html", "coui://hbui/index.html", "ui://./hbui/index.html?x=1", "ui://./hbui/index.html#/play/all"})
        assert(PlayLook::IsPage(u));
    for (const char* u : {"", "ui://./hbui/gameplay.html", "/hbui/index-ded6287479b3aaccfe37.js", "/hbui/index.html.png", "/other/index.html", "index.html", "/xhbui/index.html"})
        assert(!PlayLook::IsPage(u));

    // The game's own page is kept as it is, byte for byte; ours goes in once, before its head ends.
    const std::string page = "<!doctype html><html><head><script defer=\"defer\" src=\"/hbui/index-1.js\"></script></head><body><div id=\"root\"></div></body></html>";
    const std::string with = PlayLook::Insert(page, true);
    const size_t at = with.find("<style id=\"originx-play\">");
    assert(at != std::string::npos && at < with.find("</head>"));
    std::string without = with;
    without.erase(with.find(PlayLook::Head(true)), PlayLook::Head(true).size());
    assert(without == page);
    assert(PlayLook::Insert(with, true) == with);                                   // never twice
    for (const char* other : {"", "not a page", "<html><body></body></html>"}) assert(PlayLook::Insert(other, true) == other);   // a page we do not know
    assert(Count(PlayLook::Head(true), "</style>") == 1 && Count(PlayLook::Head(true), "</script>") == 1);

    // The switch: the page starts with the state it was read with, and asks again each time PLAY opens.
    assert(Has(PlayLook::Head(true), "on=true") && Has(PlayLook::Head(false), "on=false") && !Has(PlayLook::Head(false), "on=true"));
    const auto width = [](const std::string& png) { return static_cast<unsigned char>(png.at(19)); };
    const auto yes = PlayLook::OwnFile("ui://./hbui/originx/state-3.png", true), no = PlayLook::OwnFile("ui://./hbui/originx/state-4.png", false);
    assert(yes && no && width(yes->bytes) == 2 && width(no->bytes) == 1 && yes->bytes.substr(1, 3) == "PNG" && yes->type == "image/png");
    // A name of ours that does not exist is still ours (the game is not asked for it), everything else is the game's.
    const auto gone = PlayLook::OwnFile("/hbui/originx/none.png", true);
    assert(gone && gone->bytes.empty());
    for (const char* u : {"/hbui/index.html", "/hbui/assets/listItem.png", "/hbui/originx", "", "/x/originx/state.png"}) assert(!PlayLook::OwnFile(u, true));

    // Every picture the look names is answered, and every one we answer is used.
    const std::string play = PlayLook::Css(), settings = PlayLook::SettingsCss(), css = play + settings;
    std::set<std::string> named, given;
    for (size_t u = css.find("url("); u != std::string::npos; u = css.find("url(", u + 1)) {
        const std::string url = css.substr(u + 4, css.find(')', u) - u - 4);
        assert(url.rfind("/hbui/originx/", 0) == 0);
        const auto file = PlayLook::OwnFile(url, true);
        if (!file || file->bytes.empty()) { std::cerr << "no picture for " << url << "\n"; return 1; }
        named.insert(url.substr(14));
    }
    for (const auto& p : PlayLook::Pictures()) { given.insert(std::string(p.name) + ".png"); assert(p.picture.w == p.picture.h && p.picture.px.size() == static_cast<size_t>(p.picture.w) * p.picture.h); }
    assert(named == given);

    // Nothing outside PLAY and Settings is touched: every rule starts at a class our script sets there only. What is for
    // Settings alone never reaches PLAY (the author on 2026-12-29: PLAY stays as it is, with the world behind it).
    assert(!Has(play, ".ox-set") && !Has(settings, ".ox-play") && Has(PlayLook::Head(true), css));
    size_t rules = 0;
    for (size_t open = css.find('{'), from = 0; open != std::string::npos; from = css.find('}', open) + 1, open = css.find('{', from), ++rules) {
        std::string selectors = css.substr(from, open - from);
        while (!selectors.empty()) {
            const size_t comma = selectors.find(',');
            const std::string one = selectors.substr(0, comma);
            if (one.rfind(open < play.size() ? ".ox-play" : ".ox-set", 0) != 0) { std::cerr << "not only on our screens: " << one << "\n"; return 1; }
            selectors = comma == std::string::npos ? "" : selectors.substr(comma + 1);
        }
    }
    assert(rules > 20 && Count(css, "{") == Count(css, "}"));
    // Colours and pictures only: nothing that could move a button away from where the game puts it.
    for (const char* bad : {"display:", "position:", "content:", ";width:", "{width:", "height:", "font", "visibility", "pointer-events", "@", "\n", "<", ">"})
        if (Has(css, bad)) { std::cerr << "in the look: " << bad << "\n"; return 1; }
    // Settings: the page's ground covers what is behind it; PLAY's does not.
    const auto ground = [](const std::string& sheet) {
        const size_t at = sheet.find(".vanilla-neutral50-overlay");
        const size_t from = sheet.find("background-color:", at) + 17;
        return sheet.substr(from, sheet.find_first_of(";}", from) - from);
    };
    // With the dark that is in the background pictures this is the approved 0.62.
    assert(std::fabs(1 - (1 - std::atof(ground(play).c_str() + 13)) * (1 - HomeBackdrop::kDark) - 0.62) < 0.001);
    assert(ground(play).rfind("rgba(8,13,30,", 0) == 0 && ground(settings) == "#0c1122");
    for (const auto& p : PlayLook::Pictures())
        if (std::string(p.name).rfind("row", 0) == 0) assert(p.picture.px[p.picture.px.size() / 2 + p.picture.w / 2] >> 24 == 0xFF);
    assert(Has(settings, "row.png") && Has(settings, "row_hover.png") && !Has(play, "row.png"));
    // The parts that would be without a colour if a class name of the page changed are named by what they are.
    for (const char* part : {".vanilla-primary-background", ".vanilla-neutral50-background", ".vanilla-secondary-border-interactive", "[data-testid=toggle]"}) assert(Has(settings, part));

    // Making and changing a world (the author on 2026-12-29: yes, those too): the same look as Settings. PLAY keeps its own.
    const std::string script = PlayLook::Script(true);
    for (const char* route : {"/oreui-settings", "/create-new-world", "/start-from-template", "/edit-world", "/edit-realm-world"}) assert(Has(script, "\"" + std::string(route) + "\""));
    assert(!Has(script, "[\"/play"));
    // There the list stands under Play (or Create): the open part is a quiet box, only the button is blue (the author on
    // 2026-12-29: are Play and General the same colour in Minecraft?). In Settings, without such a button, it stays blue.
    const std::string open = ".vanilla-neutral80-background-select.selected{", world = ".ox-set.ox-world " + open;
    const auto rule = [&](const std::string& start) { const size_t at = settings.find(start); return at == std::string::npos ? std::string() : settings.substr(at, settings.find('}', at) - at); };
    assert(Has(rule(".ox-set " + open), "/play.png") && Has(rule(world), "/row_hover.png") && settings.find(world) > settings.find(".ox-set " + open));
    assert(Has(script, "\"ox-world\""));
    // A choice that cannot be pressed has our frame too, not the game's grey one.
    assert(Has(settings, ".vanilla-secondary-border-disable") && Has(settings, "[data-testid=toggle].disabled"));

    // The same blue and the same boxes as the home screen.
    const auto home = HomeLook::Pictures();
    size_t same = 0;
    for (const auto& p : PlayLook::Pictures())
        for (const auto& [mine, theirs] : {std::pair{"play", HomeLook::kPlay}, {"play_hover", HomeLook::kPlayHover}, {"button", HomeLook::kButton}, {"button_hover", HomeLook::kButtonHover}})
            if (std::strcmp(p.name, mine) == 0)
                for (const auto& [name, picture] : home) if (std::strcmp(name, theirs) == 0) { assert(p.picture.px == picture.px); same++; }
    assert(same == home.size());
    std::cout << "OK " << rules << " rules, " << css.size() << " bytes\n";
}
