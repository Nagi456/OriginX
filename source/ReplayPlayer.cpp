#include "ReplayPlayer.h"
#include "ReplayServer.h"
#include "ReplayNetwork.h"
#include "launcher/VersionId.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>
#include <winver.h>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include "ReplayCameraChannel.h"   // after winsock2.h (it brings windows.h)

namespace ReplayPlayer {
namespace {

using MyClientReplayServer::Session;
using MyClientReplayServer::State;

std::mutex mutex;                      // guards everything below
std::unique_ptr<Session> session;
std::thread worker;
std::atomic<bool> running{false};
SOCKET sock = INVALID_SOCKET;
MyClientReplayNetwork::Lease network;
sockaddr_in client{};                  // the game, once it joined
bool haveClient = false;
uint64_t startedAt = 0;
Status last;                           // kept after the playback ends (the error stays readable)

// Milliseconds of the fine clock (ReplayCameraChannel.h): GetTickCount64's 15.6 ms steps made the playback clock,
// and the camera path that follows it, move in jumps.
uint64_t Now() { return MyClientReplayCameraChannel::NowMicros() / 1000; }

// Best effort: a protected/unreadable executable leaves the current version unknown.
// Resolve version.dll dynamically so this does not add a HUD linker dependency.
std::string RunningGameVersion(uint32_t pid)
{
    if (!pid) return {};
    std::vector<wchar_t> executable(32768);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return {};
    DWORD length = static_cast<DWORD>(executable.size());
    const bool found = QueryFullProcessImageNameW(process, 0, executable.data(), &length) != FALSE;
    CloseHandle(process);
    if (!found) return {};
    HMODULE module = LoadLibraryExW(L"version.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) return {};
    struct Library { HMODULE module; ~Library() { FreeLibrary(module); } } library{module};
    using Size = DWORD(WINAPI*)(LPCWSTR, LPDWORD);
    using Read = BOOL(WINAPI*)(LPCWSTR, DWORD, DWORD, LPVOID);
    using Query = BOOL(WINAPI*)(LPCVOID, LPCWSTR, LPVOID*, PUINT);
    const auto sizeOf = reinterpret_cast<Size>(reinterpret_cast<void*>(GetProcAddress(module, "GetFileVersionInfoSizeW")));
    const auto read = reinterpret_cast<Read>(reinterpret_cast<void*>(GetProcAddress(module, "GetFileVersionInfoW")));
    const auto query = reinterpret_cast<Query>(reinterpret_cast<void*>(GetProcAddress(module, "VerQueryValueW")));
    if (!sizeOf || !read || !query) return {};
    DWORD ignored = 0;
    const DWORD size = sizeOf(executable.data(), &ignored);
    if (!size || size > 4u * 1024 * 1024) return {};
    std::vector<unsigned char> bytes(size);
    VS_FIXEDFILEINFO* version = nullptr;
    UINT versionSize = 0;
    if (!read(executable.data(), 0, size, bytes.data()) ||
        !query(bytes.data(), L"\\", reinterpret_cast<LPVOID*>(&version), &versionSize) ||
        !version || versionSize < sizeof *version || version->dwSignature != 0xfeef04bd) return {};
    return MyClientLauncher::VersionId(std::to_string(HIWORD(version->dwFileVersionMS)) + "." +
        std::to_string(LOWORD(version->dwFileVersionMS)) + "." + std::to_string(HIWORD(version->dwFileVersionLS)) + "." +
        std::to_string(LOWORD(version->dwFileVersionLS)));
}

Phase PhaseOf(State s)
{
    switch (s) {
    case State::Waiting: return Phase::Waiting;
    case State::Playing: return Phase::Playing;
    case State::Finished: return Phase::Finished;
    case State::Closed: return Phase::Idle;
    default: return Phase::Joining;
    }
}

void Send(const std::vector<std::string>& datagrams, const sockaddr_in& to)
{
    for (const auto& d : datagrams)
        if (sendto(sock, d.data(), static_cast<int>(d.size()), 0, reinterpret_cast<const sockaddr*>(&to), sizeof to) == SOCKET_ERROR && session)
            session->NoteSendFailed(static_cast<uint32_t>(WSAGetLastError()));   // hud-replay.log (Diagnostics)
}

// The socket loop: datagrams in, Pump every few ms, datagrams out.
void Run()
{
    std::vector<char> buffer(65536);
    while (running.load()) {
        fd_set read;
        FD_ZERO(&read);
        FD_SET(sock, &read);
        timeval wait{0, 2000};
        const int ready = select(0, &read, nullptr, nullptr, &wait);
        std::lock_guard guard(mutex);
        if (!session) break;
        if (ready > 0) {
            for (int i = 0; i < 256; ++i) {
                sockaddr_in from{};
                int fromLen = sizeof from;
                const int got = recvfrom(sock, buffer.data(), static_cast<int>(buffer.size()), 0, reinterpret_cast<sockaddr*>(&from), &fromLen);
                if (got <= 0) break;
                // Only this PC; and after the game connected, only that game.
                if (ntohl(from.sin_addr.s_addr) >> 24 != 127) { session->NoteIgnored(); continue; }
                if (haveClient && (from.sin_addr.s_addr != client.sin_addr.s_addr || from.sin_port != client.sin_port) &&
                    static_cast<uint8_t>(buffer[0]) >= 0x80) continue;
                session->OnDatagram(buffer.data(), static_cast<size_t>(got), ntohl(from.sin_addr.s_addr), ntohs(from.sin_port), Now());
                if (!haveClient && session->GetState() != State::Waiting) { client = from; haveClient = true; }
                Send(session->out, from);
                session->out.clear();
                u_long pending = 0;
                if (ioctlsocket(sock, FIONREAD, &pending) != 0 || pending == 0) break;
            }
        }
        if (session->GetState() == State::Waiting && Now() - startedAt > 60000) {
            last.error = L"Minecraft did not join the replay within a minute.";
            break;
        }
        session->Pump(Now());
        if (haveClient) Send(session->out, client);
        session->out.clear();
        if (haveClient && session->GetState() == State::Waiting) {   // a jump back: the game connects again
            haveClient = false;
            startedAt = Now();
        }
        last.phase = PhaseOf(session->GetState());
        last.positionMs = session->PositionMs();
        last.positionAtMicros = MyClientReplayCameraChannel::NowMicros();
        last.paused = session->Paused();
        last.speed = session->Speed();
        last.packsRequested = session->PacksRequested();
        last.freeCamera = session->FreeCamera();
        last.rewinding = session->Rewinding();
        last.inWorld = session->InWorld();
        if (session->GetState() == State::Closed) break;
    }
    std::lock_guard guard(mutex);
    running.store(false);
    last.phase = Phase::Idle;
    if (session) last.diagnostics = session->Diagnostics();
}

// Says goodbye to the game (it shows its disconnected screen), stops the thread and frees everything.
void Shutdown()
{
    {
        std::lock_guard guard(mutex);
        if (session && sock != INVALID_SOCKET && running.load()) {
            session->Stop(Now());
            if (haveClient) Send(session->out, client);
            session->out.clear();
        }
        running.store(false);
    }
    if (worker.joinable()) worker.join();
    std::lock_guard guard(mutex);
    if (session) last.diagnostics = session->Diagnostics();
    session.reset();
    haveClient = false;
    last.phase = Phase::Idle;
    if (sock != INVALID_SOCKET) { closesocket(sock); sock = INVALID_SOCKET; }
    network.Reset();
}

}  // namespace

bool Start(const std::wstring& path, std::wstring& error, uint32_t gamePid)
{
    Shutdown();
    auto s = std::make_unique<Session>();
    if (!s->Open(_wfopen(path.c_str(), L"rb"))) {
        const std::string& e = s->Rec().error;
        error.assign(e.begin(), e.end());
        return false;
    }
    const std::string warnings = s->Rec().Warnings(RunningGameVersion(gamePid));
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { error = L"Network start failed."; return false; }
    MyClientReplayNetwork::Lease startup([] { WSACleanup(); });
    SOCKET so = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (so == INVALID_SOCKET) { error = L"Could not open a network socket."; return false; }
    int big = 8 << 20;
    setsockopt(so, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&big), sizeof big);
    setsockopt(so, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&big), sizeof big);
    u_long nonBlocking = 1;
    ioctlsocket(so, FIONBIO, &nonBlocking);
    uint16_t port = 0;
    for (uint16_t p = 19150; p < 19170 && !port; ++p) {
        sockaddr_in at{};
        at.sin_family = AF_INET;
        at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        at.sin_port = htons(p);
        if (bind(so, reinterpret_cast<sockaddr*>(&at), sizeof at) == 0) port = p;
    }
    if (!port) { closesocket(so); error = L"No free local port (19150-19169)."; return false; }
    s->port = port;
    {
        std::lock_guard guard(mutex);
        sock = so;
        network = std::move(startup);
        last = Status{};
        haveClient = false;
        startedAt = Now();
        last.phase = Phase::Waiting;
        last.lengthMs = s->Rec().LengthMs();
        last.file = path;
        last.warning.assign(warnings.begin(), warnings.end());
        session = std::move(s);
    }
    running.store(true);
    worker = std::thread(Run);
    return true;
}

uint16_t Port()
{
    std::lock_guard guard(mutex);
    return session ? session->port : 0;
}

bool OpenJoinLink(std::wstring& error)
{
    const uint16_t port = Port();
    if (!port) { error = L"The replay server is not running."; return false; }
    const std::wstring uri = L"minecraft://connect/?serverUrl=127.0.0.1&serverPort=" + std::to_wstring(port);
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", uri.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32) {
        Shutdown();
        error = L"Could not ask Minecraft to join (minecraft:// link failed).";
        return false;
    }
    return true;
}

void Fail(const std::wstring& error)
{
    Shutdown();
    std::lock_guard guard(mutex);
    last.error = error;
}

void Stop() { Shutdown(); }

Status Get()
{
    std::lock_guard guard(mutex);
    return last;
}

std::string DiagnosticsNow()
{
    std::lock_guard guard(mutex);
    return session ? session->Diagnostics() : last.diagnostics;
}

bool Active()
{
    std::lock_guard guard(mutex);
    return session != nullptr && last.phase != Phase::Idle;
}

void SetPaused(bool paused)
{
    std::lock_guard guard(mutex);
    if (session) { session->SetPaused(paused); last.paused = session->Paused(); }
}

void SeekTo(uint64_t positionMs)
{
    std::lock_guard guard(mutex);
    if (session) session->SeekTo(positionMs, Now());
}

void SetFreeCamera(bool on)
{
    std::lock_guard guard(mutex);
    if (session) session->SwitchCamera(on);
}

// Video export: one frame of the paused clock (ReplayServer.h Session::Step).
void Step(double ms)
{
    std::lock_guard guard(mutex);
    if (session) session->Step(ms);
}

void SetSpeed(float speed)
{
    std::lock_guard guard(mutex);
    if (session) { session->SetSpeed(speed); last.speed = session->Speed(); }
}

void SetTimeOverride(int time)
{
    std::lock_guard guard(mutex);
    if (session) session->SetTimeOverride(time);
}

}  // namespace ReplayPlayer
