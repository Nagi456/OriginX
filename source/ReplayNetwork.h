#pragma once
// A successful WSAStartup owns exactly one cleanup, including socket/bind failure paths.
#include <utility>
namespace MyClientReplayNetwork {
class Lease {
    void (*cleanup_)() = nullptr;
public:
    Lease() = default;
    explicit Lease(void (*cleanup)()) noexcept : cleanup_(cleanup) {}
    Lease(const Lease&) = delete;
    Lease& operator=(const Lease&) = delete;
    Lease(Lease&& other) noexcept : cleanup_(other.cleanup_) { other.cleanup_ = nullptr; }
    Lease& operator=(Lease&& other) noexcept {
        if (this != &other) { Reset(); cleanup_ = other.cleanup_; other.cleanup_ = nullptr; }
        return *this;
    }
    ~Lease() { Reset(); }
    void Reset() { if (cleanup_) { const auto cleanup = cleanup_; cleanup_ = nullptr; cleanup(); } }
};
}
