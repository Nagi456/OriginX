#pragma once

#include "ClientInstance.h"
#include <cstddef>
#include <string>
#include <vector>

namespace OreUI { class Router; class RouterHistory; class RouterLocation; }

namespace MyClientGame::RouterView {
#define MYCLIENT_ROUTER_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_ROUTER_LAYOUT

// An OreUI::RouterLocation, read by offset (unit 4d-1 of leaving LeviLamina: no SDK header).
struct Location {
    alignas(8) std::byte raw[LocationSize[ClientLayout::VersionIndex]];
};

// OreUI::RouterHistory::mEntries (std::vector<RouterLocation>)
inline const std::vector<Location>& Entries(const OreUI::Router& router)
{
    const auto* bytes = reinterpret_cast<const std::byte*>(&router);
    const auto* history = bytes + HistoryOffset[ClientLayout::VersionIndex];
    return *reinterpret_cast<const std::vector<Location>*>(history + EntriesOffset[ClientLayout::VersionIndex]);
}

inline const std::string& Path(const Location& location)
{
    return *reinterpret_cast<const std::string*>(location.raw + PathOffset[ClientLayout::VersionIndex]);
}
}
