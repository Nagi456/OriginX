#pragma once

#include <algorithm>
#include <cmath>

// The "Windows にインストール" step of a version switch. Windows often reports 0% the whole time and then 99% at the
// very end (author's report 2026-12-09), so while no percent has come in the step says "working" and a light moves
// along the bar instead of a still 0% (option 1 of the author's pick, preview approved 2026-12-09).
namespace InstallBar {

constexpr unsigned long long kLoopMs = 1400;   // one pass of the light across the bar
constexpr double kWidth = 0.3;                 // the light's length, as a part of the bar
constexpr double kEdge = 0.04;                 // it fades out this close to either end of the bar

// step: 0 check, 1 download, 2 install, 3 getting ready. percent: Windows' last percent, <= 0 when none yet.
constexpr bool Working(int step, int percent) { return step == 2 && percent <= 0; }

// How strongly the light covers the point x (0 = left end of the bar, 1 = right end) at time ms: 0 to 1.
inline double GlowAlpha(double x, unsigned long long ms)
{
    const double t = static_cast<double>(ms % kLoopMs) / static_cast<double>(kLoopMs);
    const double left = -kWidth + t * (1.0 + kWidth);   // starts just off the left end, leaves past the right one
    const double inside = (x - left) / kWidth;
    if (inside <= 0.0 || inside >= 1.0) return 0.0;
    const double light = std::sin(inside * 3.14159265358979323846);
    const double edge = std::clamp(std::min(x, 1.0 - x) / kEdge, 0.0, 1.0);
    return std::clamp(light * light * edge, 0.0, 1.0);
}

}   // namespace InstallBar
