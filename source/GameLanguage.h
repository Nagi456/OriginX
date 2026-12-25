#pragma once
// Game Language (docs/superpowers/specs/2026-11-28-game-language-design.md): the game's languages in the order of its
// own language list (texts/languages.json), except Japanese first (user, 2026-11-30: 9th in the list was too far down to
// find), and the Switch key's rule. Shared by the HUD and the DLL.
#include <cstdint>
#include <cstring>
#include <iterator>
#include <string>
#include <string_view>

namespace MyClientGameLanguage {
struct Language { const char* code; const wchar_t* native; const wchar_t* english; };

inline constexpr Language kLanguages[] = {
    {"ja_JP", L"日本語", L"Japanese"},
    {"en_US", L"English (US)", L"English (US)"},
    {"en_GB", L"English (UK)", L"English (UK)"},
    {"de_DE", L"Deutsch", L"German"},
    {"es_ES", L"Español (España)", L"Spanish (Spain)"},
    {"es_MX", L"Español (México)", L"Spanish (Mexico)"},
    {"fr_FR", L"Français (France)", L"French (France)"},
    {"fr_CA", L"Français (Canada)", L"French (Canada)"},
    {"it_IT", L"Italiano", L"Italian"},
    {"ko_KR", L"한국어", L"Korean"},
    {"pt_BR", L"Português (Brasil)", L"Portuguese (Brazil)"},
    {"pt_PT", L"Português (Portugal)", L"Portuguese (Portugal)"},
    {"ru_RU", L"Русский", L"Russian"},
    {"zh_CN", L"简体中文", L"Chinese (Simplified)"},
    {"zh_TW", L"繁體中文", L"Chinese (Traditional)"},
    {"nl_NL", L"Nederlands", L"Dutch"},
    {"bg_BG", L"Български", L"Bulgarian"},
    {"cs_CZ", L"Čeština", L"Czech"},
    {"da_DK", L"Dansk", L"Danish"},
    {"el_GR", L"Ελληνικά", L"Greek"},
    {"fi_FI", L"Suomi", L"Finnish"},
    {"hu_HU", L"Magyar", L"Hungarian"},
    {"id_ID", L"Bahasa Indonesia", L"Indonesian"},
    {"nb_NO", L"Norsk bokmål", L"Norwegian"},
    {"pl_PL", L"Polski", L"Polish"},
    {"sk_SK", L"Slovenčina", L"Slovak"},
    {"sv_SE", L"Svenska", L"Swedish"},
    {"tr_TR", L"Türkçe", L"Turkish"},
    {"uk_UA", L"Українська", L"Ukrainian"},
};
inline constexpr int kLanguageCount = static_cast<int>(std::size(kLanguages));

// Index in kLanguages, or -1.
inline int Find(std::string_view code) {
    for (int i = 0; i < kLanguageCount; ++i)
        if (code == kLanguages[i].code) return i;
    return -1;
}
inline bool ValidCode(std::string_view code) { return Find(code) >= 0; }

// The game draws item counts in its pixel font (textures/font/default8.png) except in Japanese, Korean and Chinese,
// where it uses its smooth font. False for an unknown code (an older DLL), so the HUD keeps its own font then.
inline bool PixelDigits(std::string_view code) {
    return ValidCode(code) && code != "ja_JP" && code != "ko_KR" && code != "zh_CN" && code != "zh_TW";
}

// The Switch key goes to the language used before the current one; empty when there is none to go to.
inline std::string QuickSwitchTarget(std::string_view current, std::string_view previous) {
    if (!ValidCode(previous) || previous == current) return {};
    return std::string(previous);
}

// DLL side: a new request (number not 0 and not the one taken last) is taken once; `doneSeq` becomes its number and
// `code` the request's text, read up to its NUL or the field's end.
inline bool TakeRequest(const char (&request)[16], uint32_t requestSeq, uint32_t& doneSeq, std::string& code) {
    if (requestSeq == 0 || requestSeq == doneSeq) return false;
    const void* end = std::memchr(request, 0, sizeof request);
    code.assign(request, end ? static_cast<const char*>(end) - request : sizeof request);
    doneSeq = requestSeq;
    return true;
}
// Writes `code` into a 16-byte field, cut to 15 bytes and NUL-terminated.
inline void CopyCode(char (&out)[16], std::string_view code) {
    const size_t n = code.size() < sizeof out - 1 ? code.size() : sizeof out - 1;
    std::memcpy(out, code.data(), n);
    std::memset(out + n, 0, sizeof out - n);
}
// HUD: 0 = unknown (no fresh word from the DLL), 1 = switchable, 2 = not available on this build, 3 = switchable but the
// last request was refused, 4 = the DLL speaks another channel version (the game was started before an update: restart).
// `flags` are FeatureData.h's LangSwitchable (1) | LangFailed (2).
inline int HudState(bool fresh, uint32_t flags, bool otherVersion) {
    if (otherVersion) return 4;
    if (!fresh) return 0;
    if (!(flags & 1u)) return 2;
    return (flags & 2u) ? 3 : 1;
}
inline bool CanSwitch(int state) { return state == 1 || state == 3; }
// The line shown (detail page and toast) for a state in which nothing can be switched; nullptr when switching works.
inline const wchar_t* StateNote(int state) {
    switch (state) {
    case 0: return L"Waiting for the game";
    case 2: return L"Not available on this game version yet";
    case 4: return L"Restart Minecraft to use this";
    default: return nullptr;
    }
}
// HUD: the language to treat as current. The one last asked for (number `requestedSeq`, at `requestedAt` ms) until the
// DLL reports it ran that request (`appliedSeq`), or 5 s pass; then the game's own (`current`).
inline std::string ShownLanguage(std::string_view current, std::string_view requested, uint32_t requestedSeq,
                                 uint32_t appliedSeq, uint64_t requestedAt, uint64_t now) {
    if (requestedSeq && appliedSeq != requestedSeq && !requested.empty() && now >= requestedAt && now - requestedAt <= 5000)
        return std::string(requested);
    return std::string(current);
}
// DLL: a switch counts only when the game's own option reads back the code asked for.
inline bool GameTook(std::string_view asked, std::string_view after) { return !asked.empty() && asked == after; }
// DLL: the verdict on one switch. `threw`: setLanguage threw. `readBack`: getLanguage afterwards returned `after` (false when
// it threw: the set went through, so it counts as switched and the next read shows the truth).
inline bool SwitchFailed(bool threw, bool readBack, std::string_view asked, std::string_view after) {
    return threw || (readBack && !GameTook(asked, after));
}

// HUD: one press (from the list or the Switch key), followed until the game answers.
struct Press {
    std::string code;            // the language asked for; empty = no press
    std::string previousBefore;  // the Switch key's "before" language at the press, put back if the switch fails
    uint64_t pressedAt = 0;      // ms
    uint32_t seq = 0;            // its number in the channel; 0 = not sent yet (the channel's lock was busy)
};
enum class PressStep { Idle, Send, Wait, Switched, Refused, NoAnswer, Busy };
// Send: try to write it (again). Busy: it could not be written within 1 s. Switched / Refused: the DLL ran it (`flags`
// LangFailed = refused). NoAnswer: not run within 5 s.
inline PressStep Step(const Press& p, uint32_t appliedSeq, uint32_t flags, uint64_t now) {
    if (p.code.empty()) return PressStep::Idle;
    const uint64_t age = now >= p.pressedAt ? now - p.pressedAt : 0;
    if (!p.seq) return age <= 1000 ? PressStep::Send : PressStep::Busy;
    if (appliedSeq == p.seq) return (flags & 2u) ? PressStep::Refused : PressStep::Switched;
    return age > 5000 ? PressStep::NoAnswer : PressStep::Wait;
}
}  // namespace MyClientGameLanguage
