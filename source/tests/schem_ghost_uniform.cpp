// g++ -std=c++17 -Wall -Wextra -Werror -I. tests/schem_ghost_uniform.cpp -o /tmp/schem-ghost-uniform
#include "client/SchemGhostUniform.h"
#include <cstdio>
#include <cstring>
#include <vector>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

namespace {
// A uniform description as the game lays it out: the name's hash at +0x28.
struct Desc { unsigned char pad[0x28]{}; uint64_t hash = 0; };
// One entry of the instance's uniform list (16 bytes): the description, then the value's offset in the data.
struct Entry { const Desc* desc; uint16_t offset; uint16_t pad1; uint8_t dirty; uint8_t pad2[3]; };
static_assert(sizeof(Entry) == 16);
}

int main()
{
    using namespace MyClientGame::SchemGhost;
    // the hashes the 26.51.1 ItemInHand executor uses (0x5FE2E7E stores ChangeColor's)
    CHECK(UniformHash("ChangeColor") == 0x234E1FBE741B0790ull);
    CHECK(UniformHash("OverlayColor") == 0x68CDB279F1BE6B02ull);
    CHECK(UniformHash("TileLightColor") == 0xEB14110B861C4ED2ull);
    CHECK(kChangeColor == UniformHash("ChangeColor"));
    CHECK(kMatColor == UniformHash("MatColor"));

    Desc change, mat, other;
    change.hash = kChangeColor; mat.hash = kMatColor; other.hash = 1;
    std::vector<Entry> list{{&other, 0, 0, 0, {}}, {&change, 16, 0, 0, {}}, {&mat, 32, 0, 0, {}}};
    const auto* raw = reinterpret_cast<const unsigned char*>(list.data());
    CHECK(HashAt(raw, list.size(), 1) == kChangeColor);
    CHECK(HashAt(raw, list.size(), 3) == 0);   // past the end
    CHECK(FindUniform(raw, list.size(), kMatColor) == 2);
    CHECK(FindUniform(raw, list.size(), 12345) == -1);
    list[0].desc = nullptr;   // an empty entry is skipped, not read
    CHECK(HashAt(raw, list.size(), 0) == 0);
    CHECK(FindUniform(raw, list.size(), kMatColor) == 2);

    // the mark: CHANGE_COLOR's red one step above 1.0
    float marked[4]{};
    MarkedChangeColor(0.5f, marked);
    CHECK(IsMarked(marked));
    CHECK(marked[1] == 1.f && marked[2] == 1.f && marked[3] == 0.5f);
    const float plain[4]{1.f, 1.f, 1.f, 0.5f}, none[4]{0.f, 0.f, 0.f, 0.f};
    CHECK(!IsMarked(plain));
    CHECK(!IsMarked(none));
    CHECK(!IsMarked(nullptr));
    // test196: steady light for the ghost: white tile light (the face shading factor w kept), no overlay
    const float tile[4]{0.3f, 0.2f, 0.1f, 0.7f};
    float steady[4]{};
    SteadyTileLight(tile, steady);
    CHECK(steady[0] == 1.f && steady[1] == 1.f && steady[2] == 1.f && steady[3] == 0.7f);
    float overlay[4]{0.5f, 0.5f, 0.5f, 0.5f};
    NoOverlay(overlay);
    CHECK(overlay[0] == 0.f && overlay[1] == 0.f && overlay[2] == 0.f && overlay[3] == 0.f);
    if (!failures) std::printf("PASS\n");
    return failures ? 1 : 0;
}
