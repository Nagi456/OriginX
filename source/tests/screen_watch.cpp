// ScreenWatch.h: the steps of the screen's refreshes and of the desktop's pictures around a stop of the game.
#include "../ScreenWatch.h"

#include <cassert>
#include <iostream>

using MyClientScreenWatch::Watch;

int main()
{
    {   // Nothing noted (the function is missing): said so, no numbers made up.
        Watch w;
        assert(w.Text(1000, 1500) == " Screen (test348): no numbers.");
        w.Add(900, 10, 1);
        assert(w.Text(1000, 1500) == " Screen (test348): no numbers.");   // one note gives no step
    }
    {   // The screen stood still from 1100 to 1500 while the game was away from 1040 to 1520; the desktop was drawn once before.
        Watch w;
        const uint64_t refreshes[] = {100, 114, 128, 134, 134, 134, 134, 140, 154};   // at 800, 900, ... 1600
        const uint64_t pictures[] = {7, 7, 7, 8, 8, 8, 8, 10, 10};
        for (int i = 0; i < 9; ++i) w.Add(800 + 100 * i, refreshes[i], pictures[i]);
        // From the last note before the stop (1000) to the first one after it (1600).
        assert(w.Text(1040, 1520) == " Screen (test348): from -40 ms, refreshes 6 0 0 0 6 14, desktop drawn 1 0 0 0 2 0.");
    }
    {   // The stop's end lies after the newest note: up to that one.
        Watch w;
        for (int i = 0; i < 5; ++i) w.Add(1000 + 100 * i, 14 * i, i);
        assert(w.Text(1210, 1490) == " Screen (test348): from -10 ms, refreshes 14 14, desktop drawn 1 1.");
    }
    {   // A long stop: the first 12 steps are enough. Notes older than the ones kept are not used.
        Watch w;
        for (int i = 0; i < 100; ++i) w.Add(100 * i, 10 * i, 0);
        assert(w.Text(8000, 9900) == " Screen (test348): from 0 ms, refreshes 10 10 10 10 10 10 10 10 10 10 10 10, desktop drawn 0 0 0 0 0 0 0 0 0 0 0 0.");
        assert(w.Text(100, 300) == " Screen (test348): no numbers.");
    }
    {   // A counter that starts again (another screen): no huge number.
        Watch w;
        w.Add(0, 5000, 90); w.Add(100, 3, 1); w.Add(200, 17, 2);
        assert(w.Text(10, 190) == " Screen (test348): from -10 ms, refreshes ? 14, desktop drawn ? 1.");
    }
    std::cout << "screen_watch OK\n";
}
