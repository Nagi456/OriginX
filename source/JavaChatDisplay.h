#pragma once
#include "JavaChatChannel.h"
#include <array>

namespace JavaChatDisplay {
class History {
    MyClientJavaChat::Snapshot previous{};
public:
    std::array<uint64_t, MyClientJavaChat::MaxLines> born{};
    void Update(MyClientJavaChat::Snapshot next, uint64_t now) {
        next.count = std::min(next.count, MyClientJavaChat::MaxLines);
        if (next.count == previous.count && !std::memcmp(next.lines, previous.lines, sizeof next.lines)) return;
        unsigned overlap = std::min(previous.count, next.count);
        while (overlap && std::memcmp(previous.lines + previous.count - overlap, next.lines,
                                      overlap * MyClientJavaChat::MaxBytes)) --overlap;
        for (unsigned i = 0; i < overlap; ++i) born[i] = born[previous.count - overlap + i];
        for (unsigned i = overlap; i < next.count; ++i) born[i] = now;
        previous = next;
    }
};
inline double Opacity(uint64_t elapsed, bool open) {
    if (open) return 0;   // the game shows its own list then
    const double fade = std::clamp((10000.0 - elapsed) / 1000.0, 0.0, 1.0);
    return fade * fade;
}
}
