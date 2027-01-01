#pragma once
// DiscordStatus.h through the Discord app's pipe on this PC (\\.\pipe\discord-ipc-0..9), on a thread of its own: the HUD only
// says what should be shown. No Discord app, or one that is closed later: looked for again every 15 seconds. Nothing goes to
// the internet from here.
#include <windows.h>
#include "DiscordStatus.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace DiscordStatusWin {
struct State
{
    std::mutex lock;
    std::condition_variable wake;
    DiscordStatus::Shown want;
    bool stop = false, started = false, ended = false;
};
// Never freed: the thread may still be in a call to a Discord that does not answer while the HUD ends.
inline State& Shared() { static State* const s = new State; return *s; }

class Pipe
{
public:
    ~Pipe() { Close(); }
    bool IsOpen() const { return handle != INVALID_HANDLE_VALUE; }
    void Close() { if (IsOpen()) CloseHandle(handle); handle = INVALID_HANDLE_VALUE; reader = {}; }
    bool Open(int number)
    {
        Close();
        // IDENTIFICATION: whoever owns the pipe may learn who we are, not act as us
        handle = CreateFileW((L"\\\\.\\pipe\\discord-ipc-" + std::to_wstring(number)).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                             OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
        return IsOpen();
    }
    bool Write(DiscordStatus::Op op, const std::string& text)
    {
        const std::string frame = DiscordStatus::Frame(op, text);
        DWORD done = 0;
        if (WriteFile(handle, frame.data(), static_cast<DWORD>(frame.size()), &done, nullptr) && done == frame.size()) return true;
        Close();
        return false;
    }
    // What has arrived, without waiting for more. Closes itself when Discord is gone.
    bool Next(DiscordStatus::Message& out)
    {
        while (IsOpen() && !reader.Next(out))
        {
            char part[4096];
            DWORD there = 0, got = 0;
            if (reader.Broken() || !PeekNamedPipe(handle, nullptr, 0, nullptr, &there, nullptr)) { Close(); return false; }
            if (!there) return false;
            if (!ReadFile(handle, part, there < sizeof part ? there : static_cast<DWORD>(sizeof part), &got, nullptr)) { Close(); return false; }
            reader.Add(part, got);
        }
        return IsOpen();
    }
private:
    HANDLE handle = INVALID_HANDLE_VALUE;
    DiscordStatus::Reader reader;
};

inline void Run(State& s)
{
    using namespace DiscordStatus;
    constexpr uint64_t LookAgainMs = 15000, AnswerMs = 5000;
    Pipe pipe;
    Sender send;
    Message m;
    uint64_t nonce = 0, lookAt = 0;
    const auto wait = [&s](int ms) {   // true: the HUD ends
        std::unique_lock<std::mutex> hold(s.lock);
        return s.wake.wait_for(hold, std::chrono::milliseconds(ms), [&s] { return s.stop; });
    };
    for (;;)
    {
        const bool stop = wait(500);
        {
            std::lock_guard<std::mutex> hold(s.lock);
            send.Want(stop ? Shown{} : s.want, GetTickCount64());
        }
        if (!send.Wanted().pid)   // off, no game or the end: Discord takes the activity away when the pipe closes
        {
            pipe.Close();
            lookAt = 0;
            if (stop) return;
            continue;
        }
        if (!pipe.IsOpen())
        {
            if (GetTickCount64() < lookAt) continue;
            lookAt = GetTickCount64() + LookAgainMs;
            for (int n = 0; n < 10 && !pipe.IsOpen(); ++n)
            {
                if (!pipe.Open(n) || !pipe.Write(Op::Hello, Hello())) continue;
                bool ready = false;
                for (const uint64_t until = GetTickCount64() + AnswerMs; pipe.IsOpen() && !ready && GetTickCount64() < until;)
                {
                    while (!ready && pipe.Next(m)) ready = m.op == Op::Text && IsReady(m.text);
                    if (!ready && wait(50)) break;
                }
                if (!ready) pipe.Close();
            }
            if (!pipe.IsOpen()) continue;
            send.Forget();
        }
        while (pipe.Next(m))
        {
            if (m.op == Op::Ping && !pipe.Write(Op::Pong, m.text)) break;
            if (m.op == Op::Close) { pipe.Close(); break; }
        }
        if (pipe.IsOpen() && send.Due(GetTickCount64()) && pipe.Write(Op::Text, SetActivity(send.Wanted(), ++nonce)))
            send.Sent(GetTickCount64());
    }
}

// What Discord should show from now on; pid 0 = nothing.
inline void Want(const DiscordStatus::Shown& shown)
{
    State& s = Shared();
    std::lock_guard<std::mutex> hold(s.lock);
    s.want = shown;
    if (s.started || s.stop || !shown.pid) return;
    try
    {
        std::thread([&s] {
            try { Run(s); } catch (...) {}
            std::lock_guard<std::mutex> done(s.lock);
            s.ended = true;
            s.wake.notify_all();
        }).detach();
        s.started = true;
    }
    catch (...) {}   // no thread: nothing in Discord, the HUD goes on
}

// At the HUD's end: gives the thread a moment to close the pipe, never more.
inline void Stop()
{
    State& s = Shared();
    std::unique_lock<std::mutex> hold(s.lock);
    s.stop = true;
    s.wake.notify_all();
    if (s.started) s.wake.wait_for(hold, std::chrono::milliseconds(300), [&s] { return s.ended; });
}
} // namespace DiscordStatusWin
