#include "FrameSteps.h"
#include <cassert>
#include <iostream>
using namespace MyClientFrameSteps;
int main() {
    // Repeated sets of the same target / viewport say nothing and the draws around them are one group.
    std::vector<Step> s = {Step::ListStart(), Step::Target(7, true), Step::Viewport(1920, 1111), Step::Draw(300), Step::Draw(600),
                           Step::Target(7, true), Step::Viewport(1920, 1111), Step::Draw(100)};
    auto lines = Describe(s);
    assert(lines.size() == 1 && lines[0] == "| T7+z V1920x1111 D3/1000");
    // The same target without depth, a depth clear, a new list: each is a possible world / UI boundary and stays.
    s = {Step::Target(1, true), Step::Draw(10), Step::ClearDepth(), Step::Target(1, false), Step::Draw(6), Step::ListStart(), Step::Draw(6)};
    lines = Describe(s);
    assert(lines[0] == "T1+z D1/10 zclear T1 D1/6 | D1/6");
    // Resources: transitions by what they become, copies with both ends, the screen marked.
    Step to = Step::Use(2, 1920, 1111, "rt"); 
    Step copy = Step::Copy(2, 3);
    copy.screenB = true;
    lines = Describe({to, copy, Step::Compute(), Step::Compute(), Step::Indirect(4)});
    assert(lines[0] == "#2(1920x1111)>rt copy#2>#3p C2 I4");
    // Long frames are cut into lines, and at most maxLines of them, saying what is left out.
    std::vector<Step> many;
    for (uint32_t i = 0; i < 1000; i++) { many.push_back(Step::Target(i, false)); many.push_back(Step::Draw(3)); }
    lines = Describe(many, 200, 4);
    assert(lines.size() == 5);
    for (int i = 0; i < 4; i++) assert(lines[i].size() <= 200);
    assert(lines[4].find("more steps") != std::string::npos);
    assert(Describe({}).empty());
    std::cout << "frame_steps OK\n";
}
