// Settings written off the UI thread (DeferredSave.h): the newest text always lands, Flush waits for it.
#include "../DeferredSave.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <vector>
int main()
{
    std::mutex m; std::vector<std::string> wrote; bool fail = false;
    DeferredSave save([&](const std::wstring&, const std::string& bytes) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        std::lock_guard<std::mutex> lock(m);
        wrote.push_back(bytes); return !fail;
    });
    save.Flush();   // nothing posted: returns at once
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 50; i++) save.Post(L"config", "text " + std::to_string(i));
    const double posted = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    assert(posted < 15);                             // the caller does not wait for the file
    save.Flush();
    { std::lock_guard<std::mutex> lock(m); assert(wrote.back() == "text 49" && wrote.size() < 50); }   // newest text, older ones skipped
    std::wstring failed;
    assert(!save.TakeFailure(failed));
    fail = true; save.Post(L"config", "x"); save.Flush();
    assert(save.TakeFailure(failed) && failed == L"config" && !save.TakeFailure(failed));
    fail = false;
    save.Post(L"config", "last");
    { DeferredSave gone([&](const std::wstring&, const std::string& b) { std::lock_guard<std::mutex> lock(m); wrote.push_back(b); return true; });
      gone.Post(L"config", "at the end"); }          // destroyed right after: still written
    save.Flush();
    std::lock_guard<std::mutex> lock(m);
    bool end = false, last = false;
    for (const auto& w : wrote) { end |= w == "at the end"; last |= w == "last"; }
    assert(end && last);
    std::puts("deferred save ok");
}
