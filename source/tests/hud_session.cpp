#include "HudSession.h"
#include <cassert>
int main() {
    // Projection is relative to the game client, independent of non-client borders.
    assert(HudSession::Project(.5f, 800) == 400);
    assert(HudSession::Project(0.f, 600) == 0);
    assert(HudSession::Project(1.f, 600) == 600);
    HudSession::Identity identity;
    assert(!identity.Observe(10));
    assert(!identity.Observe(10));
    assert(identity.Observe(20));
    assert(!identity.Observe(20));
    assert(identity.Observe(0));
    assert(!identity.Observe(30));
}
