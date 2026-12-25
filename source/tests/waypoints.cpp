// g++ -std=c++17 -Wall -Wextra -Werror -I. tests/waypoints.cpp -o /tmp/wp && /tmp/wp
#include "Waypoints.h"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace MyClientWaypoints;

int main()
{
    // Names: tabs and line breaks become spaces, trimmed, at most 24 characters (UTF-8 kept whole).
    assert(CleanName("  a\tb\nc\r ") == "a b c");
    assert(CleanName(std::string(30, 'x')).size() == 24);
    assert(CleanName("\xE3\x81\x82\xE3\x81\x84") == "\xE3\x81\x82\xE3\x81\x84");   // two Japanese letters stay whole
    {
        std::string long_jp;
        for (int i = 0; i < 30; i++) long_jp += "\xE3\x81\x82";
        assert(CleanName(long_jp).size() == 24 * 3);
    }
    assert(CleanName("   ").empty());

    // File round trip, a broken line is skipped and counted.
    std::vector<Waypoint> list;
    assert(Add(list, Waypoint{"Base", 2, 10, 64, -20, 0}));
    assert(Add(list, Waypoint{"Ne\tther", 5, -9, 70, 3, 1, false}));
    Waypoint death{"Death", 0, 1, 2, 3, 0};
    death.death = true;
    assert(Add(list, death));
    const std::string text = Serialize(list) + "garbage line\n1\t2\n";
    int skipped = 0;
    const auto back = Parse(text, &skipped);
    assert(skipped == 2);
    assert(back.size() == 3);
    assert(back[0].name == "Base" && back[0].color == 2 && back[0].x == 10 && back[0].y == 64 && back[0].z == -20 && back[0].dim == 0 && back[0].shown);
    assert(back[1].name == "Ne ther" && back[1].dim == 1 && !back[1].shown);
    assert(back[2].death && !back[0].death);
    // A colour out of range is read as 0.
    assert(Parse("Base\t99\t1\t2\t3\t0\t1\t0\n", nullptr)[0].color == 0);

    // At most 100.
    std::vector<Waypoint> many;
    for (int i = 0; i < kMaxWaypoints; i++) assert(Add(many, Waypoint{"w", 0, i, 0, 0, 0}));
    assert(!Add(many, Waypoint{"w", 0, 0, 0, 0, 0}));
    // An empty name is refused.
    assert(!Add(many, Waypoint{"  ", 0, 0, 0, 0, 0}) && many.size() == 100);

    // Death: only known health going from above 0 to 0.
    DeathTracker d;
    assert(!d.Update(true, 20));
    assert(d.Update(true, 0));
    assert(!d.Update(true, 0));
    assert(!d.Update(true, 20));   // respawn
    DeathTracker unknown;
    assert(!unknown.Update(false, 0) && !unknown.Update(true, 0));   // first reading 0: not seen dying
    DeathTracker gap;
    assert(!gap.Update(true, 10) && !gap.Update(false, 0) && gap.Update(true, 0));   // a gap keeps the last known

    // Reached within 3 blocks.
    assert(Reached(death, 1, 2, 5.9) && !Reached(death, 1, 2, 6.1));

    // Nether / Overworld (floor for negatives).
    assert(Convert(-9, 17, 0) == std::make_pair(-2, 2));
    assert(Convert(-2, 3, 1) == std::make_pair(-16, 24));

    // Screen: straight ahead is the centre, behind is not drawn.
    const Camera cam{0, 64, 0, 0, 0, 70};   // yaw 0 looks along +Z
    double sx = 0, sy = 0;
    assert(ToScreen(cam, 0, 64, 10, 800, 600, sx, sy) && std::fabs(sx - 400) < 0.01 && std::fabs(sy - 300) < 0.01);
    assert(!ToScreen(cam, 0, 64, -10, 800, 600, sx, sy));
    assert(ToScreen(cam, -3, 64, 10, 800, 600, sx, sy) && sx > 400);   // at yaw 0 the right of the screen is -X
    std::cout << "waypoints: ok\n";
}
