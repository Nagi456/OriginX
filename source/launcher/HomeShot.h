#pragma once
// The launcher's background (docs/superpowers/specs/2026-12-05-launcher-flarial-style-design.md): the author's own
// Minecraft screenshot (launcher/home-shot.jpg, embedded as the HOMESHOT resource), filling the window like CSS
// "cover" (cut evenly on the long side), blurred, and darkened toward the edges so the centred text stays readable.
// CoverCrop, Blur, Vignette and Darken are pure and unit-tested on the host (tests/launcher_home_shot.cpp).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace MyClientLauncher::HomeShot {

struct Crop { int x, y, w, h; };

// The part of a srcW x srcH picture that fills a dstW x dstH area without stretching.
inline Crop CoverCrop(int srcW, int srcH, int dstW, int dstH)
{
    if (srcW <= 0 || srcH <= 0 || dstW <= 0 || dstH <= 0) return {0, 0, std::max(srcW, 0), std::max(srcH, 0)};
    // srcW / srcH > dstW / dstH: the source is wider, keep its height
    if (static_cast<long long>(srcW) * dstH > static_cast<long long>(srcH) * dstW)
    {
        const int w = static_cast<int>((static_cast<long long>(srcH) * dstW + dstH / 2) / dstH);
        return {(srcW - w) / 2, 0, w, srcH};
    }
    const int h = static_cast<int>((static_cast<long long>(srcW) * dstH + dstW / 2) / dstW);
    return {0, (srcH - h) / 2, srcW, h};
}

// One box-blur pass over `count` pixels `step` apart (0x00RRGGBB), the edges repeated outward.
inline void BoxLine(uint32_t* px, int count, int step, int radius, std::vector<uint32_t>& line)
{
    line.resize(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) line[static_cast<size_t>(i)] = px[static_cast<size_t>(i) * step];
    const auto at = [&](int i) { return line[static_cast<size_t>(std::clamp(i, 0, count - 1))]; };
    const uint32_t span = static_cast<uint32_t>(2 * radius + 1);
    uint32_t sum[3] = {0, 0, 0};
    for (int i = -radius; i <= radius; ++i)
        for (int c = 0; c < 3; ++c) sum[c] += (at(i) >> (16 - 8 * c)) & 0xFF;
    for (int i = 0; i < count; ++i)
    {
        uint32_t out = 0;
        for (int c = 0; c < 3; ++c) out |= ((sum[c] + span / 2) / span) << (16 - 8 * c);
        px[static_cast<size_t>(i) * step] = out;
        const uint32_t leaving = at(i - radius), coming = at(i + radius + 1);
        for (int c = 0; c < 3; ++c) sum[c] += ((coming >> (16 - 8 * c)) & 0xFF) - ((leaving >> (16 - 8 * c)) & 0xFF);
    }
}

// A soft blur (three box passes each way, close to a Gaussian of about `radius`) of a w x h 0x00RRGGBB picture.
inline void Blur(uint32_t* px, int w, int h, int radius)
{
    if (!px || w <= 1 || h <= 1 || radius <= 0) return;
    std::vector<uint32_t> line;
    for (int pass = 0; pass < 3; ++pass)
    {
        for (int y = 0; y < h; ++y) BoxLine(px + static_cast<size_t>(y) * w, w, 1, radius, line);
        for (int x = 0; x < w; ++x) BoxLine(px + x, h, w, radius, line);
    }
}

// How far (0..1) the pixel at x, y of a w x h window is taken toward the background: a little everywhere, more
// toward the edges and the most in the corners.
inline double Vignette(int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0) return 0.0;
    const double dx = (x + 0.5 - w / 2.0) / (w / 2.0), dy = (y + 0.5 - h / 2.0) / (h / 2.0);
    const double d2 = std::clamp((dx * dx + dy * dy) / 2.0, 0.0, 1.0);
    return 0.32 + 0.48 * d2;
}

// 0x00RRGGBB taken `amount` of the way to the background RGB(8, 11, 20).
inline uint32_t Darken(uint32_t pixel, double amount)
{
    const auto mix = [amount](uint32_t c, double to) {
        return static_cast<uint32_t>(c + (to - c) * amount + 0.5);
    };
    return (mix((pixel >> 16) & 0xFF, 8) << 16) | (mix((pixel >> 8) & 0xFF, 11) << 8) | mix(pixel & 0xFF, 20);
}

} // namespace MyClientLauncher::HomeShot

#ifdef _WIN32
#include <windows.h>
#include <wincodec.h>

namespace MyClientLauncher::HomeShot {

// The embedded picture cut, scaled, blurred and darkened to w x h (a 32bpp top-down DIB). nullptr when it cannot
// be read; the window then paints a plain dark background. COM must be initialised on this thread.
inline HBITMAP Background(int w, int h, int blurRadius)
{
    if (w < 8 || h < 8 || w > 8192 || h > 8192) return nullptr;
    HRSRC found = FindResourceW(nullptr, L"HOMESHOT", MAKEINTRESOURCEW(10));
    HGLOBAL loaded = found ? LoadResource(nullptr, found) : nullptr;
    auto* bytes = loaded ? static_cast<BYTE*>(LockResource(loaded)) : nullptr;
    const DWORD size = found ? SizeofResource(nullptr, found) : 0;
    if (!bytes || !size) return nullptr;
    IWICImagingFactory* factory = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) || !factory) return nullptr;
    IWICStream* stream = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICBitmapClipper* clipper = nullptr;
    IWICBitmapScaler* scaler = nullptr;
    IWICFormatConverter* converter = nullptr;
    HBITMAP bitmap = nullptr;
    do
    {
        if (FAILED(factory->CreateStream(&stream)) || !stream || FAILED(stream->InitializeFromMemory(bytes, size))) break;
        if (FAILED(factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) || !decoder) break;
        if (FAILED(decoder->GetFrame(0, &frame)) || !frame) break;
        UINT srcW = 0, srcH = 0;
        if (FAILED(frame->GetSize(&srcW, &srcH)) || !srcW || !srcH) break;
        const Crop c = CoverCrop(static_cast<int>(srcW), static_cast<int>(srcH), w, h);
        const WICRect part{c.x, c.y, c.w, c.h};
        if (FAILED(factory->CreateBitmapClipper(&clipper)) || !clipper || FAILED(clipper->Initialize(frame, &part))) break;
        if (FAILED(factory->CreateBitmapScaler(&scaler)) || !scaler ||
            FAILED(scaler->Initialize(clipper, static_cast<UINT>(w), static_cast<UINT>(h), WICBitmapInterpolationModeFant))) break;
        if (FAILED(factory->CreateFormatConverter(&converter)) || !converter ||
            FAILED(converter->Initialize(scaler, GUID_WICPixelFormat32bppBGR, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) break;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof info.bmiHeader;
        info.bmiHeader.biWidth = w;
        info.bmiHeader.biHeight = -h;   // top-down
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bitmap || !bits) { bitmap = nullptr; break; }
        const UINT stride = static_cast<UINT>(w) * 4;
        if (FAILED(converter->CopyPixels(nullptr, stride, stride * static_cast<UINT>(h), static_cast<BYTE*>(bits))))
        {
            DeleteObject(bitmap);
            bitmap = nullptr;
            break;
        }
        auto* px = static_cast<uint32_t*>(bits);
        for (size_t i = 0; i < static_cast<size_t>(w) * h; ++i) px[i] &= 0x00FFFFFFu;
        Blur(px, w, h, blurRadius);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) px[static_cast<size_t>(y) * w + x] = Darken(px[static_cast<size_t>(y) * w + x], Vignette(x, y, w, h));
    } while (false);
    if (converter) converter->Release();
    if (scaler) scaler->Release();
    if (clipper) clipper->Release();
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    if (stream) stream->Release();
    factory->Release();
    return bitmap;
}

// The logo icon (resource 2) scaled smoothly to size x size, as a premultiplied 32bpp DIB for AlphaBlend. GDI's own
// icon scaling (LoadImage / DrawIconEx at another size) leaves jagged edges, so the 256 px image is scaled here.
// nullptr when it cannot be made. COM must be initialised on this thread.
inline HBITMAP Logo(HINSTANCE instance, int size)
{
    if (size < 4 || size > 1024) return nullptr;
    HICON icon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(2), IMAGE_ICON, 256, 256, LR_DEFAULTCOLOR));
    if (!icon) return nullptr;
    IWICImagingFactory* factory = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) || !factory)
    {
        DestroyIcon(icon);
        return nullptr;
    }
    IWICBitmap* source = nullptr;
    IWICBitmapScaler* scaler = nullptr;
    IWICFormatConverter* converter = nullptr;
    HBITMAP bitmap = nullptr;
    do
    {
        if (FAILED(factory->CreateBitmapFromHICON(icon, &source)) || !source) break;
        if (FAILED(factory->CreateBitmapScaler(&scaler)) || !scaler ||
            FAILED(scaler->Initialize(source, static_cast<UINT>(size), static_cast<UINT>(size), WICBitmapInterpolationModeFant))) break;
        if (FAILED(factory->CreateFormatConverter(&converter)) || !converter ||
            FAILED(converter->Initialize(scaler, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) break;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof info.bmiHeader;
        info.bmiHeader.biWidth = size;
        info.bmiHeader.biHeight = -size;   // top-down
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bitmap || !bits) { bitmap = nullptr; break; }
        const UINT stride = static_cast<UINT>(size) * 4;
        if (FAILED(converter->CopyPixels(nullptr, stride, stride * static_cast<UINT>(size), static_cast<BYTE*>(bits))))
        {
            DeleteObject(bitmap);
            bitmap = nullptr;
        }
    } while (false);
    if (converter) converter->Release();
    if (scaler) scaler->Release();
    if (source) source->Release();
    factory->Release();
    DestroyIcon(icon);
    return bitmap;
}

} // namespace MyClientLauncher::HomeShot
#endif
