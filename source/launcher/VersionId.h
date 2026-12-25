#pragma once
#include <algorithm>
#include <string>
#include <vector>

namespace MyClientLauncher {
// The id MyClient uses ("26.51.1", or "1.21.120.4" before 26.x) from any spelling of a version:
// MicrosoftGame.config packs patch and build ("1.26.5101.0"), the database pads the build and
// names the channel ("Release 1.26.51.01"). Empty when the text is not a version.
inline std::string VersionId(std::string text)
{
    const auto space = text.rfind(' ');
    if (space != std::string::npos) text = text.substr(space + 1);
    std::vector<unsigned long> parts;
    size_t start = 0;
    while (start <= text.size())
    {
        const auto dot = std::min(text.find('.', start), text.size());
        const auto part = text.substr(start, dot - start);
        if (part.empty() || part.size() > 9 || part.find_first_not_of("0123456789") != std::string::npos) return {};
        parts.push_back(std::stoul(part));
        start = dot + 1;
    }
    if (parts.size() == 4 && parts[0] >= 26) parts.pop_back();   // "26.51.1.0"
    else if (parts.size() == 4 && parts[3] == 0 && parts[2] >= 100)
        parts = {parts[0], parts[1], parts[2] / 100, parts[2] % 100};   // "1.26.5101.0"
    if (parts.size() == 4 && parts[0] == 1 && parts[1] >= 26) parts.erase(parts.begin());
    if (parts.size() != 3 && parts.size() != 4) return {};
    std::string id;
    for (const auto part : parts) id += (id.empty() ? "" : ".") + std::to_string(part);
    return id;
}

inline std::string VersionForMessage(const std::string& raw)
{
    const auto id = VersionId(raw);
    return id.empty() ? raw : id;
}
}
