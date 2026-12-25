#pragma once
// The update check of Home's bar (MyClientLauncher.cpp CheckEverything): up to three answers come in on their own
// threads - the public list, the account's test/early list and the launcher's list. Author, 2026-12-22: the bar was
// empty after the first answer and the update popped up later; it now says "checking" until all of them are in.
// Pure: tests/launcher_update_check.cpp runs it on Linux.
#include <cstdint>

namespace MyClientLauncher {

class UpdateCheck {
public:
    enum Part { List, Account, Launcher, Parts };
    enum class View { None, Checking, UpToDate, Failed };
    static constexpr uint64_t UpToDateMs = 1500;
    static constexpr uint64_t LimitMs = 10000;   // a server that does not answer: Launch does not wait longer

    void Begin(uint64_t now)
    {
        for (int i = 0; i < Parts; ++i) pending_[i] = failed_[i] = false;
        begunAt_ = now;
        doneAt_ = 0;
        begun_ = true;
    }
    void Start(Part part) { pending_[part] = true; }
    // Only an answer this check asked for counts (Launch and a login fetch lists of their own).
    bool Done(Part part, bool ok, uint64_t now)
    {
        if (!pending_[part]) return false;
        pending_[part] = false;
        failed_[part] = !ok;
        doneAt_ = now;
        return true;
    }
    uint64_t BegunAt() const { return begunAt_; }
    void Fail(Part part) { begun_ = true; pending_[part] = false; failed_[part] = true; }

    bool Running(uint64_t now) const { return Pending() && now - begunAt_ < LimitMs; }
    // What the bar says while nothing is offered; an offer takes the bar itself.
    View Show(uint64_t now, bool offered) const
    {
        if (!begun_ || offered) return View::None;
        if (Running(now)) return View::Checking;
        if (Pending()) return View::Failed;
        for (bool failed : failed_) if (failed) return View::Failed;
        return doneAt_ && now - doneAt_ < UpToDateMs ? View::UpToDate : View::None;
    }

private:
    bool Pending() const
    {
        for (bool pending : pending_) if (pending) return true;
        return false;
    }
    bool begun_ = false, pending_[Parts] = {}, failed_[Parts] = {};
    uint64_t begunAt_ = 0, doneAt_ = 0;
};

} // namespace MyClientLauncher
