// The version a launcher opened for the first time starts with (author, 2027-01-01: a fresh download stood on
// "26.51.1 was not found" while the PC had 26.71.1).
#undef NDEBUG
#include "../launcher/FirstVersion.h"
#include <cassert>
#include <cstdio>
int main()
{
    using MyClientLauncher::FirstVersion;
    using Ids = std::vector<std::string>;
    const Ids list{"26.51.1", "26.60.5", "26.45.1", "26.62.1", "26.70.3", "26.71.1"};
    // what Windows starts wins, even when other versions are there too
    assert(FirstVersion(list, "26.71.1", {}) == "26.71.1");
    assert(FirstVersion(list, "26.60.5", {"26.51.1", "26.71.1"}) == "26.60.5");
    // not known yet, or a version without support: the newest supported one on this PC
    assert(FirstVersion(list, "", {"26.51.1", "26.70.3", "26.62.1"}) == "26.70.3");
    assert(FirstVersion(list, "26.80.1", {"26.45.1", "26.80.1"}) == "26.45.1");
    assert(FirstVersion({"1.9.1", "1.10.1"}, "", {"1.9.1", "1.10.1"}) == "1.10.1");   // numbers, not letters
    // nothing to go by: no answer, the caller keeps what it has
    assert(FirstVersion(list, "", {}).empty());
    assert(FirstVersion({}, "26.71.1", {"26.71.1"}).empty());   // the list has not arrived
    assert(FirstVersion(list, "26.80.1", {"26.80.1"}).empty());
    std::puts("ok launcher_first_version");
}
