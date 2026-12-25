#pragma once

#include "ClientInstance.h"

namespace MyClientGame::SkinView {
inline constexpr unsigned Absent = ~0u;   // the version has no such field
#define MYCLIENT_SKIN_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_SKIN_LAYOUT

// Read-only borrow by offset; game/SkinObjects.h has the skin objects themselves (unit 5b).
template <class T, class Skin>
const T& Read(const Skin& skin, const unsigned (&offsets)[5])
{
    return *reinterpret_cast<const T*>(reinterpret_cast<const std::byte*>(&skin) +
                                      offsets[ClientLayout::VersionIndex]);
}}
