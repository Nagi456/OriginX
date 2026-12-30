#pragma once
// A copy of the few game files the HUD's icons need (item / block textures, the texture lists, the .lang files),
// made by the DLL inside the game. Xbox-app (GDK) installs protect their Content folder: the launcher already
// cannot read Minecraft.Windows.exe there (it attaches instead), and the HUD, a normal process, could not read
// data\resource_packs either, so every icon (Armor HUD, Shulker Preview, Block Details and its tool) was a letter.
// The game process itself reads those files, so the DLL copies them to
//   %LOCALAPPDATA%\MyClient\game-data\<key>\data\resource_packs\<pack>\...
// (the same layout as the game folder: the HUD passes the mirror's root wherever it passed the game folder).
// stamp.txt holds "<game folder>|<exe size>|<exe write time>"; an early or partial copy has a suffix and is redone next start.
#include <string>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
#include <utility>
#include <string_view>
#include <limits>
#ifdef _WIN32
#include <windows.h>
#else
#include <codecvt>
#include <cwctype>
#include <locale>
#endif

namespace MyClientGameData {

// A complete published stamp, including intentionally usable early/partial copies.
inline bool ValidStamp(std::string_view stamp) {
    if (stamp.size() > 4096 || stamp.substr(0, 3) != "v6|") return false;
    stamp.remove_prefix(3);
    const auto pathEnd = stamp.find('|');
    if (pathEnd == 0 || pathEnd == stamp.npos) return false;
    if (stamp.substr(0, pathEnd).find_first_of("\r\n\0", 0, 3) != stamp.npos) return false;
    stamp.remove_prefix(pathEnd + 1);
    for (unsigned field = 0; field < 2; ++field) {
        const auto end = stamp.find('|');
        const auto number = stamp.substr(0, end);
        uint64_t value = 0;
        if (number.empty()) return false;
        for (const unsigned char c : number) {
            if (c < '0' || c > '9' || value > ((std::numeric_limits<uint64_t>::max)() - (c - '0')) / 10) return false;
            value = value * 10 + c - '0';
        }
        if (!value) return false;
        if (field == 0) {
            if (end == stamp.npos) return false;
            stamp.remove_prefix(end + 1);
        } else {
            return end == stamp.npos || stamp.substr(end) == "|early" || stamp.substr(end) == "|partial";
        }
    }
    return false;
}

inline bool EndsWith(const std::string& s, const char* tail)
{
    const std::string t(tail);
    return s.size() >= t.size() && s.compare(s.size() - t.size(), t.size(), t) == 0;
}
inline bool StartsWith(const std::string& s, const char* head) { return s.rfind(head, 0) == 0; }

struct BrEntry { std::string name; uint32_t offset, size; };

// Offsets are relative to the payload AFTER the entire table, not to the file start.
// Validate every record before exposing any: a bad later entry invalidates the whole archive.
inline bool ParseBrArchive(const uint8_t* data, size_t len, std::vector<BrEntry>& out, size_t& dataStart)
{
    out.clear(); dataStart = 0;
    constexpr uint8_t magic[] = {0x7d, 0x27, 0x25, 0xb1, 0xa0, 0x52, 0x70, 0x26};
    if (!data || len < 16 || std::memcmp(data, magic, sizeof magic) != 0) return false;
    const auto u32 = [](const uint8_t* p) {
        return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
    };
    const uint32_t count = u32(data + 8);
    if (u32(data + 12) != 1 || count > (len - 16) / 256) return false;
    const size_t start = 16 + size_t(count) * 256;
    std::vector<BrEntry> entries;
    entries.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        const auto* record = data + 16 + i * 256;
        const size_t length = record[0];
        if (!length || length > 247) return false;
        for (size_t j = 1; j <= length; ++j)
            if (record[j] == 0 || record[j] > 0x7f) return false; // names are ASCII, not NUL-terminated
        std::string name(reinterpret_cast<const char*>(record + 1), length);
        if (name.find_first_of("/\\:") != std::string::npos || name.find("..") != std::string::npos) return false;
        const uint32_t offset = u32(record + 248), size = u32(record + 252);
        // Subtraction avoids wraparound for hostile u32 offsets/sizes and on 32-bit hosts.
        if (offset > len - start || size > len - start - offset) return false;
        entries.push_back({std::move(name), offset, size});
    }
    out.swap(entries); dataStart = start;
    return true;
}

inline std::string BrArchiveDir(const std::string& relInPack)
{
    if (!StartsWith(relInPack, "__brarchive/") || !EndsWith(relInPack, ".brarchive")) return {};
    const std::string dir = relInPack.substr(12, relInPack.size() - 12 - 10);
    if (dir.empty() || dir.find_first_of("\\:") != std::string::npos) return {};
    size_t begin = 0;
    do {
        const size_t end = dir.find('/', begin);
        const std::string part = dir.substr(begin, end == std::string::npos ? end : end - begin);
        if (part.empty() || part == "." || part == "..") return {};
        if (end == std::string::npos) break;
        begin = end + 1;
    } while (true);
    return dir;
}

// Potion Effects: the game's effect pictures and their frame, and its letters. Block Details: the hearts.
inline bool EffectArt(const std::string& rel)
{
    constexpr std::string_view ui = "textures/ui/";
    if (rel == "font/default8.png" || rel == "textures/ui/hud_mob_effect_background.png") return true;
    if (rel == "textures/ui/heart.png" || rel == "textures/ui/heart_half.png" || rel == "textures/ui/heart_background.png") return true;
    return StartsWith(rel, "textures/ui/") && EndsWith(rel, "_effect.png") && rel.find('/', ui.size()) == std::string::npos;
}

// Home Screen's background: the title screen's six panorama pictures, for the packs that leave some (or all) to the game.
inline bool PanoramaArt(const std::string& rel)
{
    constexpr std::string_view head = "textures/ui/panorama_";
    return rel.size() == head.size() + 5 && StartsWith(rel, "textures/ui/panorama_") && EndsWith(rel, ".png") &&
           rel[head.size()] >= '0' && rel[head.size()] <= '5';
}

// Whether a file of a pack (path inside the pack, '/' separated, lower case) is copied.
inline bool Wanted(const std::string& rel)
{
    if (rel == "blocks.json" || rel == "manifest.json" || rel == "pack_icon.png" ||
        rel == "textures/item_texture.json" || rel == "textures/terrain_texture.json" || rel == "texts/languages.json")
        return true;
    if (StartsWith(rel, "texts/")) return EndsWith(rel, ".lang") && rel.find('/', 6) == std::string::npos;
    const bool picture = EndsWith(rel, ".png") || EndsWith(rel, ".tga");
    if (!picture) return false;
    if (StartsWith(rel, "textures/entity/") || StartsWith(rel, "textures/items/") || StartsWith(rel, "textures/blocks/")) return true;
    return StartsWith(rel, "textures/ui/empty_armor_slot_") || EffectArt(rel) || PanoramaArt(rel);
}

inline bool Priority(const std::string& rel)
{
    return StartsWith(rel, "textures/items/") || StartsWith(rel, "textures/ui/empty_armor_slot") ||
           StartsWith(rel, "textures/blocks/") || rel == "textures/item_texture.json" ||
           rel == "textures/terrain_texture.json" || rel == "blocks.json" || EffectArt(rel) || PanoramaArt(rel);
}

inline std::string MirrorKey(std::wstring gameDir)
{
    const auto end = gameDir.find_last_not_of(L"\\/");
    if (end == std::wstring::npos) return {};
    gameDir.resize(end + 1);
#ifdef _WIN32
    const int length = static_cast<int>(gameDir.size());
    const int lowerLength = LCMapStringW(LOCALE_INVARIANT, LCMAP_LOWERCASE, gameDir.data(), length, nullptr, 0);
    if (!lowerLength) return {};
    std::wstring lower(lowerLength, L'\0');
    if (!LCMapStringW(LOCALE_INVARIANT, LCMAP_LOWERCASE, gameDir.data(), length, lower.data(), lowerLength)) return {};
    const int byteCount = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, lower.data(), lowerLength, nullptr, 0, nullptr, nullptr);
    if (!byteCount) return {};
    std::string utf8(byteCount, '\0');
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, lower.data(), lowerLength, utf8.data(), byteCount, nullptr, nullptr))
        return {};
#else
    for (wchar_t& c : gameDir) c = static_cast<wchar_t>(std::towlower(c));
    const auto utf8 = std::wstring_convert<std::codecvt_utf8<wchar_t>, wchar_t>().to_bytes(gameDir);
#endif
    uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : utf8) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    std::string key(16, '0');
    for (auto it = key.rbegin(); it != key.rend(); ++it, hash >>= 4)
        *it = "0123456789abcdef"[hash & 15];
    return key;
}

}  // namespace MyClientGameData

#ifdef _WIN32
#include <filesystem>
#include <fstream>
#include <iterator>

namespace MyClientGameData {
namespace fs = std::filesystem;

inline fs::path MirrorBase()
{
    wchar_t base[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return {};
    return fs::path(base) / L"MyClient" / L"game-data";
}

inline fs::path MirrorRoot(const std::wstring& gameDir)
{
    if (gameDir.empty()) return {};
    const auto key = MirrorKey(gameDir);
    const auto base = MirrorBase();
    return key.empty() || base.empty() ? fs::path{} : base / key;
}

inline std::string ReadStamp(const fs::path& root)
{
    HANDLE file = CreateFileW((root / L"stamp.txt").c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return {};
    char bytes[4097]; DWORD read = 0;
    const bool ok = ReadFile(file, bytes, sizeof(bytes), &read, nullptr) != FALSE;
    CloseHandle(file);
    const std::string stamp = ok ? std::string(bytes, read) : std::string();
    return ValidStamp(stamp) ? stamp : std::string();
}

inline bool WriteStamp(const fs::path& root, const std::string& stamp) {
    if (!ValidStamp(stamp)) return false;
    const auto temp = root / (L"stamp-" + std::to_wstring(GetCurrentProcessId()) + L".tmp");
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool ok = WriteFile(file, stamp.data(), static_cast<DWORD>(stamp.size()), &written, nullptr) &&
              written == stamp.size() && FlushFileBuffers(file);
    if (!CloseHandle(file)) ok = false;
    if (ok) ok = MoveFileExW(temp.c_str(), (root / L"stamp.txt").c_str(),
                              MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    if (!ok) DeleteFileW(temp.c_str());
    return ok;
}

// True when the vanilla pack's item pictures sit as loose files there. 26.x keeps them inside __brarchive files,
// so a game folder that can be read (an install registered from a plain folder) still has none (r57-test56: no
// HUD icon at all on such an install, because the HUD read the game folder instead of the DLL's extracted copy).
inline bool HasLooseItemTextures(const std::wstring& root)
{
    std::error_code ec;
    return fs::is_directory(fs::path(root) / L"data" / L"resource_packs" / L"vanilla" / L"textures" / L"items", ec);
}

// The folder the HUD reads game textures from: the DLL's finished copy when there is one, else the game folder.
// The copy comes first: it holds the loose files and the pictures taken out of __brarchive. A game
// folder with a textures\items folder can still miss most pictures (2026-11-19, test59, 26.51.1:
// MyClient\game\26.51.1 was chosen and empty_armor_slot_* and copper_chestplate were all missing).
inline std::wstring TextureFolder(const std::wstring& gameDir, const fs::path& root, const std::string& stamp)
{
    std::error_code ec;
    if (!root.empty() && ValidStamp(stamp) && fs::is_directory(root / L"data" / L"resource_packs", ec))
        return root.wstring();
    return gameDir;
}
}  // namespace MyClientGameData
#endif
