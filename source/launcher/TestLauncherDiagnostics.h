#pragma once
#include <cstdint>
#include <optional>
#include <string>

namespace MyClientTestLauncher {
struct Check {
    uint64_t current;
    bool hasExe, signaturesStopped, testChannel, hasStatus;
    std::optional<uint64_t> offered;
    bool downloading, waiting;
    uint64_t skipped;
};
inline std::string SkipReason(const Check& check)
{
    if (!check.current) return "build unknown";
    if (!check.hasExe) return "exe path unknown";
    if (check.signaturesStopped) return "signatures stopped";
    if (!check.testChannel) return "channel is not test";
    if (!check.hasStatus) return "no account status";
    if (!check.offered) return "status has no test launcher";
    if (check.downloading) return "download already running";
    if (check.waiting) return "update already waiting";
    if (*check.offered <= check.current)
        return "not newer (current " + std::to_string(check.current) + " offered " + std::to_string(*check.offered) + ")";
    if (*check.offered == check.skipped) return "skipped build " + std::to_string(check.skipped);
    return {};
}
}
