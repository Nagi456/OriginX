#pragma once

#include "../FpsBenchmark.h"
#include "FeatureData.h"
#include "Log.h"

#include <windows.h>
#include <atomic>

namespace MyClientFpsBenchmark::Stage1 {

// Temporary Stage 1 control. Stage 2 replaces this worker's key polling
// and one-line report with the configurable HUD control and result display.
enum class Capture { Idle, Ready, Writing, Done };
inline std::atomic<Capture> capture{Capture::Idle};
inline std::atomic<bool> stop{false};
inline HANDLE worker = nullptr;
inline Run run;
inline constexpr int Seconds = 60;

inline Context Screen(uint32_t bits) noexcept
{
    using namespace MyClientFeatures;
    if (!(bits & GameWorldKnown) || !(bits & GameScreenKnown)) return Context::Unknown;
    if (!(bits & GameInWorld)) return Context::OutsideWorld;
    if (bits & GamePaused) return Context::Pause;
    return bits & GameMenuOpen ? Context::Menu : Context::World;
}

// Called only after the render hook's idle gate. The CAS guards the buffer
// even if a second renderer calls the hook during the same session.
inline void Frame(uint32_t screens, Conditions conditions) noexcept
{
    Capture expected = Capture::Ready;
    if (!capture.compare_exchange_strong(expected, Capture::Writing)) return;
    LARGE_INTEGER now{};
    const auto context = Screen(screens);
    if (run.stamps.empty()) {
        run.startContext = context;
        run.previousContext = context;
        run.worldOnly = State::Yes;
        run.comparable = State::Yes;
    }
    const bool done = !QueryPerformanceCounter(&now) || run.Note(now.QuadPart, context, conditions);
    capture.store(done ? Capture::Done : Capture::Ready, std::memory_order_release);
}

inline const char* Name(Context context)
{
    switch (context) {
    case Context::World: return "world";
    case Context::Menu: return "menu";
    case Context::Pause: return "paused";
    case Context::Loading: return "loading";
    case Context::OutsideWorld: return "outside_world";
    default: return "unknown";
    }
}

inline const char* Name(State state)
{
    return state == State::Yes ? "yes" : state == State::No ? "no" : "unknown";
}

inline bool GameForeground() noexcept
{
    DWORD pid = 0;
    if (const HWND window = GetForegroundWindow()) GetWindowThreadProcessId(window, &pid);
    return pid == GetCurrentProcessId();
}

inline void Report(const char* reason)
{
    const auto result = Summarize(run);
    MyClientLog::Get().info(
        "FPS benchmark v{}: {} reason={} intervals={} avg={:.2f} low1={:.2f} low0.1={:.2f} min={:.2f} max={:.2f} median_ms={:.3f} p99_ms={:.3f} start_context={} context_changed={} world_only={} comparable={}",
        FormatVersion, MetricDescription, result.count ? reason : "no_intervals", result.count, result.averageFps, result.low1Fps, result.low01Fps,
        result.minFps, result.maxFps, result.medianMs, result.p99Ms, Name(run.startContext), run.contextChanged,
        Name(result.count ? run.worldOnly : State::Unknown), Name(result.count ? run.comparable : State::Unknown));
}

inline DWORD WINAPI Poll(void*) noexcept
{
    bool previous = false;
    bool stopRequested = false;
    ULONGLONG deadline = 0;
    while (!stop.load(std::memory_order_acquire)) {
        try {
            const bool down = (GetAsyncKeyState(VK_F10) & 0x8000) &&
                              (GetAsyncKeyState(VK_CONTROL) & 0x8000) &&
                              (GetAsyncKeyState(VK_SHIFT) & 0x8000);
            const bool pressed = down && !previous && GameForeground();
            previous = down;
            const auto state = capture.load(std::memory_order_acquire);
            if (state == Capture::Idle && pressed) {
                LARGE_INTEGER frequency{};
                if (QueryPerformanceFrequency(&frequency) && frequency.QuadPart > 0) {
                    run.Start(frequency.QuadPart, frequency.QuadPart * Seconds, Context::Unknown, {});
                    deadline = GetTickCount64() + Seconds * 1000;
                    stopRequested = false;
                    capture.store(Capture::Ready, std::memory_order_release);
                }
            } else if (state != Capture::Idle) {
                stopRequested |= pressed;
                if (state == Capture::Done) {
                    capture.store(Capture::Idle, std::memory_order_release);
                    Report(run.full ? "capacity" : "duration");
                } else if (stopRequested || GetTickCount64() >= deadline) {
                    Capture ready = Capture::Ready;
                    if (capture.compare_exchange_strong(ready, Capture::Idle))
                        Report(stopRequested ? "manual" : "duration");
                }
            }
        } catch (...) {
            // Preparation and reporting failures stay on the diagnostic worker.
        }
        Sleep(30);
    }
    return 0;
}

inline bool Start() noexcept
{
    if (worker) return true;
    stop.store(false, std::memory_order_release);
    worker = CreateThread(nullptr, 0, Poll, nullptr, 0, nullptr);
    return worker != nullptr;
}

// Called as part of normal shutdown, outside the loader lock.
inline void Stop() noexcept
{
    stop.store(true, std::memory_order_release);
    if (worker) {
        WaitForSingleObject(worker, INFINITE);
        CloseHandle(worker);
        worker = nullptr;
    }
    for (;;) {
        Capture state = capture.load(std::memory_order_acquire);
        if (state != Capture::Writing && capture.compare_exchange_weak(state, Capture::Idle)) break;
        Sleep(1);
    }
}

} // namespace MyClientFpsBenchmark::Stage1
