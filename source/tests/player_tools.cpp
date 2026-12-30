// PlayerTools.h: the logic of Auto Jump / Sneak / Sprint, FOV Changer, Fog Color, Freelook, Paper Doll, Potion Effects.
#include "../PlayerTools.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>
using namespace MyClientTools;
static bool Near(float a, float b, float e = 0.01f) { return std::fabs(a - b) <= e; }

static void Input()
{
    InputHold hold;
    // Nothing on: the game's input is left alone.
    assert(hold.Next(KeyUp | KeySneak, 0.f, 0, true) == (KeyUp | KeySneak));
    // Auto Sneak: held while playing, let go in a menu, held again, let go when switched off.
    assert(hold.Next(0, 0.f, AutoSneak, true) == (KeySneak | KeySneakNow));
    assert(hold.Next(KeySneak | KeySneakNow, 0.f, AutoSneak, false) == 0);
    assert(hold.Next(0, 0.f, AutoSneak, true) == (KeySneak | KeySneakNow));
    assert(hold.Next(KeySneak | KeySneakNow | KeyUp, 0.f, 0, true) == KeyUp);
    // Once let go, a key the player holds is the player's.
    assert(hold.Next(KeySneak, 0.f, 0, true) == KeySneak);
    // Hold W: sprint only while going forward.
    hold = {};
    assert(hold.Next(0, 0.f, SprintHold, true) == 0);
    assert(hold.Next(KeyUp, 0.f, SprintHold, true) == (KeyUp | KeySprint));
    assert(hold.Next(KeyUp | KeyDown | KeySprint, 0.f, SprintHold, true) == (KeyUp | KeyDown));   // S as well
    assert(hold.Next(KeyDown, 0.f, SprintHold, true) == KeyDown);
    assert(hold.Next(1u << 15, 0.f, SprintHold, true) == (1u << 15));                             // sideways only: no
    assert(hold.Next(0, 0.8f, SprintHold, true) == KeySprint);                                    // a controller's stick
    // W let go: the sprint goes with it.
    hold = {};
    hold.Next(KeyUp, 0.f, SprintHold, true);
    assert(hold.Next(KeySprint, 0.f, SprintHold, true) == 0);
    // The player's own sprint key stays theirs.
    hold = {};
    assert(hold.Next(KeySprint, 0.f, SprintHold, true) == KeySprint);
    // Auto run: forward on its own, not while S is held, not in menus.
    hold = {};
    assert(hold.Next(0, 0.f, SprintRun, true) == (KeyUp | KeySprint));
    assert(hold.Next(KeyUp | KeySprint | KeyDown, 0.f, SprintRun, true) == KeyDown);
    assert(hold.Next(0, 0.f, SprintRun, false) == 0);
    // Auto run becomes Hold W on a server.
    assert(OnServer(SprintRun | AutoSneak, false) == (SprintHold | AutoSneak));
    assert(OnServer(SprintRun, true) == SprintRun);
    assert(OnServer(FogOn, false) == FogOn);
}

static void Fov()
{
    assert(Near(ToolFov(70.f, 70.f, 100.f, false), 100.f));
    assert(Near(ToolFov(77.f, 70.f, 100.f, false), 110.f));       // sprinting: +10 % as in the game
    assert(Near(ToolFov(77.f, 70.f, 100.f, true), 100.f));        // steady
    assert(Near(ToolFov(77.f, 0.f, 100.f, false), 100.f));        // the game's setting unknown
    assert(ToolFov(170.f, 70.f, 150.f, false) <= 170.f);
    assert(ClampFov(5.f) == FovMin && ClampFov(400.f) == FovMax && ClampFov(std::nanf("")) == FovDefault);
}

static void Fog()
{
    float color[4] = {.1f, .2f, .3f, 1.f}, start = 80.f, end = 100.f;
    TintFog(color, start, end, 0xFF8000, 1.f);
    assert(Near(color[0], 1.f) && Near(color[1], .502f) && Near(color[2], 0.f) && Near(color[3], 1.f) && start == 80.f && end == 100.f);
    TintFog(color, start, end, 0xFF8000, 4.f);                     // closer, and softer: not a wall of colour
    assert(Near(start, 5.f) && Near(end, 25.f));
    start = 80.f; end = 100.f;
    TintFog(color, start, end, 0, .1f);                            // never thinner than the game's
    assert(start == 80.f && end == 100.f);
    // Optimization's pack leaves the fog the last 0.1 % of the view (test335-340: Fog Color did nothing with it on):
    // with a colour asked for it starts where the game's own fog does.
    start = 99.9f; end = 100.f;
    TintFog(color, start, end, 0xFF8000, 1.f);
    assert(Near(start, 92.f) && end == 100.f);
    start = 99.9f; end = 100.f;
    TintFog(color, start, end, 0xFF8000, 2.f);
    assert(Near(start, 23.f) && Near(end, 50.f));
    start = 0.f; end = 0.f;
    TintFog(color, start, end, 0xFF8000, 5.f);
    assert(start == 0.f && end == 0.f);
}

static void Look()
{
    Freelook look;
    float rot[2] = {10.f, 90.f}, prev[2] = {10.f, 90.f};
    look.Frame(true, rot, prev);                                  // key down: the body's direction is remembered
    assert(look.On());
    rot[0] += 5.f; rot[1] += 30.f;                                // the mouse
    look.BeforeTick(rot, prev);
    assert(rot[0] == 10.f && rot[1] == 90.f && prev[1] == 90.f);  // the game's tick sees the body's direction
    look.AfterTick(rot, prev);
    assert(rot[0] == 15.f && rot[1] == 120.f && prev[1] == 120.f);
    rot[1] += 1.f;
    look.Frame(false, rot, prev);                                 // key up: back
    assert(!look.On() && rot[0] == 10.f && rot[1] == 90.f && prev[0] == 10.f && prev[1] == 90.f);
    look.BeforeTick(rot, prev); look.AfterTick(rot, prev);
    assert(rot[1] == 90.f);
    // The player's own model keeps its face while the camera looks around (author, test338: the face turned too).
    float head[2] = {90.f, 90.f};
    look.BeforeDraw(rot, prev, head);
    assert(rot[1] == 90.f && head[0] == 90.f);
    look.AfterDraw(rot, prev, head);
    look.Frame(true, rot, prev);
    rot[0] = 40.f; rot[1] = 200.f; prev[0] = 38.f; prev[1] = 190.f; head[0] = 200.f; head[1] = 95.f;
    look.BeforeDraw(rot, prev, head);
    assert(rot[0] == 10.f && rot[1] == 90.f && prev[0] == 10.f && prev[1] == 90.f && head[0] == 90.f && head[1] == 90.f);
    look.AfterDraw(rot, prev, head);
    assert(rot[0] == 40.f && rot[1] == 200.f && prev[0] == 38.f && prev[1] == 190.f && head[0] == 200.f && head[1] == 95.f);
    look.BeforeDraw(rot, prev, nullptr);                          // a player whose head is not known
    look.AfterDraw(rot, prev, nullptr);
    assert(rot[1] == 200.f && prev[1] == 190.f);
    look.Frame(false, rot, prev);
    assert(rot[0] == 10.f && rot[1] == 90.f);
    // The game's newer way of drawing puts its creatures in a list and works them out together at the end, after the hook
    // around one creature: the player who looks around is kept out of the list, everybody else goes in (author, 2026-12-27:
    // the head still turned).
    int me = 0, other = 0;
    look.Frame(false, rot, prev);
    assert(!look.DrawnAlone(&me, &me));                           // not looking around: the game's own way
    look.Frame(true, rot, prev);
    assert(look.DrawnAlone(&me, &me) && !look.DrawnAlone(&other, &me) && !look.DrawnAlone(nullptr, nullptr));
    look.Forget();
    assert(!look.DrawnAlone(&me, &me));
    // Turned by the game during the tick (a teleport): that is the new direction, and the look follows it.
    look.Frame(true, rot, prev);
    rot[1] = 100.f;
    look.BeforeTick(rot, prev);
    rot[1] = 0.f;
    look.AfterTick(rot, prev);
    look.Frame(false, rot, prev);
    assert(rot[1] == 0.f);
    // Where it may be used.
    assert(OffTheHive(true, "", false));                      // own world
    assert(!OffTheHive(false, "geo.hivebedrock.network", false));
    assert(!OffTheHive(false, "play.example.net", true));     // the tab list says Hive
    assert(OffTheHive(false, "play.example.net", false));
    assert(!OffTheHive(false, "", false));                    // a server that does not say which one it is
}

static void Doll()
{
    // The box of a doll 1/10 of the screen high, its middle at (.25, .5) of a 480x270 screen.
    const DollSpot at = PlaceDoll(.25f, .5f, .1f, 480.f, 270.f);
    const float block = 270.f * .1f / DollBlocksHigh;
    assert(Near(at.size, block));
    assert(Near(at.x + at.size / 2, 120.f));                                     // centred
    // The game puts the model's neck, not its feet, on the control's middle (the author's picture of test338: the doll
    // hung out of the box's bottom, its chin on the control's middle). A model is 32 pixels high, 16 of them .9375 blocks:
    // the hat's top is 8.5 above the neck, the soles 24.25 below it.
    const float neck = at.y + at.size / 2, pixel = block * .9375f / 16;
    const float boxTop = 270.f * .45f, boxBottom = 270.f * .55f, over = neck - 8.5f * pixel - boxTop, under = boxBottom - (neck + 24.25f * pixel);
    assert(over > 0 && under > 0 && std::abs(over - under) < block * .05f);     // all of it inside, as much room above as below
    assert(PlaceDoll(.5f, .5f, 0.f, 480.f, 270.f).size > 0.f);
    assert(PlaceDoll(.5f, .5f, .1f, 0.f, 0.f).size == 0.f);                      // no screen size: not moved
}

static void EffectNames()
{
    assert(std::string(EffectName(1)) == "Speed" && std::string(EffectName(16)) == "Night Vision");
    assert(EffectName(0) == nullptr && EffectName(999) == nullptr);
    assert(LevelText(0).empty() && LevelText(1) == L"II" && LevelText(3) == L"IV" && LevelText(20) == L"21");
    assert(TimeText(90 * 20) == L"1:30" && TimeText(5 * 20) == L"0:05" && TimeText(-1) == L"\u221E" && TimeText(3700 * 20) == L"1:01:40");
    assert(TimeText(19) == L"0:01" && TimeText(0) == L"0:00");
    assert(EndingSoon(10 * 20) && !EndingSoon(11 * 20) && !EndingSoon(-1));
    assert(std::string(DimensionName(0, false)) == "Overworld" && std::string(DimensionName(2, false)) == "The End" && !*DimensionName(7, false));
}

static void Death()
{
    DeathNote note;
    const DeathSpot here{10.9, 65.62, -3.2, 1};
    std::string text;
    // Alive, hurt, then dead: noted, and said once the player is alive again (a chat line fades on the death screen).
    assert(!note.Tick(true, 20, here, text) && !note.Tick(true, 3, here, text));
    assert(!note.Tick(true, 0, here, text));
    assert(!note.Tick(true, 0, {500, 80, 500, 0}, text));   // still the place it happened
    assert(note.Tick(true, 20, {0.5, 70, 0.5, 0}, text));
    assert(text == DeathText(here, false));
    assert(!note.Tick(true, 20, here, text));               // once only
    // Health unknown for a moment (a dimension change) does not lose it or invent one.
    assert(!note.Tick(true, 0, here, text) && !note.Tick(false, 0, here, text));
    assert(note.Tick(true, 20, here, text));
    assert(!note.Tick(false, 0, here, text) && !note.Tick(true, 20, here, text));
    // Left the world from the death screen: the next world is not told.
    assert(!note.Tick(true, 0, here, text));
    note.LeftWorld();
    assert(!note.Tick(true, 20, here, text));
    // Joining a world while dead says nothing: where it happened is not known.
    DeathNote fresh;
    assert(!fresh.Tick(true, 0, here, text) && !fresh.Tick(true, 20, here, text));
    // The feet, rounded down, and the dimension.
    assert(DeathText({10.9, 65.62, -3.2, 1}, false) == "\xC2\xA7" "cDeath: \xC2\xA7" "fX 10, Y 64, Z -4 \xC2\xA7" "7(Nether)");
    assert(DeathText({0, 65.62, 0, 0}, true).find("死んだ場所") != std::string::npos);
    assert(DeathText({0, 65.62, 0, -1}, false).find('(') == std::string::npos);   // unknown: left out
}
static void EffectIcons()
{
    assert(std::string(EffectIcon(1)) == "speed_effect" && std::string(EffectIcon(37)) == "breath_of_the_nautilus_effect");
    assert(std::string(EffectIcon(25)) == "poison_effect" && !EffectIcon(6) && !EffectIcon(0) && !EffectIcon(99));
    assert(std::string(EffectLangKey(1)) == "potion.moveSpeed" && !EffectLangKey(99));
    for (uint32_t id = 1; id <= EffectIdMax; ++id) assert(EffectName(id) && EffectLangKey(id));
}

// Auto Sneak's Toggle: one press of the sneak key sneaks until the next press. `raw` is what the game holds; the game marks a
// press (KeySneakPressed) until its tick has sent it.
static void Sneaking()
{
    constexpr uint32_t down = KeySneak | KeySneakNow, mark = KeySneakPressed;
    SneakToggle t;
    uint32_t raw = 0;
    const auto frame = [&](bool playing = true, bool flying = false) { raw = t.Next(raw, true, playing, flying); return (raw & KeySneak) != 0; };
    assert(!frame());
    raw |= down | mark; assert(frame());          // pressed
    raw &= ~mark; assert(frame());                // the tick sent the mark, still held down
    raw &= ~down; assert(frame() && frame());     // let go: still sneaking
    raw |= KeyUp; assert(frame() && (raw & KeyUp));
    raw |= down | mark; assert(!frame());         // pressed again: up at once, though the key is still down
    raw &= ~mark; assert(!frame());
    raw &= ~down; assert(!frame() && !frame());
    // Two presses before the tick clears the mark still count as two.
    raw |= down | mark; assert(frame());
    raw &= ~down; assert(frame());
    raw &= ~mark; assert(frame());
    // A menu lets go; it comes back afterwards.
    assert(!frame(false)); assert(!frame(false)); assert(frame());
    // Flying: the key is the game's (down), and nothing stays on.
    assert(!frame(true, true));
    raw |= down | mark; assert(frame(true, true));
    raw &= ~(down | mark); assert(!frame(true, true));
    assert(!frame());
    // Switched off: nothing of ours stays.
    raw |= down | mark; frame(); raw &= ~(down | mark); assert(frame());
    raw = t.Next(raw, false, true, false); assert(!(raw & down));
    raw |= down | mark; raw = t.Next(raw, false, true, false); assert((raw & down) == down);   // the player's own key

    // A game build that never sets the mark: the key's own state is enough.
    t = {}; raw = 0;
    raw |= down; assert(frame()); assert(frame());
    raw &= ~down; assert(frame()); assert(frame());
    raw |= down; frame(); raw &= ~down;           // a press that cannot be seen shows as its release
    assert(!frame()); assert(!frame());
    raw |= down; assert(frame());
}

// The view's own matrix: turned about the middle of the screen, and nothing else.
static void LeaningView()
{
    // A camera that looks somewhere, away from the origin (by columns, like the game's).
    const float yaw = .7f, pitch = -.3f;
    const float right[3] = {std::cos(yaw), 0.f, std::sin(yaw)}, back[3] = {-std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)};
    const float up[3] = {back[1] * right[2] - back[2] * right[1], back[2] * right[0] - back[0] * right[2], back[0] * right[1] - back[1] * right[0]};
    const float at[3] = {12.f, -60.f, 340.f};
    float view[16] = {};
    const float* rows[3] = {right, up, back};
    for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) { view[c * 4 + r] = rows[r][c]; view[12 + r] -= rows[r][c] * at[c]; }
    view[15] = 1.f;
    float was[16]; std::copy(view, view + 16, was);
    const auto see = [](const float (&m)[16], const float (&p)[3], int row) { return m[row] * p[0] + m[4 + row] * p[1] + m[8 + row] * p[2] + m[12 + row]; };
    const auto from = [&](float x, float y, float ahead, float (&p)[3]) { for (int i = 0; i < 3; ++i) p[i] = at[i] + right[i] * x + up[i] * y - back[i] * ahead; };
    LeanView(view, 10.f);
    float p[3];
    from(0, 0, 25, p);                                                      // what the crosshair points at stays there
    assert(Near(see(view, p, 0), 0.f, .001f) && Near(see(view, p, 1), 0.f, .001f) && Near(see(view, p, 2), -25.f, .001f));
    from(8, 0, 25, p);                                                      // leaning to the right: the right side goes up
    assert(Near(see(view, p, 0), 8.f * std::cos(10.f * 3.14159265f / 180.f), .001f) && Near(see(view, p, 1), 8.f * std::sin(10.f * 3.14159265f / 180.f), .001f));
    assert(Near(see(view, p, 2), see(was, p, 2), .001f));                   // as far away as before
    for (int i : {2, 3, 6, 7, 10, 11, 14, 15}) assert(view[i] == was[i]);   // depth is not touched
    LeanView(view, -10.f);
    for (int i = 0; i < 16; ++i) assert(Near(view[i], was[i], .0005f));
}

static void Leaning()
{
    // `turn` degrees a second to the right for `seconds`, seen at `fps`.
    struct Flight {
        CameraTilt tilt; float yaw = 0.f, lean = 0.f, most = 0.f, least = 0.f;
        void Go(float turn, float seconds, float fps, bool gliding, int percent, float side = 0.f, bool wanted = true)
        {
            for (int i = 0; i < int(seconds * fps + .5f); ++i) {
                yaw = std::remainder(yaw + turn / fps, 360.f);              // the game keeps it within half a turn
                lean = tilt.Step(wanted, yaw, side, 1.f / fps, gliding, percent);
                most = std::max(most, lean); least = std::min(least, lean);
            }
        }
    };
    {   // Nobody moves: level, to the bit.
        Flight f; f.yaw = 123.f; f.Go(0, 2, 144, true, 100); assert(f.most == 0.f && f.least == 0.f);
        f.Go(90, 2, 144, true, 0); assert(f.most == 0.f && f.least == 0.f);                 // 0%: none
        f.Go(90, 2, 144, true, 100, 5.f, false); assert(f.most == 0.f && f.least == 0.f);   // not wanted: none
    }
    {   // With an elytra it leans into the turn, and as far the other way.
        Flight right, left; right.Go(90, 2, 144, true, 70); left.Go(-90, 2, 144, true, 70);
        assert(right.lean > 20.f && right.lean < 28.f && Near(left.lean, -right.lean, .01f));
        assert(right.least == 0.f);
        Flight slow, fast; slow.Go(30, 2, 144, true, 70); fast.Go(2000, 2, 144, true, 70);
        assert(slow.lean > 5.f && slow.lean < right.lean && fast.lean > right.lean && fast.most <= TiltElytraMost * .7f + .001f);
        // The turn is over: back to level without swinging over, and then at rest.
        const float held = right.lean; right.most = 0.f;
        right.Go(0, .1f, 144, true, 70); assert(right.lean > held * .5f && right.lean < held + 1.f);
        right.Go(0, 4, 144, true, 70); assert(right.lean == 0.f && right.least == 0.f);
    }
    {   // On foot: little, and also to the side you walk to. An elytra has only the turn.
        Flight foot; foot.Go(200, 2, 144, false, 40); assert(foot.lean > 2.f && foot.lean < TiltWalkMost * .4f + .001f);
        Flight side; side.Go(0, 1, 144, false, 40, 4.3f); assert(side.lean > 1.f && side.lean < 3.f);
        Flight other; other.Go(0, 1, 144, false, 40, -4.3f); assert(Near(other.lean, -side.lean, .01f));
        Flight both; both.Go(400, 1, 144, false, 100, 50.f); assert(both.most <= TiltWalkMost + .001f);
        Flight air; air.Go(0, 1, 144, true, 70, 30.f); assert(air.lean == 0.f);
    }
    {   // The same at any frame rate.
        Flight a, b; a.Go(120, .35f, 60, true, 70); b.Go(120, .35f, 960, true, 70); assert(Near(a.lean, b.lean, 1.f) && a.lean > 8.f);
        a.Go(0, .25f, 60, true, 70); b.Go(0, .25f, 960, true, 70); assert(Near(a.lean, b.lean, 1.f));
    }
    {   // Never a jump: each frame is a small step, whatever happens.
        Flight f; f.Go(300, .5f, 144, true, 100); float was = f.lean; assert(was > 20.f);
        const auto small = [&](float step) { const bool ok = std::fabs(f.lean - was) < step; was = f.lean; return ok; };
        f.Go(0, 1.f / 144, 144, false, 40); assert(small(3.f));              // landed
        f.Go(0, 1.f / 144, 144, false, 40, 0.f, false); assert(small(3.f));  // a menu opened, or The Hive
        for (int i = 0; i < 400; ++i) { f.Go(0, 1.f / 144, 144, false, 40, 0.f, false); assert(small(3.f)); }
        assert(f.lean == 0.f);
        f.yaw = 170.f; f.Go(0, 1.f / 144, 144, true, 100); assert(f.lean == 0.f);   // back from it, facing elsewhere
        f.yaw = 10.f; f.Go(0, 1, 144, true, 100); assert(f.most < 40.f);
    }
    {   // The game puts the player somewhere else, facing another way: that is no turn.
        Flight f; f.Go(0, .1f, 144, true, 100); f.yaw = 170.f; f.Go(0, 1, 144, true, 100); assert(f.lean == 0.f && f.most == 0.f && f.least == 0.f);
    }
    {   // Bad numbers and hitches.
        CameraTilt t; assert(t.Step(true, std::nanf(""), 0, .007f, true, 70) == 0.f);
        t.Step(true, 0, 0, .007f, true, 70);
        assert(std::isfinite(t.Step(true, 20, std::nanf(""), 30.f, true, 70)) && std::isfinite(t.Step(true, 40, 0, 0.f, true, 70)));
        assert(std::isfinite(t.Step(true, 60, 0, std::nanf(""), true, 70)) && std::fabs(t.Step(true, 60, 0, 30.f, false, 70)) < 45.f);
        t.Forget(); assert(t.Step(true, 90, 0, .007f, true, 70) == 0.f);
    }
    // To the right of where they face: south (yaw 0) has the west (-X) on the right, west (90) the north (-Z).
    assert(Near(SideSpeed(0, -.2f, .1f), 4.f, .001f) && Near(SideSpeed(90, .3f, -.2f), 4.f, .001f) && Near(SideSpeed(180, .2f, 0), 4.f, .001f));
    assert(Near(SideSpeed(-90, 0, .2f), 4.f, .001f) && Near(SideSpeed(0, 0, 1), 0.f, .001f));
}

static void Clicks()
{
    ClickLimit limit;
    int held = 0;
    const auto press = [&](int button, uint64_t at, bool playing = true) { const bool ok = limit.Pass(button, 1, at, 3, 0, playing); if (!ok) ++held; return ok; };
    const auto release = [&](int button, uint64_t at, bool playing = true) { return limit.Pass(button, 0, at, 3, 0, playing); };
    for (uint64_t t : {1000, 1100, 1200}) assert(press(1, t) && release(1, t + 40));
    assert(!press(1, 1300) && !release(1, 1340));            // the fourth in a second, with its release
    assert(limit.left == 1 && limit.right == 0);
    assert(press(1, 2000) && release(1, 2040));              // a second after the first
    for (uint64_t t = 1000; t < 1500; t += 20) assert(press(2, t) && release(2, t + 10));   // right: no limit
    assert(limit.Pass(0, 0, 1300, 3, 3, true) && limit.Pass(4, 120, 1300, 3, 3, true) && limit.Pass(3, 1, 1300, 3, 3, true));
    // In a menu nothing is limited; a release always follows its press.
    limit = {};
    for (uint64_t t = 1000; t < 1500; t += 20) assert(press(1, t, false));
    limit = {};
    for (uint64_t t : {1000, 1100, 1200}) press(1, t);
    assert(!press(1, 1300));
    assert(!release(1, 1340, false));                        // the menu opened in between
    limit = {};
    press(1, 1000);
    assert(limit.Pass(1, 0, 1100, 0, 0, true));

    uint32_t packed = PackExtras(30, 70, 12, 20);
    assert(WalkTilt(packed) == 30 && ElytraTilt(packed) == 70 && LeftLimit(packed) == 12 && RightLimit(packed) == 20);
    packed = PackExtras(0, 100, 0, 30);
    assert(WalkTilt(packed) == 0 && ElytraTilt(packed) == 100 && LeftLimit(packed) == 0 && RightLimit(packed) == 30);
    packed = PackExtras(-5, 900, 77, -1);
    assert(WalkTilt(packed) == 0 && ElytraTilt(packed) == 100 && LeftLimit(packed) == 30 && RightLimit(packed) == 0);
    // Held-back counts cross as two bytes that wrap.
    HeldBack count;
    count.Take(PackHeld(3, 1)); assert(count.left == 0 && count.right == 0);   // the first look is where counting starts
    count.Take(PackHeld(5, 1)); assert(count.left == 2 && count.right == 0);
    count.Take(PackHeld(258, 4)); assert(count.left == 255 && count.right == 3);
}

// A HUD part whose width follows its words stays in the window.
static void Window()
{
    assert(InsideWindow(1660, 200, 1920) == 1660);
    assert(InsideWindow(1825, 330, 1920) == 1590);   // the author's screen (2026-12-23): the names ran off its right edge
    assert(InsideWindow(-40, 200, 1920) == 0);
    assert(InsideWindow(300, 2000, 1920) == 0);      // wider than the window: its left end is what shows
    assert(InsideWindow(1825, 330, 0) == 1825);      // the window is not known
}

// One set of icons (test345): the game's go while Potion Effects shows them, and only then.
static void GameEffectIcons()
{
    assert(HidesGameEffects(EffectsWanted, true) && HidesGameEffects(EffectsWanted | FogOn, true));
    assert(!HidesGameEffects(0, true) && !HidesGameEffects(FogOn | DollOn, true));   // off, or the HUD is gone (flags 0)
    assert(!HidesGameEffects(EffectsWanted, false));                                 // ours cannot be read: keep the game's
}

int main()
{
    Window(); Sneaking(); LeaningView(); Leaning(); Clicks();
    Death(); EffectIcons(); GameEffectIcons(); Input(); Fov(); Fog(); Look(); Doll(); EffectNames();
    std::puts("player tools ok");
}
