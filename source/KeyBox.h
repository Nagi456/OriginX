#pragma once
// The launcher's login key as Windows keeps secrets (DPAPI): only the same Windows user on the same PC can open it again, so
// an account.json that is given away or lands in a backup is of no use to anyone. The box is Base64 text ("tokenBox"), read
// by the HUD and written by launcher 66 and later. A program running as the same user can still open it.
#include <cstdint>
#include <string>
#ifdef _WIN32
#ifndef _WINDOWS_
#include <winsock2.h>   // before windows.h, for the files that need it
#include <windows.h>
#endif
#include <wincrypt.h>
#endif

namespace KeyBox {

inline std::string Text(const std::string& bytes)
{
    static constexpr char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        std::uint32_t three = 0;
        for (std::size_t k = 0; k < 3; ++k) three = three << 8 | (i + k < bytes.size() ? static_cast<unsigned char>(bytes[i + k]) : 0u);
        for (std::size_t k = 0; k < 4; ++k) out += i + k <= bytes.size() ? letters[three >> (18 - 6 * k) & 63] : '=';
    }
    return out;
}
// "" for anything Text() does not make.
inline std::string Bytes(const std::string& text)
{
    if (text.size() % 4) return {};
    std::string out;
    std::uint32_t bits = 0;
    int have = 0;
    for (const char c : text) {
        const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (v < 0) break;
        bits = bits << 6 | static_cast<std::uint32_t>(v);
        if ((have += 6) >= 8) out += static_cast<char>(bits >> (have -= 8) & 255);
    }
    return Text(out) == text ? out : std::string();
}

#ifdef _WIN32
namespace detail {
template <class Call> inline std::string Run(const std::string& in, Call&& call)
{
    if (in.empty()) return {};
    DATA_BLOB from{static_cast<DWORD>(in.size()), reinterpret_cast<BYTE*>(const_cast<char*>(in.data()))}, to{};
    if (!call(from, to) || !to.pbData) return {};
    std::string out(reinterpret_cast<const char*>(to.pbData), to.cbData);
    SecureZeroMemory(to.pbData, to.cbData);
    LocalFree(to.pbData);
    return out;
}
}  // namespace detail
// "" when Windows cannot do it (the launcher then keeps the key as before).
inline std::string Seal(const std::string& key)
{
    return Text(detail::Run(key, [](DATA_BLOB& from, DATA_BLOB& to) {
        return CryptProtectData(&from, L"OriginX", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &to);
    }));
}
// "" for another user's or PC's box, or a damaged one.
inline std::string Open(const std::string& box)
{
    return detail::Run(Bytes(box), [](DATA_BLOB& from, DATA_BLOB& to) {
        return CryptUnprotectData(&from, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &to);
    });
}
#else
inline std::string Seal(const std::string&) { return {}; }
inline std::string Open(const std::string&) { return {}; }
#endif

}  // namespace KeyBox
