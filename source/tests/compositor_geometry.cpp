#include "../CompositorGeometry.h"
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace MyClientCompositor;

static bool Near(double a, double b, double eps = 1e-3) { return std::fabs(a - b) < eps; }

int main()
{
    // Looking along +Z (yaw 0, pitch 0) from the origin, 90° vertical FOV on 200x100: a point straight
    // ahead lands in the centre; one block up at distance 1 lands at the top edge (focal = 50 px).
    Camera cam; cam.fov = 90;
    Projector p(cam, 200, 100);
    double x0, y0, x1, y1;
    const float ahead[3] = {0, 0, 1}, up[3] = {0, 1, 1}, behind[3] = {0, 0, -1};
    assert(p.Segment(ahead, up, x0, y0, x1, y1));
    assert(Near(x0, 100) && Near(y0, 50) && Near(x1, 100) && Near(y1, 0));
    // +X is to the LEFT when looking along +Z in Bedrock (yaw 0): the HUD's projector agrees.
    const float left[3] = {1, 0, 1};
    assert(p.Segment(ahead, left, x0, y0, x1, y1) && x1 < 100);
    // fully behind: nothing; half behind: clipped to the near plane, still drawn
    assert(!p.Segment(behind, behind, x0, y0, x1, y1));
    assert(p.Segment(ahead, behind, x0, y0, x1, y1));
    // yaw 90 looks along -X
    Camera turned = cam; turned.yaw = 90;
    Projector q(turned, 200, 100);
    const float minusX[3] = {-1, 0, 0}, minusXup[3] = {-1, 1, 0};
    assert(q.Segment(minusX, minusXup, x0, y0, x1, y1) && Near(x0, 100) && Near(y0, 50));

    // The game's matrices for the same camera give the same picture. View: rows = right, up, -forward
    // (right-handed, looking down -Z), camera-relative (origin = eye). Projection: perspective, 90° vertical.
    {
        Camera c2; c2.x = 10; c2.y = 64; c2.z = -5; c2.yaw = 30; c2.pitch = 20; c2.fov = 70;
        const double rad = 3.14159265358979323846 / 180.0, yaw = c2.yaw * rad, pitch = c2.pitch * rad;
        const double f[3] = {-std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
        const double rt[3] = {-std::cos(yaw), 0.0, -std::sin(yaw)};
        const double u[3] = {rt[1] * f[2] - rt[2] * f[1], rt[2] * f[0] - rt[0] * f[2], rt[0] * f[1] - rt[1] * f[0]};
        Matrices m{};
        for (int k = 0; k < 3; k++) { m.view[k * 4 + 0] = (float)rt[k]; m.view[k * 4 + 1] = (float)u[k]; m.view[k * 4 + 2] = (float)-f[k]; }
        m.view[15] = 1;
        const double aspect = 200.0 / 100.0, t = 1.0 / std::tan(c2.fov * rad / 2), n = 0.1, fa = 100;
        m.proj[0] = (float)(t / aspect); m.proj[5] = (float)t; m.proj[10] = (float)(fa / (n - fa)); m.proj[11] = -1; m.proj[14] = (float)(fa * n / (n - fa));
        m.origin[0] = c2.x; m.origin[1] = c2.y; m.origin[2] = c2.z;
        Projector byAngles(c2, 200, 100), byMatrices(m, 200, 100);
        const float p0[3] = {9, 63, -1}, p1[3] = {11.5f, 65, 0};
        double a0, b0, a1, b1, c0, d0, c1, d1;
        assert(byAngles.Segment(p0, p1, a0, b0, a1, b1) && byMatrices.Segment(p0, p1, c0, d0, c1, d1));
        assert(Near(a0, c0, 1e-3) && Near(b0, d0, 1e-3) && Near(a1, c1, 1e-3) && Near(b1, d1, 1e-3));
        const float behind0[3] = {10, 64, -9}, behind1[3] = {10.5f, 64, -9};
        assert(!byMatrices.Segment(behind0, behind1, c0, d0, c1, d1));
    }

    std::vector<Vertex> v;
    Builder b(v, 200, 100);
    b.Picture();
    assert(v.size() == 6 && Near(v[0].x, -1) && Near(v[0].y, 1) && Near(v[4].x, 1) && Near(v[4].y, -1) && v[4].u == 1 && v[4].v == 1);
    v.clear();
    b.Line(0, 50, 200, 50, 2, FromRgb(0xFF0000));
    assert(v.size() == 6 && v[0].u < 0 && Near(v[0].r, 1) && Near(v[0].g, 0));
    // the quad is 2 px thick: 1 px above and below the centre line (y = 0 in clip space)
    assert(Near(std::fabs(v[0].y), 2.0 / 100));
    v.clear();
    AddBlockOutline(b, p, 0, -1, 3, 0x50B4FF, 2);
    assert(v.size() == 12 * 6);
    v.clear();
    MyClientTabList::Box box{};
    box.min[0] = -0.3f; box.min[1] = -1; box.min[2] = 4; box.max[0] = 0.3f; box.max[1] = 0.8f; box.max[2] = 4.6f;
    box.kind = 0;
    for (auto& m : box.visible) m = 0xFF;
    const uint32_t red[4] = {0xFF0000, 0xFF0000, 0xFF0000, 0xFF0000};
    AddHitboxes(b, p, &box, 1, 1u, 2, red);
    assert(v.size() == 12 * 8 * 6);
    v.clear();
    AddHitboxes(b, p, &box, 1, 2u, 2, red);   // players filtered out
    assert(v.empty());
    box.visible[0] = 0x0F;               // half of edge 0 hidden
    AddHitboxes(b, p, &box, 1, 1u, 2, red);
    assert(v.size() == (11 * 8 + 4) * 6);
    v.clear();
    const uint32_t own[4] = {0x00FF00, 0, 0, 0};   // the player colour chosen in the HUD
    AddHitboxes(b, p, &box, 1, 1u, 2, own);
    assert(!v.empty() && Near(v[0].r, 0) && Near(v[0].g, 1));
    {
        // Name tag logo. Three author screenshots (test226, test227, test231) fit one model: the game centres the
        // text, a space is 4 font px, and the name starts (spaces * 2 + our widening - 0.35) font px after
        // textLeft (the tag point minus the half width). The logo sits 1.5 px before the name (test231 "ずれすぎ":
        // it overlapped the name). test232 (author 2026-12-11) measured the margins: left of the logo
        // 1 + widening + 2 * spaces - gap - logo, right of the name 1 + widening - 2 * spaces. 3 spaces left 5.5 vs
        // 1.8 font px; 2 spaces and a widening of 6 give 2.5 vs 3.
        const int originalHalfWidth = 20;
        assert(MarkSpaces(10.f) == 2 && MarkSpaces(12.f) == 2 && MarkSpaces(20.f) == 4);
        assert(MarkWidening(0) == 0 && MarkWidening(2) == 6 && MarkWidening(4) == 10);
        for (float line : {10.f, 12.f, 20.f}) {
            const int s = MarkSpaces(line), w = MarkWidening(s);
            const double left = 1 + w + 2 * s - kLogoNameGap - line * kMarkVisible, right = 1 + w - 2 * s;
            assert(left >= 1.0 && right >= 1.0 && std::fabs(left - right) <= 2.0);   // whole spaces: within 2 px
        }
        NameMark m{{0, 0, 4}, 4.f, 10, float(originalHalfWidth + 6)};
        double x0, y0, x1, y1;
        assert(NameMarkRect(p, m, 600, x0, y0, x1, y1));
        double cx, cy, per;
        assert(p.Point(m.pos, cx, cy, per));
        const double font = per * 4 * kFontPixel;
        assert(Near(float(y1 - y0), float(8 * font)) && Near(float(x1 - x0), float(y1 - y0)));
        const double textLeft = cx - (originalHalfWidth + 6) * font;
        const double nameStart = textLeft + (2 * 2 + 6 - 0.35) * font;
        assert(Near(float(x1 - 0.5 * font), float(nameStart - 1.5 * font)));    // visible right edge: 1.5 px before the name
        // test234 (author 2026-12-11, "もうちょい下"): the logo's drawn part ended 3 screen px (0.7 font px) above the
        // name's baseline; it now ends on the baseline.
        assert(Near(float(y0 + 0.5 * font), float(cy + 0.7 * font)) && Near(float(y1 - 0.5 * font), float(cy + 7.7 * font)));
        m.width = 80 + 6;  // a longer name, same icon height
        assert(NameMarkRect(p, m, 600, x0, y0, x1, y1));
        assert(Near(float(x1 - 0.5 * font), float(cx - (80 + 6) * font + (2 * 2 + 6 - 0.35 - 1.5) * font)) &&
               Near(float(x1 - x0), float(8 * font)));
        // Text widths in the game's font (advance with the 1 px gap): the nick's background is fitted to the nick.
        assert(TagTextWidth("naz6") == 24 && TagTextWidth("Nick") == 19 && TagTextWidth("\xC2\xA7" "aNick") == 19);
        assert(TagTextWidth("") == 0 && TagTextWidth(" ") == 4 && TagTextWidth("il.") == 7);
        assert(NickHalfWidthDelta("naz6", "Nick") == -3 && NickHalfWidthDelta("Nick", "naz6") == 3 &&
               NickHalfWidthDelta("Bob", "Tom") == 0);
        NameMark far = m; far.pos[2] = 8;
        double fx0, fy0, fx1, fy1;
        assert(NameMarkRect(p, far, 600, fx0, fy0, fx1, fy1) && (fy1 - fy0) < (y1 - y0));
        NameMark behind = m; behind.pos[2] = -4;
        assert(!NameMarkRect(p, behind, 600, x0, y0, x1, y1));
        NameMark none = m; none.scale = 0;
        assert(!NameMarkRect(p, none, 600, x0, y0, x1, y1));
        v.clear();
        b.Image(10, 20, 30, 40);
        assert(v.size() == 6 && Near(v[0].u, 0) && Near(v[4].u, 1) && Near(v[4].v, 1));
    }
    {
        const std::string colour = "\xC2\xA7" "a";
        const std::string serverName = "\xC2\xA7" "c[VIP] Alex";
        std::string text = serverName;
        int width = 25;
        // 2 spaces widen the half width by 6 (2 per space keeps the native margin right of the name, +2 each side).
        assert(StyleNameMark(text, colour, 10.f, &width) == 2);
        assert(text == "  " + colour + serverName && width == 31);
        assert(StyleNameMark(text, colour, 10.f, &width) == 0);
        assert(text == "  " + colour + serverName && width == 31);
        assert(StyleNameMark(text, colour, 20.f, &width) == 2);
        assert(text == "    " + colour + serverName && width == 35);
        assert(StyleNameMark(text, colour, 20.f, &width) == 0 && width == 35);
        StyleNameMark(text, colour, 10.f, &width);
        assert(text == "  " + colour + serverName && width == 31);
        text = "   " + serverName; width = 31;  // the server's indentation and format survive
        assert(StyleNameMark(text, colour, 10.f, &width) == 2);
        assert(text == "  " + colour + "   " + serverName && width == 37);
        text = colour + "Alex"; width = 12;  // already coloured, still needs the gap
        assert(StyleNameMark(text, colour, 12.f, &width) == 2);
        assert(text == "  " + colour + "Alex" && width == 18);
        text = "Alex";  // custom background mesh: keep tier colour only
        StyleNameMark(text, colour, 10.f, nullptr);
        assert(text == colour + "Alex");
    }
    {
        NameMarkFrames frames;
        NameMark mark{{1, 0, 4}, 1.f, 10, 18};
        frames.Submit(&mark, 1, 20, 100);
        assert(frames.ForDraw(false).count == 1 && frames.ForDraw(true).count == 0);
        assert(!frames.Latch(20) && frames.ForDraw(true).marks[0].pos[0] == 1);
        mark.pos[0] = 2;
        frames.Submit(&mark, 1, 21, 110);
        assert(frames.ForDraw(false).marks[0].pos[0] == 2 && frames.ForDraw(true).marks[0].pos[0] == 1);
        assert(!frames.Latch(21) && frames.ForDraw(true).marks[0].pos[0] == 2);
        assert(frames.ForDraw(true).at == 110);
        assert(!frames.Latch(22) && frames.ForDraw(true).count == 0);  // no extraction this frame
        assert(frames.ForDraw(false).count == 1 && frames.ForDraw(false).at == 110);
        frames.Submit(nullptr, 0, 23, 120);
        assert(!frames.Latch(23) && frames.ForDraw(true).count == 0 && frames.ForDraw(false).count == 0);
        for (unsigned i = 0; i < 25; ++i) {
            const uint64_t frame = 30 + i;
            frames.Submit(&mark, 1, frame, 200 + i);
            // A match breaks the streak. Only the tenth subsequent mismatch warns.
            assert(frames.Latch(frame + (i == 6 ? 0 : 1)) == (i == 16));
        }
    }
    // Name-tag logos: hidden under the game's menus (settings, pause, inventory...), kept in chat, where the
    // world and its name tags stay visible (author 2026-12-10).
    assert(MyClientCompositor::NameLogosShown(false, false));
    assert(!MyClientCompositor::NameLogosShown(true, false));
    assert(MyClientCompositor::NameLogosShown(true, true));
    std::puts("compositor geometry ok");
}
