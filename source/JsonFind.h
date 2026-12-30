#pragma once
// One value of a small JSON text by its key, read from the front without a call for every letter. std::regex did this until
// test362, and it goes one call deeper with each letter it matches: one resource pack with a description of about 3,600
// letters ended the HUD at every start. The answers are the same (tests/json_find.cpp compares the two).
#include <cstddef>
#include <string>

namespace JsonFind {

struct Found {
    std::size_t begin = 0, end = 0;   // from the key's first quote to behind the value
    std::string value;                // as it stands in the text: escapes are kept
};

inline bool Digit(char c) { return c >= '0' && c <= '9'; }
inline std::size_t Skip(const std::string& text, std::size_t at)
{
    while (at < text.size() && (text[at] == ' ' || (text[at] >= '\t' && text[at] <= '\r'))) ++at;
    return at;
}
// The place of the value behind the next `"key" :` from `from` on; `from` becomes where to go on looking.
inline bool Next(const std::string& text, const std::string& quoted, std::size_t& from, std::size_t& begin, std::size_t& value)
{
    while ((begin = text.find(quoted, from)) != std::string::npos) {
        from = begin + 1;
        const std::size_t colon = Skip(text, begin + quoted.size());
        if (colon < text.size() && text[colon] == ':') { value = Skip(text, colon + 1); return true; }
    }
    return false;
}

// "key": "text". `Wanted` may refuse a value; the next one is looked at then.
template <class Wanted>
inline bool Text(const std::string& text, const char* key, Found& out, Wanted&& wanted, std::size_t from = 0)
{
    const std::string quoted = '"' + std::string(key) + '"';
    std::size_t begin = 0, at = 0;
    while (Next(text, quoted, from, begin, at)) {
        if (at >= text.size() || text[at] != '"') continue;
        std::size_t i = at + 1;
        while (i < text.size() && text[i] != '"') {
            if (text[i] == '\\' && (++i >= text.size() || text[i] == '\n' || text[i] == '\r')) { i = text.size(); break; }
            ++i;
        }
        if (i >= text.size()) continue;
        out = {begin, i + 1, text.substr(at + 1, i - at - 1)};
        if (wanted(out.value)) return true;
    }
    return false;
}
inline bool Text(const std::string& text, const char* key, Found& out, std::size_t from = 0)
{
    return Text(text, key, out, [](const std::string&) { return true; }, from);
}
// The same, but an empty one does not count.
inline bool Filled(const std::string& text, const char* key, Found& out, std::size_t from = 0)
{
    return Text(text, key, out, [](const std::string& value) { return !value.empty(); }, from);
}

// "key": 12.5 (the letters a number is made of; whether they make one is for the caller to see)
inline bool Number(const std::string& text, const char* key, Found& out, std::size_t from = 0)
{
    const std::string quoted = '"' + std::string(key) + '"';
    std::size_t begin = 0, at = 0;
    while (Next(text, quoted, from, begin, at)) {
        std::size_t end = at;
        while (end < text.size() && (Digit(text[end]) || text[end] == '.' || text[end] == 'e' || text[end] == 'E' ||
                                     text[end] == '+' || text[end] == '-')) ++end;
        if (end == at) continue;
        out = {begin, end, text.substr(at, end - at)};
        return true;
    }
    return false;
}

// "key": [1, 2, 3]
inline bool Three(const std::string& text, const char* key, std::string (&out)[3], std::size_t from = 0)
{
    const std::string quoted = '"' + std::string(key) + '"';
    std::size_t begin = 0, at = 0;
    while (Next(text, quoted, from, begin, at)) {
        if (at >= text.size() || text[at] != '[') continue;
        int n = 0;
        for (; n < 3; ++n) {
            const std::size_t first = Skip(text, at + 1);
            std::size_t end = first;
            while (end < text.size() && Digit(text[end])) ++end;
            at = Skip(text, end);
            if (end == first || at >= text.size() || text[at] != (n < 2 ? ',' : ']')) break;
            out[n] = text.substr(first, end - first);
        }
        if (n == 3) return true;
    }
    return false;
}

}  // namespace JsonFind
