#pragma once
#include "SkinChannel.h"
#include <windows.h>
#include <wincodec.h>
#include "ComLifetime.h"

// Embedded 2048x1024 atlases are decoded and scaled to the skin channel size on first use.
namespace CapeLibrary {
inline constexpr uint32_t MaxId = static_cast<uint32_t>(MyClientSkin::Cape::Last);
inline const wchar_t* Name(uint32_t id) {
    constexpr const wchar_t* names[] = {L"なし", L"Founder", L"Member", L"Patron", L"Creator", L"Moderator", L"Nebula", L"Partner", L"Developer",
        L"Eclipse", L"Aurora", L"Royal", L"Crimson"};
    static_assert(sizeof(names) / sizeof(names[0]) == MaxId + 1);
    return names[id <= MaxId ? id : 0];
}
// `face`: the outside of the cape alone (seen from behind), RGBA at the design's own size.
inline constexpr uint32_t FaceWidth = 320, FaceHeight = 512;
inline bool Load(uint32_t id, std::vector<uint8_t>& rgba, std::vector<uint8_t>& face) {
    rgba.clear();
    face.clear();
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
            MyClientLifetime::ReleasePtr<IWICBitmapSource> whole;
            const WICRect outside{32, 32, static_cast<INT>(FaceWidth), static_cast<INT>(FaceHeight)};
            face.resize(FaceWidth * FaceHeight * 4);
            ok = ok && SUCCEEDED(WICConvertBitmapSource(GUID_WICPixelFormat32bppRGBA, frame.Get(), whole.Put())) && whole.Get() &&
                SUCCEEDED(whole->CopyPixels(&outside, FaceWidth * 4, static_cast<UINT>(face.size()), face.data()));
        }
    }
    if (!ok) { rgba.clear(); face.clear(); }
    return ok;
}
} // namespace CapeLibrary
