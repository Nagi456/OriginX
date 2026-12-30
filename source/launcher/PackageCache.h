#pragma once
// The version-switch engine's msixvc cache and switch-log reading (design:
// docs/superpowers/specs/2026-11-19-version-switch-engine-design.md). Pure functions only: no file system, so
// tests/launcher_package_cache.cpp runs them on Linux. The launcher does the I/O around them.
#include <algorithm>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace MyClientLauncher {
namespace PackageCache {

// Limits (design §3): at most 6 versions and 20 GB. Was 3: with the four versions the client supports, a switch
// deleted one that was needed again soon, so it was downloaded every time (2026-12-01 author).
constexpr size_t DefaultMaxVersions = 6;
constexpr uint64_t DefaultMaxBytes = 20ull * 1024 * 1024 * 1024;

inline constexpr const char* Prefix = "Microsoft.MinecraftUWP_";
inline constexpr const char* Extension = ".msixvc";
inline constexpr const char* PartialSuffix = ".partial";

// A version id such as 26.45.1: digits and dots only, no leading/trailing/double dot.
inline bool ValidId(const std::string& id)
{
    if (id.empty() || id.size() > 32 || id.front() == '.' || id.back() == '.') return false;
    for (size_t i = 0; i < id.size(); ++i)
    {
        const char c = id[i];
        if (c == '.') { if (id[i + 1] == '.') return false; }
        else if (c < '0' || c > '9') return false;
    }
    return true;
}
inline std::string FileName(const std::string& id) { return std::string(Prefix) + id + Extension; }
inline std::string PartialName(const std::string& id) { return FileName(id) + PartialSuffix; }

// The version id of a finished cache file, or "" for anything else (a .partial, another file).
inline std::string IdOf(const std::string& name)
{
    const std::string prefix = Prefix, extension = Extension;
    if (name.size() <= prefix.size() + extension.size() || name.compare(0, prefix.size(), prefix) != 0 ||
        name.compare(name.size() - extension.size(), extension.size(), extension) != 0)
        return {};
    const std::string id = name.substr(prefix.size(), name.size() - prefix.size() - extension.size());
    return ValidId(id) ? id : std::string{};
}
inline bool IsPartial(const std::string& name)
{
    const std::string suffix = PartialSuffix;
    return name.size() > suffix.size() && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0 &&
           !IdOf(name.substr(0, name.size() - suffix.size())).empty();
}

struct Entry { std::string id; uint64_t bytes = 0; int64_t lastUsed = 0; };   // lastUsed: any increasing clock

// Which cached versions to delete so that at most maxVersions files and maxBytes remain, least recently used
// first. Versions in `keep` (the one being installed, the one running) are never chosen, even when that leaves the
// cache over the limit.
inline std::vector<std::string> ToEvict(std::vector<Entry> entries, const std::set<std::string>& keep,
                                        size_t maxVersions = DefaultMaxVersions, uint64_t maxBytes = DefaultMaxBytes)
{
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        return a.lastUsed != b.lastUsed ? a.lastUsed < b.lastUsed : a.id < b.id;
    });
    size_t count = entries.size();
    uint64_t total = 0;
    for (const auto& e : entries) total += e.bytes;
    std::vector<std::string> evict;
    for (const auto& e : entries)
    {
        if (count <= maxVersions && total <= maxBytes) break;
        if (keep.count(e.id)) continue;
        evict.push_back(e.id);
        --count;
        total -= e.bytes;
    }
    return evict;
}

// Install failures that mean the package file itself is bad (worth deleting it and downloading once more):
// Windows could not open or read it, or its signature does not match its content. Registration errors are
// kept apart (2026-11-20 report #9/#10): they say nothing about the file, so a good cached file is not thrown
// away for them. 0x80073CF6 is ERROR_INSTALL_REGISTRATION_FAILURE, "The package can't be registered"
// (learn.microsoft.com/windows/win32/appxpkg/troubleshooting): a registration error, not a damaged file.
//   0x80073CF0 ERROR_INSTALL_OPEN_PACKAGE_FAILED   the package couldn't be opened
//   0x8007000D ERROR_INVALID_DATA                  0x80070570 ERROR_FILE_CORRUPT
//   0x80080204 APPX_E_INVALID_MANIFEST             0x800B0100 TRUST_E_NOSIGNATURE
//   0x80096010 TRUST_E_BAD_DIGEST (content does not match its signature)
inline bool PackageFileDamaged(const std::string& log)
{
    static const char* codes[] = {"0x80073CF0", "0x8007000D", "0x80070570", "0x80080204", "0x800B0100", "0x80096010"};
    std::string upper = log;
    for (auto& c : upper) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    for (const char* code : codes)
    {
        std::string wanted = code;
        for (auto& c : wanted) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        if (upper.find(wanted) != std::string::npos) return true;
    }
    return false;
}

} // namespace PackageCache

} // namespace MyClientLauncher
