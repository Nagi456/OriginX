#pragma once
// How far the download of a release's files is (they come one after another): written by the thread that downloads, read by
// the window while it draws the loading screen.
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <vector>

namespace MyClientLauncher {
class PackageProgress
{
    std::atomic<uint64_t> all_{0}, done_{0}, file_{0};
public:
    void Start(const std::vector<uint64_t>& sizes)
    {
        uint64_t all = 0;
        for (const uint64_t size : sizes) all += size;
        all_ = 0;   // (not known for a moment, rather than the new size with the old count)
        done_ = 0; file_ = 0;
        all_ = all;
    }
    void Stop() { all_ = 0; }
    // One file: `get` counts its bytes as they come.
    template <class F> void File(uint64_t size, F&& get)
    {
        struct Over { std::atomic<uint64_t>& bytes; ~Over() { bytes = 0; } } over{file_};
        get(file_);
        done_ += size;
    }
    // 0..1, or -1 when nothing is being fetched.
    double Part() const
    {
        const uint64_t all = all_;
        return all ? std::min(1.0, static_cast<double>(done_ + file_) / static_cast<double>(all)) : -1;
    }
};
}
