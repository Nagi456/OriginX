#pragma once
// The Windows side of PcPass.h: where the PC's key and the pass are kept, and asking the Worker for a new pass.
// The key: %ProgramData%\OriginX\pc.key, encrypted for this PC (DPAPI, any Windows user of the PC can open it, another PC
// cannot). The pass: %LOCALAPPDATA%\MyClient\pass.txt. Neither is ever written to a log.
#include "CapeClient.h"   // the HTTPS call (winsock before windows.h)
#include "PcPass.h"
#include <bcrypt.h>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace PcPass {

// GET /launcher/pass-key of the Worker (worker/src/pass.ts). It follows the Worker's SIGNING_KEY.
inline constexpr const char* WorkerKeyText = "4r5G5diVU9Rd-CJDIVElicf0PnXlMj-tDGyX9NlDfB4";

inline std::filesystem::path EnvFolder(const wchar_t* name)
{
    wchar_t text[MAX_PATH]{};
    const DWORD n = GetEnvironmentVariableW(name, text, MAX_PATH);
    return n && n < MAX_PATH ? std::filesystem::path(text) : std::filesystem::path();
}
inline std::filesystem::path PassFile() { return EnvFolder(L"LOCALAPPDATA") / L"MyClient" / L"pass.txt"; }
inline std::filesystem::path KeyFile() { return EnvFolder(L"ProgramData") / L"OriginX" / L"pc.key"; }

inline std::string ReadAll(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return text.size() > 65536 ? std::string() : text;
}
// In one step, so nobody reads half a file. The name carries the process: the launcher and the HUD may both write.
inline bool WriteAll(const std::filesystem::path& file, const std::string& text)
{
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    std::filesystem::path part = file;
    part += L"." + std::to_wstring(GetCurrentProcessId()) + L".new";
    { std::ofstream out(part, std::ios::binary | std::ios::trunc); out << text; if (!out.flush()) return false; }
    for (int i = 0; i < 10; ++i) {   // another OriginX part may be reading it right now
        if (MoveFileExW(part.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        Sleep(50);
    }
    std::filesystem::remove(part, ec);
    return false;
}

inline bool LoadPc(Pc& pc)
{
    const std::string raw = KeyBox::detail::Run(KeyBox::Bytes(ReadAll(KeyFile())), [](DATA_BLOB& from, DATA_BLOB& to) {
        return CryptUnprotectData(&from, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &to);
    });
    if (raw.size() != 32) return false;
    Key seed;
    std::memcpy(seed.data(), raw.data(), seed.size());
    pc = PcFromSeed(seed);
    return true;
}
// Only the launcher makes a key. A file that cannot be opened here (it came from another PC) is replaced.
inline bool LoadOrMakePc(Pc& pc)
{
    if (LoadPc(pc)) return true;
    Key seed;
    if (BCryptGenRandom(nullptr, seed.data(), static_cast<ULONG>(seed.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return false;
    const std::string box = KeyBox::Text(KeyBox::detail::Run(std::string(seed.begin(), seed.end()), [](DATA_BLOB& from, DATA_BLOB& to) {
        return CryptProtectData(&from, L"OriginX", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN | CRYPTPROTECT_LOCAL_MACHINE, &to);
    }));
    return !box.empty() && WriteAll(KeyFile(), box) && LoadPc(pc);
}

inline Saved LoadSaved() { return ReadSaved(ReadAll(PassFile())); }
inline Check CheckSaved(const std::string& release, Pass* out = nullptr)
{
    Pc pc; Key worker;
    const Saved saved = LoadSaved();
    if (saved.pass.empty()) return Check::Missing;
    if (!LoadPc(pc)) return Check::OtherPc;
    if (!KeyFromText(WorkerKeyText, worker)) return Check::Broken;
    return CheckPass(saved.pass, worker, pc.Name(), release, static_cast<int64_t>(std::time(nullptr)), saved.seen, out);
}

// Asks for a new pass and keeps it. action: "ask" or "move". A PC whose clock is wrong asks once more with the Worker's time.
inline Answer Ask(const Pc& pc, const std::string& token, const std::string& action)
{
    Answer a;
    int64_t at = static_cast<int64_t>(std::time(nullptr));
    for (int round = 0; round < 2; ++round) {
        int status = 0; std::string body;
        if (!CapeClient::Call(L"POST", L"/launcher/pass", token, RequestBody(pc, action, at, token), status, body)) status = 0;
        a = ReadAnswer(status, body);
        if (a.state != State::Clock) break;
        at = a.now;
    }
    const int64_t now = static_cast<int64_t>(std::time(nullptr));
    if (a.state == State::Ok) WriteAll(PassFile(), SavedText({a.pass, now, false}));
    else if (Refuses(a.state)) WriteAll(PassFile(), SavedText({"", now, a.state == State::OtherPc && !LoadSaved().pass.empty() ? true : LoadSaved().moved}));
    else if (Saved saved = LoadSaved(); !saved.pass.empty() && now > saved.seen) { saved.seen = now; WriteAll(PassFile(), SavedText(saved)); }
    return a;
}

} // namespace PcPass
