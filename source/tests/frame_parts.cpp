// FrameParts.h (test366): when the game's frame is looked into, how a copied stack is walked, and how the samples are added up.
#include "../FrameParts.h"

#include <cassert>
#include <iostream>

using namespace MyClientFrameParts;

int main()
{
    {   // When: only while playing in front, heavy frames up to three times and light ones once, a minute apart.
        Plan p;
        assert(p.Next(false, 3.0, 0) == Take::None);
        assert(p.Next(true, 1.8, 0) == Take::None);              // neither heavy nor light
        assert(p.Next(true, 2.5, 1000) == Take::Heavy);
        assert(p.Next(true, 2.5, 11000) == Take::None);          // too soon
        assert(p.Next(true, 1.2, 12000) == Take::Light);         // the other kind has its own minute
        assert(p.Next(true, 1.2, 200000) == Take::None);         // once is enough
        assert(p.Next(true, 2.0, 61000) == Take::Heavy);
        assert(p.Next(true, 2.5, 121000) == Take::Heavy);
        assert(p.Next(true, 2.5, 300000) == Take::None);
        assert(Plan{}.Next(true, 0, 0) == Take::None);           // no frame measured
    }
    {   // A copied stack: only what points into the piece that was copied moves with it.
        uint64_t regs[] = {0x1000, 0x1ff8, 0x2000, 0x0fff, 0x7ff600000000};
        Rebase(regs, 5, 0x1000, 0x2000, 0x50000);
        assert(regs[0] == 0x51000 && regs[1] == 0x51ff8 && regs[2] == 0x52000 && regs[3] == 0x0fff && regs[4] == 0x7ff600000000);
        uint64_t down[] = {0x9000};
        Rebase(down, 1, 0x9000, 0xa000, uint64_t(0) - 0x8000);
        assert(down[0] == 0x1000);
    }
    const auto name = [](uint64_t f) { return "f" + std::to_string(f); };
    {   // Stacks come innermost first; what is outside the frame function is counted apart, what called it is left out.
        Tree t(100);
        const uint64_t a[] = {3, 2, 1, 100, 900, 901};
        const uint64_t b[] = {4, 2, 1, 100, 900, 901};
        const uint64_t c[] = {5, 100, 900};
        const uint64_t d[] = {7, 901};
        for (int i = 0; i < 6; ++i) t.Add(a, 6);
        for (int i = 0; i < 2; ++i) t.Add(b, 6);
        t.Add(c, 3);
        t.Add(d, 2);
        t.Add(nullptr, 0);                                       // a stack that could not be read
        assert(t.Samples() == 9 && t.Outside() == 1 && t.Unread() == 1);
        const auto lines = t.Lines(name, 0.05, 20);
        // f1 > f2 always go together: one line. Shares are of the samples inside the frame.
        assert(lines.size() == 5);
        assert(lines[0] == "100.0% f100");
        assert(lines[1] == " 88.9% f1 > f2");
        assert(lines[2] == "  66.7% f3 (itself 66.7%)");
        assert(lines[3] == "  22.2% f4 (itself 22.2%)");
        assert(lines[4] == " 11.1% f5 (itself 11.1%)");
        assert(t.Lines(name, 0.3, 20).size() == 3);              // small parts left out
        assert(t.Lines(name, 0.05, 2).size() == 2);
        assert(t.Busiest(name, 2) == "f3 66.7%, f4 22.2%");      // by the time in the function itself
        assert(t.Anywhere(name, 3) == "f1 88.9%, f2 88.9%, f3 66.7%");
    }
    {   // A function that calls itself counts once a sample; the frame function itself may be the innermost.
        Tree t(100);
        const uint64_t a[] = {2, 1, 2, 100};
        const uint64_t b[] = {100};
        t.Add(a, 4);
        t.Add(b, 1);
        assert(t.Anywhere(name, 1) == "f1 50.0%" || t.Anywhere(name, 1) == "f2 50.0%");
        assert(t.Lines(name, 0.01, 9)[0] == "100.0% f100 (itself 50.0%)");
    }
    {   // Nothing taken: no lines, no division by zero.
        Tree t(100);
        assert(t.Lines(name, 0.05, 20).empty() && t.Busiest(name, 3).empty() && t.Anywhere(name, 3).empty());
    }
    std::cout << "frame parts: ok\n";
}
