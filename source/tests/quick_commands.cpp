// Command Hotkeys' ready-made commands (QuickCommands.h): what each key sends, and the names the settings file uses.
#include "../QuickCommands.h"
#include <cassert>
#include <cstdio>
#include <set>
#include <string>

int main()
{
    using namespace QuickCommands;
    const auto line = [](const char* id) { const int i = IndexOf(id); return i < 0 ? std::wstring() : std::wstring(kAll[i].line); };
    assert(line("survival") == L"/gamemode survival" && line("creative") == L"/gamemode creative");
    assert(line("adventure") == L"/gamemode adventure" && line("spectator") == L"/gamemode spectator");
    assert(line("peaceful") == L"/difficulty peaceful" && line("easy") == L"/difficulty easy");
    assert(line("normal") == L"/difficulty normal" && line("hard") == L"/difficulty hard");
    assert(line("day") == L"/time set day" && line("night") == L"/time set night");
    assert(line("clear") == L"/weather clear" && line("rain") == L"/weather rain" && line("thunder") == L"/weather thunder");
    assert(IndexOf("nothing") < 0 && IndexOf("") < 0);
    // Each group is written once as a heading, so its commands stand together; a name is a word of the settings file.
    std::set<std::string> ids;
    std::set<std::wstring> groups;
    std::wstring last;
    for (const auto& c : kAll) {
        assert(ids.insert(c.id).second && std::string(c.id).find(' ') == std::string::npos);
        if (last != c.group) assert(groups.insert(c.group).second);
        last = c.group;
    }
    assert(static_cast<int>(ids.size()) == kCount && groups.size() == 4);
    std::puts("quick commands ok");
}
