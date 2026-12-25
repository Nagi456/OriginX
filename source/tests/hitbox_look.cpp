// The look of the Hitbox module (HitboxLook.h): rainbow boxes, the red line at eye height, the blue look line, and how a
// 3D line becomes lines of one pixel side by side, a fixed width on the screen.
#include "../HitboxLook.h"
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
using namespace MyClientHitboxLook;

namespace {
bool Near(double a, double b, double e = 1e-3) { return std::fabs(a - b) < e; }

// A camera at the origin looking along -Z of the view (column-major), turned by yaw about Y, with a small offset as from
// view bobbing.
struct Cam { float view[16], proj[16]; };
Cam MakeCam(double yawDeg, double fovDeg, double aspect, double tx = 0, double ty = 0, double tz = 0)
{
    Cam c{};
    const double a = yawDeg * 3.14159265358979 / 180, s = std::sin(a), k = std::cos(a);
    const float view[16] = {float(k), 0, float(s), 0, 0, 1, 0, 0, float(-s), 0, float(k), 0, float(tx), float(ty), float(tz), 1};
    const double f = 1 / std::tan(fovDeg * 3.14159265358979 / 360);
    const float proj[16] = {float(f / aspect), 0, 0, 0, 0, float(f), 0, 0, 0, 0, -1, -1, 0, 0, -0.05f, 0};
    for (int i = 0; i < 16; i++) { c.view[i] = view[i]; c.proj[i] = proj[i]; }
    return c;
}
struct Pixel { double x, y, depth; };
Pixel Screen(const Cam& c, const float p[3], double w, double h)
{
    double q[3];
    for (int r = 0; r < 3; r++) q[r] = c.view[r] * p[0] + c.view[4 + r] * p[1] + c.view[8 + r] * p[2] + c.view[12 + r];
    const double d = -q[2];
    return {(c.proj[0] * q[0] / d + 1) * w / 2, (1 - c.proj[5] * q[1] / d) * h / 2, d};
}
double Distance(const Pixel& a, const Pixel& b) { return std::hypot(a.x - b.x, a.y - b.y); }
}  // namespace

int main()
{
    {   // The rainbow of the approved sample: pale (saturation 0.65), full brightness, once round per period.
        assert(RainbowRgb(0, 4000) == 0xFF5959);
        assert(RainbowRgb(4000, 4000) == 0xFF5959 && RainbowRgb(400000, 4000) == 0xFF5959);
        const auto near = [](uint32_t a, uint32_t b) {
            for (int s = 0; s < 24; s += 8)
                if (std::abs(int((a >> s) & 255) - int((b >> s) & 255)) > 2) return false;
            return true;
        };
        assert(near(RainbowRgb(1333, 4000), 0x59FF59) && near(RainbowRgb(2667, 4000), 0x5959FF));
        for (uint64_t t = 0; t < 4000; t += 16)   // no jump from one frame to the next
            for (int s = 0; s < 24; s += 8)
                assert(std::abs(int((RainbowRgb(t, 4000) >> s) & 255) - int((RainbowRgb(t + 16, 4000) >> s) & 255)) <= 6);
        assert(RainbowRgb(123, 0) == RainbowRgb(123, kDefaultPeriodMs));   // a HUD that sends nothing
    }
    {   // The slider: 1 (slow) to 10 (fast), 5 is the sample's 4 seconds.
        assert(kDefaultPeriodMs == 4000 && PeriodMs(5) == 4000 && PeriodMs(1) == 20000 && PeriodMs(10) == 2000);
        assert(PeriodMs(0) == 20000 && PeriodMs(99) == 2000);
    }
    {   // Colours: a chosen one, or the rainbow; the two lines are off at 0.
        assert(ColorOf(MyClientFeatures::HitboxCustom | 0x123456, 1000, 4000) == 0x123456);
        assert(ColorOf(0, 1000, 4000) == RainbowRgb(1000, 4000));
        assert(LineOn(MyClientFeatures::HitboxCustom) && !LineOn(0) && !LineOn(0xFF0000));
    }
    {   // Bedrock: yaw 0 looks along +Z, 90 along -X; a positive pitch looks down.
        const Vec a = LookDirection(0, 0), b = LookDirection(0, 90), c = LookDirection(90, 0), d = LookDirection(-30, 180);
        assert(Near(a.x, 0) && Near(a.y, 0) && Near(a.z, 1));
        assert(Near(b.x, -1) && Near(b.y, 0) && Near(b.z, 0));
        assert(Near(c.x, 0) && Near(c.y, -1) && Near(c.z, 0));
        assert(Near(d.x, 0) && Near(d.y, 0.5) && Near(d.z, -std::sqrt(0.75)));
        // Between two ticks, the short way round.
        assert(Near(TurnBetween(10, 20, 0.5f), 15) && Near(TurnBetween(170, -170, 0.5f), 180) && Near(TurnBetween(-170, 170, 0.5f), -180));
        assert(Near(TurnBetween(10, 370, 0.5f), 10));
    }
    {   // Arrows and the like carry their yaw and pitch the other way round. Only a flight that fits the mirrored direction
        // and not the plain one says so; a boat drifting sideways, or anything slow, says nothing.
        const Vec plain = LookDirection(10, 40), travel{-plain.x * 2, -plain.y * 2, plain.z * 2};
        assert(FliesMirrored(10, 40, travel) == Flight::Mirrored);
        assert(FliesMirrored(10, 40, {plain.x * 2, plain.y * 2, plain.z * 2}) == Flight::Plain);
        assert(FliesMirrored(0, 40, {1, 0, 0}) == Flight::Unknown);
        assert(FliesMirrored(10, 40, {travel.x * 0.01f, travel.y * 0.01f, travel.z * 0.01f}) == Flight::Unknown);
        assert(FliesMirrored(0, 0, {0, 0, 2}) == Flight::Unknown);   // straight along Z both ways are the same
        const Vec back = Mirror(plain);
        assert(Near(back.x, -plain.x) && Near(back.y, -plain.y) && Near(back.z, plain.z));
    }
    {   // Eye height above the box's bottom: the game's own, or 85% of the height (Minecraft's rule) when it has none.
        assert(Near(EyeHeight(1.62f, 1.8f), 1.62));
        assert(Near(EyeHeight(0.f, 0.25f), 0.2125) && Near(EyeHeight(5.f, 1.f), 0.85) && Near(EyeHeight(-1.f, 1.f), 0.85));
        assert(Near(EyeHeight(std::nanf(""), 1.f), 0.85));
        assert(Near(EyeHeight(1.74f, 1.95f), 1.74));
    }
    {   // A jump, tick by tick: the game's eye position is one tick behind the box, the lines must not be. A player's place is
        // 1.62 above the box's bottom; the box moves 0.42 up in the first tick and falls faster and faster later.
        float before = 65.62f;
        for (const float step : {0.42f, 0.333f, 0.248f, 0.165f, 0.083f, 0.f, -0.078f, -0.155f, -0.23f, -0.304f, -0.376f, -3.9f}) {
            const float now = before + step;
            const Vec eyes = EyesNow({0.3f, before, -0.2f}, {0.3f, before, -0.2f}, {0.55f, now, -0.2f});
            assert(Near(EyeHeight(eyes.y - (now - 1.62f), 1.8f), 1.62));
            assert(Near(eyes.x, 0.55) && Near(eyes.z, -0.2));
            before = now;
        }
        // A mob whose place is at its feet, going down a step: its eyes are above its place.
        const Vec mob = EyesNow({4, 71.74f, 4}, {4, 70, 4}, {4, 69.5f, 4});
        assert(Near(EyeHeight(mob.y - 69.5f, 1.95f), 1.74));
    }
    {   // The game draws the experience orb's picture 0.15 blocks beside the orb's own place (its model starts at 0 instead of
        // being centred, scale 0.3): the box goes where the picture is. Everything else stays where the game keeps it.
        const Vec orb = PictureOffset(69), item = PictureOffset(64), none = PictureOffset(0);
        assert(Near(orb.x, 0.15) && Near(orb.y, 0) && Near(orb.z, 0));
        assert(item.x == 0 && item.y == 0 && item.z == 0 && none.x == 0 && none.y == 0 && none.z == 0);
    }
    for (double yaw : {0.0, 35.0, 170.0}) {   // The own box is not drawn from inside: in first person the eye is in it.
        // The eye is where the view matrix puts it, not at the render origin.
        const Cam first = MakeCam(yaw, 70, 16.0 / 9, 0.03, -0.02, 0.01), third = MakeCam(yaw, 70, 16.0 / 9, 0.1, -0.2, -4);
        Body own;   // the origin is at the player's eyes
        own.min[0] = -0.3; own.min[1] = -1.62; own.min[2] = -0.3;
        own.max[0] = 0.3; own.max[1] = 0.18; own.max[2] = 0.3;
        assert(EyeInside(Pen(first.view, first.proj, 1080, 2), own));
        assert(!EyeInside(Pen(third.view, third.proj, 1080, 2), own));
        // Half a tick behind while running: still first person.
        own.min[2] -= 0.32; own.max[2] -= 0.32;
        assert(EyeInside(Pen(first.view, first.proj, 1080, 2), own));
    }
    for (double yaw : {0.0, 35.0, 170.0}) {
        const double W = 1920, H = 1080;
        const Cam cam = MakeCam(yaw, 70, W / H, 0.03, -0.02, 0.01);
        const Pen pen(cam.view, cam.proj, float(H), 2);
        assert(pen.Usable());
        const auto place = [&](double side, double up, double depth, double out[3]) {   // camera space -> world, without the bobbing
            out[0] = cam.view[0] * side + cam.view[1] * up + cam.view[2] * -depth;
            out[1] = cam.view[4] * side + cam.view[5] * up + cam.view[6] * -depth;
            out[2] = cam.view[8] * side + cam.view[9] * up + cam.view[10] * -depth;
        };
        // A sloping line that goes away from the eye: two lines of one pixel, one pixel apart across the direction in which
        // the line covers fewer pixels (so that no hole shows between them), centred, one pixel longer at each end.
        double p[3], q[3];
        place(-1, -0.5, 3, p);
        place(1.5, 0.8, 12, q);
        std::vector<Line> lines;
        pen.Make(p, q, 0, lines);
        assert(lines.size() == 2);
        Pixel v[2][2];
        for (int n = 0; n < 2; n++) for (int i = 0; i < 2; i++) v[n][i] = Screen(cam, lines[n].v[i], W, H);
        const float fp[3] = {float(p[0]), float(p[1]), float(p[2])}, fq[3] = {float(q[0]), float(q[1]), float(q[2])};
        const Pixel sp = Screen(cam, fp, W, H), sq = Screen(cam, fq, W, H);
        assert(std::fabs(sq.x - sp.x) > std::fabs(sq.y - sp.y));   // more across than up: the two lie one above the other
        for (int i = 0; i < 2; i++) {
            assert(Near(v[0][i].x, v[1][i].x, 0.02));
            const double apart = std::fabs(v[0][i].y - v[1][i].y);
            assert(apart > 0.9 && apart < 1.0);
        }
        const Pixel mid0{(v[0][0].x + v[1][0].x) / 2, (v[0][0].y + v[1][0].y) / 2, 0}, mid1{(v[0][1].x + v[1][1].x) / 2, (v[0][1].y + v[1][1].y) / 2, 0};
        assert(Near(Distance(mid0, sp), 1, 0.02) && Near(Distance(mid1, sq), 1, 0.02));
        assert(Near(Distance(mid0, mid1), Distance(sp, sq) + 2, 0.03));
        // A little nearer than the line itself, never by more than a five-hundredth, so that it does not flicker against
        // a surface it lies on.
        assert(v[0][0].depth < sp.depth && v[0][0].depth > sp.depth * (1 - 1 / 400.0));
        assert(v[0][1].depth < sq.depth && v[0][1].depth > sq.depth * (1 - 1 / 400.0));
        // An upright one: side by side. Three of them on a large screen.
        place(0.5, -1, 5, p);
        place(0.5, 1, 5, q);
        lines.clear();
        Pen(cam.view, cam.proj, float(H), 3).Make(p, q, 0, lines);
        assert(lines.size() == 3);
        for (int n = 0; n < 2; n++) {
            const Pixel a = Screen(cam, lines[n].v[0], W, H), b = Screen(cam, lines[n + 1].v[0], W, H);
            assert(Near(a.y, b.y, 0.02) && std::fabs(a.x - b.x) > 0.9 && std::fabs(a.x - b.x) < 1.0);
        }
        // One end behind the eye: cut in front of it. Both behind: nothing.
        place(-1, -0.5, 3, p);
        place(0.4, 0.2, -2, q);
        lines.clear();
        pen.Make(p, q, 0, lines);
        assert(lines.size() == 2);
        for (const Line& line : lines) for (int i = 0; i < 2; i++) assert(Screen(cam, line.v[i], W, H).depth > 0.04);
        place(-1, 0.5, -3, p);
        lines.clear();
        pen.Make(p, q, 0, lines);
        assert(lines.empty());
        // Lines on the ground are raised by half their width, so that the ground does not cover the lower one.
        place(-1, -1.6, 10, p);
        place(1, -1.6, 10, q);
        pen.Make(p, q, 1, lines);
        const float ground[3] = {float(p[0]), float(p[1]), float(p[2])};
        for (const Line& line : lines) for (int i = 0; i < 2; i++) assert(Screen(cam, line.v[i], W, H).y <= Screen(cam, ground, W, H).y + 0.05);
    }
    {   // Matrices that cannot be used.
        Cam cam = MakeCam(0, 70, 16.0 / 9);
        cam.proj[5] = 0;
        assert(!Pen(cam.view, cam.proj, 1080, 2).Usable());
        cam = MakeCam(0, 70, 16.0 / 9);
        cam.view[3] = std::nanf("");
        cam.view[0] = std::nanf("");
        assert(!Pen(cam.view, cam.proj, 1080, 2).Usable());
        assert(LineWidth(1080) == 2 && LineWidth(1440) == 3 && LineWidth(0) == 2);
    }
    {   // One body: the box, the eye line round it, the look line of two blocks.
        const Cam cam = MakeCam(0, 70, 16.0 / 9);
        const Pen pen(cam.view, cam.proj, 1080, 2);
        Body body;
        body.min[0] = -0.3; body.min[1] = -1.6; body.min[2] = -5.3;
        body.max[0] = 0.3; body.max[1] = 0.2; body.max[2] = -4.7;
        body.eye = 1.62f;
        body.look = {0, 0, 1};
        std::vector<Line> box, eye, look;
        AddBody(pen, body, box, &eye, &look);
        assert(box.size() == 24 && eye.size() == 16 && look.size() == 2);   // two pixels wide; near: the eye line's two rims are apart
        const Pixel from = Screen(cam, look[0].v[0], 1920, 1080), to = Screen(cam, look[0].v[1], 1920, 1080);
        assert(Near(from.depth, 5, 0.02) && Near(to.depth, 3, 0.02));
        for (const Line& line : eye)
            for (auto& c : line.v) assert(std::fabs(c[1] - 0.02) < 0.03);
        box.clear(); eye.clear(); look.clear();
        body.min[2] = -40.3; body.max[2] = -39.7;
        AddBody(pen, body, box, &eye, &look);
        assert(box.size() == 24 && eye.size() == 8 && look.size() == 2);   // far: they are one line
        box.clear();
        AddBody(pen, body, box, nullptr, nullptr);
        assert(box.size() == 24);
        body.hasLook = false;
        look.clear(); eye.clear();
        AddBody(pen, body, box, &eye, &look);
        assert(look.empty() && !eye.empty());
    }
    std::puts("hitbox_look OK");
}
