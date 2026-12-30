#include "../HomeReplayInput.h"
#include <cassert>
#include <iostream>
#include <thread>
int main() {
    HomeReplayInput input;
    input.Event(true, true); input.Event(false, true); // down + up between two polls
    input.Event(false, false); // later unrelated up cannot erase a valid click
    assert(input.Take()); assert(!input.Take());
    input.Event(true, true); input.Event(false, false); assert(!input.Take()); // release outside
    input.Event(true, false); input.Event(false, true); assert(!input.Take()); // press outside
    input.Event(true, true); input.Event(false, true);
    input.Reset(); assert(!input.Take()); // loss of focus/menu transition

    // The button's place, handed from the drawing loop to the mouse hook's thread.
    assert(!input.Inside(0, 0) && !input.Near(0, 0)); // no button yet
    input.Place(20, 30, 120, 60);
    assert(input.Inside(20, 30) && input.Inside(119, 59) && !input.Inside(120, 59) && !input.Inside(19, 40) && !input.Inside(60, 60));
    // Every mouse event on the PC passes through OriginX while the hook is in: on the home screen only close to the button
    // (author 2026-12-28: the mouse was slow all the time the home screen was in front).
    assert(input.Near(60, 45) && input.Near(120 + HomeReplayInput::kNear - 1, 45) && !input.Near(120 + HomeReplayInput::kNear, 45));
    assert(input.Near(60, 60 + HomeReplayInput::kNear - 1) && !input.Near(60, 60 + HomeReplayInput::kNear) && !input.Near(900, 500));
    input.Place(-40, -10, 60, 20); assert(input.Inside(-40, -10) && input.Inside(0, 0) && !input.Inside(60, 0)); // partly off the window
    input.Place(0, 0, 0, 0); assert(!input.Inside(0, 0) && !input.Near(0, 0));

    // The hook has a thread of its own: no click is lost or counted twice while the loop looks for it.
    int seen = 0;
    std::thread hook([&] { for (int i = 0; i < 20000; ++i) { input.Event(true, true); input.Event(false, true); while (input.Waiting()) std::this_thread::yield(); } });
    while (seen < 20000) if (input.Take()) ++seen; else std::this_thread::yield();
    hook.join();
    assert(!input.Take());
    std::cout << "home_replay_input ok\n";
}
