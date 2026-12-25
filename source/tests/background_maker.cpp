#include "../BackgroundMaker.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>
// Pictures made on another thread (Shulker Preview's first popup, 2026-12-24): the asker never waits.
using namespace std::chrono_literals;

template<class Test> bool Until(Test test)
{
    for (int i = 0; i < 2000; ++i) { if (test()) return true; std::this_thread::sleep_for(1ms); }
    return false;
}

int main()
{
    using Maker = BackgroundMaker<int, std::string>;
    // Asking does not wait for the work, and what is ready is handed over once.
    {
        std::atomic<bool> go{false};
        std::atomic<int> made{0};
        Maker maker([&](const int& n) { while (!go) std::this_thread::sleep_for(1ms); ++made; return std::to_string(n); });
        const auto before = std::chrono::steady_clock::now();
        maker.Ask("a", 1, false);
        maker.Ask("a", 1, false);   // asked again on every frame until it is there: made once
        assert(std::chrono::steady_clock::now() - before < 500ms);
        assert(maker.Take().empty());
        go = true;
        std::vector<std::pair<std::string, std::string>> got;
        assert(Until([&] { for (auto& one : maker.Take()) got.push_back(one); return !got.empty(); }));
        assert(got.size() == 1 && got[0].first == "a" && got[0].second == "1");
        std::this_thread::sleep_for(20ms);
        assert(made == 1 && maker.Take().empty());
        maker.Ask("a", 2, false);   // taken: may be asked for again
        assert(Until([&] { const auto more = maker.Take(); return more.size() == 1 && more[0].second == "2"; }));
    }
    // What is on screen now goes before what is made ahead, also when it was already waiting its turn.
    {
        std::atomic<bool> started{false}, go{false};
        std::mutex lock;
        std::vector<int> order;
        Maker maker([&](const int& n) {
            started = true;
            while (!go) std::this_thread::sleep_for(1ms);
            std::lock_guard<std::mutex> guard(lock);
            order.push_back(n);
            return std::string();
        });
        maker.Ask("0", 0, false);
        assert(Until([&] { return started.load(); }));
        for (int n = 1; n <= 4; ++n) maker.Ask(std::to_string(n), n, false);
        maker.Ask("9", 9, true);
        maker.Ask("3", 3, true);
        maker.Ask("0", 0, true);    // the one being made is left alone
        go = true;
        assert(Until([&] { std::lock_guard<std::mutex> guard(lock); return order.size() == 6; }));
        assert((order == std::vector<int>{0, 3, 9, 1, 2, 4}));
    }
    // Other texture packs: nothing asked for before is handed over, not even the one being made.
    {
        std::atomic<bool> started{false}, go{false};
        Maker maker([&](const int& n) { started = true; while (!go) std::this_thread::sleep_for(1ms); return std::to_string(n); });
        maker.Ask("x", 1, false);
        maker.Ask("y", 2, false);
        assert(Until([&] { return started.load(); }));
        maker.Forget();
        maker.Ask("x", 3, false);
        go = true;
        std::vector<std::pair<std::string, std::string>> got;
        assert(Until([&] { for (auto& one : maker.Take()) got.push_back(one); return !got.empty(); }));
        std::this_thread::sleep_for(20ms);
        for (auto& one : maker.Take()) got.push_back(one);
        assert(got.size() == 1 && got[0].first == "x" && got[0].second == "3");
    }
    // A file that cannot be read must not end the thread: an empty answer, and the next one is made.
    {
        Maker maker([](const int& n) -> std::string { if (n == 1) throw std::runtime_error("unreadable"); return "fine"; });
        maker.Ask("bad", 1, false);
        maker.Ask("good", 2, false);
        std::vector<std::pair<std::string, std::string>> got;
        assert(Until([&] { for (auto& one : maker.Take()) got.push_back(one); return got.size() == 2; }));
        assert(got[0].first == "bad" && got[0].second.empty() && got[1].second == "fine");
    }
    // Closing the client does not wait for everything still in the queue.
    {
        std::atomic<int> made{0};
        {
            Maker maker([&](const int&) { std::this_thread::sleep_for(5ms); ++made; return std::string(); });
            for (int n = 0; n < 500; ++n) maker.Ask(std::to_string(n), n, false);
        }
        assert(made < 100);
        Maker unused([](const int&) { return std::string(); });   // never asked: no thread to stop
    }
    std::cout << "background maker ok\n";
    return 0;
}
