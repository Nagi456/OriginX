#include "launcher/GameVersions.h"
#include <cassert>
#include <cstdlib>
#include <iostream>

using namespace MyClientLauncher;

namespace {
void Write(const fs::path& path, const std::string& content)
{
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    output << content;
    assert(output.good());
}

std::string Config(const std::string& name, const std::string& version)
{
    return "<Game><Identity Name=\"" + name + "\" Version=\"" + version +
           "\"/><ExecutableList><Executable Name=\"Minecraft.Windows.exe\"/></ExecutableList></Game>";
}
}

int main()
{
    assert(VersionForMessage("1.26.6501.0") == "26.65.1");
    assert(VersionForMessage("unknown") == "unknown");
    // Version spellings: MicrosoftGame.config packs patch and build, the database pads the build.
    assert(VersionId("1.26.5101.0") == "26.51.1");
    assert(VersionId("1.26.51.01") == "26.51.1");
    assert(VersionId("Release 1.26.60.05") == "26.60.5");
    assert(VersionId("26.51.1.0") == "26.51.1");
    assert(VersionId("1.21.12004.0") == "1.21.120.4");
    assert(VersionId("Release 1.21.120.04") == "1.21.120.4");
    assert(VersionId("1.26.10004.0") == "26.100.4");
    assert(VersionId("") == "" && VersionId("Release") == "" && VersionId("1.26") == "" && VersionId("1.x.3.4") == "");

    assert(CompareVersionIds("26.60.5", "26.51.1") > 0);
    assert(CompareVersionIds("26.51.1", "26.51.1") == 0);
    assert(CompareVersionIds("1.21.132.1", "26.10.4") < 0);
    assert(CompareVersionIds("26.100.1", "26.60.5") > 0);

    // Database: release channel only, newest first, one entry per version.
    const Json db = Json::parse(R"({"file_version":1,
        "releaseVersions":[{"version":"Release 1.26.51.01"},{"version":"Release 1.26.60.05"},{"version":"Release 1.26.51.01"},
                           {"version":"junk"},{"urls":[]},{"version":"Release 1.21.132.01"}],
        "previewVersions":[{"version":"Preview 1.26.70.20"}]})");
    const auto published = ParseVersionDb(db);
    assert((published == std::vector<std::string>{"26.60.5", "26.51.1", "1.21.132.1"}));
    bool threw = false;
    try { ParseVersionDb(Json::parse(R"({"file_version":1})")); } catch (const std::exception&) { threw = true; }
    assert(threw);

    // Installed versions are read from MicrosoftGame.config; Preview and broken folders are skipped.
    const fs::path root = fs::temp_directory_path() / "myclient-versions-test";
    fs::remove_all(root);
    Write(root / "a" / "MicrosoftGame.config", Config("Microsoft.MinecraftUWP", "1.26.5101.0"));
    Write(root / "b" / "MicrosoftGame.config", Config("Microsoft.MinecraftWindowsBeta", "1.26.7020.0"));
    Write(root / "c" / "MicrosoftGame.config", "<Game>");
    assert(InstalledVersion(root / "a") == "26.51.1");
    assert(InstalledVersion(root / "b").empty());
    assert(InstalledVersion(root / "c").empty());
    assert(InstalledVersion(root / "missing").empty());

    // LeviLauncher keeps its versions under %APPDATA%\levilauncher.exe, or under base_root from its config.
    const fs::path appData = root / "appdata";
    assert(LeviLauncherVersionRoots(appData) == std::vector<fs::path>{appData / "levilauncher.exe" / "versions"});
    Write(appData / "levilauncher.exe" / "config.json", R"({"base_root":"D:\\Levi"})");
    const auto roots = LeviLauncherVersionRoots(appData);
    assert(roots.size() == 2 && roots[0] == fs::path("D:\\Levi") / "versions" && roots[1] == appData / "levilauncher.exe" / "versions");
    Write(appData / "levilauncher.exe" / "config.json", "not json");
    assert(LeviLauncherVersionRoots(appData).size() == 1);

    // Rows: every known version once, newest first, with what MyClient and this PC have.
    const auto rows = VersionRows(published, {{"26.51.1", true}, {"26.52.3", false}}, {"26.51.1", "26.40.5"});
    assert(rows.size() == 5);
    assert(rows[0].id == "26.60.5" && rows[0].published && !rows[0].inCatalog && !rows[0].installed);
    assert(rows[1].id == "26.52.3" && !rows[1].published && rows[1].inCatalog && !rows[1].supported && rows[1].catalogIndex == 1);
    assert(rows[2].id == "26.51.1" && rows[2].published && rows[2].supported && rows[2].installed && rows[2].catalogIndex == 0);
    assert(rows[3].id == "26.40.5" && !rows[3].published && rows[3].installed && !rows[3].inCatalog);
    assert(rows[4].id == "1.21.132.1");

    // All patches remain reachable within their family, including more than the old 12-row cap.
    assert(VersionFamily("26.51.1") == "1.26");
    assert(VersionFamily("1.21.132.1") == "1.21");
    assert(VersionFamily("1.20.81.1") == "1.20");
    std::vector<std::string> many;
    for (int patch = 1; patch <= 20; ++patch) many.push_back("26." + std::to_string(patch) + ".1");
    many.push_back("1.21.132.1");
    many.push_back("1.20.81.1");
    const auto families = GroupVersionRows(VersionRows(many, {}, {}));
    assert(families.size() == 3 && families[0].label == "1.26" && families[0].rows.size() == 20);
    assert(families[0].rows.front().id == "26.20.1" && families[0].rows.back().id == "26.1.1");
    assert(families[1].label == "1.21" && families[2].label == "1.20");
    assert(GroupVersionRows({}).empty());

    // Only 1.26, starting at 26.45. Keep newer unsupported versions visible but never actionable.
    const auto clientRows = ClientVersionRows(VersionRows(
        {"26.44.9", "26.45.0", "26.45.1", "26.51.1", "26.62.1", "1.21.132.1", "27.1.0"},
        {{"26.51.1", true}, {"26.62.1", false}}, {"26.62.1"}, {"26.62.1"}));
    assert(clientRows.size() == 4 && clientRows.front().id == "26.62.1" && clientRows.back().id == "26.45.0");
    assert(GroupVersionRows(clientRows).size() == 1);
    assert(clientRows.front().installed && clientRows.front().downloadable);
    assert(!ClientVersionSelectable(clientRows.front().id, clientRows.front().supported));
    assert(ClientVersionSelectable("26.51.1", true));
    assert(!ClientVersionSelectable("26.51.1", false));
    assert(!ClientVersionSelectable("26.44.9", true));
    assert(!ClientVersionSelectable("1.21.132.1", true));
    assert(!ClientVersionSelectable("27.1.0", true));

    // Download links: only Minecraft packages on the Xbox CDN, HTTPS tried first, .cn mirrors last.
    const std::string cdn = "http://assets1.xboxlive.com/11/a/b/1.26.6005.0.c/Microsoft.MinecraftUWP_1.26.6005.0_x64__8wekyb3d8bbwe.msixvc";
    assert(GamePackageUrl(cdn));
    assert(GamePackageUrl("https://xvcf1.xboxlive.com/x/MICROSOFT.MINECRAFTUWP_1.21.12004.0_x64__8wekyb3d8bbwe.msixvc"));
    assert(GamePackageUrl("http://d1.xboxlive.cn/x/Microsoft.MinecraftUWP_1.26.6005.0_x64__8wekyb3d8bbwe.msixvc"));
    assert(!GamePackageUrl("http://evil.example/x/Microsoft.MinecraftUWP_1.26.6005.0_x64__8wekyb3d8bbwe.msixvc"));
    assert(!GamePackageUrl("http://xboxlive.com.evil.example/Microsoft.MinecraftUWP_1.msixvc"));
    assert(!GamePackageUrl("http://user@assets1.xboxlive.com/Microsoft.MinecraftUWP_1.msixvc"));
    assert(!GamePackageUrl("http://assets1.xboxlive.com/Microsoft.MinecraftUWP_1.msixvc?x=1"));
    assert(!GamePackageUrl("http://assets1.xboxlive.com/Other.Game_1.msixvc"));
    assert(!GamePackageUrl("http://assets1.xboxlive.com/Microsoft.MinecraftUWP_1.exe"));
    assert(!GamePackageUrl("ftp://assets1.xboxlive.com/Microsoft.MinecraftUWP_1.msixvc"));
    const Json linked = Json::parse(R"({"releaseVersions":[
        {"version":"Release 1.26.60.05","urls":["http://d1.xboxlive.cn/x/Microsoft.MinecraftUWP_1.26.6005.0_x64__8wekyb3d8bbwe.msixvc",
            "http://assets1.xboxlive.com/x/Microsoft.MinecraftUWP_1.26.6005.0_x64__8wekyb3d8bbwe.msixvc","http://evil.example/a.msixvc",3]},
        {"version":"Release 1.26.51.01","urls":["http://evil.example/Microsoft.MinecraftUWP_1.msixvc"]},
        {"version":"Release 1.26.52.03"}]})");
    const auto links = ParseVersionLinks(linked);
    assert(links.size() == 1 && links.at("26.60.5").size() == 2);
    const auto order = PackageDownloadOrder(links.at("26.60.5"));
    assert(order.size() == 4);
    assert(order[0] == "https://assets1.xboxlive.com/x/Microsoft.MinecraftUWP_1.26.6005.0_x64__8wekyb3d8bbwe.msixvc");
    assert(order[1] == "http://assets1.xboxlive.com/x/Microsoft.MinecraftUWP_1.26.6005.0_x64__8wekyb3d8bbwe.msixvc");
    assert(order[2].rfind("https://d1.xboxlive.cn/", 0) == 0 && order[3].rfind("http://d1.xboxlive.cn/", 0) == 0);
    assert(ParseVersionLinks(Json::parse("[]")).empty());
    // Pieces of a game package: consecutive, covering every byte once, the last one shorter.
    {
        using namespace PackageDownload;
        const auto pieces = Plan(100, 32);
        assert(pieces.size() == 4);
        assert(pieces[0].first == 0 && pieces[0].last == 31 && pieces[1].first == 32 && pieces[3].first == 96 && pieces[3].last == 99);
        assert(Plan(64, 32).size() == 2 && Plan(64, 32)[1].last == 63);
        assert(Plan(0, 32).empty() && Plan(10, 0).empty());
        const unsigned long long big = 2490064896ull;   // the 26.45.1 package
        const auto real = Plan(big);
        unsigned long long covered = 0;
        for (size_t i = 0; i < real.size(); ++i)
        {
            assert(real[i].first == covered && real[i].last >= real[i].first);
            covered = real[i].last + 1;
        }
        assert(covered == big && real.size() == 75);
        assert(RangesAccepted("bytes") && RangesAccepted("Bytes") && !RangesAccepted("none") && !RangesAccepted(""));
        assert(ContentRangeIs("bytes 32-63/100", {32, 63}, 100));
        assert(ContentRangeIs("Bytes 32-63/100", {32, 63}, 100));
        assert(!ContentRangeIs("bytes 32-64/100", {32, 63}, 100));
        assert(!ContentRangeIs("bytes 32-63/*", {32, 63}, 100));
        assert(!ContentRangeIs("bytes 32-63/101", {32, 63}, 100));
    }
    const auto marked = VersionRows(published, {}, {}, {"26.60.5", "9.9.9"});
    assert(marked.size() == 3 && marked[0].downloadable && !marked[1].downloadable);
    // The real database, when the test is given its path.
    if (const char* real = std::getenv("MYCLIENT_VERSION_DB"))
    {
        const auto all = ParseVersionLinks(ReadJson(real));
        assert(!all.empty());
        for (const auto& [id, urls] : all) assert(!urls.empty() && !ParseVersionDb(ReadJson(real)).empty());
        std::cout << "real database: " << all.size() << " versions with links, newest " << ParseVersionDb(ReadJson(real)).front()
                  << (all.count(ParseVersionDb(ReadJson(real)).front()) ? " (has links)" : " (no links)") << "\n";
    }

    fs::remove_all(root);
    std::cout << "PASS: version ids from config and database spellings, ordering, database parsing, installed version reading, "
                 "LeviLauncher folders, version rows and package links.\n";
}
