#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <algorithm>
#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

namespace MyClientParty {
constexpr uint32_t Magic = 0x5059434d, Version = 1, MaxPlayers = 64, TagBytes = 33;
constexpr uint64_t LeaseMs = 5000;   // how long the HUD's settings count after its last pass (1 s dropped invites when it stood still)
enum class Status : uint32_t { Waiting, Disabled, OtherServer, Ready, Sent, UnknownFormat, Failed };
struct Config { uint64_t at; uint32_t enabled, count; char tags[MaxPlayers][TagBytes]; };
struct Shared {
    uint32_t magic, version, size, pid;
    Config config;
    uint64_t at;
    Status status;
    uint32_t sent;
};
static_assert(sizeof(Config) == 2128 && sizeof(Shared) == 2160);
static_assert(std::is_standard_layout_v<Shared> && std::is_trivially_copyable_v<Shared>);
inline bool Fresh(uint64_t at, uint64_t now, uint64_t lease = LeaseMs) {
    return at && at <= now && now - at <= lease;
}
inline std::string Lower(std::string_view value) {
    std::string out(value);
    for (auto& c : out) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return out;
}
inline bool ValidTag(std::string_view tag) {
    if (tag.empty() || tag.size() >= TagBytes || tag.front() == ' ' || tag.back() == ' ') return false;
    for (unsigned char c : tag)
        if (!(c >= 'a' && c <= 'z') && !(c >= 'A' && c <= 'Z') &&
            !(c >= '0' && c <= '9') && c != ' ' && c != '_' && c != '-' && c != '#') return false;
    return true;
}
// Two ways of writing one name: capitals never matter, and "#" is only in the newer form (Alex#1234 is Alex1234 in the game).
inline bool SameTag(std::string_view a, std::string_view b) {
    const auto key = [](std::string_view tag) {
        auto out = Lower(tag);
        out.erase(std::remove(out.begin(), out.end(), '#'), out.end());
        return out;
    };
    return key(a) == key(b);
}
// The name typed or pasted into the menu's box: wide letters (Japanese input) become plain ones, spaces around it go.
// Empty when it is not a name Hive could show.
inline std::string TypedTag(std::wstring_view typed) {
    std::string out;
    for (const wchar_t w : typed) {
        auto c = static_cast<uint32_t>(w);
        if (c >= 0xff01 && c <= 0xff5e) c -= 0xfee0;
        else if (c == 0x3000) c = ' ';
        if (c < 32 || c == 127) continue;
        if (c > 127) return {};
        out += static_cast<char>(c);
    }
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return ValidTag(out) ? out : std::string{};
}
inline bool Valid(const Shared& s, uint32_t pid) {
    return s.magic == Magic && s.version == Version && s.size == sizeof(Shared) && s.pid == pid;
}
inline bool Active(const Config& c, uint64_t now) {
    if (!Fresh(c.at, now) || c.enabled != 1 || !c.count || c.count > MaxPlayers) return false;
    for (uint32_t i = 0; i < c.count; ++i) {
        const auto* end = static_cast<const char*>(std::memchr(c.tags[i], 0, TagBytes));
        if (!end || !ValidTag(std::string_view(c.tags[i], end - c.tags[i]))) return false;
    }
    return true;
}
inline bool Registered(const Config& c, std::string_view tag, uint64_t now) {
    if (!ValidTag(tag) || !Active(c, now)) return false;
    for (uint32_t i = 0; i < c.count; ++i) if (SameTag(c.tags[i], tag)) return true;
    return false;
}
// The bare, lower-case host name. Featured servers report a URL instead of a name (2026-11-19, Hive from the
// featured list: "https://nethernet.playhive.com:19132"), so a scheme, a path and a trailing ":port" are dropped.
inline std::string HostName(std::string_view host) {
    if (const auto scheme = host.find("://"); scheme != host.npos) host.remove_prefix(scheme + 3);
    if (const auto slash = host.find('/'); slash != host.npos) host = host.substr(0, slash);
    if (const auto colon = host.rfind(':'); colon != host.npos && host.find(':') == colon && colon + 1 < host.size() &&
        host.find_first_not_of("0123456789", colon + 1) == host.npos) host = host.substr(0, colon);
    auto h = Lower(host);
    if (!h.empty() && h.back() == '.') h.pop_back();
    return h;
}
inline bool DomainOrSub(std::string_view h, std::string_view base) {
    return h == base || (h.size() > base.size() + 1 && h[h.size() - base.size() - 1] == '.' &&
        h.compare(h.size() - base.size(), base.size(), base) == 0);
}
// hivebedrock.network or playhive.com, or any subdomain of them: names only Hive can give out.
inline bool HiveDomain(std::string_view host) {
    const auto h = HostName(host);
    return DomainOrSub(h, "hivebedrock.network") || DomainOrSub(h, "playhive.com");
}
// One letter of UTF-8 and how many bytes it has; a broken byte is a letter of its own.
inline uint32_t Letter(std::string_view s, size_t at, size_t& size) {
    const auto byte = [&](size_t i) { return static_cast<uint32_t>(static_cast<unsigned char>(s[i])); };
    const uint32_t first = byte(at);
    size = first >= 0xf0 && first < 0xf8 ? 4 : first >= 0xe0 ? 3 : first >= 0xc0 ? 2 : 1;
    if (first >= 0xf8 || at + size > s.size()) size = 1;
    if (size == 1) return first;
    uint32_t letter = first & (0x7fu >> size);
    for (size_t i = 1; i < size; ++i) {
        if ((byte(at + i) & 0xc0) != 0x80) { size = 1; return first; }
        letter = letter << 6 | (byte(at + i) & 0x3f);
    }
    return letter;
}
inline bool Between(uint32_t c, uint32_t from, uint32_t to) { return c >= from && c <= to; }
// Letters without a width, and spaces and line ends of any kind.
inline bool Invisible(uint32_t c) {
    return c == 0xad || c == 0x34f || c == 0x61c || c == 0x180e || Between(c, 0x200b, 0x200f) || Between(c, 0x202a, 0x202e) ||
           Between(c, 0x2060, 0x206f) || Between(c, 0xfe00, 0xfe0f) || c == 0xfeff;
}
inline bool Space(uint32_t c) {
    return c <= 32 || Between(c, 0x7f, 0xa0) || Between(c, 0x2000, 0x200a) || c == 0x2028 || c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
}
// Pictures (Hive's font: private use) and signs. Not the letters of any alphabet: with those it is another name.
inline bool Sign(uint32_t c) {
    if (c < 0x80) return !Between(c, '0', '9') && !Between(c, 'A', 'Z') && !Between(c, 'a', 'z') && c != '_' && c != '-' && c != '#';
    return (Between(c, 0xa1, 0xbf) && c != 0xaa && c != 0xb5 && c != 0xba) || c == 0xd7 || c == 0xf7 || Between(c, 0x2010, 0x205e) ||
           Between(c, 0x20a0, 0x20cf) || Between(c, 0x2190, 0x245f) || Between(c, 0x2500, 0x2bff) || Between(c, 0x3001, 0x3003) ||
           Between(c, 0x3008, 0x301f) || Between(c, 0xe000, 0xf8ff) || c == 0xfffd || Between(c, 0x1f000, 0x1faff) || c >= 0xf0000;
}
// A line as it is read: no colour codes (any of them, Bedrock keeps adding new ones), one kind of space.
inline std::string Clean(std::string_view input) {
    if (input.size() > 1024) return {};
    std::string out;
    for (size_t i = 0, size = 0; i < input.size(); i += size) {
        const uint32_t c = Letter(input, i, size);
        if (c == 0xa7) { if (i + size < input.size()) { i += size; Letter(input, i, size); } continue; }
        if (Invisible(c)) continue;
        if (Space(c)) out += ' '; else out += input.substr(i, size);
    }
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}
// Without the pictures, signs and spaces in front of it, and the same behind it.
inline std::string_view SkipSignsBefore(std::string_view text) {
    for (size_t size = 0; !text.empty() && Sign(Letter(text, 0, size)); ) text.remove_prefix(size);
    return text;
}
inline std::string_view SkipSignsAfter(std::string_view text, bool picturesOnly = false) {
    while (!text.empty()) {
        size_t at = text.size() - 1, size = 0;
        while (at && (static_cast<unsigned char>(text[at]) & 0xc0) == 0x80) --at;
        const uint32_t c = Letter(text, at, size);
        if (at + size != text.size() || !Sign(c) || (picturesOnly && c < 0x80 && c != ' ')) return text;
        text.remove_suffix(size);
    }
    return text;
}
// Candidate sentences are deliberately anchored. The user's Japanese wording
// is approximate; live Hive localization has not yet been captured.
inline std::string Invite(std::string_view message, unsigned packetType, bool authored, bool localized) {
    if (authored || localized || (packetType != 0 && packetType != 6)) return {};
    const auto clean = Clean(message);
    const auto text = SkipSignsAfter(clean, true);   // (the sentence's own "!" or "." stays)
    constexpr std::string_view suffixes[] = {
        "からパーティへの招待が来ています", "からパーティへの招待が来ています。",
        "からパーティーへの招待が来ています", "からパーティーへの招待が来ています。",
        " has invited you to their party!", " has invited you to join their party!",
        " has invited you to their party.", " has invited you to join their party.",
        // Wording seen on a real invite (English): "<Gamertag> wants you to join their party!"
        " wants you to join their party!", " wants you to join their party.", " wants you to join their party"
    };
    for (auto suffix : suffixes) {
        if (text.size() > suffix.size() && text.compare(text.size()-suffix.size(), suffix.size(), suffix) == 0) {
            const auto tag = SkipSignsAfter(SkipSignsBefore(text.substr(0, text.size()-suffix.size())));
            if (ValidTag(tag)) return std::string(tag);
        }
    }
    return {};
}
inline bool NoInviteReply(std::string_view message, unsigned packetType, bool authored) {
    if (authored || (packetType != 0 && packetType != 6)) return false;
    const auto text = Lower(Clean(message));
    constexpr std::string_view replies[] = {
        "招待は来ていません", "招待が来ていません",
        "no invite", "not invited you", "don't have an invite", "do not have an invite", "no pending invite"
    };
    for (auto reply : replies)
        if (text.find(reply) != text.npos) return true;
    return false;
}
// Hive's answer to a command sent too soon after another one (2026-11-28 screenshot).
inline bool TooFastReply(std::string_view message, unsigned packetType, bool authored) {
    if (authored || (packetType != 0 && packetType != 6)) return false;
    return Lower(Clean(message)).find("commands too quickly") != std::string::npos;
}
inline bool Has(std::string_view text, std::string_view part) { return text.find(part) != std::string_view::npos; }
// A line about a party, and one that reads like an invite in words not known yet.
inline bool PartyLine(std::string_view message) { return Has(Lower(message), "party") || Has(message, "\xe3\x83\x91\xe3\x83\xbc\xe3\x83\x86\xe3\x82\xa3"); }
inline bool LooksLikeInvite(std::string_view message) {
    const auto l = Lower(message);
    return PartyLine(message) && (Has(l, "invit") || Has(l, "wants you") || Has(l, "request") || Has(message, "\xe6\x8b\x9b\xe5\xbe\x85"));
}
// "You joined ..." after an accept: it worked.
inline bool LooksLikeJoined(std::string_view message) { return PartyLine(message) && !LooksLikeInvite(message) && Has(Lower(message), "join"); }
// What kinds of letters a word has, e.g. "U+E1xx, 5 plain": enough to see why a line was not read, never what it says.
inline std::string Kinds(std::string_view word) {
    std::vector<uint32_t> blocks;
    size_t plain = 0;
    for (size_t i = 0, size = 0; i < word.size(); i += size) {
        const uint32_t c = Letter(word, i, size);
        if (c < 0x80 && (!Sign(c) || c == '\'')) { ++plain; continue; }
        if (std::find(blocks.begin(), blocks.end(), c >> 8) == blocks.end()) blocks.push_back(c >> 8);
    }
    if (blocks.empty()) return {};
    std::string out;
    for (const uint32_t block : blocks) { char hex[16]; std::snprintf(hex, sizeof hex, "U+%02Xxx", block); out += (out.empty() ? "" : ", ") + std::string(hex); }
    return out + (plain ? ", " + std::to_string(plain) + " plain" : "");
}
// A line for the log without its contents: Hive's own common words stay, everything else is only its length in bytes and,
// when it is not plain letters, their kinds; then the colour codes and control letters in the line.
inline std::string Shape(std::string_view message) {
    constexpr std::string_view words[] = {
        "a", "accept", "accepted", "already", "an", "and", "are", "been", "by", "can", "created", "denied", "deny", "disbanded",
        "don't", "expired", "for", "from", "game", "has", "have", "in", "invitation", "invite", "invited", "is", "it", "join", "joined",
        "leader", "leave", "left", "lobby", "member", "members", "new", "no", "not", "now", "of", "open", "party", "rejoined", "the",
        "their", "them", "they", "this", "to", "type", "use", "wants", "was", "were", "will", "with", "you", "you're", "you've", "your"};
    std::string out, codes;
    std::vector<unsigned char> controls;
    for (size_t at = 0; at < message.size(); ++at) {
        const auto c = static_cast<unsigned char>(message[at]);
        if (c < 32 && std::find(controls.begin(), controls.end(), c) == controls.end()) controls.push_back(c);
        if (c == 0xa7 && at && static_cast<unsigned char>(message[at - 1]) == 0xc2) {
            const char code = at + 1 < message.size() && message[at + 1] > 32 && message[at + 1] < 127 ? message[at + 1] : '?';
            if (codes.find(code) == codes.npos) codes += code;
        }
    }
    size_t i = 0;
    while (i < message.size() && out.size() < 300) {
        const auto c = static_cast<unsigned char>(message[i]);
        if (c == 0xc2 && i + 1 < message.size() && static_cast<unsigned char>(message[i + 1]) == 0xa7) { i = std::min(i + 3, message.size()); continue; }
        if (c <= 32) { if (!out.empty() && out.back() != ' ') out += ' '; ++i; continue; }
        size_t end = i;
        std::string word;
        while (end < message.size() && static_cast<unsigned char>(message[end]) > 32) {
            if (static_cast<unsigned char>(message[end]) == 0xc2 && end + 1 < message.size() && static_cast<unsigned char>(message[end + 1]) == 0xa7) { end = std::min(end + 3, message.size()); continue; }
            word += message[end++];
        }
        i = end;
        std::string tail;
        while (!word.empty() && Has(".,!?:;)", std::string_view(&word.back(), 1))) { tail.insert(tail.begin(), word.back()); word.pop_back(); }
        const auto known = [&] { const auto l = Lower(word); return std::find(std::begin(words), std::end(words), l) != std::end(words); };
        if (!word.empty() && !known() && word.size() > 2 && word.compare(word.size() - 2, 2, "'s") == 0) { tail = "'s" + tail; word.resize(word.size() - 2); }
        if (!word.empty()) {
            const auto kinds = Kinds(word);
            out += known() ? word : "<" + std::to_string(word.size()) + (kinds.empty() ? "" : ": " + kinds) + ">";
        }
        out += tail;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    if (!codes.empty()) out += " [codes " + codes + "]";
    for (size_t k = 0; k < controls.size(); ++k) { char hex[8]; std::snprintf(hex, sizeof hex, "%02x", controls[k]); out += (k ? " " : " [control ") + std::string(hex); }
    return controls.empty() ? out : out + "]";
}
// The menu's status line: what happened is shown for a while, then it waits for the next invite again.
constexpr uint64_t StatusMs = 30000;
inline Status ShownStatus(Status status, uint64_t since, uint64_t now) {
    const bool passing = status == Status::Sent || status == Status::UnknownFormat || status == Status::Failed;
    return passing && now - since > StatusMs ? Status::Ready : status;
}
inline std::string AcceptAnyCommand() { return "/party accept"; }
inline std::string AcceptCommand(std::string_view tag) {
    if (!ValidTag(tag)) return {};
    // Hive officially documents /party accept [player]. Quotes preserve spaces.
    return "/party accept \"" + std::string(tag) + "\"";
}
// Hive refuses a command that comes too soon after another one ("You're issuing commands too quickly", 2026-11-28).
constexpr uint64_t RetryDelayMs = 3000;
constexpr uint64_t InviteLifeMs = 20000;   // an invite waits this long for a loading screen or the HUD's settings
constexpr uint64_t DuplicateMs = 2000;     // the same invite printed twice
constexpr uint64_t ReplyMs = 5000;         // Hive's answer to an accept comes within this time
constexpr int MaxResends = 2;
enum class Drop : uint32_t { None, Late, Off, NotListed };
// The invites that arrived and what to send for them. Up to test367 an invite was thrown away when it came within 2 s of
// another accept, within 30 s of the last one from the same friend, or during a loading screen; now it waits.
// Not thread safe: PartyAdapter holds its mutex around every call.
class Inbox {
public:
    struct Send { std::string command, tag; bool any = false; int resends = 0; uint64_t serial = 0; };
    void Reset() { next_.reset(); last_.reset(); lastAt_ = 0; open_ = false; dropped_ = Drop::None; }
    void Invited(std::string_view tag, uint64_t now) {
        if (last_ && SameTag(last_->tag, tag) && now - lastAt_ < DuplicateMs) return;
        next_ = Item{{AcceptCommand(tag), std::string(tag), false, 0, ++serial_}, lastAt_ ? std::max(now, lastAt_ + RetryDelayMs) : now, now + InviteLifeMs};
    }
    // Hive has no invite under the name just accepted (the inviter is not the leader): once more without a name.
    bool NoInvite(uint64_t now) {
        if (!Answers(now) || last_->any) return false;
        open_ = false;
        if (next_) return false;
        Again(*last_, true, 0, lastAt_ + RetryDelayMs);
        return true;
    }
    // Hive refused the accept as too fast: the same one again after its pause.
    bool TooFast(uint64_t now) {
        if (!Answers(now)) return false;
        open_ = false;
        if (next_) { next_->due = std::max(next_->due, now + RetryDelayMs); return true; }
        if (last_->resends >= MaxResends) return false;
        Again(*last_, last_->any, last_->resends + 1, now + RetryDelayMs);
        return true;
    }
    // "You joined ...": true when it answers an accept. A later "too quickly" is about something the player typed.
    bool Joined(uint64_t now) { const bool answers = Answers(now); open_ = false; return answers; }
    // The command to send now, if any. Sent() must follow.
    std::optional<Send> Tick(const Config& config, bool hive, uint64_t now) {
        if (!next_) return {};
        if (now > next_->until) return Lose(Drop::Late);
        if (Fresh(config.at, now) && (config.enabled != 1 || !config.count)) return Lose(Drop::Off);
        if (!hive || !Active(config, now)) return {};
        if (!Registered(config, next_->send.tag, now)) return Lose(Drop::NotListed);
        if (now < next_->due) return {};
        return next_->send;
    }
    // A send that failed stays and is tried on the next tick; an invite that came meanwhile is not touched.
    void Sent(const Send& send, bool success, uint64_t now) {
        if (!success) return;
        last_ = send; lastAt_ = now; open_ = true;
        if (next_ && next_->send.serial == send.serial) next_.reset();
    }
    Drop Dropped() { return std::exchange(dropped_, Drop::None); }

private:
    struct Item { Send send; uint64_t due = 0, until = 0; };
    std::optional<Item> next_;
    std::optional<Send> last_;
    uint64_t lastAt_ = 0, serial_ = 0;
    bool open_ = false;
    Drop dropped_ = Drop::None;
    bool Answers(uint64_t now) const { return open_ && last_ && now >= lastAt_ && now - lastAt_ <= ReplyMs; }
    void Again(const Send& send, bool any, int resends, uint64_t due) {
        next_ = Item{{any ? AcceptAnyCommand() : AcceptCommand(send.tag), send.tag, any, resends, ++serial_}, due, due + ReplyMs};
    }
    std::optional<Send> Lose(Drop why) { next_.reset(); dropped_ = why; return {}; }
};
}
