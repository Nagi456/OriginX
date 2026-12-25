#include "launcher/TestLauncherDiagnostics.h"
#include <cassert>

int main() {
    using namespace MyClientTestLauncher;
    Check check{45, true, false, true, true, 46, false, false, 0};
    assert(SkipReason(check).empty());
    for (auto [field, reason] : {
             std::pair{&Check::hasExe, "exe path unknown"},
             std::pair{&Check::testChannel, "channel is not test"},
             std::pair{&Check::hasStatus, "no account status"}}) {
        check.*field = false;
        assert(SkipReason(check) == reason);
        check.*field = true;
    }
    check.current = 0;
    assert(SkipReason(check) == "build unknown");
    check.current = 45;
    check.signaturesStopped = true;
    assert(SkipReason(check) == "signatures stopped");
    check.signaturesStopped = false;
    check.offered.reset();
    assert(SkipReason(check) == "status has no test launcher");
    check.offered = 46;
    check.downloading = true;
    assert(SkipReason(check) == "download already running");
    check.downloading = false;
    check.waiting = true;
    assert(SkipReason(check) == "update already waiting");
    check.waiting = false;
    check.offered = 45;
    assert(SkipReason(check) == "not newer (current 45 offered 45)");
    check.offered = check.skipped = 46;
    assert(SkipReason(check) == "skipped build 46");
}
