#pragma once
#include <windows.h>
#include <objbase.h>
#include "ScopedLifetime.h"
namespace MyClientLifetime {
// Balance S_OK and S_FALSE on this thread; changed-mode belongs to the existing apartment.
class ComApartment {
    HRESULT result_;
public:
    ComApartment() : result_(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) {}
    ~ComApartment() { if (SUCCEEDED(result_)) CoUninitialize(); }
    bool Usable() const { return SUCCEEDED(result_) || result_ == RPC_E_CHANGED_MODE; }
    ComApartment(const ComApartment&) = delete;
    ComApartment& operator=(const ComApartment&) = delete;
};
}
