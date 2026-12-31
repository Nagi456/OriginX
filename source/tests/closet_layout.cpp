#include "../ClosetLayout.h"
#include "../CapeFan.h"
#include <cassert>
#include <cmath>
#include <cstdio>

int main()
{
    using namespace ClosetLayout;
    // The order on the page: None, the ones for everyone (Member, then 9..12), Founder (1), then as numbered.
    const int order[] = {0, 2, 9, 10, 11, 12, 1, 3, 4, 5, 6, 7, 8};
    for (int slot = 0; slot < 13; ++slot) assert(CapeSlot(order[slot]) == slot && SlotCape(slot) == order[slot]);

    constexpr float left = 96, right = 1008, panelBottom = 700;   // the Skins page, panel units
    const Card doll = DollCard(left);
    const Card model = DollModel(left);
    assert(doll.x == left);
    assert(model.x > doll.x && model.x + model.width < doll.x + doll.width && model.y > doll.y);
    assert(model.y + model.height <= DollName(left).y);
    assert(DollName(left).y + DollName(left).height <= DollState(left).y);
    assert(DollState(left).y + DollState(left).height <= doll.y + doll.height);
    assert(doll.y + doll.height < panelBottom - 20);

    // The fan: beside the doll, inside the page, its name under it, the small ones under that, above the switches.
    const float edge = left + DollWidth + 20;
    assert(FanMiddle(left, right) - CapeFan::HalfSpan >= edge - 0.01f && FanMiddle(left, right) + CapeFan::HalfSpan <= right + 0.01f);
    assert(FanCentre - CapeFan::Width * 0.8f >= Top && FanCentre + CapeFan::Width * 0.8f < FanName(left, right).y);
    assert(FanName(left, right).y + FanName(left, right).height < GroupTitle(left, right, 0).y);
    assert(GroupTitle(left, right, 0).y + GroupTitle(left, right, 0).height < ThumbTop - 3);
    for (int a = 0; a < Capes; ++a) {
        const Card t = Thumb(left, right, a);
        assert(t.x >= edge - 0.01f && t.x + t.width <= right + 0.01f && std::fabs(t.width * 1.6f - t.height) < 0.01f && t.width > 40);
        assert(t.y + t.height < ThumbBottom && ThumbBottom + 4 < SwitchRow(left, right, 0).y);
        if (a) assert(t.x - Thumb(left, right, a - 1).x - t.width >= (a == FreeCapes ? 17.9f : 4.9f));   // room for the ring
    }
    assert(std::fabs(Thumb(left, right, Capes - 1).x + Thumb(left, right, 0).width - right) < 0.01f);   // both ends line up
    assert(GroupTitle(left, right, 1).x == Thumb(left, right, FreeCapes).x);
    for (int row = 0; row < 3; ++row) {
        const Card r = SwitchRow(left, right, row);
        assert(r.x == Thumb(left, right, 0).x && std::fabs(r.x + r.width - right) < 0.01f);
        assert(r.y + r.height <= doll.y + doll.height);
        if (row) assert(r.y >= SwitchRow(left, right, row - 1).y + SwitchRow(left, right, row - 1).height);
    }
    std::puts("closet layout ok");
}
