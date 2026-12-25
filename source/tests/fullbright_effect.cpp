// g++ -std=c++17 -Wall -Wextra -Werror -I. tests/fullbright_effect.cpp -o /tmp/fullbright-effect
#include "client/FullbrightEffect.h"
#include <cstdio>
#include <cstring>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

int main()
{
    using namespace MyClientGame::Fullbright;
    CHECK(kNightVision == 16u);
    CHECK(kEffectSlotSize == 0x90u);

    const unsigned char* slot = EndlessNightVision();
    uint32_t id = 0; int32_t duration = 0;
    std::memcpy(&id, slot + kIdAt, sizeof(id));
    std::memcpy(&duration, slot + kDurationAt, sizeof(duration));
    CHECK(id == kNightVision);
    CHECK(duration == -1);   // endless: the frame function then uses the full scale (1.0)
    CHECK(EndlessNightVision() == slot);   // one static slot

    // only night vision is replaced, only inside the frame function, only while Full Bright is wanted
    CHECK(ShouldReplace(true, true, kNightVision));
    CHECK(!ShouldReplace(false, true, kNightVision));
    CHECK(!ShouldReplace(true, false, kNightVision));
    CHECK(!ShouldReplace(true, true, 26u));   // conduit power stays the game's
    if (!failures) std::printf("PASS\n");
    return failures ? 1 : 0;
}
