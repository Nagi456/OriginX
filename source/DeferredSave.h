#pragma once
// Settings files written on their own thread (test334): the click that changed a setting is drawn first and does not wait
// for the disk (each save is flushed to it). Only the newest text of a file matters: older ones still waiting are
// skipped. Flush() returns when everything posted is on disk; the destructor flushes too.
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

class DeferredSave {
public:
    using Writer = std::function<bool(const std::wstring& path, const std::string& bytes)>;
    explicit DeferredSave(Writer writer) : writer_(std::move(writer)), thread_([this] { Run(); }) {}
    ~DeferredSave()
    {
        { std::lock_guard<std::mutex> lock(mutex_); stop_ = true; }
        wake_.notify_all();
        thread_.join();
    }
    DeferredSave(const DeferredSave&) = delete;
    DeferredSave& operator=(const DeferredSave&) = delete;

    // One file per object: a different path waits for the one before it.
    void Post(const std::wstring& path, std::string bytes)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        if (next_ && next_->first != path) done_.wait(lock, [this] { return !next_; });
        next_.emplace(path, std::move(bytes));
        lock.unlock();
        wake_.notify_all();
    }
    void Flush()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        done_.wait(lock, [this] { return !next_ && !writing_; });
    }
    // A save that failed since the last call (for the toast, which belongs to the UI thread).
    bool TakeFailure(std::wstring& path)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!failed_) return false;
        path = std::move(*failed_);
        failed_.reset();
        return true;
    }

private:
    void Run()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        for (;;) {
            wake_.wait(lock, [this] { return stop_ || next_; });
            if (!next_) return;   // stopping, and nothing left to write
            const auto job = std::move(*next_);
            next_.reset();
            writing_ = true;
            lock.unlock();
            bool ok = false;
            try { ok = writer_(job.first, job.second); } catch (...) {}
            lock.lock();
            writing_ = false;
            if (!ok) failed_ = job.first;
            done_.notify_all();
        }
    }
    Writer writer_;
    std::mutex mutex_;
    std::condition_variable wake_, done_;
    std::optional<std::pair<std::wstring, std::string>> next_;
    std::optional<std::wstring> failed_;
    bool writing_ = false, stop_ = false;
    std::thread thread_;   // last: started when everything above exists
};
