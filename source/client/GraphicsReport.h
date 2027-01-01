#pragma once
// test404 (temporary, goes when the cause is known): why a PC whose graphics card has DirectX 12 refuses it. A user's RTX 5070 Ti
// answered D3D12CreateDevice with 0x887A0004, in Minecraft without OriginX too (TODO.md S-12). One report per game start, only when
// DirectX 12 is refused or the game draws with DirectX 11. Nothing is changed, and no folder or PC name is written.
#include <d3d11.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <windows.h>
#include <wrl/client.h>

#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>

namespace MyClientGraphicsReport {
using Say = std::function<void(const std::string&)>;
template <class T> using Com = Microsoft::WRL::ComPtr<T>;

inline std::string Code(HRESULT hr)
{
    char text[16];
    std::snprintf(text, sizeof text, "0x%08X", static_cast<unsigned>(hr));
    return text;
}
inline std::string Utf8(const wchar_t* text)
{
    char out[256] = {};
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out, sizeof out - 1, nullptr, nullptr);
    return out;
}
inline std::string Name(const DXGI_ADAPTER_DESC1& d)
{
    return Utf8(d.Description) + " (" + std::to_string(d.DedicatedVideoMemory >> 20) + " MB" +
           (d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE ? ", software" : "") + (d.Flags & DXGI_ADAPTER_FLAG_REMOTE ? ", remote" : "") + ")";
}

// Every graphics card Windows names, in Windows' order (the first is the one a program gets when it names none).
inline void Cards(const Say& say)
{
    using MakeFactory = HRESULT(WINAPI*)(REFIID, void**);
    using MakeDevice12 = HRESULT(WINAPI*)(IUnknown*, D3D_FEATURE_LEVEL, REFIID, void**);
    const HMODULE dxgi = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const HMODULE d3d12 = LoadLibraryExW(L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto factoryFn = dxgi ? reinterpret_cast<MakeFactory>(reinterpret_cast<void*>(GetProcAddress(dxgi, "CreateDXGIFactory1"))) : nullptr;
    const auto deviceFn = d3d12 ? reinterpret_cast<MakeDevice12>(reinterpret_cast<void*>(GetProcAddress(d3d12, "D3D12CreateDevice"))) : nullptr;
    Com<IDXGIFactory1> factory;
    const HRESULT made = factoryFn ? factoryFn(IID_PPV_ARGS(&factory)) : E_NOINTERFACE;
    if (FAILED(made) || !factory) { say("Graphics (test404): no list of graphics cards (" + Code(made) + ")."); return; }
    UINT count = 0;
    for (; count < 8; ++count) {
        Com<IDXGIAdapter1> card;
        DXGI_ADAPTER_DESC1 d{};
        if (factory->EnumAdapters1(count, &card) != S_OK || !card || FAILED(card->GetDesc1(&d))) break;
        UINT screens = 0;
        for (Com<IDXGIOutput> screen; screens < 8 && card->EnumOutputs(screens, screen.ReleaseAndGetAddressOf()) == S_OK;) ++screens;
        LARGE_INTEGER v{};
        const bool driver = SUCCEEDED(card->CheckInterfaceSupport(__uuidof(IDXGIDevice), &v));
        const HRESULT twelve = deviceFn ? deviceFn(card.Get(), D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), nullptr) : E_NOINTERFACE;
        say("Graphics (test404): card " + std::to_string(count) + " " + Name(d) + ", screens " + std::to_string(screens) + ", driver " +
            (driver ? std::to_string(HIWORD(v.HighPart)) + "." + std::to_string(LOWORD(v.HighPart)) + "." + std::to_string(HIWORD(v.LowPart)) + "." +
                          std::to_string(LOWORD(v.LowPart)) : std::string("?")) +
            ", DirectX 12 " + (SUCCEEDED(twelve) ? "yes" : "no (" + Code(twelve) + ")"));
    }
    if (!count) say("Graphics (test404): Windows names no graphics card.");
}

// The DLLs DirectX is made of in this game, and whether they are Windows' own; tools that sit between the game and the card.
inline void Files(const Say& say)
{
    wchar_t system[MAX_PATH] = {};
    const UINT length = GetSystemDirectoryW(system, MAX_PATH);
    std::string text;
    for (const wchar_t* name : {L"d3d12.dll", L"D3D12Core.dll", L"d3d11.dll", L"dxgi.dll", L"d3d9.dll", L"ReShade64.dll", L"nvngx_dlssg.dll", L"sl.interposer.dll",
                                L"RTSSHooks64.dll", L"SpecialK64.dll"}) {
        const HMODULE module = GetModuleHandleW(name);
        if (!module) continue;
        wchar_t path[1024] = {};
        const DWORD n = GetModuleFileNameW(module, path, 1024);
        const bool own = n && n < 1024 && length && length < MAX_PATH && CompareStringOrdinal(path, static_cast<int>(length), system, static_cast<int>(length), TRUE) == CSTR_EQUAL;
        text += (text.empty() ? "" : ", ") + Utf8(name) + (own ? " (Windows)" : " (from another folder)");
    }
    say("Graphics (test404): loaded: " + (text.empty() ? std::string("none") : text));
}

// What the DirectX control panel and Windows' graphics settings can switch. Names and numbers only: texts can hold folders.
inline void Settings(const Say& say)
{
    std::string text;
    int left = 24;
    const std::function<void(HKEY, const wchar_t*, const std::string&, int)> walk = [&](HKEY root, const wchar_t* path, const std::string& shown, int depth) {
        HKEY key = nullptr;
        if (RegOpenKeyExW(root, path, 0, KEY_READ | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS) return;
        for (DWORD i = 0; left > 0; ++i) {
            wchar_t name[256]; DWORD n = 256, type = 0, number = 0, size = sizeof number;
            const LSTATUS got = RegEnumValueW(key, i, name, &n, nullptr, &type, reinterpret_cast<BYTE*>(&number), &size);
            if (got != ERROR_SUCCESS && got != ERROR_MORE_DATA) break;
            if (wcschr(name, L'\\')) continue;
            --left;
            text += (text.empty() ? "" : ", ") + shown + Utf8(name) + (got == ERROR_SUCCESS && type == REG_DWORD ? "=" + std::to_string(number) : "");
        }
        for (DWORD i = 0; depth && left > 0; ++i) {
            wchar_t name[256]; DWORD n = 256;
            if (RegEnumKeyExW(key, i, name, &n, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
            walk(key, name, shown + Utf8(name) + "/", depth - 1);
        }
        RegCloseKey(key);
    };
    walk(HKEY_CURRENT_USER, L"Software\\Microsoft\\Direct3D", "user/", 2);
    walk(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Direct3D", "PC/", 1);
    say("Graphics (test404): Direct3D settings: " + (text.empty() ? std::string("none") : text));
}

inline void Report(const Say& say)
{
    static LONG once = 0;
    if (InterlockedExchange(&once, 1)) return;
    Cards(say);
    Files(say);
    Settings(say);
}

// The game made its picture with something other than DirectX 12: with what, on which card.
inline void NotTwelve(IUnknown* device, const Say& say)
{
    static LONG once = 0;
    if (!device || InterlockedExchange(&once, 1)) return;
    Com<ID3D11Device> eleven;
    Com<IDXGIDevice> dxgi;
    Com<IDXGIAdapter> card;
    Com<IDXGIAdapter1> card1;
    DXGI_ADAPTER_DESC1 d{};
    const bool is11 = SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&eleven))) && eleven;
    const bool known = SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&dxgi))) && dxgi && SUCCEEDED(dxgi->GetAdapter(&card)) && card &&
                       SUCCEEDED(card.As(&card1)) && card1 && SUCCEEDED(card1->GetDesc1(&d));
    say(std::string("Graphics (test404): the game draws with ") + (is11 ? "DirectX 11 (feature level " + Code(eleven->GetFeatureLevel()) + ")" : "neither DirectX 12 nor 11") +
        (known ? " on " + Name(d) : std::string()) + ".");
}
}  // namespace MyClientGraphicsReport
