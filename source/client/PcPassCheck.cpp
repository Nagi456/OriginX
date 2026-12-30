// One PC per account (PcPass.h) in the game: the pass the launcher and the HUD keep fresh is checked here too, so the DLL
// does nothing for a HUD without the check. The result goes to the log as a word, never the pass.
#include "PcPassWin.h"
#include "client/Log.h"
#include "client/PcPassCheck.h"
#include "client/ReleaseTag.h"
#include <atomic>
#include <chrono>
#include <thread>
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")

namespace MyClientPcPass {
namespace {
std::atomic<bool> allowed{false};
const char* Word(PcPass::Check c)
{
    using PcPass::Check;
    switch (c) {
    case Check::Ok: return "ok";
    case Check::Missing: return "none";
    case Check::Broken: return "not readable";
    case Check::OtherPc: return "made for another PC";
    case Check::Expired: return "expired";
    case Check::ClockBack: return "clock is behind";
    case Check::Channel: return "not for this kind of version";
    }
    return "?";
}
}
bool Allowed() { return allowed.load(std::memory_order_relaxed); }
void Start()
{
    static std::atomic<bool> started{false};
    if (started.exchange(true)) return;
    std::thread([] {
        int last = -1;
        for (;;) {
            PcPass::Check check = PcPass::Check::Broken;
            try { check = PcPass::CheckSaved(MyClientRelease::Tag()); } catch (...) {}
            allowed.store(check == PcPass::Check::Ok, std::memory_order_relaxed);
            if (static_cast<int>(check) != last) { last = static_cast<int>(check); MyClientLog::Get().info("PC pass: {}", Word(check)); }
            std::this_thread::sleep_for(check == PcPass::Check::Ok ? std::chrono::seconds(60) : std::chrono::seconds(2));
        }
    }).detach();
}
}
