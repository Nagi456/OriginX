// How far the download of OriginX's files is, for the loading screen (launcher 66: the percent was never known before).
#include "launcher/PackageProgress.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <stdexcept>
using namespace MyClientLauncher;

int main()
{
    const auto near = [](double a, double b) { return std::fabs(a - b) < 1e-9; };
    PackageProgress p;
    assert(p.Part() < 0);                       // nothing is being fetched: not known
    p.Start({100, 300, 600});
    assert(p.Part() == 0);
    // The files come one after another; each counts its own bytes from 0.
    p.File(100, [&](std::atomic<uint64_t>& got) { got = 50; assert(near(p.Part(), .05)); got = 100; assert(near(p.Part(), .1)); });
    assert(near(p.Part(), .1));
    p.File(300, [&](std::atomic<uint64_t>& got) { assert(near(p.Part(), .1)); got = 150; assert(near(p.Part(), .25)); got = 300; });
    assert(near(p.Part(), .4));
    // One that breaks off: what it had got does not stay, and the error goes on.
    bool thrown = false;
    try { p.File(600, [&](std::atomic<uint64_t>& got) { got = 400; throw std::runtime_error("cut"); }); } catch (const std::runtime_error&) { thrown = true; }
    assert(thrown && near(p.Part(), .4));
    p.File(600, [&](std::atomic<uint64_t>& got) { got = 600; });
    assert(p.Part() == 1);
    p.File(600, [&](std::atomic<uint64_t>& got) { got = 600; assert(p.Part() == 1); });   // never more than all
    assert(p.Part() == 1);
    p.Start({10});                              // the next one starts again
    assert(p.Part() == 0);
    p.Start({});
    assert(p.Part() < 0);
    p.Start({5, 5}); p.Stop();
    assert(p.Part() < 0);
    std::puts("launcher_package_progress: ok");
}
