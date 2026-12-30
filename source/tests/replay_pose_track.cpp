// 2026-12-30 author report: "my own movement looks laggy at times" in a replay. The recorded poses are 50 ms apart in truth, but
// their times come from a clock with 15.6 ms steps (47, 47, 63...).
#undef NDEBUG
#include "../ReplayPoseTrack.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
int main()
{
    using Track = ReplayPoseTrack;
    Track t;
    Track::Values out{};
    assert(!t.At(0, out));
    // a steady walk, 0.2 blocks per 50 ms, with the times a real recording has
    double at = 0, worst = 0, last = 0, x = 0;
    int shown = 0;
    std::vector<std::pair<double, double>> poses;
    for (int i = 0; i < 400; ++i) { poses.push_back({std::floor(i * 50.0 / 15.625) * 15.625, i * 0.2}); }
    size_t next = 0;
    for (at = 0; at < 19000; at += 7) {
        while (next < poses.size() && poses[next].first <= at) { t.Add(poses[next].first, {float(poses[next].second), 64, 0, 0, 0, 0}); ++next; }
        if (!t.At(at, out)) continue;
        x = out[0];
        if (at > 1500) { worst = std::max(worst, std::fabs((x - last) - 7 * 0.2 / 50)); assert(x >= last); }
        last = x; ++shown;
    }
    assert(shown > 2000 && worst < 0.006);                    // 0.028 a step: never a stop, never a jump
    assert(std::fabs(x - (at - 7) * 0.2 / 50) < 0.5);         // and not far behind
    // turning goes the short way
    t.Clear(); assert(!t.At(0, out));
    t.Add(0, {0, 0, 0, 0, 170, 170}); t.Add(50, {0, 0, 0, 0, -170, -170}); t.Add(100, {0, 0, 0, 0, -150, -150});
    for (double p = 0; p < 200; p += 5) if (t.At(p, out)) assert(std::fabs(out[4]) >= 149.9f);
    // the clock stands still: the same pose; a pause in the recording: it waits at the last one, then goes on
    Track::Values again{}; assert(t.At(120, out) && t.At(120, again) && out == again);
    t.Clear(); for (int i = 0; i < 5; ++i) t.Add(i * 50, {float(i), 0, 0, 0, 0, 0});
    assert(t.At(900, out) && out[0] == 4);
    t.Add(1200, {4, 0, 0, 0, 0, 0}); t.Add(1250, {5, 0, 0, 0, 0, 0});
    assert(t.At(1255, out) && out[0] == 4 && t.At(1400, out) && out[0] == 5);
    std::puts("replay pose track ok");
}
