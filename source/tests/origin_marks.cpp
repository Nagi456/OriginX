#include "MarksPack.h"
#include <cassert>
#include <cstring>
#include <string>

int main() {
    OriginMarks::Table table;
    table.count = 2;
    std::strcpy(table.rows[0].name, "Ab");
    std::strcpy(table.rows[1].name, "Abc");
    assert(OriginMarks::MatchMarkName("Ab", table) == &table.rows[0]);
    assert(OriginMarks::MatchMarkName("[VIP] \xC2\xA7" "aAbc", table) == &table.rows[1]);
    assert(OriginMarks::MatchMarkName("A\xC2\xA7" "eb", table) == &table.rows[0]);
    assert(!OriginMarks::MatchMarkName("different", table));
    // A long server tag that matched before widening must still match on the next extraction.
    const std::string longTag = std::string(508, 'x') + " Abc";
    assert(OriginMarks::MatchMarkName(longTag, table) == &table.rows[1]);
    assert(OriginMarks::MatchMarkName("   \xC2\xA7" "a" + longTag, table) == &table.rows[1]);
    table.count = OriginMarks::MaxUsers;
    std::strcpy(table.rows.back().name, "Last");
    std::strcpy(table.self.name, "Self");
    table.self.tier = 1;
    assert(OriginMarks::MatchMarkName("Last", table) == &table.rows.back());
    assert(OriginMarks::MatchMarkName("Self", table) == &table.self);
    // Lobby statues and NPCs carry a player's name plus more lines ("Self\nThe Bridge Winner").
    // A player's own tag is one line, so a tag with a line break gets no logo.
    assert(!OriginMarks::MatchMarkName("Self\nThe Bridge Winner", table));
    assert(!OriginMarks::MatchMarkName("\xC2\xA7" "6Last\n\xC2\xA7" "7Winner", table));
    assert(!OriginMarks::MatchMarkName("Self\r\n", table));
    for (unsigned tier = 0; tier <= 15; ++tier) {
        char prefix[6]{};
        assert(OriginMarks::Prefix("Ab", tier, prefix) == (tier >= 1 && tier <= 7));
        if (tier >= 1 && tier <= 7) {
            assert(std::string_view(prefix, 3) == "\xEE\x87\xB0");
            assert(prefix[5] == " afec69d"[tier]);
            assert(!OriginMarks::Prefix(std::string_view(prefix, sizeof prefix), tier, prefix));
        }
    }
    assert(MarksPack::GlyphPath() == "font/glyph_E1.png");
    auto stack = MarksPack::WithEntry({}, true);
    assert(stack.size() == 1 && MarksPack::WithEntry(stack, true).size() == 1);
    assert(MarksPack::WithEntry(stack, false).empty());
    // The pack version follows the glyph, so the game re-reads the picture whenever it changes.
    const std::string version = MarksPack::Version();
    assert(version == MarksPack::VersionFor(MarksPack::Payload()) && version != "1,0,1");
    assert(MarksPack::VersionFor("a") != MarksPack::VersionFor("b"));
    const std::string manifest = MarksPack::Manifest();
    size_t uses = 0;
    for (size_t at = manifest.find("\"version\":[" + version + "]"); at != std::string::npos;
         at = manifest.find("\"version\":[" + version + "]", at + 1)) ++uses;
    assert(uses == 2);
    assert(stack[0].json.find("\"version\":[" + version + "]") != std::string::npos);
}
