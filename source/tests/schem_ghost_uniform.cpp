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
    // 26.45..26.62: the setter takes the uniform's place in the list. A marked ChangeColor becomes white and MatColor gets
    // the alpha; everything else goes through as it came.
    list[0].desc = &other;
    unsigned char instance[0x40]{};
    const void* listAt = list.data();
    const uint16_t count = 3;
    std::memcpy(instance + kListAt, &listAt, sizeof listAt);
    std::memcpy(instance + kCountAt, &count, sizeof count);
    struct Set { uint64_t what; float v[4]; const void* out; };
    std::vector<Set> sets;
    const auto byPlace = [&](unsigned char* self, const uint16_t* index, const ValueByPlace* value) {
        CHECK(self == instance);
        CHECK(value->count == 1);
        uint32_t whole = 0; std::memcpy(&whole, index, 3);
        CHECK((whole >> 16) == 1);   // "there is one", beside the place
        Set made{*index, {}, nullptr}; std::memcpy(made.v, value->values, 16); sets.push_back(made);
    };
    const uint32_t changePlace = 1u | (1u << 16), otherPlace = 0u | (1u << 16);
    const auto place = [](const uint32_t& p) { return reinterpret_cast<const uint16_t*>(&p); };
    const ValueByPlace markedPlace{1, marked}, plainPlace{1, plain};
    SetByPlace(byPlace, instance, place(changePlace), &markedPlace);
    CHECK(sets.size() == 2);
    CHECK(sets[0].what == 1 && sets[0].v[0] == 1.f && sets[0].v[1] == 1.f && sets[0].v[2] == 1.f && sets[0].v[3] == 1.f);
    CHECK(sets[1].what == 2 && sets[1].v[0] == 1.f && sets[1].v[1] == 1.f && sets[1].v[2] == 1.f && sets[1].v[3] == 0.5f);
    sets.clear();
    SetByPlace(byPlace, instance, place(changePlace), &plainPlace);
    CHECK(sets.size() == 1 && sets[0].what == 1 && sets[0].v[3] == 0.5f);
    sets.clear();
    SetByPlace(byPlace, instance, place(otherPlace), &markedPlace);   // the mark on another uniform is not ours
    CHECK(sets.size() == 1 && sets[0].what == 0 && IsMarked(sets[0].v));

    // 26.70 on: the setter looks the uniform up by its name's hash, writes the place to `out` and returns it.
    unsigned char placeOut[4]{};
    const auto byName = [&](unsigned char* self, void* out, const uint64_t* name, const ValueByName* value) -> void* {
        CHECK(self == instance);
        CHECK(value->count == 1);
        Set made{*name, {}, out}; std::memcpy(made.v, value->values, 16); sets.push_back(made);
        return out;
    };
    const ValueByName markedName{marked, 1}, plainName{plain, 1};
    const uint64_t changeName = kChangeColor, otherName = 77;
    sets.clear();
    CHECK(SetByName(byName, instance, placeOut, &changeName, &markedName) == placeOut);
    CHECK(sets.size() == 2);
    CHECK(sets[0].what == kChangeColor && sets[0].out == placeOut && sets[0].v[0] == 1.f && sets[0].v[3] == 1.f);
    CHECK(sets[1].what == kMatColor && sets[1].out != placeOut && sets[1].v[0] == 1.f && sets[1].v[3] == 0.5f);   // the caller's place stays ChangeColor's
    sets.clear();
    CHECK(SetByName(byName, instance, placeOut, &changeName, &plainName) == placeOut);
    CHECK(sets.size() == 1 && sets[0].v[3] == 0.5f);
    sets.clear();
    CHECK(SetByName(byName, instance, placeOut, &otherName, &markedName) == placeOut);
    CHECK(sets.size() == 1 && sets[0].what == 77 && IsMarked(sets[0].v));
    // a material without MatColor: white, nothing more
    const uint16_t two = 2;
    std::memcpy(instance + kCountAt, &two, sizeof two);
    sets.clear();
    SetByPlace(byPlace, instance, place(changePlace), &markedPlace);
    CHECK(sets.size() == 1 && sets[0].v[0] == 1.f && !IsMarked(sets[0].v));
    // nothing to read: passed on as it came
    int passed = 0;
    SetByPlace([&](unsigned char* self, const uint16_t* index, const ValueByPlace* value) { ++passed; CHECK(!self && !index && !value); },
               nullptr, nullptr, nullptr);
    CHECK(SetByName([&](unsigned char*, void* out, const uint64_t*, const ValueByName*) -> void* { ++passed; return out; },
                    nullptr, placeOut, nullptr, nullptr) == placeOut);
    CHECK(passed == 2);
    if (!failures) std::printf("PASS\n");
    return failures ? 1 : 0;
}
