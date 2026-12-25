// test327: the bottleneck and tick-parts lines (Bottleneck.h), host-tested.
#include "Bottleneck.h"
#include <cassert>
#include <cmath>

using namespace MyClientBottleneck;

int main()
{
    // 1 % low: 99 frames of 4 ms and 1 of 20 ms -> slowest (100-1)/100+1 = 1 frame -> about 50 FPS
    FrameHistogram h;
    for (int i = 0; i < 99; i++) h.Note(4'000'000);
    h.Note(20'000'000);
    auto s = Summarize(h.Take());
    assert(s.frames == 100 && std::abs(s.low1Fps - 1000.0 / 20.05) < 0.5 && std::abs(s.longestMs - 20.0) < 1e-9);
    assert(std::abs(s.averageFps - 100000.0 / (99 * 4.05 + 20.05)) < 1e-6);
    assert(Summarize(h.Take()).frames == 0);   // Take() cleared it
    // over 100 ms -> last bin, longest kept
    h.Note(250'000'000);
    s = Summarize(h.Take());
    assert(s.frames == 1 && std::abs(s.longestMs - 250.0) < 1e-9 && std::abs(s.low1Fps - 4.0) < 1e-9);
    // empty window
    FrameHistogram empty;
    s = Summarize(empty.Take());
    assert(s.frames == 0 && s.averageFps == 0 && s.low1Fps == 0);

    // thread deltas: 9.5 s of CPU in 10 s = 95 %; new thread 7 skipped
    auto d = Deltas({{1, 0}, {2, 10'000'000}}, {{1, "Main", 95'000'000}, {2, "", 30'000'000}, {7, "New", 50'000'000}}, 10.0, 1, 2);
    assert(d.size() == 2 && std::abs(d[0].percent - 95.0) < 1e-9 && d[0].frame && d[1].tick && std::abs(d[1].percent - 20.0) < 1e-9);
    // a counter that went backwards (id reused) is skipped, not huge
    d = Deltas({{3, 50'000'000}}, {{3, "R", 10'000'000}}, 10.0, 0, 0);
    assert(d.empty());
    // pick keeps frame/tick even when not in the top 1
    auto p = Pick({{3, "A", 50}, {1, "Main", 10, true}, {2, "T", 5, false, true}}, 1);
    assert(p.size() == 3 && p[0].id == 3 && p[1].id == 1 && p[2].id == 2);

    // verdict order
    assert(Verdict(95.0, {{1, "Main", 99, true}}) == "GPU");
    assert(Verdict(50.0, {{1, "Main", 92, true}}) == "frame thread");
    assert(Verdict(std::nullopt, {{1, "Main", 40, true}, {5, "", 93}}) == "#5 thread");
    assert(Verdict(std::nullopt, {{1, "Main", 40, true}, {5, "Worker", 93}}) == "Worker thread");
    assert(Verdict(10.0, {{1, "Main", 40, true}}) == "waiting");

    // tick parts line
    TickParts t;
    t.ns[Hitbox] = 3'000'000; t.calls = 2; t.totalNs = 5'000'000; t.longestNs = 4'000'000; t.boxes = 12; t.lockHolder = "exit";
    auto line = FormatTickParts(t.Take(), 10.0);
    assert(line.rfind("Tick parts (test327, 10 s): ", 0) == 0);
    assert(line.find("2 calls") != std::string::npos && line.find("hitbox 3.0 ms (12 boxes)") != std::string::npos);
    assert(line.find("held by exit") != std::string::npos);
    assert(t.Take().calls == 0);   // Take() cleared it

    // bottleneck line
    auto b = FormatBottleneck("waiting", {}, std::nullopt, {}, {});
    assert(b.rfind("Bottleneck (test327, 10 s): waiting", 0) == 0 && b.find("gpu unknown") != std::string::npos);
    b = FormatBottleneck("GPU", {600, 240, 200, 12.5}, 97.2, {{1, "Main", 64, true}, {9, "", 12}}, {1.2, 0.5, 30, 4, 300});
    assert(b.find("gpu 97%") != std::string::npos && b.find("Main[frame] 64%") != std::string::npos && b.find("#9 12%") != std::string::npos);
    assert(b.find("fps 240") != std::string::npos && b.find("1% low 200") != std::string::npos && b.find("longest 12.5 ms") != std::string::npos);
    assert(b.find("levelTick 30.0") != std::string::npos);
    // GPU counter instances: only this process's 3D engines
    assert(Own3dEngine("pid_1234_luid_0x00000000_0x0000C2E1_phys_0_eng_0_engtype_3D", 1234));
    assert(!Own3dEngine("pid_12345_luid_0x00000000_0x0000C2E1_phys_0_eng_0_engtype_3D", 1234));
    assert(!Own3dEngine("pid_1234_luid_0x00000000_0x0000C2E1_phys_0_eng_3_engtype_Copy", 1234));
    return 0;
}
