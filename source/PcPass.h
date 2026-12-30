#pragma once
// One PC per Discord account (docs/superpowers/specs/2026-12-29-one-pc-pass-design.md): the PC's own key and the pass the
// Worker (worker/src/pass.ts) gives for it. The launcher asks for the pass; the launcher, the HUD and the DLL check it here,
// so all three follow the same rules. Pure and tested in tests/pc_pass.cpp; the files and the request are in PcPassWin.h.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "launcher/vendor/monocypher/monocypher_unity.h"
#include "launcher/vendor/nlohmann/json.hpp"

namespace PcPass {

using Key = std::array<uint8_t, 32>;

inline std::string ToText(const uint8_t* bytes, size_t size)   // base64url without '='
{
    static constexpr char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    uint32_t bits = 0; int have = 0;
    for (size_t i = 0; i < size; ++i)
        for (bits = bits << 8 | bytes[i], have += 8; have >= 6;) out += letters[bits >> (have -= 6) & 63];
    if (have) out += letters[bits << (6 - have) & 63];
    return out;
}
inline bool FromText(const std::string& text, std::string& out)
{
    out.clear();
    uint32_t bits = 0; int have = 0;
    for (const char c : text) {
        const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '-' ? 62 : c == '_' ? 63 : -1;
        if (v < 0) return false;
        bits = bits << 6 | static_cast<uint32_t>(v);
        if ((have += 6) >= 8) out += static_cast<char>(bits >> (have -= 8) & 255);
    }
    return ToText(reinterpret_cast<const uint8_t*>(out.data()), out.size()) == text;
}
inline bool KeyFromText(const std::string& text, Key& key)
{
    std::string raw;
    if (!FromText(text, raw) || raw.size() != key.size()) return false;
    std::memcpy(key.data(), raw.data(), key.size());
    return true;
}

struct Pc {
    Key seed{}, pub{};
    std::string Name() const { return ToText(pub.data(), pub.size()); }
};
inline Pc PcFromSeed(const Key& seed)
{
    Pc pc; pc.seed = seed;
    Key copy = seed;   // the call wipes the seed it is given
    uint8_t secret[64];
    crypto_ed25519_key_pair(secret, pc.pub.data(), copy.data());
    crypto_wipe(secret, sizeof secret);
    return pc;
}
// The body of POST /launcher/pass. action: "ask" or "move" (use this PC instead).
inline std::string RequestBody(const Pc& pc, const std::string& action, int64_t at, const std::string& token)
{
    const std::string text = "OriginX-pc-v1\n" + action + "\n" + std::to_string(at) + "\n" + token;
    Key copy = pc.seed;
    uint8_t secret[64], pub[32], sig[64];
    crypto_ed25519_key_pair(secret, pub, copy.data());
    crypto_ed25519_sign(sig, secret, reinterpret_cast<const uint8_t*>(text.data()), text.size());
    crypto_wipe(secret, sizeof secret);
    return "{\"pc\":\"" + pc.Name() + "\",\"action\":\"" + action + "\",\"at\":" + std::to_string(at) + ",\"sig\":\"" + ToText(sig, sizeof sig) + "\"}";
}

enum class Check { Ok, Missing, Broken, OtherPc, Expired, ClockBack, Channel };
struct Pass { std::string user, pc; std::vector<std::string> channels; int64_t from = 0, until = 0; };

inline constexpr int64_t ClockSlack = 600;

// Which channel a build needs: "r58-test391" is given out on test, and the same files later on early; "r59" is for everyone.
// A build made by hand ("dev") checks like a general one.
inline bool BuildAllowed(const std::string& release, const std::vector<std::string>& channels)
{
    const auto has = [&](const char* name) { return std::find(channels.begin(), channels.end(), name) != channels.end(); };
    return release.find("-test") != std::string::npos ? has("test") || has("early") : has("stable");
}

// seen: the latest time this PC was known to be at (0 = unknown); a clock put back before it does not make a pass last longer.
inline Check CheckPass(const std::string& text, const Key& workerKey, const std::string& pcName, const std::string& release,
                       int64_t now, int64_t seen, Pass* out = nullptr)
{
    if (text.empty()) return Check::Missing;
    const size_t a = text.find('.'), b = a == std::string::npos ? a : text.find('.', a + 1);
    if (text.size() > 4096 || b == std::string::npos || text.substr(0, a) != "p1") return Check::Broken;
    const std::string payload = text.substr(a + 1, b - a - 1), message = "OriginX-pass-v1\n" + payload;
    std::string sig, raw;
    if (!FromText(text.substr(b + 1), sig) || sig.size() != 64 || !FromText(payload, raw) ||
        crypto_ed25519_check(reinterpret_cast<const uint8_t*>(sig.data()), workerKey.data(), reinterpret_cast<const uint8_t*>(message.data()), message.size()) != 0)
        return Check::Broken;
    const auto doc = nlohmann::json::parse(raw, nullptr, false);
    if (!doc.is_object() || !doc.contains("sub") || !doc["sub"].is_string() || !doc.contains("pc") || !doc["pc"].is_string() ||
        !doc.contains("ch") || !doc["ch"].is_array() || !doc.contains("iat") || !doc["iat"].is_number_integer() ||
        !doc.contains("exp") || !doc["exp"].is_number_integer()) return Check::Broken;
    Pass pass{doc["sub"].get<std::string>(), doc["pc"].get<std::string>(), {}, doc["iat"].get<int64_t>(), doc["exp"].get<int64_t>()};
    for (const auto& c : doc["ch"]) if (c.is_string()) pass.channels.push_back(c.get<std::string>());
    if (out) *out = pass;
    if (pass.pc != pcName) return Check::OtherPc;
    if (now + ClockSlack < std::max(pass.from, seen)) return Check::ClockBack;
    if (now >= pass.until) return Check::Expired;
    return BuildAllowed(release, pass.channels) ? Check::Ok : Check::Channel;
}

// ---- what the Worker answers
enum class State { Ok, OtherPc, Blocked, NotMember, Login, Clock, NoAnswer };
struct Answer { State state = State::NoAnswer; std::string pass, preview; int64_t moveAt = 0, now = 0; };
inline Answer ReadAnswer(int status, const std::string& body)
{
    Answer a;
    if (status == 401) { a.state = State::Login; return a; }
    if (status != 200 && status != 409) return a;
    const auto doc = nlohmann::json::parse(body, nullptr, false);
    if (!doc.is_object()) return a;
    const auto text = [&](const char* k) { return doc.contains(k) && doc[k].is_string() ? doc[k].get<std::string>() : std::string(); };
    const auto number = [&](const char* k) { return doc.contains(k) && doc[k].is_number_integer() ? doc[k].get<int64_t>() : int64_t(0); };
    const std::string state = text("state");
    a.pass = text("pass"); a.preview = text("preview"); a.moveAt = number("moveAt"); a.now = number("now");
    if (state == "ok" && !a.pass.empty()) a.state = State::Ok;
    else if (state == "other-pc") a.state = State::OtherPc;
    else if (state == "blocked") a.state = State::Blocked;
    else if (state == "not-member") a.state = State::NotMember;
    else if (state == "clock" && a.now > 0) a.state = State::Clock;
    return a;
}
// The Worker said no: a pass still saved here must not be used. No answer (or a login that ran out) leaves it to the saved one.
inline bool Refuses(State s) { return s == State::OtherPc || s == State::Blocked || s == State::NotMember; }

// ---- pass.txt: the pass ("moved" once another PC took over), then the latest time this PC was seen at
struct Saved { std::string pass; int64_t seen = 0; bool moved = false; };
inline std::string SavedText(const Saved& s) { return (s.moved ? "moved" : s.pass) + "\n" + std::to_string(s.seen) + "\n"; }
inline Saved ReadSaved(const std::string& text)
{
    Saved s;
    const size_t end = text.find_first_of("\r\n");
    const std::string first = text.substr(0, end);
    s.moved = first == "moved";
    if (first.compare(0, 3, "p1.") == 0) s.pass = first;
    if (end != std::string::npos) s.seen = std::strtoll(text.c_str() + end, nullptr, 10);
    return s;
}

} // namespace PcPass
