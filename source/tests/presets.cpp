#include "../Presets.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
// Presets file format: name TAB key=0|1,... TAB detail line;detail line (UTF-8 names kept intact).
int main()
{
    using namespace Presets;
    Preset p{"PvP", {{"f3", true}, {"f12", false}, {"hive", true}}, {}};
    assert(Serialize(p) == "PvP\tf3=1,f12=0,hive=1");
    Preset q;
    assert(Parse(Serialize(p), q) && q.name == "PvP" && q.states.size() == 3 && q.states[0].second && !q.states[1].second);
    assert(CountOn(q) == 2 && q.details.empty());
    assert(Parse("\xE3\x82\xB5\xE3\x83\x90\xE3\x82\xA4\xE3\x83\x90\xE3\x83\xAB\tf1=1\r", q) && q.name == "\xE3\x82\xB5\xE3\x83\x90\xE3\x82\xA4\xE3\x83\x90\xE3\x83\xAB" && q.states.size() == 1);
    assert(!Parse("no tab here", q) && !Parse("\tf1=1", q) && !Parse("  \tf1=1", q));
    assert(Parse("Empty\t", q) && q.states.empty());
    assert(Parse("Bad\tf1,=1,f2=,f3=1", q) && q.states.size() == 1 && q.states[0].first == "f3");
    assert(Parse("Strict\tf1=2,f2=10,f3=1junk,f4x=1,f5=1", q));
    assert(q.states.size() == 1 && q.states[0].first == "f5" && q.states[0].second);
    assert(CleanName(" a\tb\nc ") == "a b c");
    std::string jp; for (int i = 0; i < 30; i++) jp += "\xE3\x81\x82";   // 90 bytes of "あ"
    const std::string cut = CleanName(jp);
    assert(cut.size() <= MaxNameBytes && cut.size() % 3 == 0);

    // --- places, colours and settings (test350, author 2026-12-25: 「3 いれて」; never the keys) ---
    const std::string config =
        "VERSION 4\nSHORTCUTS 0 0 0 0 0 0 0 67\nNICK 1 My Name\nTIMER 1 10 20 1.5 0 5 30 1 1 84 82\n"
        "SCHEMATIC 1 60 0 1 0 76 1 1 121\nHUD 1 2 1 3 4 1 5 6 1 7 8 1 9 10 1.25\nCOMMANDKEY 0 71 2f6875 \nAUTOMOVE 1 0 1 1 0\n"
        "HUD_COLORS 1 0 2 3 4 0 0 0\nHUD_COLORS 12 1 0 0 0 0 0 0\nPARTY_BEGIN\nFriend\nPARTY_END\n";
    p.details = DetailsOf(config);
    // On/off is the states' business, a key is nobody's: neither is in the file. Nor is anything personal.
    assert((p.details == std::vector<std::string>{"TIMER . 10 20 1.5 0 5 30 1 1 . .", "SCHEMATIC . 60 . . 0 . . 1 .", "HUD 1 2 1 3 4 1 5 6 1 7 8 1 9 10 1.25",
                                                  "AUTOMOVE . . . 1 0", "HUD_COLORS 1 0 2 3 4 0 0 0", "HUD_COLORS 12 1 0 0 0 0 0 0"}));
    const std::string line = Serialize(p);
    for (const char* never : {"67", "84", "82", "76", "121", "71", "My", "Friend", "2f6875"}) assert((" " + line + " ").find(std::string(" ") + never + " ") == std::string::npos);
    assert(Parse(line + "\r\n", q) && q.states == p.states && q.details == p.details);
    // Applied over settings changed since: the keys and what is on stay as they are now.
    const std::string changed =
        "SHORTCUTS 9 9 9 9 9 9 9 9\nTIMER 0 500 600 1 1 1 1 0 0 70 71\nSCHEMATIC 0 100 0 0 1 75 0 0 119\nHUD 0 0 1 0 0 1 0 0 1 0 0 1 0 0 1\nAUTOMOVE 0 1 0 0 1\n"
        "HUD_COLORS 1 1 1 1 1 1 1 1\nHUD_COLORS 2 9 9 9 9 9 9 9\nHUD_COLORS 12 0 5 5 5 5 5 5\n";
    assert(Overlay(q, changed) == "TIMER 0 10 20 1.5 0 5 30 1 1 70 71\nSCHEMATIC 0 60 0 0 0 75 0 1 119\nHUD 1 2 1 3 4 1 5 6 1 7 8 1 9 10 1.25\nAUTOMOVE 0 1 0 1 0\n"
                                  "HUD_COLORS 1 0 2 3 4 0 0 0\nHUD_COLORS 12 1 0 0 0 0 0 0\n");
    assert(SameDetails(q, config) && !SameDetails(q, changed));
    // Only a key changed, or a module switched: still the same settings.
    std::string other = config; other.replace(other.find("84 82"), 5, "90 91"); other.replace(other.find("TIMER 1"), 7, "TIMER 0");
    assert(SameDetails(q, other));
    // A preset from before (on/off only) changes nothing else and matches whatever the settings are.
    assert(Parse("Old\tf3=1", q) && Overlay(q, changed).empty() && SameDetails(q, changed));
    // A release with one more setting on a line: that one stays as it is now. A line it does not know, or a broken one: left out.
    assert(Parse("Later\tf3=1,\tAUTOMOVE . . . 1;NEWTHING 1 2;NICK 0 x;SHORTCUTS 1;ZOOMLEVEL 300;HUD 1 a 1;PING", q));
    assert((q.details == std::vector<std::string>{"AUTOMOVE . . . 1", "ZOOMLEVEL 300", "PING"}));
    assert(Overlay(q, "AUTOMOVE 0 1 0 0 1\nPING 1 5 6 1\n") == "AUTOMOVE 0 1 0 1 1\nPING 1 5 6 1\n");

    // Every line the HUD writes to its config is either in a preset or left out on purpose: a new setting is not forgotten.
    std::ifstream in("MyClient.cpp", std::ios::binary);
    assert(in && "run from source/");
    std::string source((std::istreambuf_iterator<char>(in)), {});
    const size_t from = source.find("void WriteConfig("), to = source.find("\nvoid SaveConfig()\n{");
    assert(from != std::string::npos && to != std::string::npos && from < to);
    source = source.substr(from, to - from);
    std::set<std::string> written;
    for (size_t at = source.find("L\""); at != std::string::npos; at = source.find("L\"", at + 2)) {
        std::string key;
        for (size_t i = at + 2; i < source.size() && (std::isupper((unsigned char)source[i]) || std::isdigit((unsigned char)source[i]) || source[i] == '_'); ++i) key += source[i];
        if (key.size() > 1) written.insert(key);
    }
    assert(written.size() > 60 && written.count("HUD") && written.count("PAPERDOLL"));
    for (const auto& key : written) {
        const bool inPreset = DetailLineOf(key) != nullptr, leftOut = std::find(std::begin(kNotInPresets), std::end(kNotInPresets), key) != std::end(kNotInPresets);
        if (inPreset == leftOut) std::cout << key << ": in presets or not? (Presets.h)" << std::endl;
        assert(inPreset != leftOut);
    }
    for (const auto& l : kDetailLines) assert(written.count(l.key));
    std::cout << "presets ok\n";
    return 0;
}
