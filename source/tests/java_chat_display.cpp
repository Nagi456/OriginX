#include "JavaChatDisplay.h"
#include "FeatureData.h"
#include <cassert>

int main() {
    using namespace MyClientFeatures;
    static_assert(Version == 26 && sizeof(Stats) == 48 && sizeof(Shared) == 2704);
    static_assert(((GameChatKnown | GameChatOpen) & (GameScreenKnown | GameMenuOpen | GamePaused |
                  GameWorldKnown | GameInWorld | GameTitleKnown | GameOnTitle)) == 0);
    Stats stats{};
    stats.reserved = GameChatKnown | GameChatOpen | GameMenuOpen;
    assert(stats.reserved == 386);
    JavaChatDisplay::History history;
    MyClientJavaChat::Snapshot snapshot{};
    snapshot.count = 1;
    std::strcpy(snapshot.lines[0], "same");
    history.Update(snapshot, 100);
    snapshot.count = 2;
    std::strcpy(snapshot.lines[1], "same");
    history.Update(snapshot, 200);
    history.Update(snapshot, 300);
    assert(history.born[0] == 100 && history.born[1] == 200);
    snapshot.count = 12;
    for (auto& line : snapshot.lines) std::strcpy(line, "same");
    history.Update(snapshot, 400);
    history.Update(snapshot, 500);
    assert(history.born[11] == 400);
    std::strcpy(snapshot.lines[11], "new");
    history.Update(snapshot, 600);
    assert(history.born[0] == 200 && history.born[11] == 600);
    assert(JavaChatDisplay::Opacity(9000, false) == 1);
    assert(JavaChatDisplay::Opacity(9500, false) == 0.25);
    assert(JavaChatDisplay::Opacity(10000, false) == 0);
    // With the chat open the game shows its own list, larger and with scrolling: ours would lie on it (2027-01-01).
    assert(JavaChatDisplay::Opacity(0, true) == 0 && JavaChatDisplay::Opacity(60000, true) == 0);
}
