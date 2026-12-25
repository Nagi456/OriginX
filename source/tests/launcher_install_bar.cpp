// The "Windows にインストール" step while Windows still says 0% (author's report 2026-12-09: it sat at 0% and then
// jumped to 99%): the launcher shows "working" and a light moving along the bar instead of a still 0%.
#include "launcher/InstallBar.h"

#include <cassert>

int main()
{
    // Only the install step, and only while no percent has come in.
    assert(InstallBar::Working(2, 0));
    assert(InstallBar::Working(2, -1));
    assert(!InstallBar::Working(2, 1));
    assert(!InstallBar::Working(2, 99));
    assert(!InstallBar::Working(1, 0));   // the download has its own byte count
    assert(!InstallBar::Working(3, 0));

    // The light crosses the bar once per loop, left to right, and fades out at both ends of the bar.
    const unsigned long long half = InstallBar::kLoopMs / 2;
    assert(InstallBar::GlowAlpha(0.5, half) > 0.9);
    assert(InstallBar::GlowAlpha(0.1, half) == 0.0);
    assert(InstallBar::GlowAlpha(0.9, half) == 0.0);
    assert(InstallBar::GlowAlpha(0.0, 0) == 0.0);
    assert(InstallBar::GlowAlpha(1.0, InstallBar::kLoopMs - 1) == 0.0);
    assert(InstallBar::GlowAlpha(0.3, InstallBar::kLoopMs / 3) > InstallBar::GlowAlpha(0.7, InstallBar::kLoopMs / 3));
    assert(InstallBar::GlowAlpha(0.7, 2 * InstallBar::kLoopMs / 3) > InstallBar::GlowAlpha(0.3, 2 * InstallBar::kLoopMs / 3));
    // the next loop starts over
    assert(InstallBar::GlowAlpha(0.5, half + InstallBar::kLoopMs) == InstallBar::GlowAlpha(0.5, half));
    for (int i = 0; i <= 100; i++)
        for (unsigned long long ms = 0; ms < InstallBar::kLoopMs; ms += 70)
        {
            const double a = InstallBar::GlowAlpha(i / 100.0, ms);
            assert(a >= 0.0 && a <= 1.0);
        }
}
