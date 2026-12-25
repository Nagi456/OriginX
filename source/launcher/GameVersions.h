#pragma once
#include "../Lang.h"
#include "Install.h"
#include <map>

namespace MyClientLauncher {
// Released Minecraft versions (version numbers and Microsoft download links). The list is the one LeviLauncher
// reads (LiteLDev/minecraft-windows-gdk-version-db historical_versions.json), copied unchanged by the author with
// tools/make_versions_list.py and signed (versions/stable, design 2026-11-20 §6-1): the launcher reads only our copy.
inline constexpr const char* VersionDbUrl = "https://originx.originx-client.workers.dev/dl/stable/versions.json";

// Negative when a is older than b.
inline int CompareVersionIds(const std::string& a, const std::string& b)
{
    size_t i = 0, j = 0;
    while (i < a.size() || j < b.size())
    {
        unsigned long x = 0, y = 0;
        for (; i < a.size() && a[i] != '.'; ++i) x = x * 10 + static_cast<unsigned long>(a[i] - '0');
        for (; j < b.size() && b[j] != '.'; ++j) y = y * 10 + static_cast<unsigned long>(b[j] - '0');
        if (x != y) return x < y ? -1 : 1;
        ++i;
        ++j;
    }
    return 0;
}

// Release versions in the database, newest first, each once.
inline std::vector<std::string> ParseVersionDb(const Json& db)
{
    if (!db.is_object() || !db.contains("releaseVersions") || !db.at("releaseVersions").is_array())
        throw std::runtime_error(Lang::T("公開版の一覧の形式が不正です。", "The published version list has an invalid format."));
    std::vector<std::string> ids;
    for (const auto& item : db.at("releaseVersions"))
    {
        if (!item.is_object() || !item.contains("version") || !item.at("version").is_string()) continue;
        const auto id = VersionId(item.at("version").get<std::string>());
        if (!id.empty() && std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end(), [](const std::string& a, const std::string& b) { return CompareVersionIds(a, b) > 0; });
    return ids;
}

// A Minecraft package on Microsoft's Xbox CDN (the links in the database point there). Windows checks
// the package's Store signature when it installs it, so the plain-HTTP mirrors in the list are kept too.
inline bool GamePackageUrl(const std::string& url)
{
    const auto text = Lower(url);
    size_t start = 0;
    if (text.rfind("https://", 0) == 0) start = 8;
    else if (text.rfind("http://", 0) == 0) start = 7;
    else return false;
    const auto slash = text.find('/', start);
    if (slash == std::string::npos || text.find_first_of("?#@\\ ") != std::string::npos || text.find("..") != std::string::npos) return false;
    const auto host = text.substr(start, slash - start);
    if (host.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-") != std::string::npos) return false;
    const auto endsWith = [](const std::string& value, const std::string& tail) {
        return value.size() > tail.size() && value.compare(value.size() - tail.size(), tail.size(), tail) == 0;
    };
    if (!endsWith(host, ".xboxlive.com") && !endsWith(host, ".xboxlive.cn")) return false;
    const auto file = text.substr(text.rfind('/') + 1);
    return file.rfind("microsoft.minecraftuwp_", 0) == 0 && endsWith(file, ".msixvc");
}

// Download links of every released version (the database's "urls"), only the ones on the Xbox CDN.
inline std::map<std::string, std::vector<std::string>> ParseVersionLinks(const Json& db)
{
    std::map<std::string, std::vector<std::string>> links;
    if (!db.is_object() || !db.contains("releaseVersions") || !db.at("releaseVersions").is_array()) return links;
    for (const auto& item : db.at("releaseVersions"))
    {
        if (!item.is_object() || !item.contains("version") || !item.at("version").is_string() ||
            !item.contains("urls") || !item.at("urls").is_array()) continue;
        const auto id = VersionId(item.at("version").get<std::string>());
        if (id.empty() || links.count(id)) continue;
        std::vector<std::string> urls;
        for (const auto& url : item.at("urls"))
            if (url.is_string() && GamePackageUrl(url.get<std::string>())) urls.push_back(url.get<std::string>());
        if (!urls.empty()) links[id] = urls;
    }
    return links;
}

// The order to try the links in: the .com hosts before the .cn ones, each over HTTPS first.
inline std::vector<std::string> PackageDownloadOrder(const std::vector<std::string>& urls)
{
    std::vector<std::string> sorted = urls;
    std::stable_sort(sorted.begin(), sorted.end(), [](const std::string& a, const std::string& b) {
        return (Lower(a).find(".xboxlive.cn/") == std::string::npos) > (Lower(b).find(".xboxlive.cn/") == std::string::npos);
    });
    std::vector<std::string> order;
    for (const auto& url : sorted)
    {
        const auto secure = Lower(url).rfind("http://", 0) == 0 ? "https://" + url.substr(7) : url;
        for (const auto& candidate : {secure, url})
            if (std::find(order.begin(), order.end(), candidate) == order.end()) order.push_back(candidate);
    }
    return order;
}

// Version id of the Release game in a folder, empty when it has none (Preview, broken, missing).
inline std::string InstalledVersion(const fs::path& directory)
{
    try
    {
        const auto identity = ReadGameIdentity(directory);
        return ReleaseGameName(identity.name) && identity.listsExecutable ? VersionId(identity.version) : std::string{};
    }
    catch (const std::exception&) { return {}; }
}

// Where LeviLauncher puts the versions it installs: its "base_root" setting when set, and the
// default %APPDATA%\levilauncher.exe\versions.
inline std::vector<fs::path> LeviLauncherVersionRoots(const fs::path& appData)
{
    const auto home = appData / "levilauncher.exe";
    std::vector<fs::path> roots;
    try
    {
        const auto config = ReadJson(home / "config.json");
        const auto base = config.value("base_root", std::string{});
        if (!base.empty()) roots.push_back(fs::u8path(base) / "versions");
    }
    catch (const std::exception&) { /* No LeviLauncher, or an unreadable config. */ }
    roots.push_back(home / "versions");
    return roots;
}

struct CatalogEntry { std::string id; bool available = false; };

struct VersionRow {
    std::string id;
    bool published = false;   // in the public list of released versions
    bool inCatalog = false;   // MyClient lists it
    bool supported = false;   // MyClient has a DLL for it
    bool installed = false;   // found on this PC
    bool downloadable = false;   // the database has a link to Microsoft's package
    size_t catalogIndex = 0;
};

inline bool ClientVersionVisible(const std::string& id)
{
    return id.rfind("26.", 0) == 0 && CompareVersionIds(id, "26.45.0") >= 0;
}

inline bool ClientVersionSelectable(const std::string& id, bool supported)
{
    return supported && ClientVersionVisible(id);
}

inline std::vector<VersionRow> ClientVersionRows(std::vector<VersionRow> rows)
{
    rows.erase(std::remove_if(rows.begin(), rows.end(), [](const VersionRow& row) {
        return !ClientVersionVisible(row.id);
    }), rows.end());
    return rows;
}

// Canonical 26.x ids belong to the displayed 1.26 family; older ids already start with 1.
inline std::string VersionFamily(const std::string& id)
{
    const auto dot = id.find('.');
    if (dot == std::string::npos) return id;
    if (id.substr(0, dot) != "1") return "1." + id.substr(0, dot);
    return id.substr(0, id.find('.', dot + 1));
}

struct VersionFamilyRows { std::string label; std::vector<VersionRow> rows; };
inline std::vector<VersionFamilyRows> GroupVersionRows(const std::vector<VersionRow>& rows)
{
    std::vector<VersionFamilyRows> groups;
    for (const auto& row : rows)
    {
        const auto label = VersionFamily(row.id);
        auto group = std::find_if(groups.begin(), groups.end(), [&](const VersionFamilyRows& g) { return g.label == label; });
        if (group == groups.end()) groups.push_back({label, {row}});
        else group->rows.push_back(row);
    }
    return groups;
}

// Every version from the three sources once, newest first.
inline std::vector<VersionRow> VersionRows(const std::vector<std::string>& published, const std::vector<CatalogEntry>& catalog,
                                           const std::vector<std::string>& installed,
                                           const std::vector<std::string>& downloadable = {})
{
    std::map<std::string, VersionRow> rows;
    const auto row = [&rows](const std::string& id) -> VersionRow& { auto& r = rows[id]; r.id = id; return r; };
    for (const auto& id : published) row(id).published = true;
    for (size_t i = 0; i < catalog.size(); ++i)
    {
        auto& r = row(catalog[i].id);
        r.inCatalog = true;
        r.supported = catalog[i].available;
        r.catalogIndex = i;
    }
    for (const auto& id : installed) row(id).installed = true;
    for (const auto& id : downloadable) if (rows.count(id)) rows[id].downloadable = true;
    std::vector<VersionRow> result;
    for (auto& [id, r] : rows) result.push_back(r);
    std::sort(result.begin(), result.end(), [](const VersionRow& a, const VersionRow& b) { return CompareVersionIds(a.id, b.id) > 0; });
    return result;
}

// The Xbox CDN slows each connection down (2026-11-22: 10.6 MB/s on one connection, about 100 MB/s on eight), so a
// game package is fetched in pieces over several connections at once (DownloadGamePackage).
namespace PackageDownload {
inline constexpr unsigned Connections = 8;
inline constexpr unsigned long long PieceBytes = 32ull << 20;
inline constexpr unsigned Attempts = 4;   // per piece: a cut connection fetches only that piece again
struct Piece { unsigned long long first, last; };   // byte range, both ends included

// Consecutive pieces covering [0, total). The connections take them in order, so the file grows from the front.
inline std::vector<Piece> Plan(unsigned long long total, unsigned long long pieceBytes = PieceBytes)
{
    std::vector<Piece> pieces;
    if (!pieceBytes) return pieces;
    for (unsigned long long first = 0; first < total; first += pieceBytes)
        pieces.push_back({first, std::min(total, first + pieceBytes) - 1});
    return pieces;
}

// The server's "Accept-Ranges" says it can answer a byte range.
inline bool RangesAccepted(std::string text)
{
    text = Lower(text);
    return text.find("bytes") != std::string::npos;
}

// The answer's "Content-Range" ("bytes 0-1023/2048") is exactly the piece asked for, of a file of `total` bytes.
inline bool ContentRangeIs(const std::string& text, const Piece& piece, unsigned long long total)
{
    const std::string expected = "bytes " + std::to_string(piece.first) + "-" + std::to_string(piece.last) + "/" + std::to_string(total);
    return Lower(text) == expected;
}
} // namespace PackageDownload
} // namespace MyClientLauncher
