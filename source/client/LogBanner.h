#pragma once
// The big "OriginX" letters at the top of the DLL's own log, the way LeviLamina opens the game's log
// (author 2026-12-06): thin ASCII letters, each written as an ordinary INFO line, then the release and the game.
// Only plain ASCII: box-drawing letters are double width in Japanese fonts and fell apart, and '#' letters were
// hard to read. Our own letters; nothing from LeviLamina or LeviLauncher. Written once when the log opens (Log.cpp).
#include <string>
#include <string_view>
#include <vector>

namespace MyClientLog {
inline std::vector<std::string> BannerLines(std::string_view release, std::string_view game)
{
    std::vector<std::string> lines{
        "  ___       _       _      __  __",
        " / _ \\ _ __(_) __ _(_)_ __ \\ \\/ /",
        "| | | | '__| |/ _` | | '_ \\ \\  /",
        "| |_| | |  | | (_| | | | | |/  \\",
        " \\___/|_|  |_|\\__, |_|_| |_/_/\\_\\",
        "              |___/"};
    lines.push_back(std::string("OriginX ").append(release).append(" / Minecraft ").append(game));
    return lines;
}
} // namespace MyClientLog
