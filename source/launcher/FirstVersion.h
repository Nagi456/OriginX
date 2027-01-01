// The version a launcher opened for the first time starts with (author, 2027-01-01). Until the player picks one
// themselves: the version Windows starts, else the newest one on this PC. Only versions OriginX supports.
#pragma once
#include "GameVersions.h"
#include <algorithm>
#include <string>
#include <vector>

namespace MyClientLauncher {
// Empty: nothing to go by (the list or Windows' answer is not here yet); the caller keeps what it has.
inline std::string FirstVersion(const std::vector<std::string>& supported, const std::string& normal, const std::vector<std::string>& installed)
{
    const auto has = [&](const std::string& id) { return !id.empty() && std::find(supported.begin(), supported.end(), id) != supported.end(); };
    if (has(normal)) return normal;
    std::string best;
    for (const auto& id : installed)
        if (has(id) && (best.empty() || CompareVersionIds(id, best) > 0)) best = id;
    return best;
}
}
