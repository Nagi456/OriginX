#pragma once
// PLAY screen (PlayLook.h): what stands between the game and its web engine for one request of that page. The game reads
// its own file into Page, and Page hands the engine that file with our look in it; everything it does not know goes through
// as it is. Own answers a request for one of our own pictures without the game.
// cohtml::IAsyncResourceResponse (the SDK's, or tests/play_answer.cpp's) has to be known before this file.
#include "../PlayLook.h"

#include <atomic>
#include <cstring>
#include <deque>
#include <string>

namespace PlayAnswer {
using Response = cohtml::IAsyncResourceResponse;

inline bool Write(Response& to, const std::string& bytes)
{
    void* space = to.GetSpace(bytes.size());
    if (!space) return false;
    std::memcpy(space, bytes.data(), bytes.size());
    return true;
}

// Lives until the game is done with it (Done): the game says Finish once, on whichever thread read the file.
class Page final : public Response {
public:
    Page(Response& to, bool on) : to_(to), on_(on) {}
    bool Done() const { return done_.load(std::memory_order_acquire); }
    bool Changed() const { return changed_; }

    void* GetSpace(uint64_t size) override
    {
        try { return pieces_.emplace_back(static_cast<size_t>(size), '\0').data(); } catch (...) { return nullptr; }
    }
    void ReceiveUserImage(UserImageData const& image) override { to_.ReceiveUserImage(image); }
    void ReceiveOptimizedData(cohtml::DataBuffer const* data) override { to_.ReceiveOptimizedData(data); }
    void SignalProgress() override { to_.SignalProgress(); }
    void SetStatus(unsigned short status) override { status_ = status; statusSet_ = true; }
    void SetResponseURL(char const* url) override { to_.SetResponseURL(url); }
    void SetHeader(char const* name, char const* value) override { to_.SetHeader(name, value); }
    void Finish(Status status) override
    {
        if (finished_) return;
        finished_ = true;
        if (status == Status::Success && !pieces_.empty() && !Deliver()) status = Status::Failure;
        pieces_.clear();
        if (statusSet_) to_.SetStatus(status_);   // after the bytes, as the game does it
        to_.Finish(status);
        done_.store(true, std::memory_order_release);
    }

private:
    bool Deliver()
    {
        try {
            std::string page;
            for (const auto& piece : pieces_) page += piece;
            if (status_ == 200 || status_ == 0) {
                std::string ours = PlayLook::Insert(page, on_);
                if (ours.size() != page.size()) { changed_ = Write(to_, ours); return changed_; }
            }
            return Write(to_, page);
        } catch (...) { return false; }
    }
    Response& to_;
    const bool on_;
    std::deque<std::string> pieces_;   // a piece never moves once the game has it
    unsigned short status_ = 0;
    bool statusSet_ = false, finished_ = false, changed_ = false;
    std::atomic<bool> done_{false};
};

// true: the request was for a file of ours and has its answer.
inline bool Own(const char* url, bool on, Response& to)
{
    if (!url) return false;
    const auto file = PlayLook::OwnFile(url, on);
    if (!file) return false;
    const bool ok = !file->bytes.empty() && Write(to, file->bytes);
    to.SetStatus(ok ? 200 : 404);
    to.Finish(ok ? Response::Status::Success : Response::Status::Failure);
    return true;
}

} // namespace PlayAnswer
