#include "FpsBenchmark.h"
#include <cassert>
#include <cmath>

using namespace MyClientFpsBenchmark;

int main()
{
    Run run;
    const Conditions good{State::Yes, State::Yes, State::Yes};
    run.Start(1000, 2000, Context::World, good);
    assert(!run.Note(100, Context::World, good));
    assert(!run.Note(110, Context::World, good));
    assert(!run.Note(130, Context::Pause, good));
    assert(run.Note(2101, Context::World, good));
    assert(run.startContext == Context::World && run.contextChanged);
    assert(run.worldOnly == State::No && run.comparable == State::No);
    const auto stats = Summarize(run);
    assert(stats.count == 2 && std::abs(stats.averageFps - 1000.0 / 15) < 1e-9);
    assert(stats.medianMs == 15 && stats.p99Ms == 20);
    assert(stats.low1Fps == 50 && stats.low01Fps == 50);
    assert(stats.minFps == 50 && stats.maxFps == 100);

    run.Start(1000, 1000, Context::World, {State::Yes, State::Yes, State::Unknown});
    assert(run.comparable == State::Unknown);
    run.Note(0, Context::World, good);
    run.Note(10, Context::Unknown, good);
    run.Note(20, Context::World, good);
    assert(run.worldOnly == State::Unknown && run.comparable == State::Unknown);

    run.Start(1000, 10000, Context::OutsideWorld, good, 2);
    assert(run.Note(10, Context::OutsideWorld, good) == false);
    assert(run.Note(20, Context::OutsideWorld, good));
    assert(run.full && Summarize(run).count == 1);
    assert(run.startContext == Context::OutsideWorld);
    run.Start(1000, 10000, Context::World, good, 2048);
    assert(Summarize(run).count == 0 && run.comparable == State::Yes);
    run.Note(0, Context::World, good);
    run.Note(0, Context::World, good); // duplicate timestamp does not add an interval
    for (int tick = 1; tick < 1000; ++tick) run.Note(tick, Context::World, good);
    run.Note(1099, Context::World, good);
    const auto tail = Summarize(run);
    assert(tail.count == 1000 && tail.p99Ms == 1 && tail.low01Fps == 10);
    assert(std::abs(tail.low1Fps - 10000.0 / 109) < 1e-9);
    run.Note(1100, Context::World, {State::No, State::Yes, State::Yes});
    assert(run.worldOnly == State::Yes && run.comparable == State::No);
    assert(FormatVersion == 1);
}
