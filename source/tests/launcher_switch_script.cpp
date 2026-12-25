#include "launcher/SwitchScript.h"

#include <cassert>
#include <string_view>

int main()
{
    const std::string_view script = SwitchScript;
    const auto start = script.find("foreach ($part in @('minecraftWorlds', 'minecraftpe'))");
    assert(start != std::string_view::npos);

    const auto failure = script.find("Backup failed, nothing was unregistered", start);
    assert(failure != std::string_view::npos);
    const auto unregister = script.find("Remove-AppxPackage", failure);
    assert(unregister != std::string_view::npos);
    assert(script.substr(failure, unregister - failure).find("exit 13") != std::string_view::npos);

    const auto backup = script.substr(start, failure - start);
    assert(backup.find("robocopy.exe") != std::string_view::npos);
    assert(backup.find(" /E ") != std::string_view::npos);
    assert(backup.find(" /XJ ") != std::string_view::npos);
    assert(backup.find("$LASTEXITCODE -ge 8") != std::string_view::npos);
    assert(backup.find("Copy-Item") == std::string_view::npos);

    // Every new percent Windows reports while installing goes to the log with the seconds since the install began,
    // so one switch shows whether Windows gives any percent before the end (author's report 2026-12-09).
    const auto install = script.find("Set-SwitchStep 'install 0'");
    assert(install != std::string_view::npos);
    const auto done = script.find("Set-SwitchStep 'install 100'", install);
    assert(done != std::string_view::npos);
    const auto loop = script.substr(install, done - install);
    assert(loop.find("'Install progress '") != std::string_view::npos);
    assert(loop.find("$installWatch.Elapsed.TotalSeconds") != std::string_view::npos);
    assert(loop.find("$percent -ne $lastPercent") != std::string_view::npos);
}
