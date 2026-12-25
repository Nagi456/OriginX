#include "../ScopedLifetime.h"
#include "../client/CrashAccess.h"
#include <cassert>
#include <memory>
#include <stdexcept>
#include <string>
struct Interface { int* released; void Release() { ++*released; } };
int main() {
    auto original = std::make_shared<int>(7), blank = std::make_shared<int>(0);
    auto skin = original;
    try { MyClientLifetime::RestoreValue guard(skin); skin = blank; throw std::runtime_error("packet preparation"); }
    catch (const std::runtime_error&) {}
    assert(skin == original);
    { MyClientLifetime::RestoreValue guard(skin); skin = blank; }
    assert(skin == original);
    int releases = 0; Interface a{&releases}, b{&releases};
    try {
        MyClientLifetime::ReleasePtr<Interface> first, second;
        *first.Put() = &a; *second.Put() = &b;
        throw std::bad_alloc();
    } catch (const std::bad_alloc&) {}
    assert(releases == 2);
    assert(std::string(MyClientCrash::AccessMode(0)) == "read");
    assert(std::string(MyClientCrash::AccessMode(1)) == "write");
    assert(std::string(MyClientCrash::AccessMode(8)) == "execute");
    assert(std::string(MyClientCrash::AccessMode(9)) == "unknown");
}
