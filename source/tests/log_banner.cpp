// g++ -std=c++17 -Wall -Wextra -Werror -I. tests/log_banner.cpp -o /tmp/log-banner
#include "client/LogBanner.h"
#include <cstdio>
#include <string>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

int main()
{
    const auto lines = MyClientLog::BannerLines("r58-test190", "1.26.51");
    // six rows of thin letters (each written as its own INFO line), then the release and the game
    CHECK(lines.size() == 7);
    CHECK(lines.front() == "  ___       _       _      __  __");
    CHECK(lines.back() == "OriginX r58-test190 / Minecraft 1.26.51");
    for (const auto& line : lines)
    {
        // plain ASCII only: box-drawing letters are double width in Japanese fonts; one log line each
        for (unsigned char c : line) CHECK(c >= 0x20 && c < 0x7f);
        CHECK(line.find('#') == std::string::npos);
        CHECK(!line.empty() && line.back() != ' ');
    }
    CHECK(MyClientLog::BannerLines("dev", "26.60.5").back() == "OriginX dev / Minecraft 26.60.5");
    if (failures) return 1;
    std::printf("PASS: log banner\n");
    return 0;
}
