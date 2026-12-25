#pragma once
#include "SkinChannel.h"
#include <windows.h>
#include <wincodec.h>
#include "ComLifetime.h"

// Embedded 2048x1024 atlases are decoded and scaled to the skin channel size on first use.
namespace CapeLibrary {
inline constexpr uint32_t MaxId = static_cast<uint32_t>(MyClientSkin::Cape::Developer);
inline const wchar_t* Name(uint32_t id) {
    return id == 1 ? L"Founder" : id == 2 ? L"Member" : id == 3 ? L"Patron" : id == 4 ? L"Creator" : id == 5 ? L"Moderator" : id == 6 ? L"Nebula" : id == 7 ? L"Partner" : id == 8 ? L"Developer" : L"なし";   // id 2 (blue) is free for everyone: named after the roles (2026-11-13)
}
inline bool Load(uint32_t id, std::vector<uint8_t>& rgba) {
    rgba.clear();
    if (id < 1 || id > MaxId) return false;
    const HMODULE module = GetModuleHandleW(nullptr);
    if (!module) return false;
    const HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(100 + id), MAKEINTRESOURCEW(10));
    const HGLOBAL loaded = resource ? LoadResource(module, resource) : nullptr;
    const auto* bytes = loaded ? static_cast<const uint8_t*>(LockResource(loaded)) : nullptr;
    const DWORD size = resource ? SizeofResource(module, resource) : 0;
    if (!bytes || !size || size > 16 * 1024 * 1024) return false;
    MyClientLifetime::ComApartment apartment;
    if (!apartment.Usable()) return false;
    MyClientLifetime::ReleasePtr<IWICImagingFactory> factory;
    MyClientLifetime::ReleasePtr<IWICStream> stream;
    MyClientLifetime::ReleasePtr<IWICBitmapDecoder> decoder;
    MyClientLifetime::ReleasePtr<IWICBitmapFrameDecode> frame;
    MyClientLifetime::ReleasePtr<IWICBitmapScaler> scaler;
    MyClientLifetime::ReleasePtr<IWICBitmapSource> converted;
    bool ok = false;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory, reinterpret_cast<void**>(factory.Put()))) && factory.Get() &&
        SUCCEEDED(factory->CreateStream(stream.Put())) && stream.Get() &&
        SUCCEEDED(stream->InitializeFromMemory(const_cast<BYTE*>(bytes), size)) &&
        SUCCEEDED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, decoder.Put())) && decoder.Get() &&
        SUCCEEDED(decoder->GetFrame(0, frame.Put())) && frame.Get()) {
        UINT w = 0, h = 0;
        if (SUCCEEDED(frame->GetSize(&w, &h)) && w == 2048 && h == 1024 &&
            SUCCEEDED(factory->CreateBitmapScaler(scaler.Put())) && scaler.Get() &&
            SUCCEEDED(scaler->Initialize(frame.Get(), MyClientSkin::CapeWidth, MyClientSkin::CapeHeight, WICBitmapInterpolationModeFant)) &&
            SUCCEEDED(WICConvertBitmapSource(GUID_WICPixelFormat32bppRGBA, scaler.Get(), converted.Put())) && converted.Get()) {
            rgba.resize(MyClientSkin::CapeBytes);
            ok = SUCCEEDED(converted->CopyPixels(nullptr, MyClientSkin::CapeWidth * 4, MyClientSkin::CapeBytes, rgba.data()));
        }
    }
    if (!ok) rgba.clear();
    return ok;
}
} // namespace CapeLibrary
