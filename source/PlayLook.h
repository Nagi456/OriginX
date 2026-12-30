#pragma once
// PLAY screen: Minecraft's own PLAY page in the home screen's look, with its layout as it is (look A, chosen by the author
// on 2026-12-28; design note docs/superpowers/specs/2026-12-27-home-screen-design.md). That screen is a web page of the
// game (Ore UI, gui/dist/hbui/index.html), so a resource pack cannot reach it. The DLL (client/PlayPage.cpp) answers the
// game's request for the page with the game's own file and Head() put in before </head>; the files in the game's folder
// are never changed, and without OriginX the page is Minecraft's.
//   * The page names its colours (.vanilla-<role>-<part>) and its boxes (--<part><State>BorderImage...). Only those names
//     are used for what matters. The few hashed class names (kFrame...) are for finer points and may stop matching after a
//     game update: the part then only looks a little less finished.
//   * Everything is under .ox-play, a class our script sets on the PLAY routes only and only while Home Screen is on.
//   * Settings (/oreui-settings) is another route of the same page. It has the same parts and, on top, SettingsCss() under
//     .ox-set: look C, chosen by the author on 2026-12-29 - nothing shows through, every setting a box of its own.
//     The pages that make a world, start one from a template or change one are built from the same parts: the same look.
//   * The boxes are the home screen's pictures (HomeLook.h), answered by the DLL under /hbui/originx/.
// Pure data and text: tests/play_look.cpp.
#include "HomeLook.h"
#include "LitePack.h"

#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace PlayLook {

using InventoryLook::Picture;

inline constexpr char kPath[] = "/hbui/originx/";
struct Named { const char* name; Picture picture; };

namespace detail {
// Only the upper line and corners cut away: the lower half of a world's card, right under its picture.
inline Picture Lower(uint32_t fill, uint32_t line)
{
    const Picture box = HomeLook::detail::Box(fill, line);
    Picture p = box;
    for (int y = 0; y < box.h / 2; ++y)
        for (int x = 0; x < box.w; ++x) p.px[static_cast<size_t>(y) * box.w + x] = box.px[static_cast<size_t>(box.h / 2) * box.w + x];
    return p;
}
// A box with kRoom of nothing around it, for a button that fills the bar from edge to edge.
inline constexpr int kRoom = 2;
inline Picture Wide(uint32_t fill, uint32_t line)
{
    const Picture box = HomeLook::detail::Box(fill, line);
    constexpr int room = kRoom * HomeLook::kPx;
    Picture p{box.w + 2 * room, box.h + 2 * room, std::vector<uint32_t>(static_cast<size_t>(box.w + 2 * room) * (box.h + 2 * room))};
    for (int y = 0; y < box.h; ++y)
        for (int x = 0; x < box.w; ++x) p.px[static_cast<size_t>(y + room) * p.w + x + room] = box.px[static_cast<size_t>(y) * box.w + x];
    return p;
}
// Nothing, or only a line at the left that stops before the corners (between a world's name and its pen).
inline Picture Clear(uint32_t left = 0)
{
    constexpr int side = HomeLook::kSide * HomeLook::kPx;
    Picture p{side, side, std::vector<uint32_t>(static_cast<size_t>(side) * side)};
    constexpr int slice = HomeLook::kSlice * HomeLook::kPx;
    for (int y = slice; y < side - slice; ++y)
        for (int x = 0; x < 3 * HomeLook::kPx / 4; ++x) p.px[static_cast<size_t>(y) * side + x] = left;
    return p;
}
} // namespace detail

// Answered as /hbui/originx/<name>.png. The first four are the home screen's.
inline std::vector<Named> Pictures()
{
    std::vector<Named> p;
    // The home screen's own four under this page's names (theirs in the pack are the game's, HomeLook.h).
    auto home = HomeLook::Pictures();
    const char* const names[] = {"play", "play_hover", "button", "button_hover"};
    for (size_t i = 0; i < home.size(); ++i) p.push_back({names[i], std::move(home[i].second)});
    p.push_back({"off", HomeLook::detail::Box(0x99101628, 0x663C4E78)});         // a button that cannot be pressed
    p.push_back({"play_press", HomeLook::detail::Box(0xFF2459B4, 0xFF8FC4FF)});
    p.push_back({"lower", detail::Lower(0xCC0F1528, 0xCC3C4E78)});
    p.push_back({"over", HomeLook::detail::Box(0x733A64B4, 0xFF8FC4FF)});        // the mouse over a row, or the row chosen by keys
    p.push_back({"press", HomeLook::detail::Box(0x99243F78, 0xFF8FC4FF)});
    p.push_back({"bar", detail::Wide(0xCC0F1528, 0xCC3C4E78)});                  // the two buttons in the bar at the top
    p.push_back({"bar_hover", detail::Wide(0xE61C2A50, 0xFF8FC4FF)});
    p.push_back({"clear", detail::Clear()});
    p.push_back({"pen", detail::Clear(0xCC3C4E78)});
    p.push_back({"row", detail::Wide(0xFF17203E, 0xFF2C3A63)});                  // one setting; nothing shows through it
    p.push_back({"row_hover", detail::Wide(0xFF1C2A50, 0xFF8FC4FF)});
    return p;
}

inline std::string Png(const Picture& p) { return LitePack::RgbaPng(p.w, p.h, p.px); }

namespace detail {
struct Sheet {
    std::string scope = ".ox-play", css;
    void Rule(const std::string& selectors, const std::string& body)   // "a,b" -> ".ox-play a,.ox-play b{...}"
    {
        std::string all;
        for (size_t from = 0; from <= selectors.size();) {
            const size_t comma = selectors.find(',', from), to = comma == std::string::npos ? selectors.size() : comma;
            all += (all.empty() ? "" : ",") + scope + " " + selectors.substr(from, to - from);
            from = to + 1;
        }
        css += all + "{" + body + "}";
    }
    static std::string Of(const char* role, const char* part) { return std::string(".vanilla-") + role + "-" + part; }
    static const char* Property(std::string_view part)
    {
        if (part == "text") return "color";
        return part == "border" || part == "outline" || part == "bevel" || part == "specular" ? "border-color" : "background-color";
    }
    // The page's own naming: <name> and <name>-interactive; a state is a class on the part or on one around it.
    void Colour(const char* role, const char* part, const char* value)
    {
        const std::string n = Of(role, part);
        Rule(n + "," + n + "-interactive", std::string(Property(part)) + ":" + value);
    }
    void Colour(const char* role, const char* part, const char* state, const char* shortState, const char* value)
    {
        const std::string n = Of(role, part), s = std::string(".") + state, only = n + "-" + shortState, any = n + "-interactive";
        Rule(only + s + "," + s + " " + only + "," + any + s + "," + s + " " + any, std::string(Property(part)) + ":" + value);
    }
    // The light and dark lines the page puts on its boxes, in every state they can have.
    void Lines(const char* role, const char* value)
    {
        for (const char* part : {"bevel", "specular"}) {
            const std::string n = Of(role, part);
            Rule(n + "," + n + "-interactive," + n + "-select," + n + "-hover," + n + "-press", std::string("border-color:") + value + " !important");
        }
    }
    // The page's rem is five of the game's pixels; a box's corner is five of them (HomeLook::kSlice), twenty in the picture.
    static std::string Box(const char* picture, bool wide = false)
    {
        return std::string("border-image-source:url(") + kPath + picture + ".png);border-image-outset:0 0 0 0;" +
               (wide ? "border-image-slice:28 28 28 28 fill;border-image-width:1.4rem 1.4rem 1.4rem 1.4rem" : "border-image-slice:20 20 20 20 fill;border-image-width:1rem 1rem 1rem 1rem");
    }
    // The page's boxes made of a picture: --<part><State>BorderImage...
    static std::string Variables(const char* part, std::initializer_list<std::pair<const char*, const char*>> states)
    {
        std::string v;
        for (const auto& [state, picture] : states) {
            const std::string n = std::string("--") + part + state + "BorderImage";
            v += n + "Source:url(" + kPath + picture + ".png);" + n + "Slice:20 20 20 20 fill;" + n + "Width:1rem 1rem 1rem 1rem;" + n + "Outset:0 0 0 0;";
        }
        return v;
    }
    // A button the page puts together from two boxes and four lines: one box of ours instead.
    void Button(const char* role, const char* normal, const char* hover, const char* press)
    {
        const std::string outer = Of(role, "shadow-interactive") + Of(role, "border-interactive"), inner = Of(role, "background-interactive");
        Rule(outer, "background-color:transparent;" + Box(normal));
        Rule(outer + ".hovered", Box(hover));
        Rule(outer + ".pressed", Box(press));
        Rule(outer + ".disabled", "background-color:transparent;" + Box("off"));
        Rule(inner + "," + inner + ".hovered,.hovered " + inner + "," + inner + ".pressed,.pressed " + inner + "," + inner + ".disabled,.disabled " + inner,
             "background-color:transparent");
        Lines(role, "transparent");
        Colour(role, "text", "#dfe8fb");
        Colour(role, "text", "disabled", "disable", "#7f8bab");
        Colour(role, "icon", "#dfe8fb");
        Rule(Of(role, "outline-interactive"), "border-color:#8fc4ff;border-radius:0.7rem");
    }
};
} // namespace detail

inline std::string Css()
{
    using detail::Sheet;
    Sheet s;
    // Over the game's (blurred) panorama, the home screen's dark blue instead of black. The pictures hold half of the dark
    // themselves (HomeBackdrop::kDark): with it these are the approved 0.62 and 0.72.
    s.Colour("neutral50", "overlay", "rgba(8,13,30,0.24)");
    s.Colour("neutral", "overlay", "rgba(8,13,30,0.44)");

    // Boxes: tabs, rows and cards, text fields.
    const std::initializer_list<std::pair<const char*, const char*>> row = {{"Default", "clear"}, {"Hovered", "over"}, {"Focused", "over"}, {"Pressed", "press"},
        {"PressedFocused", "press"}, {"Disabled", "clear"}, {"DisabledFocused", "over"}};
    const std::initializer_list<std::pair<const char*, const char*>> pen = {{"Default", "pen"}, {"Hovered", "over"}, {"Focused", "over"}, {"Pressed", "press"}, {"PressedFocused", "press"}};
    s.css += ".ox-play{" + Sheet::Variables("tabBarNeutral", {{"Default", "button"}, {"Hovered", "button_hover"}, {"Focused", "button_hover"}, {"Pressed", "play"}, {"PressedFocused", "play_hover"}}) +
             Sheet::Variables("listItemBase", {{"Default", "button"}, {"Focused", "button_hover"}}) + Sheet::Variables("listItemAction", row) +
             Sheet::Variables("listItemAdditionalAction", pen) + Sheet::Variables("baseTextField", {{"Default", "button"}, {"Hovered", "button_hover"}, {"Focused", "button_hover"}, {"Disabled", "off"}}) + "}";
    // The chosen tab is two of the game's pixels lower than the others, and they have their shadow below: one height and
    // the words in the middle for all, without moving the tabs.
    std::string tabs;
    for (const auto& [state, top, bottom] : {std::tuple{"Default", "0.6rem", "0.6rem"}, {"Hovered", "0.6rem", "0.6rem"}, {"Focused", "0.8rem", "0.8rem"}, {"Pressed", "0.4rem", "0.8rem"}, {"PressedFocused", "0.6rem", "1rem"}})
        tabs += std::string("--tabBarNeutral") + state + "BorderTopWidth:" + top + ";--tabBarNeutral" + state + "BorderBottomWidth:" + bottom + ";";
    s.css += ".ox-play{" + tabs + "--tabBarNeutralPressedBorderImageOutset:0.4rem 0 0 0;--tabBarNeutralPressedFocusedBorderImageOutset:0.4rem 0 0 0}";
    // A gap between the tabs, as between the home screen's buttons.
    s.Rule("[data-testid=play-screen-tab-bar-realms],[data-testid=play-screen-tab-bar-servers]", "margin-left:1.2rem");

    // The bar at the top: no white band, its two buttons as boxes.
    for (const char* part : {"background", "shadow"}) s.Colour("neutral20", part, "transparent");
    s.Lines("neutral20", "transparent");
    s.Colour("neutral20", "background", "hovered", "hover", "transparent");
    s.Colour("neutral20", "background", "pressed", "press", "transparent");
    s.Colour("neutral20", "background", "disabled", "disable", "transparent");
    s.Colour("neutral20", "text", "#ffffff");
    s.Colour("neutral20", "text", "disabled", "disable", "#7f8bab");
    s.Rule(".vanilla-neutral20-outline-interactive", "border-color:#8fc4ff;border-radius:0.6rem");
    for (const char* id : {"navigation-bar-layout-back-button", "vanilla-screen-layout-friends-button"}) {
        const std::string b = std::string("[data-testid=") + id + "]";
        s.Rule(b, "border-style:solid;border-color:transparent;border-top-width:0.2rem;border-right-width:0.2rem;border-bottom-width:0.2rem;border-left-width:0.2rem;" + Sheet::Box("bar", true));
        s.Rule(b + ".hovered", Sheet::Box("bar_hover", true));
    }
    s.Rule("[data-testid=navigation-bar-layout-back-button] img", "filter:invert(1)");

    // Plain areas, their lines and texts (also the questions that open over PLAY).
    s.Colour("neutral", "background", "#141c36");
    s.Colour("neutral60", "background", "#1a2442");
    s.Colour("neutral80", "background", "#0f1528");
    s.Colour("neutral100", "background", "#0a0f20");
    s.Colour("neutralAlpha60", "background", "rgba(15,21,40,0.8)");
    s.Rule(".vanilla-neutralAlpha60-background", "border-color:#3c4e78;border-radius:0.45rem");
    s.Colour("neutralAlpha60", "background", "hovered", "hover", "rgba(58,100,180,0.45)");
    s.Colour("neutralAlpha60", "background", "pressed", "press", "rgba(36,63,120,0.6)");
    s.Colour("neutralAlpha60", "background", "selected", "select", "rgba(47,111,220,0.72)");
    for (const char* role : {"neutral", "neutral60", "neutral80"}) {
        s.Colour(role, "background", "hovered", "hover", "#1c2a50");
        s.Colour(role, "background", "pressed", "press", "#101730");
    }
    for (const char* role : {"neutral", "neutral60", "neutral80", "neutralAlpha60"}) {
        s.Colour(role, "border", "#3c4e78");
        s.Lines(role, "rgba(143,196,255,0.12)");
        s.Colour(role, "outline", "#8fc4ff");
        s.Colour(role, "icon", "#dfe8fb");
        s.Colour(role, "text", "#eef3ff");
        const std::string dimmer = Sheet::Of(role, "text") + ".dimmer", dimmest = Sheet::Of(role, "text") + ".dimmest";
        s.Rule(dimmer + "," + dimmest, "color:#9fb2dc");
    }

    // Buttons.
    s.Button("primary", "play", "play_hover", "play_press");
    s.Colour("primary", "text", "#ffffff");
    s.Button("secondary", "button", "button_hover", "press");
    s.Button("neutral60", "button", "button_hover", "press");
    s.Rule(".vanilla-secondary-background-interactive img", "filter:invert(1)");

    s.Colour("destructiveTint", "text", "#ff9a9a");   // Hardcore, on its dark tag

    // Finer points, by hashed class names: the frame round a world's picture, the lower half of its card, the game mode's
    // tag, the short line under the chosen tab, the scroll bar's handle.
    s.Rule(".f6ae5cf73b33d1a13d74", "border-color:#3c4e78;border-top-left-radius:0.45rem;border-top-right-radius:0.45rem;overflow:hidden");
    s.Rule(".c51feb1ff6198eeeda4f", Sheet::Box("lower"));
    s.Rule(".dc39cc52471a5b453707", "background-color:rgba(12,18,36,0.86);border-color:transparent;border-top-right-radius:0.45rem");
    s.Rule(".e278296f352096778e91", "background-color:#263763;border-radius:0.2rem");
    s.Rule(".dc39cc52471a5b453707 .e278296f352096778e91", "background-color:transparent");
    s.Rule(".f4dcc17cf5bbf89c982f", "background-color:transparent");
    s.Rule("[data-testid=mouse-scrollbar] .vanilla-neutral60-background", "background-color:rgba(143,169,224,0.25)");
    s.Rule("[data-testid=mouse-scrollbar] .c2111d6c73db18cc62d4", "background-color:#8fa9e0;border-color:transparent;border-radius:0.3rem");
    s.Rule("[data-testid=mouse-scrollbar] .c2111d6c73db18cc62d4 div,[data-testid=mouse-scrollbar] .c2111d6c73db18cc62d4:after", "background-color:transparent");
    return s.css;
}

// Settings, on top of Css(): its ground, rows, switches, sliders and choices.
inline std::string SettingsCss()
{
    using detail::Sheet;
    Sheet s;
    s.scope = ".ox-set";
    const auto button = [](const char* part, const char* normal, const char* hover, const char* press) {
        return Sheet::Variables(part, {{"Default", normal}, {"Hovered", hover}, {"Focused", hover}, {"Pressed", press}, {"PressedFocused", press}, {"Disabled", "off"}, {"DisabledFocused", "off"}});
    };
    s.css += ".ox-set{" + button("pressableElevatedSecondary", "button", "button_hover", "press") + button("pressableElevatedNeutral", "button", "button_hover", "press") +
             button("pressableElevatedPrimary", "play", "play_hover", "play_press") + "}";

    // The ground covers what is behind the page. The list at the left is one sheet, every setting is a box of its own.
    s.Colour("neutral50", "overlay", "#0c1122");
    s.Rule(".vanilla-neutral-bevel,.vanilla-neutral-specular,.vanilla-neutral80-bevel", "border-color:transparent !important");
    s.Colour("neutral80", "background", "#111830");
    s.Rule(".vanilla-neutral80-border", "border-color:transparent");
    s.Rule(".vanilla-neutral80-background-select.selected", "background-color:transparent;border-color:transparent;" + Sheet::Box("play"));
    s.Rule(".vanilla-neutral80-bevel-interactive.hovered", "background-color:transparent;" + Sheet::Box("over"));
    // By hashed class names (without them the settings are plain strips under each other): a setting, the heading's
    // place, the frame round all of them, a key that waits to be pressed, and the frame of a key's button.
    s.Rule(".b9a5bc43d761ce775811.vanilla-neutral-background", "background-color:transparent");
    s.Rule(".b9a5bc43d761ce775811", Sheet::Box("row", true));
    s.Rule(".b9a5bc43d761ce775811.hovered", Sheet::Box("row_hover", true));
    s.Rule(".b9a5bc43d761ce775811.vanilla-neutral60-background", "background-color:transparent;" + Sheet::Box("row_hover", true));
    s.Rule(".e8e0efcb8b8262fc05c7", "border-image-source:none");
    s.Rule(".c5a73725709341f001d9,.af43a251b6760957ac8a", "border-color:transparent");
    s.Rule(".cb68f17a28738f82b315", "background-color:#141c36 !important;border-color:transparent"); // a part of the page that is still loading
    s.Rule(".c56dbfe5c8791857d10c", "border-color:#3c4e78;border-radius:0.45rem");

    // Switches and sliders: blue where Minecraft has green, a light handle.
    s.Rule(".vanilla-primary-background", "background-color:#2f6fdc");
    s.Rule(".vanilla-neutral50-background", "background-color:#1c2a50");
    s.Rule(".vanilla-neutral50-border,.vanilla-neutral50-border-interactive", "border-color:#3c4e78");
    s.Rule(".vanilla-neutral50-background img", "filter:invert(1)");
    s.Lines("primary", "transparent");
    s.Lines("neutral50", "transparent");
    s.Rule(".vanilla-secondary-border,.vanilla-secondary-border-disable.disabled,.vanilla-primary-border-disable.disabled", "border-color:transparent");
    s.Rule(".vanilla-secondary-shadow,.vanilla-secondary-shadow-disable,.disabled .vanilla-secondary-shadow-disable,.vanilla-secondary-shadow-interactive,.disabled .vanilla-secondary-shadow-interactive", "background-color:transparent");
    const std::string handle = ".vanilla-secondary-border.vanilla-secondary-background-interactive";
    s.Rule(handle + ",.vanilla-secondary-border-interactive", "background-color:#dfe8fb;border-color:#0f1528;border-radius:0.4rem");
    s.Rule(handle + ".hovered,.hovered " + handle, "background-color:#ffffff;border-color:#8fc4ff");
    s.Rule(".vanilla-neutral50-border-interactive.vanilla-neutral50-background-interactive", "background-color:#26355f");
    s.Rule(".vanilla-primary-border-interactive.vanilla-primary-background-interactive", "background-color:#2f6fdc;border-color:#3c4e78");
    s.Rule(".vanilla-primary-border-interactive", "border-color:#1f4fa6");
    s.Rule(".disabled .vanilla-primary-background,.disabled .vanilla-neutral50-background", "background-color:#1a2442");
    s.Rule(".disabled " + handle, "background-color:#56648c");
    s.Rule(".disabled .vanilla-neutral50-border", "border-color:#2a375a");
    s.Rule(".vanilla-primary-icon", "background-color:transparent");

    // A choice of up to five, side by side. The chosen one is two of the game's pixels lower: one height for all.
    const std::string choice = "[data-testid=toggle]", chosen = choice + ".vanilla-primary-background";
    const auto up = [](const char* picture) { return Sheet::Box(picture) + ";border-image-outset:0 0 0.4rem 0"; };
    const auto down = [](const char* picture) { return Sheet::Box(picture) + ";border-image-outset:0.4rem 0 0 0"; };
    s.Rule(choice, up("button"));
    s.Rule(choice + ".hovered,.hovered " + choice, up("button_hover"));
    s.Rule(chosen, "background-color:transparent;" + down("play"));
    s.Rule(chosen + ".hovered,.hovered " + chosen, down("play_hover"));
    s.Rule(choice + ".disabled,.disabled " + choice, up("off"));
    s.Rule(chosen + ".disabled,.disabled " + chosen, down("off"));

    // The packs of a world: the tab that is open (active or available).
    s.Rule(".vanilla-neutral-background-interactive.vanilla-neutral-border.pressed", "background-color:#2f6fdc;border-color:#8fc4ff");

    // A key's button, and the window with more choices.
    s.Rule(".vanilla-neutral80-background-disable.hovered", "background-color:#1c2a50");
    s.Rule(".vanilla-neutral80-shadow-interactive,.vanilla-neutral-shadow", "background-color:transparent");
    s.Rule(".vanilla-neutral60-border-interactive,.vanilla-neutral60-border-interactive.dimmest", "border-color:#2c3a63");
    s.Rule(".vanilla-neutral60-border-interactive.selected", "background-color:#1c2a50");

    // Making or changing a world: the list stands under Play (or Create). Only that button is blue; the open part is a quiet box.
    s.scope = ".ox-set.ox-world";
    s.Rule(".vanilla-neutral80-background-select.selected", Sheet::Box("row_hover"));
    return s.css;
}

// Sets and takes away .ox-play (and .ox-set on Settings and on the pages that make or change a world, .ox-world on the latter only) as the page changes its route. Every way out of the ordinary ends in the game's own look.
// The page asks for a picture (a new name each time, so that nothing remembers it) to learn whether Home Screen is on now:
// two pixels wide is on, one is off.
inline std::string Script(bool on)
{
    return std::string("(function(){try{var on=") + (on ? "true" : "false") + ",look=0,asked=0,tries=0;"
        "var set=[\"/oreui-settings\"],world=[\"/create-new-world\",\"/start-from-template\",\"/edit-world\",\"/edit-realm-world\"];"
        "var put=function(b,c,y){if(y)b.classList.add(c);else b.classList.remove(c)};"
        "var has=function(l,p){return l.some(function(s){return p.indexOf(s)===0})};"
        "var show=function(){var b=document.body;if(!b)return;put(b,\"ox-play\",on&&look>0);put(b,\"ox-set\",on&&look>1);put(b,\"ox-world\",on&&look===3)};"
        "var ask=function(){var i=document.createElement(\"img\");i.onload=function(){on=i.width>1;show()};i.src=\"" + kPath + "state-\"+(++asked)+\".png\"};"
        "var start=function(){if(!(window.engine&&window.engine.on)){if(++tries<200)setTimeout(start,25);return}"
        "window.engine.on(\"facet:updated:core.router\",function(r){try{var l=r.history.list,p=l.length?l[l.length-1].pathname:\"\","
        "now=p.indexOf(\"/play/\")===0||p===\"/play\"?1:has(set,p)?2:has(world,p)?3:0;if(now&&!look)ask();look=now;show()}catch(e){look=0;show()}})};"
        "start()}catch(e){}})()";
}

inline std::string Head(bool on) { return "<style id=\"originx-play\">" + Css() + SettingsCss() + "</style><script>" + Script(on) + "</script>"; }

namespace detail {
inline std::string_view Plain(std::string_view url) { return url.substr(0, url.find_first_of("?#")); }
} // namespace detail

inline bool IsPage(std::string_view url)
{
    constexpr std::string_view page = "/hbui/index.html";
    url = detail::Plain(url);
    return url.size() >= page.size() && url.substr(url.size() - page.size()) == page;
}

// The game's page with ours in it; anything that does not look like it comes back unchanged.
inline std::string Insert(std::string page, bool on)
{
    const size_t head = page.find("</head>");
    if (head == std::string::npos || page.find("<div id=\"root\">") == std::string::npos || page.find("id=\"originx-play\"") != std::string::npos) return page;
    return page.insert(head, Head(on));
}

struct File { std::string bytes; const char* type; };
// What a request under /hbui/originx/ gets (empty bytes: no such file); nothing for a request that is the game's.
inline std::optional<File> OwnFile(std::string_view url, bool on)
{
    url = detail::Plain(url);
    const size_t at = url.find(kPath);
    if (at == std::string_view::npos) return std::nullopt;
    const std::string_view name = url.substr(at + sizeof(kPath) - 1);
    if (name.substr(0, 6) == "state-") return File{LitePack::TransparentPng(on ? 2 : 1, 1), "image/png"};
    if (name.size() > 4 && name.substr(name.size() - 4) == ".png")
        for (const auto& p : Pictures())
            if (name.substr(0, name.size() - 4) == p.name) return File{Png(p.picture), "image/png"};
    return File{"", "image/png"};
}

} // namespace PlayLook
