#pragma once
#include <optional>
#include <string_view>

namespace RepositoryVirtualPolicy {
// Versions whose ResourcePackRepository virtual numbers were checked in the game itself. 26.60 / 26.62 were left out
// after the 2026-11-24 crashes, whose real cause was the allocator (#288, MallocRedirect.dll). 2026-11-29: 26.62.1's
// table (rva 0xF0FA550 from the author's log; slots 36/37 as logged) has getResourcePacksByUUID at slot 5 (it compares
// the 16-byte UUID and fills the vector), and 26.60.5's table has the same function at the same slot.
constexpr bool Checked(std::string_view version) {
    return version == "1.26.51" || version == "1.26.45" || version == "1.26.60" || version == "1.26.62";
}
// Unknown (a version whose pack stack cannot be read) counts as not applied: the pack file on disk
// alone said "hidden" there, and Java chat was drawn over a vanilla chat that was still showing (author 2026-11-28,
// 26.62.1). Design: docs/superpowers/specs/2026-11-26-outline-javachat-2660-design.md section 2-1.
constexpr bool ProfileApplied(std::optional<bool> nativeStack, bool diskProfile) {
    return nativeStack.value_or(false) && diskProfile;
}
constexpr const char* StackLabel(std::optional<bool> nativeStack) {
    return !nativeStack ? "unknown" : *nativeStack ? "true" : "false";
}
}
