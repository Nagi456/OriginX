#include "RepositoryVirtualPolicy.h"
#include <cassert>

using namespace RepositoryVirtualPolicy;
static_assert(Checked("1.26.51") && Checked("1.26.45"));
// 26.60 / 26.62: slot 5 checked in the games (2026-11-29).
static_assert(Checked("1.26.60") && Checked("1.26.62"));
static_assert(!Checked("1.26.70") && !Checked(""));
static_assert(!ProfileApplied(std::nullopt, true));
static_assert(!ProfileApplied(std::nullopt, false));
static_assert(ProfileApplied(true, true));
static_assert(!ProfileApplied(false, true));
static_assert(!ProfileApplied(true, false));
int main() {
    assert(std::string_view(StackLabel(std::nullopt)) == "unknown");
    assert(std::string_view(StackLabel(true)) == "true");
    assert(std::string_view(StackLabel(false)) == "false");
}
