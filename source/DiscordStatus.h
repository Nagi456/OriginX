#pragma once
// "Playing OriginX" in Discord (author 2027-01-01, look A: never which server). What is said to the Discord app on this PC;
// the pipe it goes through is in DiscordStatusWin.h. Tested in tests/discord_status.cpp.
// Format: https://docs.discord.com/developers/topics/rpc
#include "launcher/vendor/nlohmann/json.hpp"
#include <cstdint>
#include <string>

namespace DiscordStatus {
// OriginX's own Discord application (the site's login and the bot use it too): its name is the title Discord shows.
inline constexpr char AppId[] = "1565323840320438302";
inline constexpr char Picture[] = "https://cdn.discordapp.com/app-icons/1565323840320438302/93b4155de1dc65ec86558e6e8656bc1e.png?size=256";

enum class Place { Menu, World, Server };
inline Place PlaceOf(bool inWorld, bool serverKnown, const std::string& host)
{
    if (!inWorld) return Place::Menu;
    const bool here = host == "localhost" || host.rfind("127.", 0) == 0;   // a replay played back on this PC
    return serverKnown && !here ? Place::Server : Place::World;
}

// The version as players know it, from OriginX's own way of writing it (launcher/VersionId.h): "26.71.1" -> "1.26.71".
inline std::string ShortVersion(const std::string& id)
{
    const size_t last = id.rfind('.');
    if (last == std::string::npos) return {};
    return (id.rfind("1.", 0) == 0 ? "" : "1.") + id.substr(0, last);
}

struct Shown
{
    uint32_t pid = 0;        // the game's; 0 = show nothing
    Place place = Place::Menu;
    std::string version;     // "1.26.71"
    int64_t start = 0;       // when the game was first seen, seconds since 1970
    bool english = false;
    bool operator==(const Shown& o) const
    {
        return pid == o.pid && place == o.place && version == o.version && start == o.start && english == o.english;
    }
};

inline std::string Hello() { return nlohmann::json{{"v", 1}, {"client_id", AppId}}.dump(); }

inline std::string SetActivity(const Shown& s, uint64_t nonce)
{
    const char* const words[3][2] = {
        {"メニューを見ています", "In the menus"}, {"ワールドで遊んでいます", "Playing in a world"}, {"サーバーで遊んでいます", "Playing on a server"}};
    const nlohmann::json activity = {
        {"type", 0},
        {"details", words[static_cast<int>(s.place)][s.english ? 1 : 0]},
        {"state", s.version.empty() ? std::string("Minecraft") : "Minecraft " + s.version},
        {"timestamps", {{"start", s.start}}},
        {"assets", {{"large_image", Picture}, {"large_text", "OriginX"}}},
    };
    return nlohmann::json{{"cmd", "SET_ACTIVITY"}, {"nonce", std::to_string(nonce)}, {"args", {{"pid", s.pid}, {"activity", activity}}}}.dump();
}
inline std::string ClearActivity(uint32_t pid, uint64_t nonce)
{
    return nlohmann::json{{"cmd", "SET_ACTIVITY"}, {"nonce", std::to_string(nonce)}, {"args", {{"pid", pid}, {"activity", nullptr}}}}.dump();
}
inline bool IsReady(const std::string& text)
{
    const auto j = nlohmann::json::parse(text, nullptr, false);
    return j.is_object() && j.contains("evt") && j["evt"] == "READY";
}

enum class Op : uint32_t { Hello = 0, Text = 1, Close = 2, Ping = 3, Pong = 4 };
struct Message { Op op = Op::Text; std::string text; };

inline std::string Frame(Op op, const std::string& text)
{
    std::string out;
    for (const uint32_t v : {static_cast<uint32_t>(op), static_cast<uint32_t>(text.size())})
        for (int shift = 0; shift < 32; shift += 8) out += static_cast<char>(v >> shift & 0xff);
    return out + text;
}

class Reader
{
public:
    void Add(const char* data, size_t size) { if (!broken) bytes.append(data, size); }
    bool Next(Message& out)
    {
        if (broken || bytes.size() < 8) return false;
        const auto number = [this](size_t at) {
            uint32_t v = 0;
            for (int i = 3; i >= 0; --i) v = v << 8 | static_cast<unsigned char>(bytes[at + i]);
            return v;
        };
        const uint32_t size = number(4);
        if (size > 1024 * 1024) { broken = true; bytes.clear(); return false; }
        if (bytes.size() < 8 + static_cast<size_t>(size)) return false;
        out.op = static_cast<Op>(number(0));
        out.text = bytes.substr(8, size);
        bytes.erase(0, 8 + static_cast<size_t>(size));
        return true;
    }
    bool Broken() const { return broken; }
private:
    std::string bytes;
    bool broken = false;
};

constexpr uint64_t SettleMs = 2500;   // a server that moves you to another world shows "no world" for a moment
constexpr uint64_t GapMs = 5000;      // Discord takes 5 updates in 20 seconds
class Sender
{
public:
    void Want(const Shown& s, uint64_t now)
    {
        if (s == want) return;
        want = s;
        since = now;
    }
    bool Due(uint64_t now) const
    {
        if (known && want == sent) return false;
        if (!want.pid) return true;
        return now >= since + SettleMs && (!sentAt || now >= sentAt + GapMs);
    }
    void Sent(uint64_t now) { sent = want; sentAt = now; known = true; }
    void Forget() { known = false; sentAt = 0; }
    const Shown& Wanted() const { return want; }
private:
    Shown want, sent;
    uint64_t since = 0, sentAt = 0;
    bool known = true;   // nothing wanted, nothing shown
};
} // namespace DiscordStatus
