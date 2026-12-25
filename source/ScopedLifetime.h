#pragma once
// Local ownership guards only; never shared across the HUD/DLL ABI.
namespace MyClientLifetime {
template<class T> class RestoreValue {
    T& target_; T saved_;
public:
    explicit RestoreValue(T& target) : target_(target), saved_(target) {}
    ~RestoreValue() noexcept { target_ = saved_; }
    RestoreValue(const RestoreValue&) = delete;
    RestoreValue& operator=(const RestoreValue&) = delete;
};
template<class T> class ReleasePtr {
    T* value_ = nullptr;
public:
    ReleasePtr() = default;
    ~ReleasePtr() { if (value_) value_->Release(); }
    T* operator->() const { return value_; }
    T* Get() const { return value_; }
    T** Put() { return &value_; } // for one creation call on an empty owner
    ReleasePtr(const ReleasePtr&) = delete;
    ReleasePtr& operator=(const ReleasePtr&) = delete;
};
}
