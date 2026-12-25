// g++ -std=c++17 -Wall -Wextra -I. tests/map_faces.cpp -o /tmp/mf && /tmp/mf
#include "MapFaces.h"
#include <cassert>
#include <vector>
using namespace MyClientMapFaces;

static std::vector<uint8_t> Skin(uint32_t w, uint32_t h) { return std::vector<uint8_t>(size_t(w) * h * 4, 0); }
static void Put(std::vector<uint8_t>& s, uint32_t w, uint32_t x, uint32_t y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    uint8_t* p = &s[(size_t(y) * w + x) * 4]; p[0] = r; p[1] = g; p[2] = b; p[3] = a;
}

int main() {
    static_assert(sizeof(Shared) == 32 + MaxFaces * Side * Side * 4);
    uint32_t face[64];
    // 64x64: the face is at (8,8)-(16,16); the hat at (40,8)-(48,16) goes over it where it is opaque.
    auto s = Skin(64, 64);
    Put(s, 64, 8, 8, 0x11, 0x22, 0x33, 0xFF);     // face (0,0)
    Put(s, 64, 9, 8, 0x44, 0x55, 0x66, 0xFF);     // face (1,0)
    Put(s, 64, 41, 8, 0xAA, 0xBB, 0xCC, 0xFF);    // hat (1,0): opaque, wins
    Put(s, 64, 40, 8, 0xEE, 0xEE, 0xEE, 0x00);    // hat (0,0): clear, the face stays
    Put(s, 64, 15, 15, 0x01, 0x02, 0x03, 0xFF);   // face (7,7)
    Put(s, 64, 47, 15, 0xFF, 0x00, 0x00, 0x80);   // hat (7,7): half see-through, blended
    assert(ExtractFace(s.data(), 64, 64, face));
    assert(face[0] == 0xFF112233u && face[1] == 0xFFAABBCCu);
    assert(face[63] == 0xFF800101u || face[63] == 0xFF7F0101u);
    // 64x32 (old skins): the same places.
    auto o = Skin(64, 32);
    Put(o, 64, 8, 8, 0x10, 0x20, 0x30, 0xFF);
    assert(ExtractFace(o.data(), 64, 32, face) && face[0] == 0xFF102030u);
    // 128x128 (HD): twice the coordinates.
    auto hd = Skin(128, 128);
    Put(hd, 128, 16, 16, 0x12, 0x34, 0x56, 0xFF);
    Put(hd, 128, 18, 16, 0x65, 0x43, 0x21, 0xFF);
    assert(ExtractFace(hd.data(), 128, 128, face) && face[0] == 0xFF123456u && face[1] == 0xFF654321u);
    // Sizes that are not a classic skin: refused.
    assert(!ExtractFace(s.data(), 0, 0, face) && !ExtractFace(s.data(), 63, 64, face) && !ExtractFace(s.data(), 64, 48, face));
    assert(!ExtractFace(nullptr, 64, 64, face));
    // A face that is wholly see-through (no face drawn): refused, the white dot stays.
    auto empty = Skin(64, 64);
    assert(!ExtractFace(empty.data(), 64, 64, face));
    // Slot lookup: Mob.pad = slot + 1, 0 = none; past the published count or MaxFaces: none.
    Shared shared{};
    shared.magic = Magic; shared.version = Version; shared.size = sizeof(Shared); shared.pid = 7; shared.count = 2;
    assert(Valid(shared, 7) && !Valid(shared, 8));
    assert(FaceFor(shared, 0) == nullptr && FaceFor(shared, 1) == shared.pixels[0] && FaceFor(shared, 2) == shared.pixels[1]);
    assert(FaceFor(shared, 3) == nullptr && FaceFor(shared, MaxFaces + 1) == nullptr && FaceFor(shared, 0xFFFF) == nullptr);
    shared.count = 1000;   // nonsense count: still never past MaxFaces
    assert(FaceFor(shared, MaxFaces) == shared.pixels[MaxFaces - 1] && FaceFor(shared, MaxFaces + 1) == nullptr);
    shared.magic = 0; assert(!Valid(shared, 7));
    return 0;
}
