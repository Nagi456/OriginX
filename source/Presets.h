#pragma once
// Presets: named snapshots of which modules are ON and, since test350, of the HUD's places, colours and settings, saved to
// myclient_presets.txt (UTF-8, one per line):
//   <name> TAB <key>=<0|1>,<key>=<0|1>,... , TAB <detail>;<detail>;...
// Keys are stable ids chosen by the HUD (the module's number, or a name for Hive Utils' switches). A detail is one line of the
// config file (kDetailLines) with "." where the value is not the preset's: on/off (the states above decide), a shortcut key, or
// where you are in a schematic. Applying one puts today's value there (Overlay), so a preset never changes a key.
// Pure text handling, so it is unit-tested on the host.
#include <algorithm>
#include <cstddef>
#include <charconv>
#include <iterator>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace Presets {

constexpr size_t MaxPresets = 8, MaxNameBytes = 64;

struct Preset {
    std::string name;                                   // UTF-8
    std::vector<std::pair<std::string, bool>> states;   // key -> ON
    std::vector<std::string> details;                   // empty: made before test350, on/off only
};

// The config lines a preset keeps, and which of their values (from 0) are not its own.
struct DetailLine { const char* key; std::initializer_list<int> notOurs; };
inline const DetailLine kDetailLines[] = {
    {"HUD", {}}, {"HUD_STYLE", {}}, {"HUD_COLORS", {}}, {"COUNTERBG", {}}, {"ARMORHUD", {}}, {"CPSLABEL", {}}, {"KEYSTROKES", {}}, {"ZOOMLEVEL", {}}, {"WAYPOINTS", {}}, {"BLOCK_OUTLINE", {}},
    {"RESOURCES", {0}}, {"PING", {0}}, {"FEATURELIST", {0}}, {"SHULKER", {0}}, {"TABLIST", {0}}, {"HIVESTATS", {0}}, {"DAYTIMER", {0}},
    {"BLOCKDETAILS", {0}}, {"COORDINATES", {0}}, {"PACKDISPLAY", {0}}, {"JAVACHAT", {0}}, {"MINIMAP", {0}}, {"COMBO", {0}},
    {"POTIONEFFECTS", {0}}, {"PAPERDOLL", {0}}, {"INVENTORYHUD", {0}}, {"TIMER", {0, 9, 10}},
    {"DEBUGMENU", {0}}, {"HEALTHWARNING", {0}}, {"CPSLIMITER", {0}}, {"ITEMCOUNTER", {0}}, {"HITEFFECT", {0}}, {"BLOCKANIM", {0}},
    {"MOTIONBLUR", {0}}, {"AUTOMOVE", {0, 1, 2}}, {"FOVCHANGER", {0}}, {"FOGCOLOR", {0}}, {"FREELOOK", {0}}, {"CAMERATILT", {0}},
    {"SCHEMATIC", {0, 2, 3, 5, 6, 8}}, {"FLOATPANELS", {0}}, {"HITBOX", {0}}, {"CHUNKBORDER", {0}}, {"AUTORQ", {0}},
    {"FRAMEGEN", {0}}, {"LITE", {0}}, {"LITE2", {}}, {"LITE3", {}}, {"LITE4", {}},
};
// Written to the config but left out of presets on purpose: keys, on/off alone (the states have it), the menu and the client
// itself, and what is personal. A line in neither list fails tests/presets.cpp.
inline const char* const kNotInPresets[] = {
    "VERSION", "FEATURES", "SHORTCUTS", "SHORTCUTS2", "REPLAYKEYS", "COMMANDHOTKEYS", "COMMANDKEY", "QUICKKEY", "ZOOM", "REPLAY", "FASTINV", "LEFTHAND",
    "GAMELANG", "DEATHCOORDS", "CUSTOMINVENTORY", "HOMESCREEN", "CONNECTEDGLASS", "FULLBRIGHT", "NAMETAG", "TEXTURES", "HIVE", "FPSREAL", "MENUOPACITY", "GUI_SCALE", "MENU_ANIMATION",
    "GLASS_DARK", "GLASS_LOOK", "MENU_TEXT", "SHOW_IN_RECORDINGS", "DISCORD_STATUS", "CAPEVIS", "NICK", "CLIENT", "PINNED", "PARTY_BEGIN", "PARTY_END",
};
inline const DetailLine* DetailLineOf(const std::string& key)
{
    for (const auto& line : kDetailLines)
        if (key == line.key) return &line;
    return nullptr;
}

namespace detail {
inline std::vector<std::string> Split(const std::string& text, char at)
{
    std::vector<std::string> out;
    for (size_t from = 0; from <= text.size();) {
        size_t to = text.find(at, from);
        if (to == std::string::npos) to = text.size();
        if (to > from) out.push_back(text.substr(from, to - from));
        from = to + 1;
    }
    return out;
}
inline std::string Join(const std::vector<std::string>& words)
{
    std::string out;
    for (const auto& w : words) out += (out.empty() ? "" : " ") + w;
    return out;
}
// "HUD_COLORS 5": one line for each HUD element; every other key has one line.
inline size_t NameWords(const std::vector<std::string>& words) { return words[0] == "HUD_COLORS" ? 2 : 1; }
inline bool SameLine(const std::vector<std::string>& a, const std::vector<std::string>& b)
{
    return !a.empty() && !b.empty() && a[0] == b[0] && (NameWords(a) == 1 || (a.size() > 1 && b.size() > 1 && a[1] == b[1]));
}
// A number as the config writes it, or "." for a value that is not the preset's.
inline bool Value(const std::string& w)
{
    return w == "." || (!w.empty() && w.size() < 32 && w.find_first_not_of("0123456789+-.e") == std::string::npos && w.find_first_of("0123456789") != std::string::npos);
}
inline std::vector<std::string> Own(const std::string& configLine)   // the preset's part of a config line, {} = none
{
    auto words = Split(configLine, ' ');
    while (!words.empty() && !words.back().empty() && words.back().back() == '\r') words.back().pop_back();
    const DetailLine* line = words.empty() ? nullptr : DetailLineOf(words[0]);
    if (!line) return {};
    for (int i : line->notOurs)
        if (static_cast<size_t>(i) + 1 < words.size()) words[static_cast<size_t>(i) + 1] = ".";
    for (size_t i = 1; i < words.size(); ++i)
        if (!Value(words[i])) return {};
    return words;
}
}  // namespace detail

// What a preset keeps of a whole config file.
inline std::vector<std::string> DetailsOf(const std::string& config)
{
    std::vector<std::string> out;
    for (const auto& line : detail::Split(config, '\n'))
        if (const auto words = detail::Own(line); !words.empty()) out.push_back(detail::Join(words));
    return out;
}

// The config lines that put a preset's settings in place over `config` (the settings now).
inline std::string Overlay(const Preset& preset, const std::string& config)
{
    if (preset.details.empty()) return {};
    std::vector<std::vector<std::string>> now;
    for (const auto& line : detail::Split(config, '\n'))
        if (auto words = detail::Split(line, ' '); !words.empty() && DetailLineOf(words[0])) now.push_back(std::move(words));
    std::string out;
    for (const auto& text : preset.details) {
        const auto words = detail::Split(text, ' ');
        for (auto merged : now) {
            if (!detail::SameLine(words, merged)) continue;
            for (size_t i = 1; i < words.size() && i < merged.size(); ++i)
                if (words[i] != ".") merged[i] = words[i];
            out += detail::Join(merged) + "\n";
            break;
        }
    }
    return out;
}

// The settings now are the preset's (a key or a switched module is no difference; always for one that has on/off only).
inline bool SameDetails(const Preset& preset, const std::string& config)
{
    if (preset.details.empty()) return true;
    const auto now = DetailsOf(config);
    for (const auto& text : preset.details) {
        const auto words = detail::Split(text, ' ');
        for (const auto& line : now) {
            const auto today = detail::Split(line, ' ');
            if (!detail::SameLine(words, today)) continue;
            for (size_t i = 1; i < words.size() && i < today.size(); ++i)
                if (words[i] != "." && today[i] != "." && words[i] != today[i]) return false;
            break;
        }
    }
    return true;
}

// A name that fits in one line: tabs / line breaks become spaces, trimmed, cut to MaxNameBytes
// without splitting a UTF-8 character.
inline std::string CleanName(std::string name)
{
    for (auto& c : name)
        if (c == '\t' || c == '\r' || c == '\n') c = ' ';
    while (!name.empty() && name.front() == ' ') name.erase(name.begin());
    while (!name.empty() && name.back() == ' ') name.pop_back();
    if (name.size() > MaxNameBytes) {
        size_t cut = MaxNameBytes;
        while (cut > 0 && (static_cast<unsigned char>(name[cut]) & 0xC0) == 0x80) --cut;
        name.resize(cut);
    }
    return name;
}

inline std::string Serialize(const Preset& preset)
{
    std::string line = CleanName(preset.name) + "\t";
    for (size_t i = 0; i < preset.states.size(); ++i) {
        if (i) line += ',';
        line += preset.states[i].first + (preset.states[i].second ? "=1" : "=0");
    }
    if (!preset.details.empty()) line += ",\t";   // the comma: a release before test350 reads every state and skips the rest
    for (size_t i = 0; i < preset.details.size(); ++i) line += (i ? ";" : "") + preset.details[i];
    return line;
}

inline bool ModuleIndex(const std::string& key, int& index)
{
    if (key.size() < 2 || key[0] != 'f') return false;
    const auto parsed = std::from_chars(key.data() + 1, key.data() + key.size(), index);
    return parsed.ec == std::errc{} && parsed.ptr == key.data() + key.size() && index > 0;
}
inline bool ValidKey(const std::string& key)
{
    int index = 0;
    return key == "hive" || key == "party" || key == "autorq" || key == "hivestats" || ModuleIndex(key, index);
}

// False for a line that is not a preset (empty name, no tab).
inline bool Parse(const std::string& line, Preset& out)
{
    const auto tab = line.find('\t');
    if (tab == std::string::npos) return false;
    out = {};
    out.name = CleanName(line.substr(0, tab));
    if (out.name.empty()) return false;
    std::string rest = line.substr(tab + 1);
    while (!rest.empty() && (rest.back() == '\r' || rest.back() == '\n')) rest.pop_back();
    if (const auto more = rest.find('\t'); more != std::string::npos) {
        for (const auto& text : detail::Split(rest.substr(more + 1), ';'))
            if (const auto words = detail::Own(text); !words.empty()) out.details.push_back(detail::Join(words));
        rest.resize(more);
    }
    size_t at = 0;
    while (at < rest.size()) {
        size_t comma = rest.find(',', at);
        if (comma == std::string::npos) comma = rest.size();
        const std::string item = rest.substr(at, comma - at);
        const auto eq = item.find('=');
        if (eq != std::string::npos && eq > 0 && eq + 2 == item.size() &&
            (item[eq + 1] == '0' || item[eq + 1] == '1') && ValidKey(item.substr(0, eq)))
            out.states.emplace_back(item.substr(0, eq), item[eq + 1] == '1');
        at = comma + 1;
    }
    return true;
}

inline int CountOn(const Preset& preset)
{
    int n = 0;
    for (const auto& [key, on] : preset.states) n += on ? 1 : 0;
    return n;
}

}  // namespace Presets
