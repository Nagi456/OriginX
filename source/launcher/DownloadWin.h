#pragma once
#include "../Lang.h"
#include <winhttp.h>
#include "Updates.h"
#include "Channels.h"
#include "GameVersions.h"
#include <atomic>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>
namespace MyClientLauncher {
// HTTPS and normal Windows certificate verification; only our release assets and the
// public version list are accepted as initial URLs. Redirects must remain HTTPS.
// got: the bytes so far, for a progress display.
inline void DownloadHttps(const std::string& url, const fs::path& destination, uint64_t limit, std::atomic<uint64_t>* got = nullptr)
{
    // The public releases, the version list, or a signed link the Worker gave to a channel's file after a role check.
    if (!ReleaseUrl(url) && !SignedFileUrl(url) && url != VersionDbUrl) throw std::runtime_error(Lang::T("許可されていない更新配布先です。", "This update source is not allowed."));
    const std::wstring wide(url.begin(), url.end());
    URL_COMPONENTS parts{}; parts.dwStructSize = sizeof parts;
    parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(wide.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS)
        throw std::runtime_error(Lang::T("更新URLが不正です。", "Invalid update URL."));
    // (a signed link carries its expiry and signature in the part after the path)
    const std::wstring requestPath = std::wstring(parts.lpszUrlPath, parts.dwUrlPathLength) + std::wstring(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    struct HttpHandle { HINTERNET value; ~HttpHandle() { if (value) WinHttpCloseHandle(value); } };
    HttpHandle session{WinHttpOpen(L"MyClient/1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.value || !WinHttpSetTimeouts(session.value, 10000, 10000, 15000, 15000))
        throw std::runtime_error(Lang::T("更新通信を開始できません。", "Cannot start the update connection."));
    HttpHandle connection{WinHttpConnect(session.value, std::wstring(parts.lpszHostName, parts.dwHostNameLength).c_str(), parts.nPort, 0)};
    if (!connection.value) throw std::runtime_error(Lang::T("更新配布先に接続できません。", "Cannot connect to the update source."));
    HttpHandle request{WinHttpOpenRequest(connection.value, L"GET", requestPath.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)};
    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    if (!request.value || !WinHttpSetOption(request.value, WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof redirect) ||
        !WinHttpSendRequest(request.value, L"Cache-Control: no-cache\r\n", static_cast<DWORD>(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.value, nullptr)) throw std::runtime_error(Lang::T("更新一覧またはOriginXのファイルを取得できません。接続を確認してください。", "Cannot get the update list or OriginX's files. Check your connection."));
    DWORD status = 0, size = sizeof status;
    if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX) || status != 200)
        throw std::runtime_error(Lang::T("更新配布先から取得できません。HTTP ", "Cannot download from the update source. HTTP ") + std::to_string(status) + Lang::T("（未公開の場合もあります）。", " (it may not be published yet)."));
    std::ofstream out(destination, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error(Lang::T("ダウンロード保存先を開けません。", "Cannot open the download location."));
    uint64_t total = 0;
    const auto start = GetTickCount64();
    char buffer[65536];
    for (;;)
    {
        DWORD read = 0;
        if (!WinHttpReadData(request.value, buffer, sizeof buffer, &read)) throw std::runtime_error(Lang::T("ダウンロードが中断されました。", "The download was interrupted."));
        if (!read) break;
        total += read;
        if (got) *got = total;
        if (total > limit || GetTickCount64() - start > 300000) throw std::runtime_error(Lang::T("ダウンロードのサイズまたは時間が上限を超えました。", "The download exceeded the size or time limit."));
        out.write(buffer, read);
        if (!out) throw std::runtime_error(Lang::T("更新ファイルの書き込みに失敗しました。", "Writing the update file failed."));
    }
    out.close();
    if (!out || total == 0) throw std::runtime_error(Lang::T("更新ファイルの保存に失敗しました。", "Saving the update file failed."));
}

struct WinHttpHandle
{
    HINTERNET value = nullptr;
    ~WinHttpHandle() { if (value) WinHttpCloseHandle(value); }
};

inline std::string AsciiHeader(const wchar_t* text)
{
    std::string out;
    for (; text && *text; ++text) out += (*text > 0 && *text < 128) ? static_cast<char>(*text) : '?';
    return out;
}

// One piece of a game package (PackageDownload::Plan), written at its place in the file. Returns what went wrong
// ("" when the piece is complete) so the caller can try it again; a failed write (the disk) throws instead.
inline std::string FetchPackagePiece(HINTERNET connection, const std::wstring& path, bool secure, const PackageDownload::Piece& piece,
                                     unsigned long long total, HANDLE file, std::vector<char>& buffer, unsigned long long& got,
                                     std::atomic<unsigned long long>& done, const std::atomic<bool>& stop)
{
    WinHttpHandle request{WinHttpOpenRequest(connection, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                             secure ? WINHTTP_FLAG_SECURE : 0)};
    const std::wstring range = L"Range: bytes=" + std::to_wstring(piece.first) + L"-" + std::to_wstring(piece.last);
    if (!request.value || !WinHttpSendRequest(request.value, range.c_str(), static_cast<DWORD>(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.value, nullptr))
        return "no response (Windows error " + std::to_string(GetLastError()) + ")";
    DWORD status = 0, size = sizeof status;
    if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX) ||
        status != 206)
        return "HTTP " + std::to_string(status) + " instead of 206";
    wchar_t rangeText[96]{};
    DWORD rangeSize = sizeof rangeText;
    if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_CONTENT_RANGE, WINHTTP_HEADER_NAME_BY_INDEX, rangeText, &rangeSize, WINHTTP_NO_HEADER_INDEX) ||
        !PackageDownload::ContentRangeIs(AsciiHeader(rangeText), piece, total))
        return "another range came back (" + AsciiHeader(rangeText) + ")";
    const unsigned long long length = piece.last - piece.first + 1;
    for (;;)
    {
        if (stop) return "stopped";
        DWORD read = 0;
        if (!WinHttpReadData(request.value, buffer.data(), static_cast<DWORD>(buffer.size()), &read))
            return "interrupted (Windows error " + std::to_string(GetLastError()) + ")";
        if (!read) break;
        if (got + read > length) return "longer than asked";
        const unsigned long long at = piece.first + got;
        OVERLAPPED place{};
        place.Offset = static_cast<DWORD>(at);
        place.OffsetHigh = static_cast<DWORD>(at >> 32);
        DWORD written = 0;
        if (!WriteFile(file, buffer.data(), read, &written, &place) || written != read)
            throw std::runtime_error(Lang::T("ダウンロードの書き込みに失敗しました（空き容量を確認してください）。", "Writing the download failed (check free space)."));
        got += read;
        done += read;
    }
    return got == length ? std::string{} : "ended early";
}

// The whole package over PackageDownload::Connections connections at once, each taking the next piece in turn.
inline void DownloadPackagePieces(HINTERNET session, const std::wstring& host, INTERNET_PORT port, const std::wstring& path, bool secure,
                                  const fs::path& destination, unsigned long long expected, std::atomic<unsigned long long>& done,
                                  const std::function<void(const std::string&)>& log, const std::atomic<bool>* cancel)
{
    using namespace PackageDownload;
    DWORD connections = Connections;
    WinHttpSetOption(session, WINHTTP_OPTION_MAX_CONNS_PER_SERVER, &connections, sizeof connections);
    struct FileHandle { HANDLE value; ~FileHandle() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); } };
    FileHandle file{CreateFileW(destination.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)};
    if (file.value == INVALID_HANDLE_VALUE) throw std::runtime_error(Lang::T("ダウンロード保存先を開けません。", "Cannot open the download location."));
    const auto pieces = Plan(expected);
    std::atomic<size_t> next{0};
    std::atomic<bool> failed{false};
    std::atomic<unsigned> retries{0};
    std::mutex lock;   // the first error, and the log (one file)
    std::string error;
    const auto say = [&](const std::string& line) { if (log) { std::lock_guard<std::mutex> guard(lock); log(line); } };
    const auto fail = [&](const std::string& text) {
        { std::lock_guard<std::mutex> guard(lock); if (error.empty()) error = text; }
        failed = true;
    };
    say("downloading " + std::to_string(expected) + " bytes in " + std::to_string(pieces.size()) + " pieces over " +
        std::to_string(Connections) + " connections");
    const auto started = GetTickCount64();
    // A cancel stops every connection at its next read, like a failure of one of them.
    std::atomic<bool> watching{true};
    std::thread watcher([&] {
        while (watching && !failed) { if (cancel && *cancel) { fail("stopped"); break; } Sleep(100); }
    });
    struct StopWatcher { std::atomic<bool>& watching; std::thread& thread; ~StopWatcher() { watching = false; thread.join(); } } stopWatcher{watching, watcher};
    const auto worker = [&]() {
        try
        {
            WinHttpHandle connection{WinHttpConnect(session, host.c_str(), port, 0)};
            if (!connection.value) { fail(Lang::T("配布先に接続できません。", "Cannot connect to the download source.")); return; }
            std::vector<char> buffer(1 << 20);
            for (size_t index = 0; !failed && (index = next.fetch_add(1)) < pieces.size();)
            {
                for (unsigned attempt = 1;; ++attempt)
                {
                    unsigned long long got = 0;
                    const std::string problem = FetchPackagePiece(connection.value, path, secure, pieces[index], expected, file.value, buffer, got, done, failed);
                    if (problem.empty()) break;
                    done -= got;   // the piece starts over
                    if (failed) return;
                    if (attempt >= Attempts)
                    {
                        fail(Lang::T("ダウンロードが中断されました（", "The download was interrupted (") + problem + "）。");
                        return;
                    }
                    ++retries;
                    say("piece " + std::to_string(index) + " failed (" + problem + "), trying it again");
                    Sleep(1000 * attempt);
                }
            }
        }
        catch (const std::exception& problem) { fail(problem.what()); }
        catch (...) { fail(Lang::T("ダウンロードが中断されました。", "The download was interrupted.")); }
    };
    std::vector<std::thread> threads;
    try
    {
        for (unsigned i = 0; i < Connections; ++i) threads.emplace_back(worker);
    }
    catch (...)
    {
        failed = true;
        for (auto& thread : threads) thread.join();
        throw;
    }
    for (auto& thread : threads) thread.join();
    if (failed) throw std::runtime_error(error);
    if (done != expected) throw std::runtime_error(Lang::T("ダウンロードが途中で終わりました。", "The download ended early."));
    const auto seconds = std::max<unsigned long long>(1, (GetTickCount64() - started) / 1000);
    say("downloaded in " + std::to_string(seconds) + " s (" + std::to_string(expected / seconds / 1000000) + " MB/s), " +
        std::to_string(retries.load()) + " pieces fetched again");
}

// A Minecraft package from the Xbox CDN (several GB). HTTP is allowed because the links in the
// database are HTTP; Windows refuses the package at install time unless Microsoft signed it.
// When the server takes byte ranges, it is fetched in pieces over several connections (PackageDownload).
inline void DownloadGamePackage(const std::string& url, const fs::path& destination,
                                std::atomic<unsigned long long>& done, std::atomic<unsigned long long>& total,
                                const std::function<void(const std::string&)>& log = {}, const std::atomic<bool>* cancel = nullptr)
{
    if (!GamePackageUrl(url)) throw std::runtime_error(Lang::T("許可されていない配布先です: ", "This download source is not allowed: ") + url);
    const std::wstring wide(url.begin(), url.end());
    URL_COMPONENTS parts{}; parts.dwStructSize = sizeof parts;
    parts.dwHostNameLength = parts.dwUrlPathLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(wide.c_str(), 0, 0, &parts)) throw std::runtime_error(Lang::T("配布先のURLが不正です。", "Invalid download URL."));
    const bool secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
    const std::wstring host(parts.lpszHostName, parts.dwHostNameLength), path(parts.lpszUrlPath, parts.dwUrlPathLength);
    WinHttpHandle session{WinHttpOpen(L"MyClient/1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.value || !WinHttpSetTimeouts(session.value, 15000, 15000, 30000, 60000))
        throw std::runtime_error(Lang::T("通信を開始できません。", "Cannot start the connection."));
    WinHttpHandle connection{WinHttpConnect(session.value, host.c_str(), parts.nPort, 0)};
    if (!connection.value) throw std::runtime_error(Lang::T("配布先に接続できません。", "Cannot connect to the download source."));
    WinHttpHandle request{WinHttpOpenRequest(connection.value, L"GET", path.c_str(), nullptr,
                                             WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0)};
    if (!request.value || !WinHttpSendRequest(request.value, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.value, nullptr))
        throw std::runtime_error(Lang::T("配布先から応答がありません（Windowsエラー ", "No response from the download source (Windows error ") + std::to_string(GetLastError()) + "）。");
    DWORD status = 0, size = sizeof status;
    if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX) || status != 200)
        throw std::runtime_error(Lang::T("配布先から取得できません。HTTP ", "Cannot download from the source. HTTP ") + std::to_string(status));
    wchar_t lengthText[32]{};
    DWORD lengthSize = sizeof lengthText;
    unsigned long long expected = 0;
    if (WinHttpQueryHeaders(request.value, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, lengthText, &lengthSize, WINHTTP_NO_HEADER_INDEX))
        expected = wcstoull(lengthText, nullptr, 10);
    if (expected < 100ull * 1024 * 1024 || expected > 40ull * 1024 * 1024 * 1024)
        throw std::runtime_error(Lang::T("配布ファイルの大きさが想定外です（", "Unexpected download size (") + std::to_string(expected) + Lang::T(" バイト）。", " bytes)."));
    // The package is written here, then Windows unpacks it next to the game: room for both.
    ULARGE_INTEGER freeBytes{};
    if (GetDiskFreeSpaceExW(destination.parent_path().c_str(), &freeBytes, nullptr, nullptr) && freeBytes.QuadPart < expected * 2 + (1ull << 30))
        throw std::runtime_error(Lang::T("空き容量が足りません。約 ", "Not enough free space. About ") + std::to_string((expected * 2 >> 30) + 1) + Lang::T(" GB 必要です。", " GB is needed."));
    wchar_t rangesText[64]{};
    DWORD rangesSize = sizeof rangesText;
    const bool ranges = WinHttpQueryHeaders(request.value, WINHTTP_QUERY_ACCEPT_RANGES, WINHTTP_HEADER_NAME_BY_INDEX, rangesText, &rangesSize, WINHTTP_NO_HEADER_INDEX) &&
                        PackageDownload::RangesAccepted(AsciiHeader(rangesText));
    total = expected;
    done = 0;
    if (ranges && expected >= 2 * PackageDownload::PieceBytes)
    {
        WinHttpCloseHandle(request.value);   // the whole-file answer is not read: the pieces are asked for instead
        request.value = nullptr;
        DownloadPackagePieces(session.value, host, parts.nPort, path, secure, destination, expected, done, log, cancel);
        return;
    }
    if (log) log("the server does not take byte ranges: one connection");
    std::ofstream out(destination, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error(Lang::T("ダウンロード保存先を開けません。", "Cannot open the download location."));
    std::vector<char> buffer(1 << 20);
    unsigned long long received = 0;
    for (;;)
    {
        if (cancel && *cancel) throw std::runtime_error("stopped");
        DWORD read = 0;
        if (!WinHttpReadData(request.value, buffer.data(), static_cast<DWORD>(buffer.size()), &read))
            throw std::runtime_error(Lang::T("ダウンロードが中断されました（Windowsエラー ", "The download was interrupted (Windows error ") + std::to_string(GetLastError()) + "）。");
        if (!read) break;
        received += read;
        if (received > expected) throw std::runtime_error(Lang::T("配布ファイルが予告より大きいため中止しました。", "Stopped because the file is larger than announced."));
        out.write(buffer.data(), read);
        if (!out) throw std::runtime_error(Lang::T("ダウンロードの書き込みに失敗しました（空き容量を確認してください）。", "Writing the download failed (check free space)."));
        done = received;
    }
    out.close();
    if (!out || received != expected) throw std::runtime_error(Lang::T("ダウンロードが途中で終わりました。", "The download ended early."));
}
}
