#pragma once
#include "VtableProbe.h"

#include <cstddef>
#include <string_view>
#include <type_traits>
#include <utility>

namespace MyClientGame {
namespace ClientLayout {
inline constexpr auto Version = std::string_view(MYCLIENT_GAME_VERSION);
static_assert(Version == "1.26.45" || Version == "1.26.51" ||
              Version == "1.26.60" || Version == "1.26.62" || Version == "1.26.70" ||
              Version == "1.26.71");
// The column of Layouts.inc this build reads. 1.26.70 (2026-12-09) has a column of its own but no LeviLamina headers:
// its values were matched by hand against 26.62's code (docs/version-update.md), and HeaderIndex is the column whose
// headers the build's layout checks compare with (tests/layout_check*.h, tools/build_client.py LAYOUT_COLUMN_OF).
// 1.26.71 (2026-12-18) reads the 1.26.70 column: every vtable OriginX uses and the field reads of every hooked function
// were compared with 26.70.3 and are the same (docs/version-update.md, 対応履歴).
inline constexpr std::size_t VersionIndex =
    Version == "1.26.45" ? 0 : Version == "1.26.51" ? 1 : Version == "1.26.60" ? 2 : Version == "1.26.62" ? 3 : 4;
inline constexpr std::size_t HeaderIndex = VersionIndex == 4 ? 3 : VersionIndex;

inline constexpr unsigned Absent = ~0u;   // the version has no such slot (Call is never reached for it)
#define MYCLIENT_CLIENT_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_CLIENT_LAYOUT

template <class R, class... Args, class Self>
R Call(Self& self, const unsigned (&slots)[5], std::type_identity_t<Args>... args)
{
    void* const* table = *reinterpret_cast<void* const* const*>(&self);
    void* entry = SlotEntry(const_cast<void* const*>(table), slots[VersionIndex]);
    if constexpr (std::is_class_v<R>) {
        // MSVC x64 member ABI: the result buffer follows this for these nontrivial returns.
        using Fn = R* (*)(Self*, R*, Args...);
        alignas(R) unsigned char buffer[sizeof(R)];
        R* made = reinterpret_cast<Fn>(entry)(&self, reinterpret_cast<R*>(buffer), std::forward<Args>(args)...);
        R result(std::move(*made));
        made->~R();
        return result;
    } else {
        return reinterpret_cast<R (*)(Self*, Args...)>(entry)(&self, std::forward<Args>(args)...);
    }
}
}
}
