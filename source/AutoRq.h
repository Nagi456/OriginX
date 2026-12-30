#pragma once
// Auto RQ: when the local player dies on Hive, queue the next game with "/q <MODE>".
// Pure logic (no game or Windows types) so it can be tested on the host.
#include <cstdint>
#include <cstddef>
#include <string>
#include <string_view>
namespace MyClientAutoRq {
// Mode numbers are written by the HUD (Command.autoRq); 0 = off, kAuto = the game being played.
// `team`: the mode is played in teams, so Auto RQ waits until the whole team is out (everyone spectating)
// instead of firing on your own death. Hive only lets a party leader queue; a member's "/q" is refused.
struct Mode { const char* name; const char* command; bool team; };
constexpr Mode kModes[] = {
    {"Sky Wars Solo", "q SKY", false}, {"Sky Wars Duos", "q SKY-DUOS", true}, {"Sky Wars Squads", "q SKY-SQUADS", true},
    {"Sky Wars Mega", "q SKY-MEGA", true},
    {"Bed Wars Solo", "q BED", false}, {"Bed Wars Duos", "q BED-DUOS", true}, {"Bed Wars Squads", "q BED-SQUADS", true},
    {"Bed Wars Mega", "q BED-MEGA", true},
    {"Bed Wars Duels 1v1", "q BED-DUELS", false}, {"Bed Wars Duels 2v2", "q BED-DUELS-DUOS", true},
};
constexpr uint32_t kModeCount = sizeof(kModes) / sizeof(kModes[0]);
// `mode` is 1-based on the wire. Returns nullptr when off / out of range.
inline const Mode* Find(uint32_t mode) { return mode >= 1 && mode <= kModeCount ? &kModes[mode - 1] : nullptr; }
// The command as the game's command packet wants it: with the leading slash.
inline std::string Command(uint32_t mode) { const auto* m = Find(mode); return m ? std::string("/") + m->command : std::string(); }

inline bool TeamMode(uint32_t mode) { const auto* m = Find(mode); return m && m->team; }

// Auto: the game being played, whichever it is (author, 2026-12-30: without picking one).
constexpr uint32_t kAuto = 255;
// The game's code of a fixed mode, as "/q" takes it: "SKY-DUOS". "" for off and Auto.
inline std::string Code(uint32_t mode) { const auto* m = Find(mode); return m ? std::string(m->command + 2) : std::string(); }

// --- Team elimination (team modes) ---------------------------------------------------------------
// Hive posts "<Colour> Team has been eliminated!" ("<色>チームは全滅した！") when a team is out. Auto RQ
// compares the Minecraft colour code of that team name with the colour of your own name tag, so the
// colour's spelling or language does not matter. Colour codes are "§" (UTF-8 C2 A7) + 0-9 / a-f;
// k-o (formatting) keep the colour, r resets it.
inline bool IsSection(std::string_view s, size_t i) {
    return i + 2 < s.size() && static_cast<unsigned char>(s[i]) == 0xC2 && static_cast<unsigned char>(s[i + 1]) == 0xA7;
}
inline char ColorCode(char c) {
    if (c >= 'A' && c <= 'F') c = static_cast<char>(c - 'A' + 'a');
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ? c : 0;
}

// Visible text plus the colour code in effect for each of its bytes (0 = default colour).
struct Colored { std::string text; std::string colors; };
inline Colored Decode(std::string_view raw) {
    Colored out;
    char color = 0;
    for (size_t i = 0; i < raw.size(); ++i) {
        if (IsSection(raw, i)) {
            const char c = raw[i + 2];
            if (ColorCode(c)) color = ColorCode(c);
            else if (c == 'r' || c == 'R') color = 0;
            i += 2;
            continue;
        }
        out.text += raw[i];
        out.colors += color;
    }
    return out;
}

// The colour most of a name tag is drawn in (a rank icon in front of the name does not win). 0 = none.
inline char NameColor(std::string_view nametag) {
    const auto d = Decode(nametag);
    int counts[128] = {};
    char best = 0;
    for (size_t i = 0; i < d.text.size(); ++i) {
        const char c = d.colors[i];
        if (!c || d.text[i] == ' ' || d.text[i] == '[' || d.text[i] == ']') continue;
        if (++counts[static_cast<unsigned char>(c)] > (best ? counts[static_cast<unsigned char>(best)] : 0)) best = c;
    }
    return best;
}

struct Elimination { bool found = false; char color = 0; std::string team; std::string text; };
// Reads "<Colour> Team has been eliminated!" / "<色>チームは全滅した！": `color` is the colour code of
// the team's name (0 if the message carries none), `team` the name as written.
inline Elimination TeamEliminated(std::string_view raw) {
    Elimination e;
    const auto d = Decode(raw);
    e.text = d.text;
    std::string lower = d.text;
    for (auto& c : lower) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    size_t name = std::string::npos, end = std::string::npos;
    if (const auto p = lower.find(" team has been eliminated"); p != std::string::npos) {
        end = p;
        name = lower.rfind(' ', p == 0 ? 0 : p - 1);
        name = name == std::string::npos ? 0 : name + 1;
    } else if (const auto j = lower.find("\xE3\x83\x81\xE3\x83\xBC\xE3\x83\xA0\xE3\x81\xAF\xE5\x85\xA8\xE6\xBB\x85");   // チームは全滅
               j != std::string::npos) {
        end = j;
        name = 0;
        while (name < j && (lower[name] == ' ' || lower[name] == '[')) ++name;
    }
    if (name == std::string::npos || name >= end) return e;
    e.found = true;
    e.team = d.text.substr(name, end - name);
    while (!e.team.empty() && (e.team.back() == ' ' || e.team.back() == ']')) e.team.pop_back();
    while (!e.team.empty() && e.team.front() == '[') e.team.erase(e.team.begin());
    e.color = d.colors[name];
    return e;
}

// End of a Hive game: "<player or team> is the WINNER!" (sent to everyone in the game, whoever won).
// Auto RQ queues on it so a game you win also leads to the next one.
inline bool GameOver(std::string_view raw) {
    std::string lower = Decode(raw).text;
    for (auto& c : lower) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return lower.find(" is the winner") != std::string::npos;
}

// In a party, once every member is dead: "All members of your party are now spectating" (English game
// language). Your whole team is out, so Auto RQ queues at once (the party leader's "/q" takes everyone).
inline bool PartyAllSpectating(std::string_view raw) {
    std::string lower = Decode(raw).text;
    for (auto& c : lower) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return lower.find("all members of your party are now spectating") != std::string::npos;
}

// --- Which game is this? --------------------------------------------------------------------------
// Hive answers "/connection" with four lines; one is "You are connected to server name SKY-DUOS20" (author's picture,
// 2026-12-30): the game's code and the server's number. The other lines hold addresses: never logged.
inline std::string ConnectionText(std::string_view raw) {
    const std::string text = Decode(raw).text;
    const size_t from = text.find_first_not_of(' ');
    return from == std::string::npos ? std::string() : text.substr(from);
}
inline bool ConnectionLine(std::string_view raw) { return ConnectionText(raw).rfind("You are connected to ", 0) == 0; }
inline std::string ServerCode(std::string_view raw) {
    constexpr std::string_view head = "You are connected to server name ";
    std::string text = ConnectionText(raw);
    if (text.compare(0, head.size(), head) != 0) return {};
    text.erase(0, head.size());
    while (!text.empty() && (text.back() == ' ' || (text.back() >= '0' && text.back() <= '9'))) text.pop_back();
    while (!text.empty() && text.back() == '-') text.pop_back();
    if (text.empty() || text.size() > 32) return {};
    for (const char c : text) if (!((c >= 'A' && c <= 'Z') || c == '-')) return {};   // it goes into a command
    return text;
}
// A game "/q" knows, not a lobby or somebody's own server.
inline bool Playable(std::string_view code) {
    for (const std::string_view not_ : {"HUB", "LOBBY", "LIMBO", "REPLAY", "ARCADE", "CS"})
        if (code == not_ || (code.size() > not_.size() && code.substr(0, not_.size()) == not_ && code[not_.size()] == '-')) return false;
    return !code.empty();
}
inline bool TeamCode(std::string_view code) {
    for (const std::string_view end : {"-DUOS", "-TRIOS", "-SQUADS", "-MEGA"})
        if (code.size() > end.size() && code.substr(code.size() - end.size()) == end) return true;
    return false;
}
// How long you have to stay dead before you are out. Sky Wars and Survival Games have one life; Bed Wars (and any game not known
// here) can bring you back after a few seconds.
inline uint64_t OutAfterMs(std::string_view code) { return code == "SKY" || code == "SG" ? 0 : 10000; }

// When to queue the next game. Not thread-safe (PartyAdapter.cpp holds a lock).
class Requeue {
public:
    enum class Act { None, Ask, Queue };
    enum class Event { None, Over, PartyOut, TeamOut };   // seen in the chat since the last tick
    struct Now { bool dead = false; Event event = Event::None; };
    static constexpr uint64_t kCooldownMs = 8000, kAnswerMs = 3000, kEventMs = 10000;

    void Reset() { aliveSeen_ = false; deadSince_ = due_ = 0; Forget(); }
    // `fixed`: the picked game's code, "" = Auto. Ask and Queue: `send` is the command. An alive -> dead edge counts, a death
    // seen on the very first sample (joining as a spectator) does not.
    Act Tick(const std::string& fixed, const Now& in, uint64_t now, std::string& send) {
        if (!in.dead) {
            aliveSeen_ = true; deadSince_ = 0;
            if (!due_) Forget();
        } else if (aliveSeen_) { aliveSeen_ = false; deadSince_ = now; }
        if (in.event != Event::None) due_ = now;
        if (due_ && now - due_ > kEventMs) due_ = 0;
        if (!due_ && !deadSince_) return Act::None;
        const std::string code = fixed.empty() ? code_ : fixed;
        if (code.empty()) {
            if (asks_ >= 2 || (asks_ && now - askedAt_ < kAnswerMs)) return Act::None;
            ++asks_; askedAt_ = now; hide_ = 4;
            send = "/connection";
            return Act::Ask;
        }
        const bool playable = Playable(code);
        if (playable && !due_ && (TeamCode(code) || now - deadSince_ < OutAfterMs(code))) return Act::None;
        due_ = deadSince_ = 0; Forget();
        if (!playable || (firedAt_ && now - firedAt_ < kCooldownMs)) return Act::None;
        firedAt_ = now;
        send = "/q " + code;
        return Act::Queue;
    }
    // A line from the server. True = it answers our question: not for the chat.
    bool Line(std::string_view raw, uint64_t now) {
        if (!hide_ || now - askedAt_ > kAnswerMs * 2 || !ConnectionLine(raw)) return false;
        --hide_;
        if (const std::string code = ServerCode(raw); !code.empty()) code_ = code;
        return true;
    }
    const std::string& Seen() const { return code_; }

private:
    void Forget() { code_.clear(); asks_ = 0; }
    bool aliveSeen_ = false;
    uint64_t deadSince_ = 0, due_ = 0, askedAt_ = 0, firedAt_ = 0;
    int asks_ = 0, hide_ = 0;
    std::string code_;
};
}
