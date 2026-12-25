#pragma once
// Makes things (pictures read from files) on its own thread, so the window that needs them is drawn at once and gets
// them as they come. 2026-12-24 author report: Shulker Preview's popup came late the first time a box was hovered,
// because every picture in the box was read before the popup was drawn (~0.2 s for 27 items); after that they are known.
// One thread asks and takes (the HUD's); `make` runs on the other one only.
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

template<class Job, class Made>
class BackgroundMaker
{
public:
    explicit BackgroundMaker(std::function<Made(const Job&)> make) : make_(std::move(make)) {}
    BackgroundMaker(const BackgroundMaker&) = delete;
    BackgroundMaker& operator=(const BackgroundMaker&) = delete;
    // Waits for the one being made, not for the rest.
    ~BackgroundMaker()
    {
        {
            std::lock_guard<std::mutex> guard(lock_);
            stop_ = true;
        }
        wake_.notify_one();
        if (thread_.joinable()) thread_.join();
    }

    // Asks for `key`, unless it is already on its way. `first`: needed on screen now, before everything still waiting.
    void Ask(const std::string& key, Job job, bool first)
    {
        {
            std::lock_guard<std::mutex> guard(lock_);
            if (making_ && makingKey_ == key && makingRound_ == round_) return;
            for (const auto& done : done_) if (done.first == key) return;
            for (auto it = waiting_.begin(); it != waiting_.end(); ++it) {
                if (it->first != key) continue;
                if (first && it != waiting_.begin()) {
                    auto moved = std::move(*it);
                    waiting_.erase(it);
                    waiting_.push_front(std::move(moved));
                }
                return;
            }
            if (first) waiting_.emplace_front(key, std::move(job));
            else waiting_.emplace_back(key, std::move(job));
        }
        if (!thread_.joinable()) thread_ = std::thread([this] { Work(); });
        wake_.notify_one();
    }
    // What has been made since the last call, each once. Made{} = it could not be made.
    std::vector<std::pair<std::string, Made>> Take()
    {
        std::vector<std::pair<std::string, Made>> out;
        std::lock_guard<std::mutex> guard(lock_);
        out.swap(done_);
        return out;
    }
    // Nothing asked for before this call is handed over any more.
    void Forget()
    {
        std::lock_guard<std::mutex> guard(lock_);
        waiting_.clear();
        done_.clear();
        ++round_;
    }

private:
    void Work()
    {
        std::unique_lock<std::mutex> guard(lock_);
        for (;;) {
            wake_.wait(guard, [this] { return stop_ || !waiting_.empty(); });
            if (stop_) return;
            auto [key, job] = std::move(waiting_.front());
            waiting_.pop_front();
            making_ = true;
            makingKey_ = key;
            const uint64_t round = makingRound_ = round_;
            guard.unlock();
            Made made{};
            try { made = make_(job); } catch (...) { made = Made{}; }
            guard.lock();
            making_ = false;
            if (round == round_) done_.emplace_back(std::move(key), std::move(made));
        }
    }

    std::function<Made(const Job&)> make_;
    std::mutex lock_;
    std::condition_variable wake_;
    std::deque<std::pair<std::string, Job>> waiting_;
    std::vector<std::pair<std::string, Made>> done_;
    std::string makingKey_;
    uint64_t round_ = 0, makingRound_ = 0;
    bool making_ = false, stop_ = false;
    std::thread thread_;
};
