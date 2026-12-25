#include "../ReplayNetwork.h"
#include <cassert>
#include <utility>
using MyClientReplayNetwork::Lease;
namespace { int calls = 0; void Cleanup() { ++calls; } }
int main() {
    { Lease unused; unused.Reset(); }
    // The same ownership path is used when socket creation or bind fails after startup.
    { Lease acquired(&Cleanup); }
    assert(calls == 1);
    { Lease acquired(&Cleanup); Lease active(std::move(acquired)); acquired.Reset(); assert(calls == 1); active.Reset(); active.Reset(); }
    assert(calls == 2);
}
