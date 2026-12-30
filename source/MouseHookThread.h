#pragma once
// A low-level mouse hook in a thread of its own. While such a hook is in, Windows holds every mouse event on the PC until the
// hook's thread fetches its messages. In the drawing loop, which looks once in 16 ms, the whole mouse was that slow (author
// 2026-12-28, on the home screen; measured under Wine: 0.4 ms per move without a hook, 15.7 ms in the loop, 0.3 ms here).
#include <windows.h>
#include <atomic>

class MouseHookThread {
public:
    explicit MouseHookThread(HOOKPROC hook) : hook_(hook) {}
    // From the drawing loop, every pass: the hook is put in or taken out when the answer changes.
    void Want(bool on)
    {
        if (want_.exchange(on) == on) return;
        if (!started_) {
            started_ = true;   // it stays, asleep, until OriginX ends
            if (const HANDLE thread = CreateThread(nullptr, 0, Run, this, 0, &id_)) CloseHandle(thread);
            else started_ = want_ = false;   // the next pass tries again
        } else {
            PostThreadMessageW(id_, WM_NULL, 0, 0);   // no queue yet: the thread looks at want_ once it has one
        }
    }
    bool Installed() const { return installed_; }

private:
    static DWORD WINAPI Run(void* self) { static_cast<MouseHookThread*>(self)->Loop(); return 0; }
    void Loop()
    {
        MSG message{};
        PeekMessageW(&message, nullptr, WM_USER, WM_USER, PM_NOREMOVE);   // makes the queue
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);   // the game may take every core
        HHOOK hook = nullptr;
        UINT_PTR retry = 0;
        do {
            const bool want = want_;
            if (want && !hook) hook = SetWindowsHookExW(WH_MOUSE_LL, hook_, GetModuleHandleW(nullptr), 0);
            else if (!want && hook) { UnhookWindowsHookEx(hook); hook = nullptr; }
            installed_ = hook != nullptr;
            const bool again = want && !hook;   // refused: once a second, not at every message
            if (again && !retry) retry = SetTimer(nullptr, 0, 1000, nullptr);
            else if (!again && retry) { KillTimer(nullptr, retry); retry = 0; }
        } while (GetMessageW(&message, nullptr, 0, 0) > 0);
        if (hook) UnhookWindowsHookEx(hook);
        installed_ = false;
    }
    HOOKPROC hook_;
    DWORD id_ = 0;
    bool started_ = false;
    std::atomic<bool> want_{false}, installed_{false};
};
