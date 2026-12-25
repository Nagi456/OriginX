// While a toast bar moves with the menu open, each overlay paint is counted by kind and one line is written when
// the bar is gone (2026-12-09: the author still saw the bar stutter on the Modules page with test222).
#include "ToastPaintStats.h"

#include <cassert>
#include <string>

using ToastPaintStats::Kind;

int main()
{
    ToastPaintStats::Stats stats;
    // nothing watched: no line
    assert(stats.Note(false, Kind::FullOther, 0, 5, "").empty());

    assert(stats.Note(true, Kind::FullAsked, 100, 170, "").empty());     // the click that switched the module
    assert(stats.Note(true, Kind::ToastOnly, 186, 190, "").empty());
    assert(stats.Note(true, Kind::ToastOnly, 206, 212, "").empty());
    assert(stats.Note(true, Kind::FullRefused, 300, 370, "inGame=0").empty());
    assert(stats.Note(true, Kind::FullRefused, 386, 450, "inGame=0 shown=0").empty());
    assert(stats.Note(true, Kind::FullOther, 466, 530, "").empty());

    // the first paint after the bar is gone writes the line once
    const std::string line = stats.Note(false, Kind::FullOther, 2200, 2210, "");
    assert(!line.empty());
    assert(line.find("toast-only 2 (avg 5.0, max 6.0 ms)") != std::string::npos);
    assert(line.find("full asked 1 (avg 70.0, max 70.0 ms)") != std::string::npos);
    assert(line.find("full refused 2 (avg 67.0, max 70.0 ms; first: inGame=0)") != std::string::npos);
    assert(line.find("full other 1 (avg 64.0, max 64.0 ms)") != std::string::npos);
    assert(line.find("longest gap 88.0 ms") != std::string::npos);   // 300 - 212
    assert(line.find("over 430 ms") != std::string::npos);           // 100 .. 530
    assert(stats.Note(false, Kind::FullOther, 2300, 2310, "").empty());

    // a new stretch starts from zero
    assert(stats.Note(true, Kind::ToastOnly, 3000, 3003, "").empty());
    const std::string next = stats.Note(false, Kind::FullOther, 5000, 5005, "");
    assert(next.find("toast-only 1 (avg 3.0, max 3.0 ms)") != std::string::npos);
    assert(next.find("full refused 0") != std::string::npos);
    assert(next.find("longest gap 0.0 ms") != std::string::npos);
}
