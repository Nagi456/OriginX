#include "../ClosetLayout.h"
#include <cassert>
#include <cmath>
#include <cstdio>

int main()
{
    using namespace ClosetLayout;
    // The order on the page: None, Member (2), Founder (1), then as numbered.
    assert(CapeSlot(0) == 0 && CapeSlot(2) == 1 && CapeSlot(1) == 2);
    for (int cape = 3; cape <= 8; ++cape) assert(CapeSlot(cape) == cape);

    constexpr float left = 96, right = 1008, panelBottom = 700;   // the Skins page, panel units
    const Card doll = DollCard(left);
    const Card model = DollModel(left);
    assert(doll.x == left);
    assert(model.x > doll.x && model.x + model.width < doll.x + doll.width && model.y > doll.y);
    assert(model.y + model.height <= DollName(left).y);
    assert(DollName(left).y + DollName(left).height <= DollState(left).y);
    assert(DollState(left).y + DollState(left).height <= doll.y + doll.height);
    assert(doll.y + doll.height < panelBottom - 20);

    // Nine capes (with both role capes): inside the page, beside the doll, none over another, above the switches.
    for (int a = 0; a < 9; ++a) {
        const Card t = CapeTile(left, right, a);
        assert(t.x > doll.x + doll.width && t.x + t.width <= right + 0.01f && t.y >= doll.y);
        assert(t.y + t.height < SwitchRow(left, right, 0).y);
        for (int b = 0; b < a; ++b) {
            const Card o = CapeTile(left, right, b);
            assert(t.x >= o.x + o.width || o.x >= t.x + t.width || t.y >= o.y + o.height || o.y >= t.y + t.height);
        }
        // The cape (10 x 16) keeps its shape and leaves room for the name and the state under it.
        const Card c = CapeFace(t);
        assert(std::fabs(c.width * 1.6f - c.height) < 0.01f);
        assert(c.x > t.x && c.x + c.width < t.x + t.width && c.y > t.y);
        assert(c.y + c.height < TileName(t).y && TileName(t).y + TileName(t).height <= TileState(t).y);
        assert(TileState(t).y + TileState(t).height <= t.y + t.height);
    }
    assert(CapeTile(left, right, 0).y == doll.y);   // the grid starts level with the doll's card
    for (int row = 0; row < 3; ++row) {
        const Card r = SwitchRow(left, right, row);
        assert(r.x == CapeTile(left, right, 0).x && std::fabs(r.x + r.width - right) < 0.01f);
        assert(r.y + r.height <= doll.y + doll.height);
        if (row) assert(r.y >= SwitchRow(left, right, row - 1).y + SwitchRow(left, right, row - 1).height);
    }
    std::puts("closet layout ok");
}
