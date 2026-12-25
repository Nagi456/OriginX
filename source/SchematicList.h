#pragma once
// Schematic: the files to choose from (%LOCALAPPDATA%\MyClient\schematics and the folders in it) and small helpers of its
// page. Nothing of Windows: tests/schematic.cpp.
#include "SchematicPlaces.h"
#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace MyClientSchematic {
struct Listed {
    std::wstring file, name;   // on disk, and as shown (without the ending)
    bool folder = false;
    std::filesystem::file_time_type changed{};
};

inline std::wstring Folded(std::wstring text)
{
    for (wchar_t& c : text) c = static_cast<wchar_t>(std::towlower(static_cast<wint_t>(c)));
    return text;
}

// The folders, then the .mcstructure files, each by name. A folder that cannot be read is empty.
inline std::vector<Listed> ListFolder(const std::filesystem::path& folder, std::size_t most = 2000)
{
    std::vector<Listed> out;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(folder, std::filesystem::directory_options::skip_permission_denied, ec), end;
         !ec && it != end && out.size() < most; it.increment(ec)) {
        std::error_code one;
        Listed e;
        e.file = it->path().filename().wstring();
        e.folder = it->is_directory(one);
        if (e.folder) e.name = e.file;
        else if (Folded(it->path().extension().wstring()) == L".mcstructure") e.name = it->path().stem().wstring();
        else continue;
        e.changed = it->last_write_time(one);
        out.push_back(std::move(e));
    }
    std::sort(out.begin(), out.end(), [](const Listed& a, const Listed& b) {
        if (a.folder != b.folder) return a.folder;
        const std::wstring x = Folded(a.name), y = Folded(b.name);
        return x != y ? x < y : a.file < b.file;
    });
    return out;
}

// The entries whose name has `typed` in it (either case).
inline std::vector<Listed> Matching(const std::vector<Listed>& all, const std::wstring& typed)
{
    std::wstring want = Folded(typed);
    while (!want.empty() && std::iswspace(static_cast<wint_t>(want.back()))) want.pop_back();
    while (!want.empty() && std::iswspace(static_cast<wint_t>(want.front()))) want.erase(want.begin());
    if (want.empty()) return all;
    std::vector<Listed> out;
    for (const Listed& e : all) if (Folded(e.name).find(want) != std::wstring::npos) out.push_back(e);
    return out;
}

// A file by its way from the schematics folder, "farms/iron/one.mcstructure": what its place is kept under.
inline std::wstring Join(const std::vector<std::wstring>& folders, const std::wstring& file)
{
    std::wstring out;
    for (const std::wstring& f : folders) out += f + L"/";
    return out + file;
}
inline std::vector<std::wstring> FolderOf(const std::wstring& key)
{
    std::vector<std::wstring> out;
    std::size_t at = 0;
    for (std::size_t cut; (cut = key.find(L'/', at)) != std::wstring::npos; at = cut + 1) out.push_back(key.substr(at, cut - at));
    return out;
}
inline std::wstring LeafOf(const std::wstring& key)
{
    const std::size_t cut = key.rfind(L'/');
    return cut == std::wstring::npos ? key : key.substr(cut + 1);
}
// Is it a way that stays in the folder? (The kept file can be edited by hand.)
inline bool Inside(const std::wstring& key)
{
    if (key.empty() || key.find(L':') != std::wstring::npos || key.find(L'\\') != std::wstring::npos) return false;
    for (const std::wstring& part : FolderOf(key + L"/")) if (part.empty() || part == L"." || part == L"..") return false;
    return true;
}

inline std::wstring Commas(std::uint64_t n)
{
    std::wstring out = std::to_wstring(n);
    for (std::size_t at = out.size(); at > 3;) out.insert(at -= 3, L",");
    return out;
}

// The number of the next Load (the DLL reads the file when it changes): from the clock, so that a client started again
// does not begin with the number the game already has.
inline std::uint32_t NextLoad(std::uint32_t last, std::uint64_t tickMs)
{
    std::uint32_t next = static_cast<std::uint32_t>(tickMs / 10);
    while (next == 0 || next == last) ++next;
    return next;
}

// Blocks between the player's feet and a schematic's box (0 = inside), along the longest side.
inline int BlocksAway(const Place& at, int sx, int sy, int sz, int x, int y, int z)
{
    const auto side = [](int from, int size, int p) { return p < from ? from - p : p >= from + size ? p - (from + size - 1) : 0; };
    return std::max({side(at.x, std::max(1, sx), x), side(at.y, std::max(1, sy), y), side(at.z, std::max(1, sz), z)});
}
}  // namespace MyClientSchematic
