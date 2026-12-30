// JsonFind.h against the std::regex patterns it replaced: the same answers for short texts of all kinds.
#include "JsonFind.h"
#include <cassert>
#include <iostream>
#include <random>
#include <regex>

int main()
{
    const std::regex text("\"k\"\\s*:\\s*\"((?:[^\"\\\\]|\\\\.)*)\""), number("\"k\"\\s*:\\s*(-?[0-9.eE+-]+)"),
        filled("\"k\"\\s*:\\s*\"((?:[^\"\\\\]|\\\\.)+)\""), three("\"k\"\\s*:\\s*\\[\\s*(\\d+)\\s*,\\s*(\\d+)\\s*,\\s*(\\d+)\\s*\\]");
    const char* pieces[] = {"\"k\"", "\"k\"", "\"k\":", "\"k\" : \"", "\"k\":[1, 2,3]", "\"k\":[", ":", "\"", "\"", "\\", "\\\"", "\\\\", " ", "\n", "\r", "\t\v\f",
                            "k", "12", "-1.5e+3", "-", "1", ",", ",", "]", "[", "{", "}", "\xE3\x81\x82", "a", "\\u00a7"};
    std::mt19937 random(362);
    int found[4]{};
    for (int round = 0; round < 60000; ++round) {
        std::string s;
        for (unsigned n = random() % 14; n; --n) s += pieces[random() % std::size(pieces)];
        std::smatch m;
        JsonFind::Found f;
        const auto same = [&](const std::regex& re, bool got, int which) {
            const bool want = std::regex_search(s, m, re);
            if (want != got || (want && which < 3 && (m[1].str() != f.value || size_t(m.position(0)) != f.begin || f.begin + size_t(m.length(0)) != f.end))) {
                std::cerr << "differs (" << which << "): " << s << "\n";
                std::abort();
            }
            found[which] += want;
        };
        same(text, JsonFind::Text(s, "k", f), 0);
        same(filled, JsonFind::Filled(s, "k", f), 1);
        same(number, JsonFind::Number(s, "k", f), 2);
        std::string v[3];
        const bool got = JsonFind::Three(s, "k", v);
        same(three, got, 3);
        if (got) assert(v[0] == m[1].str() && v[1] == m[2].str() && v[2] == m[3].str());
    }
    for (int n : found) assert(n > 300);   // the texts do hold what is looked for
    std::cout << "PASS: the same as std::regex (" << found[0] << " " << found[1] << " " << found[2] << " " << found[3] << " found)\n";
}
