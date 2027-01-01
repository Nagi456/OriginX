// In-game drawing (D3D12). MyClient.exe used to show the HUD in a transparent window on top of the
// game; any visible pixel there made Windows compose the game through the desktop and capped it at
// the monitor refresh rate (200 FPS -> 60). Now the HUD hands its finished picture over shared memory
// (HudFrameChannel.h) and this file draws it into the game's back buffer right before the game
// presents it, together with the 3D lines that must follow the camera exactly (Hitbox, Block Outline).
//
// How: the factory's swap chain creation is hooked at mod load; the game's own new swap chain and queue then give
// the addresses of IDXGISwapChain::Present/Present1, ResizeBuffers/ResizeBuffers1 and
// ID3D12CommandQueue::ExecuteCommandLists. Present and resize use the shared DXGI COM slots so capture
// hooks at the saved function entries see the composed frame. The queue uses its original code hook.
// A game whose swap chain was made earlier is found through a throw-away device + swap chain instead.
// The game's direct queue is taken from its swap chain creation or its first ExecuteCommandLists call. Each
// Present then records one small command list: upload the changed rows of the HUD picture, draw it as a
// textured rectangle plus the lines, and execute it on that queue.
// GetBuffer / GetCurrentBackBufferIndex are hooked too: the game draws into our own copies of its back
// buffers ("proxies"), so Frame Generation can present the extra frames and the game frame from its own
// thread at the right moments while the game goes on with its next frame (see PresentProxied).
// A game running on D3D11 is reported as unsupported and the HUD keeps its old window.
#include "Compositor.h"
#include "../ReplayEffects.h"
#include "Log.h"
#include "FeatureAdapter.h"
#include "HitboxWorld.h"
#include "CompositorGeometry.h"
#include "HudFrameChannel.h"
#include "CursorSpriteChannel.h"
#include "FrameGen.h"
#include "FrameGenPacing.h"
#include "FrameSampler.h"
#include "GraphicsReport.h"
#include "FeatureData.h"
#include "PresentPolicy.h"
#include "../CapturePresent.h"
#include "../QueueSteps.h"
#include "../PictureReturn.h"
#include "../ScreenWatch.h"
#include "ResizeWait.h"
#include "OwnHook.h"
#include "../MotionBlur.h"
#include "../Bottleneck.h"
#include "Profile.h"

#include <windows.h>
#include <algorithm>
#include <array>
#include <psapi.h>
#include <d3d12.h>
#include <tlhelp32.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <map>
#include <d3d11.h>
#include <dwmapi.h>
#include <dxgi1_5.h>
#include <dxgi1_6.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include <atomic>
#include <cmath>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <intrin.h>
#include <vector>

namespace MyClientCompositor {
namespace {
using Microsoft::WRL::ComPtr;

using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using Present1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT, const DXGI_PRESENT_PARAMETERS*);
using ResizeFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
using Resize1Fn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain3*, UINT, UINT, UINT, DXGI_FORMAT, UINT, const UINT*, IUnknown* const*);
using ExecuteFn = void(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);
using QueueFenceFn = HRESULT(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, ID3D12Fence*, UINT64);   // Signal / Wait
using GetBufferFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, REFIID, void**);
using BufferIndexFn = UINT(STDMETHODCALLTYPE*)(IDXGISwapChain3*);
using LatencyObjectFn = HANDLE(STDMETHODCALLTYPE*)(IDXGISwapChain2*);
using CreateFactoryFn = HRESULT(WINAPI*)(REFIID, void**);
using CreateChainFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory*, IUnknown*, DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**);
using CreateHwndFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*, IUnknown*, HWND, const DXGI_SWAP_CHAIN_DESC1*,
                                                 const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*, IDXGIOutput*, IDXGISwapChain1**);
using CreateCoreFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*, IUnknown*, IUnknown*, const DXGI_SWAP_CHAIN_DESC1*, IDXGIOutput*,
                                                 IDXGISwapChain1**);
using CreateCompFn = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*, IUnknown*, const DXGI_SWAP_CHAIN_DESC1*, IDXGIOutput*,
                                                 IDXGISwapChain1**);
using CreateDeviceFn = HRESULT(WINAPI*)(IUnknown*, D3D_FEATURE_LEVEL, REFIID, void**);
using SerializeRootFn = HRESULT(WINAPI*)(const D3D12_ROOT_SIGNATURE_DESC*, D3D_ROOT_SIGNATURE_VERSION, ID3DBlob**, ID3DBlob**);
template <class Fn> Fn Proc(HMODULE module, const char* name) {
    return module ? reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(module, name))) : nullptr;
}
using CompileFn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*, LPCSTR, LPCSTR, UINT, UINT,
                                   ID3DBlob**, ID3DBlob**);

void** presentationTable = nullptr;
std::atomic<IDXGISwapChain*> gamePresentationChain{nullptr};
std::atomic<HWND> gamePresentationWindow{nullptr};
void* presentTarget = nullptr; std::atomic<void*> presentOrig{nullptr};
void* present1Target = nullptr; std::atomic<void*> present1Orig{nullptr};
void* resizeTarget = nullptr; std::atomic<void*> resizeOrig{nullptr};
void* resize1Target = nullptr; std::atomic<void*> resize1Orig{nullptr};
// An overlay may have saved our detour before replacing the slot. When it
// calls back into the same method, continue directly to the initial entry.
template<class Fn, class... Args>
HRESULT CallPresentation(std::atomic<void*>& next, void* initial, bool& calling, Args... args) {
    if (calling) return reinterpret_cast<Fn>(initial)(args...);
    struct Scope {
        bool& flag;
        explicit Scope(bool& value) : flag(value) { flag = true; }
        ~Scope() { flag = false; }
    } scope(calling);
    return reinterpret_cast<Fn>(next.load())(args...);
}

// Sample the real Present calls, including those from the frame-generation presenter.
void NotePresentResult(IDXGISwapChain* swap, const char* method, UINT flags, HRESULT hr) {
    if (!swap || swap != gamePresentationChain.load() || (flags & DXGI_PRESENT_TEST)) return;
    static std::atomic<unsigned> transitions{0}, failures{0};
    const bool failedPresent = FAILED(hr);
    const bool noteFailure = failedPresent && failures.load() < 3 && failures.fetch_add(1) < 3;
    if (!noteFailure) {
        if (transitions.load() >= 4) return;
        static std::atomic<ULONGLONG> last{0};
        const auto now = GetTickCount64();
        auto previous = last.load(std::memory_order_relaxed);
        if ((previous && now - previous < 1000) || !last.compare_exchange_strong(previous, now)) return;
    }
    BOOL fullscreen = FALSE;
    const HRESULT queried = swap->GetFullscreenState(&fullscreen, nullptr);
    const unsigned state = FAILED(queried) ? 2 : (fullscreen ? 1 : 0);
    static std::atomic<unsigned> previousState{3};
    const bool changed = previousState.exchange(state) != state;
    if (noteFailure || (changed && transitions.load() < 4 && transitions.fetch_add(1) < 4))
        MyClientLog::Get().info("Audit: {} fullscreen={} flags=0x{:X} hr=0x{:08X} fullscreenQuery=0x{:08X}",
            method, state == 2 ? "unknown" : (fullscreen ? "yes" : "no"), flags,
            static_cast<uint32_t>(hr), static_cast<uint32_t>(queried));
    if (noteFailure && (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)) {   // why the driver gave up (test258)
        ComPtr<ID3D12Device> dev;
        const HRESULT reason = SUCCEEDED(swap->GetDevice(IID_PPV_ARGS(&dev))) && dev ? dev->GetDeviceRemovedReason() : E_NOINTERFACE;
        MyClientLog::Get().warn("Audit: the GPU device was removed; reason hr=0x{:08X}", static_cast<uint32_t>(reason));
    }
}

void BeforeChainPresent(IDXGISwapChain* swap, UINT flags);
void AfterChainPresent(IDXGISwapChain* swap, UINT flags);
void MarkStep(MyClientQueueSteps::Step step);   // test352
thread_local int chainPresentDepth = 0;   // DXGI's Present may call Present1: only the outer call is marked
struct ChainPresentScope {
    IDXGISwapChain* swap;
    UINT flags;
    ChainPresentScope(IDXGISwapChain* s, UINT f) : swap(s), flags(f) { if (chainPresentDepth++ == 0) BeforeChainPresent(swap, flags); }
    ~ChainPresentScope() { if (--chainPresentDepth == 0) AfterChainPresent(swap, flags); }
};
thread_local bool presentOrigCalling = false;
HRESULT CallPresent(IDXGISwapChain* swap, UINT sync, UINT flags) {
    const bool outer = !presentOrigCalling;
    ChainPresentScope ordered(swap, flags);
    const HRESULT hr = CallPresentation<PresentFn>(presentOrig, presentTarget, presentOrigCalling, swap, sync, flags);
    if (outer) NotePresentResult(swap, "Present", flags, hr);
    return hr;
}
thread_local bool present1OrigCalling = false;
HRESULT CallPresent1(IDXGISwapChain1* swap, UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS* params) {
    const bool outer = !present1OrigCalling;
    ChainPresentScope ordered(swap, flags);
    const HRESULT hr = CallPresentation<Present1Fn>(present1Orig, present1Target, present1OrigCalling, swap, sync, flags, params);
    if (outer) NotePresentResult(swap, "Present1", flags, hr);
    return hr;
}
thread_local bool resizeOrigCalling = false;
template<class... Args>
HRESULT CallResize(Args... args) {
    return CallPresentation<ResizeFn>(resizeOrig, resizeTarget, resizeOrigCalling, args...);
}
thread_local bool resize1OrigCalling = false;
template<class... Args>
HRESULT CallResize1(Args... args) {
    return CallPresentation<Resize1Fn>(resize1Orig, resize1Target, resize1OrigCalling, args...);
}

void* executeTarget = nullptr; ExecuteFn executeOrig = nullptr;
void* signalTarget = nullptr; QueueFenceFn signalOrig = nullptr;   // test352: ID3D12CommandQueue::Signal (diagnostics)
void* waitTarget = nullptr; QueueFenceFn waitOrig = nullptr;       // test352, test361: ID3D12CommandQueue::Wait
void* getBufferTarget = nullptr; GetBufferFn getBufferOrig = nullptr;
void* indexTarget = nullptr; BufferIndexFn indexOrig = nullptr;
bool proxyHooks = false;                    // both GetBuffer and GetCurrentBackBufferIndex are hooked
void* latencyTarget = nullptr; LatencyObjectFn latencyOrig = nullptr;   // IDXGISwapChain2::GetFrameLatencyWaitableObject
std::atomic<bool> hooksAfterChain{false};   // the hooks came from a probe chain: the game's chain (and maybe its latency object) came first
void* createChainTarget = nullptr; CreateChainFn createChainOrig = nullptr;
void* createHwndTarget = nullptr; CreateHwndFn createHwndOrig = nullptr;
void* createCoreTarget = nullptr; CreateCoreFn createCoreOrig = nullptr;
void* createCompTarget = nullptr; CreateCompFn createCompOrig = nullptr;
bool tearingSupported = false;              // the system can present with tearing (IDXGIFactory5)

std::atomic<ID3D12CommandQueue*> gameQueue{nullptr};
std::atomic<bool> enabled{false};
std::mutex renderMutex;   // Present / ResizeBuffers may come from different threads

void Info(const std::string& text);
void Warn(const std::string& text);
// ---- test361: is the swap chain's next picture back from Windows? (PictureReturn.h) ----
struct PictureReturns {
    std::mutex mutex;                     // both below; no DXGI call under it (dxgi.dll puts its Wait in under its own lock)
    MyClientPictureReturn::Gate gate;
    ComPtr<ID3D12Fence> fence;            // dxgi.dll's: counts up as Windows gives the pictures back
} pictureReturns;
void NotePictureWait(ID3D12Fence* fence, uint64_t value) {
    ComPtr<ID3D12Fence> other;            // let go after the lock
    std::lock_guard guard(pictureReturns.mutex);
    if (pictureReturns.fence.Get() != fence) {   // the first one, or a new swap chain
        other = fence;
        other.Swap(pictureReturns.fence);
        pictureReturns.gate = {};
    }
    pictureReturns.gate.Waited(value);
}
void ForgetPictureReturns() {
    ComPtr<ID3D12Fence> old;
    std::lock_guard guard(pictureReturns.mutex);
    old.Swap(pictureReturns.fence);
    pictureReturns.gate = {};
}
// Around every present of the game's chain: marks for the stops' log line, and one more picture handed to Windows.
void BeforeChainPresent(IDXGISwapChain* swap, UINT flags) {
    if (!swap || (flags & DXGI_PRESENT_TEST)) return;
    if (swap == gamePresentationChain.load()) MarkStep(MyClientQueueSteps::Step::Ours);
}
void AfterChainPresent(IDXGISwapChain* swap, UINT flags) {
    if (!swap || (flags & DXGI_PRESENT_TEST)) return;
    if (swap == gamePresentationChain.load()) {
        MarkStep(MyClientQueueSteps::Step::Handover);
        std::lock_guard guard(pictureReturns.mutex);
        pictureReturns.gate.Presented();
    }
}

// ---- inputs ----
std::mutex inputMutex;
Camera camera; uint64_t cameraAt = 0;
Matrices matrices{}; float matricesPos[3] = {}; uint64_t matricesAt = 0;
std::vector<MyClientTabList::Box> boxes; uint64_t boxesAt = 0;
std::vector<float> boxShifts;   // 3 per box of `boxes`, or empty (no shift known yet)
bool hasTarget = false; int targetX = 0, targetY = 0, targetZ = 0; uint64_t targetAt = 0;
NameMarkFrames nameMarkFrames;

// ---- render state (renderMutex) ----
// One per back buffer. Everything the CPU writes for a frame (upload rows, vertices) lives here, so the
// CPU only waits when it comes back to the same back buffer — normally long finished. Waiting for the
// previous frame instead stopped the game overlapping CPU and GPU work and cost a third of the FPS.
struct Frame {
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12Resource> back;
    D3D12_CPU_DESCRIPTOR_HANDLE rtv{};
    UINT64 fenceValue = 0;                     // signalled when the GPU is done with this frame's list
    ComPtr<ID3D12Resource> upload;             // HUD rows for this frame
    uint8_t* uploadBytes = nullptr;
    UINT64 uploadSize = 0;
    ComPtr<ID3D12Resource> vertexBuffer;
    Vertex* vertexBytes = nullptr;
    ComPtr<ID3D12CommandAllocator> copyAllocator;   // copying the game's proxy picture into this back buffer
    UINT64 copyFenceValue = 0;
    ComPtr<ID3D12Resource> spriteUpload;       // the cursor sprite's picture for this frame (when it changed)
    uint8_t* spriteBytes = nullptr;
    UINT64 spriteUploadSize = 0;
};
ComPtr<ID3D12Device> device;
ComPtr<ID3D12DescriptorHeap> rtvHeap, srvHeap;
UINT rtvStep = 0;
std::vector<Frame> frames;
IDXGISwapChain* boundSwap = nullptr;   // identity only, never dereferenced or kept alive
bool boundTearing = false;             // boundSwap may present with DXGI_PRESENT_ALLOW_TEARING
DXGI_FORMAT backFormat = DXGI_FORMAT_UNKNOWN;
UINT backWidth = 0, backHeight = 0;
std::atomic<unsigned> screenHeight{0};   // backHeight, for the game's threads
ComPtr<ID3D12GraphicsCommandList> list, copyList;
ComPtr<ID3D12Fence> fence;
HANDLE fenceEvent = nullptr;
UINT64 fenceValue = 0;
ComPtr<ID3D12RootSignature> rootSignature;
ComPtr<ID3DBlob> vsBlob, psBlob;
ComPtr<ID3D12PipelineState> pipeline;
DXGI_FORMAT pipelineFormat = DXGI_FORMAT_UNKNOWN;
ComPtr<ID3D12Resource> texture;
UINT textureWidth = 0, textureHeight = 0, uploadPitch = 0;
D3D12_RESOURCE_STATES textureState = D3D12_RESOURCE_STATE_COPY_DEST;
bool textureFilled = false;
// The OriginX logo drawn beside users' name tags (slot 2), uploaded once from LogoMarkPixels.inc.
#include "LogoMarkPixels.inc"
ComPtr<ID3D12Resource> logoTexture, logoUpload;
bool logoReady = false;
// Shulker Preview's popup at the cursor (slot 3, CursorSpriteChannel.h): the HUD's picture, placed on every frame.
MyClientCursorSprite::Channel sprite;
MyClientCursorSprite::Reader spriteReader;
std::vector<uint32_t> spriteStaging;
ComPtr<ID3D12Resource> spriteTexture;
UINT spriteWidth = 0, spriteHeight = 0, spritePitch = 0;
D3D12_RESOURCE_STATES spriteState = D3D12_RESOURCE_STATE_COPY_DEST;
bool spriteFilled = false;
std::atomic<uint64_t> spriteKey{0}, spriteKeyAt{0};   // the box the game shows under the cursor (SetCursorSpriteKey)
HWND gameWindow = nullptr;                            // the swap chain's window, for the cursor position
// ---- replay editor preview and video export (2026-11-12, ReplayVideoChannel.h) ----
// Preview: the game's own picture of the frame, copied and drawn shrunk into the editor's box (no blending), under
// the HUD. Capture: a later frame's back buffer, before anything of OriginX is drawn on it, read back for the encoder.
std::mutex previewMutex;
bool previewOn = false;
float previewBox[4] = {};                               // x, y, w, h, 0..1 of the picture
MyClientReplayFx::Params previewFx;                     // the editor's Effect item, drawn by psfx on the preview
ComPtr<ID3DBlob> psFxBlob;                              // psfx (none: the preview is drawn without effects)
ComPtr<ID3D12Resource> previewTexture;                  // a copy of the back buffer (same size and format)
D3D12_RESOURCE_STATES previewState = D3D12_RESOURCE_STATE_COPY_DEST;
// Motion Blur: the last shown game picture (before the HUD), mixed into the next one (SRV slot 4).
ComPtr<ID3D12Resource> blurTexture;
D3D12_RESOURCE_STATES blurState = D3D12_RESOURCE_STATE_COPY_DEST;
ComPtr<ID3D12PipelineState> blurPipeline;               // the picture drawn with the blend factor (colour only)
double blurLastMs = 0;
bool blurHasHistory = false;
ComPtr<ID3D12PipelineState> previewPipeline;            // the same shaders, blending off
UINT srvStep = 0;
std::mutex captureMutex;
int captureCountdown = -1;                              // presents to let pass; 0 = capture this one; -1 = none
int captureState = 0;                                   // 0 none, 1 ready, 2 failed
std::vector<uint32_t> capturePixels;
UINT captureWidth = 0, captureHeight = 0;
std::string captureError;
ComPtr<ID3D12CommandAllocator> captureAllocator;
ComPtr<ID3D12GraphicsCommandList> captureList;
ComPtr<ID3D12Resource> readback;
UINT64 readbackSize = 0;
constexpr UINT kMaxVertices = 16384;   // 24 hitboxes x 96 segments x 6 + outline + picture fits
std::vector<uint32_t> staging;
std::vector<Vertex> vertices;
MyClientHudFrame::Channel hud;
MyClientHudFrame::Reader reader;
bool failed = false;

Host host{};
void Info(const std::string& text) { if (host.info) host.info(text); }
void Warn(const std::string& text) { if (host.warn) host.warn(text); }

// Each call site keeps its own failure limit and preserves the original HRESULT.
HRESULT NoteSignal(HRESULT hr, const char* site, std::atomic<unsigned>& failures) {
    if (FAILED(hr) && failures.load() < 3 && failures.fetch_add(1) < 3)
        MyClientLog::Get().warn("Audit: queue Signal failed site={} hr=0x{:08X}", site, static_cast<uint32_t>(hr));
    return hr;
}

void Fail(const char* what, HRESULT hr) {
    if (failed) return;
    failed = true;
    enabled.store(false);
    char code[16];
    std::snprintf(code, sizeof code, "0x%08X", static_cast<uint32_t>(hr));
    Warn(std::string("In-game drawing stopped: ") + what + " failed (" + code + "); the HUD falls back to its window.");
    if (auto* h = hud.Data()) { h->dllState = MyClientHudFrame::Unsupported; h->dllError = static_cast<uint32_t>(hr); }
}

D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* r, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = r;
    b.Transition.StateBefore = before;
    b.Transition.StateAfter = after;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    return b;
}
D3D12_HEAP_PROPERTIES HeapOf(D3D12_HEAP_TYPE type) { D3D12_HEAP_PROPERTIES h{}; h.Type = type; return h; }
D3D12_RESOURCE_DESC BufferDesc(UINT64 bytes) {
    D3D12_RESOURCE_DESC d{};
    d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = bytes; d.Height = 1; d.DepthOrArraySize = 1;
    d.MipLevels = 1; d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    return d;
}

// The swap chain's real back buffers and index; our own GetBuffer / GetCurrentBackBufferIndex hooks would
// hand out the proxies the game draws into.
HRESULT RealBuffer(IDXGISwapChain* swap, UINT i, ComPtr<ID3D12Resource>& out) {
    out.Reset();
    if (!swap) return E_POINTER;
    return getBufferOrig ? getBufferOrig(swap, i, IID_PPV_ARGS(&out)) : swap->GetBuffer(i, IID_PPV_ARGS(&out));
}
UINT RealIndex(IDXGISwapChain3* swap3) { return indexOrig ? indexOrig(swap3) : swap3->GetCurrentBackBufferIndex(); }

// ---- proxies (proxyMutex: only held for a lookup, never while taking renderMutex) ----
// The game's GetBuffer returns these textures (same size and format as the real back buffers) and its
// GetCurrentBackBufferIndex our own index, so the game never touches a real back buffer: each Present copies
// the proxy it drew into to the real one (or Frame Generation takes it), and the real presents can happen later
// on another thread. Only made for swap chains whose buffers the game takes after the hooks are in (creation or
// ResizeBuffers); one taken earlier keeps the real buffers and the old path.
struct Proxy {
    IDXGISwapChain* swap = nullptr;   // identity only
    std::vector<ComPtr<ID3D12Resource>> buffers;
    UINT index = 0;                   // the proxy the game draws into now
};
std::mutex proxyMutex;
std::vector<Proxy> proxies;
Proxy* FindProxy(IDXGISwapChain* swap) {
    for (auto& p : proxies)
        if (p.swap == swap) return &p;
    return nullptr;
}
void ForgetProxies(IDXGISwapChain* swap) {
    ForgetPictureReturns();
    std::lock_guard guard(proxyMutex);
    for (size_t i = 0; i < proxies.size(); i++)
        if (proxies[i].swap == swap) { proxies.erase(proxies.begin() + static_cast<std::ptrdiff_t>(i)); return; }
}

// Capture and overlay tools loaded into the game, by their hook DLLs.
std::string CaptureModules() {
    static const wchar_t* const kNames[] = {L"graphics-hook64.dll", L"DiscordHook64.dll", L"GameOverlayRenderer64.dll",
                                            L"RTSSHooks64.dll", L"nvspcap64.dll", L"MSIAfterburner.dll"};
    std::string out;
    for (const wchar_t* name : kNames) {
        if (!GetModuleHandleW(name)) continue;
        if (!out.empty()) out += ", ";
        for (const wchar_t* c = name; *c; ++c) out += static_cast<char>(*c);
    }
    return out.empty() ? "none" : out;
}
bool FromOriginX(void* returnAddress) {
    static const auto range = [] {
        HMODULE self = nullptr;
        MODULEINFO info{};
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&FromOriginX), &self);
        if (self) GetModuleInformation(GetCurrentProcess(), self, &info, sizeof info);
        const auto base = reinterpret_cast<uintptr_t>(info.lpBaseOfDll);
        return std::pair<uintptr_t, uintptr_t>(base, base + info.SizeOfImage);
    }();
    const auto at = reinterpret_cast<uintptr_t>(returnAddress);
    return at >= range.first && at < range.second;
}

bool FromGame(void* returnAddress) {
    static const auto range = [] {
        MODULEINFO info{};
        GetModuleInformation(GetCurrentProcess(), GetModuleHandleW(nullptr), &info, sizeof info);
        const auto base = reinterpret_cast<uintptr_t>(info.lpBaseOfDll);
        return std::pair<uintptr_t, uintptr_t>(base, base + info.SizeOfImage);
    }();
    const auto at = reinterpret_cast<uintptr_t>(returnAddress);
    return at >= range.first && at < range.second;
}

double NowMs();
std::atomic<unsigned> displayHz{0};
bool WaitForChecked(UINT64 value);
// r57-test40 (stutter in play: "time outside the frame 505.7 ms", outside every game hook): the GPU waits below
// time out at 500 ms. A wait that takes over 30 ms is logged (which wait, how far the GPU was, timed out or not).
void NoteGpuWait(const char* site, double startMs, UINT64 wanted, UINT64 completed, DWORD result) {
    const double took = NowMs() - startMs;
    if (took < 30.0) return;
    static double loggedAt = 0;
    if (loggedAt && NowMs() - loggedAt < 2000.0) return;
    loggedAt = NowMs();
    char text[220];
    std::snprintf(text, sizeof text, "Stutter: GPU wait '%s' took %.1f ms (wanted %llu, GPU at %llu, %s)", site, took,
                  static_cast<unsigned long long>(wanted), static_cast<unsigned long long>(completed),
                  result == WAIT_TIMEOUT ? "timed out" : "finished");
    Info(text);
}
std::atomic<uint64_t> gpuTimeouts{0};
// GPU waits that timed out (frame skipped, nothing reset or freed), added up since the game started
// (author 2026-11-20). Called once a minute by the timing summary; a line is written only when the count went up.
void ReportGpuTimeouts() {
    static uint64_t total = 0;
    const uint64_t added = gpuTimeouts.exchange(0) + MyClientFrameGen::TakeGpuTimeouts();
    total += added;
    if (!added) return;
    Info("GPU timeouts: +" + std::to_string(added) + " in the last minute, " + std::to_string(total) + " since start");
}
bool WaitFor(UINT64 value) {
    if (!value) return true;
    if (!fence) return false;
    if (fence->GetCompletedValue() < value && SUCCEEDED(fence->SetEventOnCompletion(value, fenceEvent))) {
        const double start = NowMs();
        const DWORD r = WaitForSingleObject(fenceEvent, 500);
        NoteGpuWait("frame fence", start, value, fence->GetCompletedValue(), r);
    }
    const bool done = fence->GetCompletedValue() >= value;
    if (!done) gpuTimeouts.fetch_add(1, std::memory_order_relaxed);
    return done;
}
bool WaitForGpu() { return WaitFor(fenceValue); }   // everything submitted so far (resize, new texture size)
// The same wait, saying whether the GPU really got there (the export must not read a copy still in flight).
bool WaitForChecked(UINT64 value) {
    return WaitFor(value);
}

// Only Resize uses unbounded retries. Keep a private device reference: the
// presenter may still be using render state before we can take renderMutex.
struct ResizeWait {
    ComPtr<ID3D12Device> resizeDevice;
    const char* operation;
    const double started = NowMs();
    bool removed = false;

    ResizeWait(IDXGISwapChain* swap, const char* name) : operation(name) {
        if (swap) swap->GetDevice(IID_PPV_ARGS(&resizeDevice));
    }
    bool Removed(const char* stage) {
        if (removed) return true;
        const HRESULT reason = resizeDevice ? resizeDevice->GetDeviceRemovedReason() : S_OK;
        if (reason == S_OK) return false;
        removed = true;
        char text[256];
        std::snprintf(text, sizeof text, "%s: waited %.3f s for %s; device removed (0x%08lx), continuing native resize",
                      operation, (NowMs() - started) / 1000.0, stage, static_cast<unsigned long>(reason));
        Warn(text);
        return true;
    }
    template <class Wait>
    bool UntilReady(const char* stage, DWORD intervalMs, Wait wait) {
        return MyClientResizeWait::UntilReady([&] {
            const double attemptStarted = NowMs();
            const bool ready = wait();
            // A missing event / SetEventOnCompletion failure can return at once.
            // Keep that error path from spinning and flooding WARNs on a live device.
            if (!ready && !Removed(stage)) {
                const double remaining = intervalMs - (NowMs() - attemptStarted);
                if (remaining > 0) Sleep(static_cast<DWORD>(std::ceil(remaining)));
            }
            return ready;
        }, [&] { return Removed(stage); }, [&] {
            char text[256];
            std::snprintf(text, sizeof text, "%s: waited %.3f s for %s; retrying",
                          operation, (NowMs() - started) / 1000.0, stage);
            Warn(text);
        });
    }
};

bool WaitDirectIdle();
bool ReleaseTargets(ResizeWait* resize = nullptr) {
    const auto wait = [&](const char* stage, auto attempt) {
        return resize ? resize->UntilReady(stage, 500, attempt) : attempt();
    };
    if (!wait("WaitDirectIdle", [] { return WaitDirectIdle(); }) ||
        !wait("frame fence", [] { return WaitForGpu(); }) ||
        !wait("FrameGen fence", [] { return MyClientFrameGen::Release(); })) return false;
    // FG copies are sized for these back buffers.
    previewTexture.Reset();        // sized for these back buffers too
    blurTexture.Reset();           // and Motion Blur's last picture
    blurHasHistory = false;
    frames.clear();
    boundSwap = nullptr;
    return true;
}

const char* kShader = R"(
struct VsIn { float2 pos : POSITION; float2 uv : TEXCOORD; float4 col : COLOR; };
struct PsIn { float4 pos : SV_POSITION; float2 uv : TEXCOORD; float4 col : COLOR; };
PsIn vs(VsIn i) { PsIn o; o.pos = float4(i.pos, 0, 1); o.uv = i.uv; o.col = i.col; return o; }
Texture2D picture : register(t0);
SamplerState linearClamp : register(s0);
float4 ps(PsIn i) : SV_Target { return i.uv.x < 0 ? i.col : picture.Sample(linearClamp, i.uv) * i.col; }
)";

bool CreateDeviceObjects() {
    D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 16, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
    HRESULT hr = device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&rtvHeap));
    if (FAILED(hr)) { Fail("CreateDescriptorHeap(RTV)", hr); return false; }
    rtvStep = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    // slot 0: the HUD picture, slot 1: the replay editor's preview copy, slot 2: the name tag logo, slot 3: the cursor sprite,
    // slot 4: Motion Blur's last picture
    D3D12_DESCRIPTOR_HEAP_DESC srvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 5, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
    hr = device->CreateDescriptorHeap(&srvDesc, IID_PPV_ARGS(&srvHeap));
    if (FAILED(hr)) { Fail("CreateDescriptorHeap(SRV)", hr); return false; }
    srvStep = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    hr = device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence));
    if (FAILED(hr)) { Fail("CreateFence", hr); return false; }
    fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    // Root signature: one SRV table (the picture), four constants for the preview's effect (b0, psfx only) and a
    // linear/clamp sampler.
    D3D12_DESCRIPTOR_RANGE range{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0};
    D3D12_ROOT_PARAMETER params[2]{};
    params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    params[0].DescriptorTable.NumDescriptorRanges = 1;
    params[0].DescriptorTable.pDescriptorRanges = &range;
    params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    params[1].Constants = {0, 0, 4};
    params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC rs{2, params, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
    HMODULE d3d12 = GetModuleHandleW(L"d3d12.dll");
    auto serialize = Proc<SerializeRootFn>(d3d12, "D3D12SerializeRootSignature");
    if (!serialize) { Fail("D3D12SerializeRootSignature lookup", E_NOINTERFACE); return false; }
    ComPtr<ID3DBlob> blob, error;
    hr = serialize(&rs, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &error);
    if (FAILED(hr)) { Fail("D3D12SerializeRootSignature", hr); return false; }
    hr = device->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&rootSignature));
    if (FAILED(hr)) { Fail("CreateRootSignature", hr); return false; }

    // Shaders, compiled once with the system's d3dcompiler_47.dll.
    HMODULE compiler = LoadLibraryW(L"d3dcompiler_47.dll");
    auto compile = Proc<CompileFn>(compiler, "D3DCompile");
    if (!compile) { Fail("loading d3dcompiler_47.dll", E_NOINTERFACE); return false; }
    hr = compile(kShader, std::strlen(kShader), "myclient", nullptr, nullptr, "vs", "vs_5_0", 0, 0, &vsBlob, &error);
    if (FAILED(hr)) { Fail("compiling the vertex shader", hr); return false; }
    hr = compile(kShader, std::strlen(kShader), "myclient", nullptr, nullptr, "ps", "ps_5_0", 0, 0, &psBlob, &error);
    if (FAILED(hr)) { Fail("compiling the pixel shader", hr); return false; }
    // The preview's effect shader: optional (without it the preview shows the plain picture; the export still has them).
    const std::string fxSource = std::string(kShader) + MyClientReplayFx::kPreviewShaderFx;
    ComPtr<ID3DBlob> fxError;
    if (FAILED(compile(fxSource.c_str(), fxSource.size(), "myclient", nullptr, nullptr, "psfx", "ps_5_0", 0, 0, &psFxBlob, &fxError))) {
        psFxBlob.Reset();
        MyClientLog::Get().warn("Compositor: the replay preview's effect shader did not compile (the preview shows no effects)");
    }

    return true;
}

// CPU-written memory of one frame: its vertices and (while the HUD picture is shown) its upload rows.
bool EnsureFrameBuffers(Frame& f, bool needUpload) {
    const auto uploadHeap = HeapOf(D3D12_HEAP_TYPE_UPLOAD);
    D3D12_RANGE none{0, 0};
    if (!f.vertexBuffer) {
        const auto vb = BufferDesc(UINT64(kMaxVertices) * sizeof(Vertex));
        HRESULT hr = device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &vb, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                     IID_PPV_ARGS(&f.vertexBuffer));
        if (FAILED(hr)) { Fail("creating a vertex buffer", hr); return false; }
        hr = f.vertexBuffer->Map(0, &none, reinterpret_cast<void**>(&f.vertexBytes));
        if (FAILED(hr)) { Fail("mapping a vertex buffer", hr); return false; }
    }
    const UINT64 size = UINT64(uploadPitch) * textureHeight;
    if (needUpload && f.uploadSize != size) {
        f.upload.Reset(); f.uploadBytes = nullptr; f.uploadSize = 0;
        const auto u = BufferDesc(size);
        HRESULT hr = device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &u, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                     IID_PPV_ARGS(&f.upload));
        if (FAILED(hr)) { Fail("creating a HUD upload buffer", hr); return false; }
        hr = f.upload->Map(0, &none, reinterpret_cast<void**>(&f.uploadBytes));
        if (FAILED(hr)) { Fail("mapping a HUD upload buffer", hr); return false; }
        f.uploadSize = size;
    }
    return true;
}

bool CreatePipeline(DXGI_FORMAT format) {
    D3D12_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    };
    D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
    p.pRootSignature = rootSignature.Get();
    p.VS = {vsBlob->GetBufferPointer(), vsBlob->GetBufferSize()};
    p.PS = {psBlob->GetBufferPointer(), psBlob->GetBufferSize()};
    auto& blend = p.BlendState.RenderTarget[0];
    blend.BlendEnable = TRUE;   // premultiplied alpha
    blend.SrcBlend = D3D12_BLEND_ONE; blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA; blend.BlendOp = D3D12_BLEND_OP_ADD;
    blend.SrcBlendAlpha = D3D12_BLEND_ONE; blend.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA; blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    blend.LogicOp = D3D12_LOGIC_OP_NOOP;
    blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    p.SampleMask = UINT_MAX;
    p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    p.RasterizerState.DepthClipEnable = TRUE;
    p.DepthStencilState.DepthEnable = FALSE;
    p.DepthStencilState.StencilEnable = FALSE;
    p.InputLayout = {layout, 3};
    p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    p.NumRenderTargets = 1;
    p.RTVFormats[0] = format;
    p.SampleDesc.Count = 1;
    pipeline.Reset();
    const HRESULT hr = device->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&pipeline));
    if (FAILED(hr)) { Fail("CreateGraphicsPipelineState", hr); return false; }
    pipelineFormat = format;
    // The replay editor's preview: the game picture as it is (its alpha is not a coverage), so no blending.
    // Optional: without it there is simply no shrunk preview.
    blend.BlendEnable = FALSE;
    if (psFxBlob) p.PS = {psFxBlob->GetBufferPointer(), psFxBlob->GetBufferSize()};
    previewPipeline.Reset();
    if (FAILED(device->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&previewPipeline)))) previewPipeline.Reset();
    // Motion Blur: out = last * f + now * (1 - f), colour only (the game's alpha is left as it is). Optional.
    p.PS = {psBlob->GetBufferPointer(), psBlob->GetBufferSize()};
    blend.BlendEnable = TRUE;
    blend.SrcBlend = D3D12_BLEND_BLEND_FACTOR; blend.DestBlend = D3D12_BLEND_INV_BLEND_FACTOR; blend.BlendOp = D3D12_BLEND_OP_ADD;
    blend.SrcBlendAlpha = D3D12_BLEND_ZERO; blend.DestBlendAlpha = D3D12_BLEND_ONE; blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_RED | D3D12_COLOR_WRITE_ENABLE_GREEN | D3D12_COLOR_WRITE_ENABLE_BLUE;
    blurPipeline.Reset();
    if (FAILED(device->CreateGraphicsPipelineState(&p, IID_PPV_ARGS(&blurPipeline)))) {
        blurPipeline.Reset();
        MyClientLog::Get().warn("Motion Blur: its pipeline could not be made (no blur)");
    }
    return true;
}

bool Bind(IDXGISwapChain* swap) {
    if (!ReleaseTargets()) return false;
    DXGI_SWAP_CHAIN_DESC desc{};
    HRESULT hr = swap->GetDesc(&desc);
    if (FAILED(hr)) { Fail("IDXGISwapChain::GetDesc", hr); return false; }
    if (desc.BufferCount == 0 || desc.BufferCount > 16) { Fail("unexpected back-buffer count", E_UNEXPECTED); return false; }
    gameWindow = desc.OutputWindow;
    frames.resize(desc.BufferCount);
    for (UINT i = 0; i < desc.BufferCount; i++) {
        hr = RealBuffer(swap, i, frames[i].back);
        if (FAILED(hr) || !frames[i].back) { Fail("IDXGISwapChain::GetBuffer", FAILED(hr) ? hr : E_POINTER); return false; }
        hr = device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&frames[i].allocator));
        if (FAILED(hr)) { Fail("CreateCommandAllocator", hr); return false; }
        hr = device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&frames[i].copyAllocator));
        if (FAILED(hr)) { Fail("CreateCommandAllocator", hr); return false; }
        frames[i].rtv = rtvHeap->GetCPUDescriptorHandleForHeapStart();
        frames[i].rtv.ptr += SIZE_T(i) * rtvStep;
        device->CreateRenderTargetView(frames[i].back.Get(), nullptr, frames[i].rtv);
    }
    const auto backDesc = frames[0].back->GetDesc();
    backWidth = static_cast<UINT>(backDesc.Width); backHeight = backDesc.Height; backFormat = backDesc.Format;
    screenHeight.store(backHeight, std::memory_order_relaxed);
    if (!list) {
        hr = device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, frames[0].allocator.Get(), nullptr, IID_PPV_ARGS(&list));
        if (FAILED(hr)) { Fail("CreateCommandList", hr); return false; }
        list->Close();
    }
    if (!copyList) {
        hr = device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, frames[0].copyAllocator.Get(), nullptr, IID_PPV_ARGS(&copyList));
        if (FAILED(hr)) { Fail("CreateCommandList", hr); return false; }
        copyList->Close();
    }
    if (pipelineFormat != backFormat && !CreatePipeline(backFormat)) return false;
    // Frame Generation switches V-Sync off by presenting with ALLOW_TEARING, allowed only when the swap
    // chain was made for it and is not in exclusive full screen (else the present fails).
    boundTearing = false;
    DXGI_SWAP_CHAIN_DESC1 desc1{};
    BOOL fullscreen = FALSE;
    {
        ComPtr<IDXGISwapChain1> swap1;
        if (SUCCEEDED(swap->QueryInterface(IID_PPV_ARGS(&swap1))) && swap1 && SUCCEEDED(swap1->GetDesc1(&desc1)) &&
            (desc1.Flags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING) && SUCCEEDED(swap->GetFullscreenState(&fullscreen, nullptr)))
            boundTearing = !fullscreen;
    }
    boundSwap = swap;
    // The display's refresh rate: frames presented above it are mostly replaced before they are shown.
    DEVMODEW mode{};
    mode.dmSize = sizeof mode;
    const unsigned hz = EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode) ? static_cast<unsigned>(mode.dmDisplayFrequency) : 0u;
    displayHz.store(hz);
    char chainFlags[96];
    std::snprintf(chainFlags, sizeof chainFlags, " (swap effect %d, flags 0x%X, display %u Hz)", static_cast<int>(desc1.SwapEffect),
                  static_cast<unsigned>(desc1.Flags), hz);
    Info("In-game drawing ready: " + std::to_string(desc.BufferCount) + " back buffers, " + std::to_string(backWidth) + "x" +
         std::to_string(backHeight) + ", format " + std::to_string(static_cast<int>(backFormat)) +
         ", tearing " + (boundTearing ? "allowed" : "not allowed") + chainFlags + ".");
    return true;
}

bool EnsureTexture(UINT width, UINT height) {
    if (texture && width == textureWidth && height == textureHeight) return true;
    if (!WaitForGpu()) return false;
    texture.Reset();
    D3D12_RESOURCE_DESC t{};
    t.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; t.Width = width; t.Height = height; t.DepthOrArraySize = 1;
    t.MipLevels = 1; t.Format = DXGI_FORMAT_B8G8R8A8_UNORM; t.SampleDesc.Count = 1; t.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    const auto defaultHeap = HeapOf(D3D12_HEAP_TYPE_DEFAULT);
    HRESULT hr = device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &t, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                 IID_PPV_ARGS(&texture));
    if (FAILED(hr)) { Fail("creating the HUD texture", hr); return false; }
    textureState = D3D12_RESOURCE_STATE_COPY_DEST;
    uploadPitch = (width * 4 + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1) & ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1);
    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    device->CreateShaderResourceView(texture.Get(), &srv, srvHeap->GetCPUDescriptorHandleForHeapStart());
    textureWidth = width; textureHeight = height;
    textureFilled = false;
    reader.have = false;   // the next Take copies the whole picture
    staging.assign(size_t(width) * height, 0);
    return true;
}

// The logo texture and its upload copy, recorded into `cmd` (once; the upload buffer stays for good, 16 KB).
bool EnsureLogo(ID3D12GraphicsCommandList* cmd) {
    if (logoReady) return true;
    if (!logoTexture) {
        D3D12_RESOURCE_DESC t{};
        t.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; t.Width = kLogoMarkSize; t.Height = kLogoMarkSize; t.DepthOrArraySize = 1;
        t.MipLevels = 1; t.Format = DXGI_FORMAT_B8G8R8A8_UNORM; t.SampleDesc.Count = 1; t.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
        const auto defaultHeap = HeapOf(D3D12_HEAP_TYPE_DEFAULT), uploadHeap = HeapOf(D3D12_HEAP_TYPE_UPLOAD);
        HRESULT hr = device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &t, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                     IID_PPV_ARGS(&logoTexture));
        if (FAILED(hr)) { Warn("Name tag logo: texture not created; no logo"); logoTexture.Reset(); logoReady = true; return false; }
        const UINT pitch = (kLogoMarkSize * 4 + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1) & ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1);
        const auto desc = BufferDesc(UINT64(pitch) * kLogoMarkSize);
        hr = device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                             IID_PPV_ARGS(&logoUpload));
        uint8_t* bytes = nullptr;
        if (FAILED(hr) || FAILED(logoUpload->Map(0, nullptr, reinterpret_cast<void**>(&bytes)))) {
            Warn("Name tag logo: upload buffer not created; no logo"); logoTexture.Reset(); logoUpload.Reset(); logoReady = true; return false;
        }
        for (UINT y = 0; y < kLogoMarkSize; y++) std::memcpy(bytes + size_t(y) * pitch, kLogoMarkPixels + size_t(y) * kLogoMarkSize, kLogoMarkSize * 4);
        logoUpload->Unmap(0, nullptr);
        D3D12_TEXTURE_COPY_LOCATION dst{};
        dst.pResource = logoTexture.Get(); dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; dst.SubresourceIndex = 0;
        D3D12_TEXTURE_COPY_LOCATION src{};
        src.pResource = logoUpload.Get(); src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint.Footprint = {DXGI_FORMAT_B8G8R8A8_UNORM, kLogoMarkSize, kLogoMarkSize, 1, pitch};
        cmd->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        const auto b = Transition(logoTexture.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        cmd->ResourceBarrier(1, &b);
        D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srv.Texture2D.MipLevels = 1;
        D3D12_CPU_DESCRIPTOR_HANDLE slot = srvHeap->GetCPUDescriptorHandleForHeapStart();
        slot.ptr += 2 * srvStep;
        device->CreateShaderResourceView(logoTexture.Get(), &srv, slot);
        logoReady = true;
        Info("Name tag logo: uploaded (" + std::to_string(kLogoMarkSize) + "x" + std::to_string(kLogoMarkSize) + ")");
    }
    return logoTexture != nullptr;
}

// The cursor sprite's texture (slot 3), made again only when the picture's size changes (renderMutex held).
bool EnsureSprite(UINT width, UINT height) {
    if (spriteTexture && width == spriteWidth && height == spriteHeight) return true;
    if (!WaitForGpu()) return false;
    spriteTexture.Reset();
    spriteFilled = false;
    D3D12_RESOURCE_DESC t{};
    t.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; t.Width = width; t.Height = height; t.DepthOrArraySize = 1;
    t.MipLevels = 1; t.Format = DXGI_FORMAT_B8G8R8A8_UNORM; t.SampleDesc.Count = 1; t.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    const auto defaultHeap = HeapOf(D3D12_HEAP_TYPE_DEFAULT);
    if (FAILED(device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &t, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                               IID_PPV_ARGS(&spriteTexture)))) {
        static bool told = false;
        if (!told) { told = true; Warn("Shulker Preview: the cursor picture's texture was not created; the HUD draws the popup itself"); }
        spriteTexture.Reset(); spriteWidth = spriteHeight = 0;
        return false;
    }
    spriteState = D3D12_RESOURCE_STATE_COPY_DEST;
    spritePitch = (width * 4 + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1) & ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1);
    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    D3D12_CPU_DESCRIPTOR_HANDLE slot = srvHeap->GetCPUDescriptorHandleForHeapStart();
    slot.ptr += 3 * srvStep;
    device->CreateShaderResourceView(spriteTexture.Get(), &srv, slot);
    spriteWidth = width; spriteHeight = height;
    return true;
}
bool EnsureSpriteUpload(Frame& f) {
    const UINT64 size = UINT64(spritePitch) * spriteHeight;
    if (f.spriteUploadSize == size && f.spriteUpload) return true;
    f.spriteUpload.Reset(); f.spriteBytes = nullptr; f.spriteUploadSize = 0;
    const auto uploadHeap = HeapOf(D3D12_HEAP_TYPE_UPLOAD);
    const auto u = BufferDesc(size);
    D3D12_RANGE none{0, 0};
    if (FAILED(device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &u, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                               IID_PPV_ARGS(&f.spriteUpload))) ||
        FAILED(f.spriteUpload->Map(0, &none, reinterpret_cast<void**>(&f.spriteBytes)))) {
        f.spriteUpload.Reset(); f.spriteBytes = nullptr;
        return false;
    }
    f.spriteUploadSize = size;
    return true;
}

// Device objects and back buffers of `swap`, created on first use (renderMutex held).
bool Prepare(IDXGISwapChain* swap) {
    if (failed) return false;
    ID3D12CommandQueue* queue = gameQueue.load();
    if (!queue) {
        // A D3D12 game executes command lists before its first Present; after a few hundred frames
        // without one, the game is drawing with D3D11 and there is nothing to draw into here.
        static int presentsWithoutQueue = 0;
        if (++presentsWithoutQueue == 60) {
            static const GUID kDevice11{0xdb6f6ddb, 0xac77, 0x4e88, {0x82, 0x53, 0x81, 0x9d, 0xf9, 0xbb, 0xf1, 0x40}};   // ID3D11Device
            ComPtr<IUnknown> eleven;
            if (SUCCEEDED(swap->GetDevice(kDevice11, reinterpret_cast<void**>(eleven.GetAddressOf()))))
                Warn("Graphics: the game runs on DirectX 11 (see the \"DirectX 12:\" lines at the start of this log).");
        }
        if (presentsWithoutQueue > 600) Fail("finding the game's D3D12 command queue (the game may be using D3D11)", E_NOINTERFACE);
        return false;
    }
    if (!device) {
        HRESULT hr = swap->GetDevice(IID_PPV_ARGS(&device));
        if (FAILED(hr)) hr = queue->GetDevice(IID_PPV_ARGS(&device));
        if (FAILED(hr)) { Fail("getting the game's D3D12 device", hr); device.Reset(); return false; }
        if (!CreateDeviceObjects()) return false;
    }
    return swap == boundSwap || Bind(swap);
}

// The preview copy: the back buffer's size and format, its view in SRV slot 1 (renderMutex held).
bool EnsurePreviewTexture() {
    if (previewTexture) return true;
    if (!previewPipeline || frames.empty()) return false;
    D3D12_RESOURCE_DESC t = frames[0].back->GetDesc();
    t.Flags = D3D12_RESOURCE_FLAG_NONE;
    const auto defaultHeap = HeapOf(D3D12_HEAP_TYPE_DEFAULT);
    if (FAILED(device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &t, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                               IID_PPV_ARGS(&previewTexture)))) { previewTexture.Reset(); return false; }
    previewState = D3D12_RESOURCE_STATE_COPY_DEST;
    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = t.Format;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    D3D12_CPU_DESCRIPTOR_HANDLE slot = srvHeap->GetCPUDescriptorHandleForHeapStart();
    slot.ptr += srvStep;
    device->CreateShaderResourceView(previewTexture.Get(), &srv, slot);
    return true;
}

// Motion Blur's last picture: the back buffer's size and format, its view in SRV slot 4 (renderMutex held).
bool EnsureBlurTexture() {
    if (blurTexture) return true;
    if (!blurPipeline || frames.empty()) return false;
    D3D12_RESOURCE_DESC t = frames[0].back->GetDesc();
    t.Flags = D3D12_RESOURCE_FLAG_NONE;
    const auto defaultHeap = HeapOf(D3D12_HEAP_TYPE_DEFAULT);
    if (FAILED(device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &t, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                               IID_PPV_ARGS(&blurTexture)))) { blurTexture.Reset(); return false; }
    blurState = D3D12_RESOURCE_STATE_COPY_DEST;
    blurHasHistory = false;
    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = t.Format;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    D3D12_CPU_DESCRIPTOR_HANDLE slot = srvHeap->GetCPUDescriptorHandleForHeapStart();
    slot.ptr += 4 * srvStep;
    device->CreateShaderResourceView(blurTexture.Get(), &srv, slot);
    return true;
}

// One BGRA pixel from the back buffer's format; false for a format the export does not read (HDR).
bool ToBgra(DXGI_FORMAT format, const uint8_t* rows, UINT width, UINT height, UINT pitch, std::vector<uint32_t>& out) {
    out.resize(size_t(width) * height);
    for (UINT y = 0; y < height; y++) {
        const auto* row = reinterpret_cast<const uint32_t*>(rows + size_t(y) * pitch);
        uint32_t* dst = out.data() + size_t(y) * width;
        switch (format) {
        case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: case DXGI_FORMAT_B8G8R8X8_UNORM:
            for (UINT x = 0; x < width; x++) dst[x] = row[x] | 0xFF000000u;
            break;
        case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
            for (UINT x = 0; x < width; x++) {
                const uint32_t v = row[x];
                dst[x] = 0xFF000000u | ((v & 0xFFu) << 16) | (v & 0xFF00u) | ((v >> 16) & 0xFFu);
            }
            break;
        case DXGI_FORMAT_R10G10B10A2_UNORM:
            for (UINT x = 0; x < width; x++) {
                const uint32_t v = row[x];
                const uint32_t r = (v & 0x3FFu) >> 2, g = ((v >> 10) & 0x3FFu) >> 2, b = ((v >> 20) & 0x3FFu) >> 2;
                dst[x] = 0xFF000000u | (r << 16) | (g << 8) | b;
            }
            break;
        default:
            return false;
        }
    }
    return true;
}

// The back buffer of `swap` as it is now (the game's frame, nothing of OriginX on it yet), read back to the CPU.
void CaptureNow(IDXGISwapChain* swap) {
    std::string error;
    std::vector<uint32_t> pixels;
    UINT width = 0, height = 0;
    {
        std::lock_guard guard(renderMutex);
        if (!Prepare(swap)) error = "in-game drawing is not available";
        ComPtr<IDXGISwapChain3> swap3;
        if (error.empty() && FAILED(swap->QueryInterface(IID_PPV_ARGS(&swap3)))) error = "the swap chain has no IDXGISwapChain3";
        const UINT index = error.empty() ? RealIndex(swap3.Get()) : 0;
        if (error.empty() && index >= frames.size()) error = "unknown back buffer";
        ID3D12CommandQueue* queue = gameQueue.load();
        if (error.empty() && !queue) error = "no game command queue";
        if (error.empty()) {
            ID3D12Resource* back = frames[index].back.Get();
            const D3D12_RESOURCE_DESC desc = back->GetDesc();
            D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
            UINT64 total = 0;
            device->GetCopyableFootprints(&desc, 0, 1, 0, &footprint, nullptr, nullptr, &total);
            // The previous copy into the read-back buffer must be done before the buffer is released for a larger
            // one (2026-11-20, Cl#5): after a timed-out capture the GPU may still be writing into it.
            if (!WaitForChecked(fenceValue)) error = "the GPU did not finish in time";
            if (error.empty() && (!readback || readbackSize < total)) {
                readback.Reset();
                const auto heap = HeapOf(D3D12_HEAP_TYPE_READBACK);
                const auto buffer = BufferDesc(total);
                if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                           IID_PPV_ARGS(&readback)))) error = "creating the read-back buffer";
                readbackSize = readback ? total : 0;
            }
            if (error.empty() && !captureAllocator &&
                FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&captureAllocator)))) error = "a command allocator";
            if (error.empty() && !captureList) {
                if (FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, captureAllocator.Get(), nullptr, IID_PPV_ARGS(&captureList))))
                    error = "a command list";
                else captureList->Close();
            }
            if (error.empty()) {   // the allocator's previous list is done (waited above)
                captureAllocator->Reset();
                captureList->Reset(captureAllocator.Get(), nullptr);
                const auto toCopy = Transition(back, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_SOURCE);
                captureList->ResourceBarrier(1, &toCopy);
                D3D12_TEXTURE_COPY_LOCATION dst{};
                dst.pResource = readback.Get(); dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; dst.PlacedFootprint = footprint;
                D3D12_TEXTURE_COPY_LOCATION src{};
                src.pResource = back; src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; src.SubresourceIndex = 0;
                captureList->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
                const auto toPresent = Transition(back, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PRESENT);
                captureList->ResourceBarrier(1, &toPresent);
                if (FAILED(captureList->Close())) error = "recording the copy";
                else {
                    ID3D12CommandList* lists[] = {captureList.Get()};
                    executeOrig(queue, 1, lists);
                    static std::atomic<unsigned> signalFailures{0};
                    NoteSignal(queue->Signal(fence.Get(), ++fenceValue), "capture", signalFailures);
                    uint8_t* mapped = nullptr;
                    const D3D12_RANGE readRange{0, static_cast<SIZE_T>(total)};
                    if (!WaitForChecked(fenceValue)) error = "the GPU did not finish the copy in time";
                    else if (FAILED(readback->Map(0, &readRange, reinterpret_cast<void**>(&mapped)))) error = "reading the picture back";
                    else {
                        width = static_cast<UINT>(desc.Width); height = desc.Height;
                        if (!ToBgra(desc.Format, mapped + footprint.Offset, width, height, footprint.Footprint.RowPitch, pixels))
                            error = "the game draws in a format the export cannot read (" + std::to_string(static_cast<int>(desc.Format)) +
                                    "); turn HDR off";
                        const D3D12_RANGE none{0, 0};
                        readback->Unmap(0, &none);
                    }
                }
            }
        }
    }
    std::lock_guard guard(captureMutex);
    if (error.empty()) { capturePixels.swap(pixels); captureWidth = width; captureHeight = height; captureState = 1; }
    else { captureError = error; captureState = 2; }
}

// Every real present, before anything is drawn on the frame: a capture asked for (RequestCapture) is taken once its
// frames have passed.
void CaptureIfDue(IDXGISwapChain* swap) {
    {
        std::lock_guard guard(captureMutex);
        if (captureCountdown < 0) return;
        if (captureCountdown > 0) { --captureCountdown; return; }
        captureCountdown = -1;
    }
    CaptureNow(swap);
}

void Render(IDXGISwapChain* swap) {
    if (!enabled.load() || failed) return;
    std::lock_guard guard(renderMutex);
    if (!Prepare(swap)) return;
    ID3D12CommandQueue* queue = gameQueue.load();

    const uint64_t now = GetTickCount64();
    auto* h = hud.Data();
    if (h) {
        h->dllAt = now;
        h->backWidth = backWidth; h->backHeight = backHeight;
        if (h->dllState != MyClientHudFrame::Drawing) h->dllState = MyClientHudFrame::Ready;
    }
    const bool showHud = h && MyClientHudFrame::Fresh(h->hudAt, now) && h->width && h->height;
    float box[4] = {};
    bool preview = false;
    MyClientReplayFx::Params fx;
    {
        std::lock_guard in(previewMutex);
        preview = previewOn && showHud && previewPipeline;
        for (int i = 0; i < 4; i++) box[i] = previewBox[i];
        fx = previewFx;
    }

    Camera cam{}; bool haveCamera = false;
    Matrices mats{}; bool haveMatrices = false; float matPos[3] = {};
    std::vector<MyClientTabList::Box> lineBoxes;
    NameMark marks[kMaxNameMarks]; uint32_t markCount = 0;
    {
        std::lock_guard in(inputMutex);
        const uint64_t inputNow = GetTickCount64();
        haveCamera = MyClientHudFrame::Fresh(cameraAt, inputNow, 250);
        cam = camera;
        haveMatrices = MyClientHudFrame::Fresh(matricesAt, inputNow, 250);
        const auto& batch = nameMarkFrames.ForDraw(haveMatrices);
        if (MyClientHudFrame::Fresh(batch.at, inputNow, 250)) {
            markCount = batch.count;
            std::copy_n(batch.marks, markCount, marks);
        }
        mats = matrices;
        matPos[0] = matricesPos[0]; matPos[1] = matricesPos[1]; matPos[2] = matricesPos[2];
        haveCamera = haveCamera || haveMatrices;
        if (haveCamera && MyClientGame::HitboxRequested() && !MyClientHitboxWorld::Drawing() && MyClientHudFrame::Fresh(boxesAt, inputNow, 250)) {
            lineBoxes = boxes;
            if (boxShifts.size() == lineBoxes.size() * 3)
                for (size_t i = 0; i < lineBoxes.size(); i++)
                    for (int k = 0; k < 3; k++) {
                        lineBoxes[i].min[k] += boxShifts[i * 3 + k];
                        lineBoxes[i].max[k] += boxShifts[i * 3 + k];
                    }
        }
    }
    // Motion Blur: the game picture is mixed with the last one before anything of OriginX's is drawn.
    const uint32_t blurField = MyClientGame::MotionBlurWanted();
    bool blur = MyClientMotionBlur::On(blurField) && EnsureBlurTexture();
    if (!blur) blurHasHistory = false;
    float blurFactor = 0;
    if (blur) {
        const double blurNow = NowMs();
        blurFactor = MyClientMotionBlur::BlendFactor(blurNow - blurLastMs, MyClientMotionBlur::StrengthOf(blurField), blurHasHistory);
        blurLastMs = blurNow;
        static std::atomic<uint32_t> told{0};
        if (told.exchange(blurField) != blurField)
            Info("Motion Blur: on (strength " + std::to_string(MyClientMotionBlur::StrengthOf(blurField)) + ", tau " +
                 std::to_string(static_cast<int>(MyClientMotionBlur::TauMs(MyClientMotionBlur::StrengthOf(blurField)))) + " ms)");
    }
    if (!showHud && lineBoxes.empty() && markCount == 0 && !blur) return;

    ComPtr<IDXGISwapChain3> swap3;
    if (FAILED(swap->QueryInterface(IID_PPV_ARGS(&swap3)))) { Fail("IDXGISwapChain3", E_NOINTERFACE); return; }
    const UINT index = RealIndex(swap3.Get());
    if (index >= frames.size()) return;
    Frame& frame = frames[index];
    // Only this back buffer's previous use must be finished (normally long ago): no stall per frame.
    if (!WaitFor(frame.fenceValue)) return;

    bool copyRows = false;
    uint32_t top = 0, bottom = 0;
    if (showHud) {
        if (!EnsureTexture(h->width, h->height) || !EnsureFrameBuffers(frame, true)) return;
        if (reader.Take(h, staging.data(), textureWidth, textureHeight, top, bottom) && bottom > top) {
            for (uint32_t y = top; y < bottom; y++)
                std::memcpy(frame.uploadBytes + size_t(y) * uploadPitch, staging.data() + size_t(y) * textureWidth, size_t(textureWidth) * 4);
            copyRows = true;
            textureFilled = true;
        }
        h->dllState = MyClientHudFrame::Drawing;
    }

    // Shulker Preview: the HUD's popup picture, put at this frame's cursor (it follows the mouse at the game's frame
    // rate). Only while the game shows the same box the picture was drawn for.
    bool copySprite = false;
    MyClientCursorSprite::Rect spriteRect;
    if (showHud && sprite.Data()) {
        const MyClientCursorSprite::Header* sh = sprite.Data();
        const uint64_t key = spriteKey.load(), keyAt = spriteKeyAt.load();
        const uint64_t spriteNow = GetTickCount64();   // after the reads: a time written just now is not "in the future"
        if (key && MyClientShulker::HoverFresh(keyAt, spriteNow) && MyClientCursorSprite::Fresh(sh->hudAt, spriteNow)) {
            if (spriteStaging.empty()) spriteStaging.resize(size_t(MyClientCursorSprite::MaxWidth) * MyClientCursorSprite::MaxHeight);
            uint32_t sw = 0, sht = 0;
            if (spriteReader.Take(sh, spriteStaging.data(), sw, sht)) {
                if (EnsureSprite(sw, sht) && EnsureSpriteUpload(frame)) {
                    for (uint32_t y = 0; y < sht; y++)
                        std::memcpy(frame.spriteBytes + size_t(y) * spritePitch, spriteStaging.data() + size_t(y) * sw, size_t(sw) * 4);
                    copySprite = true;
                    spriteFilled = true;
                } else {
                    spriteReader.have = false;   // read it again next frame
                }
            }
            RECT client{};
            POINT cursor{};
            if (spriteFilled && spriteReader.key == key && gameWindow && GetCursorPos(&cursor) && ScreenToClient(gameWindow, &cursor) &&
                GetClientRect(gameWindow, &client))
                spriteRect = MyClientCursorSprite::Place(cursor.x, cursor.y, client.right - client.left, client.bottom - client.top,
                                                         static_cast<int>(h->width), static_cast<int>(h->height), static_cast<int>(backWidth),
                                                         static_cast<int>(backHeight), static_cast<int>(spriteWidth),
                                                         static_cast<int>(spriteHeight), static_cast<int>(spriteReader.guiPixel));
        }
    }

    vertices.clear();
    Builder builder(vertices, static_cast<int>(backWidth), static_cast<int>(backHeight));
    if (haveMatrices) {
        // Camera-relative rendering subtracts the camera position before the view matrix; the game's
        // camera keeps it in mPosition (else take the eye from SetCamera). A view matrix that already
        // carries the world translation needs no origin at all.
        const double pl = std::sqrt(double(matPos[0]) * matPos[0] + double(matPos[1]) * matPos[1] + double(matPos[2]) * matPos[2]);
        const float* o = pl > 0.01 ? matPos : &cam.x;
        const double ol = std::sqrt(double(o[0]) * o[0] + double(o[1]) * o[1] + double(o[2]) * o[2]);
        const double tl = std::sqrt(double(mats.view[12]) * mats.view[12] + double(mats.view[13]) * mats.view[13] +
                                    double(mats.view[14]) * mats.view[14]);
        const bool absolute = ol > 4 && tl > 0.5 * ol;
        for (int i = 0; i < 3; i++) mats.origin[i] = absolute ? 0.f : o[i];
    }
    const Projector projector = haveMatrices ? Projector(mats, static_cast<int>(backWidth), static_cast<int>(backHeight))
                                             : Projector(cam, static_cast<int>(backWidth), static_cast<int>(backHeight));
    const double thickness = backHeight >= 1400 ? 3.0 : 2.0;
    if (!lineBoxes.empty()) {
        uint32_t colors[4];
        MyClientGame::HitboxColors(colors);
        AddHitboxes(builder, projector, lineBoxes.data(), static_cast<uint32_t>(lineBoxes.size()), MyClientGame::HitboxFilter(), thickness, colors);
    }
    // OriginX users' logos left of their name tags, over the lines and under the HUD (their own draw: slot 2).
    const size_t logoFirst = vertices.size();
    if (markCount && (logoTexture || !logoReady)) {
        for (uint32_t i = 0; i < markCount; i++) {
            double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
            const bool placed = NameMarkRect(projector, marks[i], backHeight, x0, y0, x1, y1);
            static bool toldLogoRect = false;
            if (!toldLogoRect) {
                toldLogoRect = true;
                char text[200];
                std::snprintf(text, sizeof text, "Name tag logo rect: placed=%s x %.3f..%.3f y %.3f..%.3f (backHeight %.0f)",
                              placed ? "true" : "false", x0, x1, y0, y1, static_cast<double>(backHeight));
                Info(text);
            }
            if (placed) builder.Image(x0, y0, x1, y1);
        }
    }
    const size_t logoEnd = vertices.size();
    size_t logoShift = 0;   // the preview's rectangle, put in front of everything below
    if (showHud && textureFilled) builder.Picture();   // last: the HUD sits on top of the lines
    // The editor's preview: first, under the lines and the HUD (whose picture leaves the box clear).
    preview = preview && textureFilled && EnsurePreviewTexture();
    if (preview) {
        const float x0 = -1.f + 2.f * box[0], x1 = -1.f + 2.f * (box[0] + box[2]);
        const float y0 = 1.f - 2.f * box[1], y1 = 1.f - 2.f * (box[1] + box[3]);
        const Vertex quad[6] = {{x0, y0, 0, 0, 1, 1, 1, 1}, {x1, y0, 1, 0, 1, 1, 1, 1}, {x0, y1, 0, 1, 1, 1, 1, 1},
                                {x1, y0, 1, 0, 1, 1, 1, 1}, {x1, y1, 1, 1, 1, 1, 1, 1}, {x0, y1, 0, 1, 1, 1, 1, 1}};
        vertices.insert(vertices.begin(), quad, quad + 6);
        logoShift = 6;
    }
    if (blur) {   // the whole screen, first of all
        const Vertex quad[6] = {{-1, 1, 0, 0, 1, 1, 1, 1}, {1, 1, 1, 0, 1, 1, 1, 1}, {-1, -1, 0, 1, 1, 1, 1, 1},
                                {1, 1, 1, 0, 1, 1, 1, 1}, {1, -1, 1, 1, 1, 1, 1, 1}, {-1, -1, 0, 1, 1, 1, 1, 1}};
        vertices.insert(vertices.begin(), quad, quad + 6);
        logoShift += 6;
    }
    // The popup last, over the HUD picture (its own draw: slot 3).
    const size_t spriteFirst = vertices.size();
    if (spriteRect.valid) builder.Image(spriteRect.x0, spriteRect.y0, spriteRect.x1, spriteRect.y1);
    if (vertices.empty() && !copyRows && !copySprite) return;
    if (vertices.size() > kMaxVertices) vertices.resize(kMaxVertices - kMaxVertices % 6);
    const bool drawSprite = spriteRect.valid && spriteFirst + 6 <= vertices.size();
    const size_t mainEnd = drawSprite ? spriteFirst : vertices.size();
    const size_t logoStop = std::min(logoEnd + logoShift, vertices.size()), logoStart = std::min(logoFirst + logoShift, logoStop);
    if (!EnsureFrameBuffers(frame, false)) return;
    if (!vertices.empty()) std::memcpy(frame.vertexBytes, vertices.data(), vertices.size() * sizeof(Vertex));

    HRESULT hr = frame.allocator->Reset();
    if (FAILED(hr)) { Fail("ID3D12CommandAllocator::Reset", hr); return; }
    hr = list->Reset(frame.allocator.Get(), pipeline.Get());
    if (FAILED(hr)) { Fail("ID3D12GraphicsCommandList::Reset", hr); return; }

    const bool drawLogos = logoStop > logoStart && EnsureLogo(list.Get());
    if (copyRows) {
        if (textureState != D3D12_RESOURCE_STATE_COPY_DEST) {
            const auto b = Transition(texture.Get(), textureState, D3D12_RESOURCE_STATE_COPY_DEST);
            list->ResourceBarrier(1, &b);
        }
        D3D12_TEXTURE_COPY_LOCATION dst{};
        dst.pResource = texture.Get(); dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; dst.SubresourceIndex = 0;
        D3D12_TEXTURE_COPY_LOCATION src{};
        src.pResource = frame.upload.Get(); src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint.Offset = 0;
        src.PlacedFootprint.Footprint = {DXGI_FORMAT_B8G8R8A8_UNORM, textureWidth, textureHeight, 1, uploadPitch};
        const D3D12_BOX box{0, top, 0, textureWidth, bottom, 1};
        list->CopyTextureRegion(&dst, 0, top, 0, &src, &box);
        const auto b = Transition(texture.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        list->ResourceBarrier(1, &b);
        textureState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    }
    if (copySprite) {
        if (spriteState != D3D12_RESOURCE_STATE_COPY_DEST) {
            const auto b = Transition(spriteTexture.Get(), spriteState, D3D12_RESOURCE_STATE_COPY_DEST);
            list->ResourceBarrier(1, &b);
        }
        D3D12_TEXTURE_COPY_LOCATION dst{};
        dst.pResource = spriteTexture.Get(); dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; dst.SubresourceIndex = 0;
        D3D12_TEXTURE_COPY_LOCATION src{};
        src.pResource = frame.spriteUpload.Get(); src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        src.PlacedFootprint.Offset = 0;
        src.PlacedFootprint.Footprint = {DXGI_FORMAT_B8G8R8A8_UNORM, spriteWidth, spriteHeight, 1, spritePitch};
        list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        const auto b = Transition(spriteTexture.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        list->ResourceBarrier(1, &b);
        spriteState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    }

    if (preview) {
        // The game's frame as it is now (only the game has drawn on it) into the preview copy.
        const D3D12_RESOURCE_BARRIER before[2] = {Transition(frame.back.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_SOURCE),
                                                  Transition(previewTexture.Get(), previewState, D3D12_RESOURCE_STATE_COPY_DEST)};
        list->ResourceBarrier(previewState == D3D12_RESOURCE_STATE_COPY_DEST ? 1 : 2, before);
        list->CopyResource(previewTexture.Get(), frame.back.Get());
        const D3D12_RESOURCE_BARRIER after[2] = {Transition(frame.back.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PRESENT),
                                                 Transition(previewTexture.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)};
        list->ResourceBarrier(2, after);
        previewState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    }

    if (!vertices.empty()) {
        if (texture && textureState != D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE) {
            const auto b = Transition(texture.Get(), textureState, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            list->ResourceBarrier(1, &b);
            textureState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        }
        const auto toTarget = Transition(frame.back.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
        list->ResourceBarrier(1, &toTarget);
        list->OMSetRenderTargets(1, &frame.rtv, FALSE, nullptr);
        const D3D12_VIEWPORT viewport{0, 0, static_cast<float>(backWidth), static_cast<float>(backHeight), 0, 1};
        const D3D12_RECT scissor{0, 0, static_cast<LONG>(backWidth), static_cast<LONG>(backHeight)};
        list->RSSetViewports(1, &viewport);
        list->RSSetScissorRects(1, &scissor);
        list->SetGraphicsRootSignature(rootSignature.Get());
        ID3D12DescriptorHeap* heaps[] = {srvHeap.Get()};
        list->SetDescriptorHeaps(1, heaps);
        list->SetGraphicsRootDescriptorTable(0, srvHeap->GetGPUDescriptorHandleForHeapStart());
        list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        const D3D12_VERTEX_BUFFER_VIEW view{frame.vertexBuffer->GetGPUVirtualAddress(), static_cast<UINT>(vertices.size() * sizeof(Vertex)),
                                            sizeof(Vertex)};
        list->IASetVertexBuffers(0, 1, &view);
        UINT first = 0;
        if (blur) {
            if (blurFactor > 0 && blurState == D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE) {
                D3D12_GPU_DESCRIPTOR_HANDLE slot = srvHeap->GetGPUDescriptorHandleForHeapStart();
                slot.ptr += 4 * srvStep;
                list->SetPipelineState(blurPipeline.Get());
                list->SetGraphicsRootDescriptorTable(0, slot);
                const float factor[4] = {blurFactor, blurFactor, blurFactor, blurFactor};
                list->OMSetBlendFactor(factor);
                list->DrawInstanced(6, 1, 0, 0);
                list->SetPipelineState(pipeline.Get());
                list->SetGraphicsRootDescriptorTable(0, srvHeap->GetGPUDescriptorHandleForHeapStart());
            }
            // The mixed picture (still without OriginX's HUD) is the next frame's "last".
            const D3D12_RESOURCE_BARRIER before[2] = {Transition(frame.back.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE),
                                                      Transition(blurTexture.Get(), blurState, D3D12_RESOURCE_STATE_COPY_DEST)};
            list->ResourceBarrier(blurState == D3D12_RESOURCE_STATE_COPY_DEST ? 1 : 2, before);
            list->CopyResource(blurTexture.Get(), frame.back.Get());
            const D3D12_RESOURCE_BARRIER after[2] = {Transition(frame.back.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET),
                                                     Transition(blurTexture.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)};
            list->ResourceBarrier(2, after);
            blurState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            blurHasHistory = true;
            first = 6;
        }
        if (preview) {
            D3D12_GPU_DESCRIPTOR_HANDLE slot = srvHeap->GetGPUDescriptorHandleForHeapStart();
            slot.ptr += srvStep;
            list->SetPipelineState(previewPipeline.Get());
            list->SetGraphicsRootDescriptorTable(0, slot);
            uint32_t constants[4] = {fx.color, 0, 0, 0};
            std::memcpy(&constants[1], &fx.brightness, 4);
            std::memcpy(&constants[2], &fx.saturation, 4);
            std::memcpy(&constants[3], &fx.vignette, 4);
            list->SetGraphicsRoot32BitConstants(1, 4, constants, 0);
            list->DrawInstanced(6, 1, first, 0);
            list->SetPipelineState(pipeline.Get());
            list->SetGraphicsRootDescriptorTable(0, srvHeap->GetGPUDescriptorHandleForHeapStart());
            first += 6;
        }
        if (drawLogos && logoStart >= first) {
            // Lines, then the logos with the logo texture, then the rest (the HUD picture) with the HUD's.
            if (logoStart > first) list->DrawInstanced(static_cast<UINT>(logoStart - first), 1, first, 0);
            D3D12_GPU_DESCRIPTOR_HANDLE slot = srvHeap->GetGPUDescriptorHandleForHeapStart();
            slot.ptr += 2 * srvStep;
            list->SetGraphicsRootDescriptorTable(0, slot);
            list->DrawInstanced(static_cast<UINT>(logoStop - logoStart), 1, static_cast<UINT>(logoStart), 0);
            list->SetGraphicsRootDescriptorTable(0, srvHeap->GetGPUDescriptorHandleForHeapStart());
            first = static_cast<UINT>(logoStop);
        } else if (logoStop > logoStart && logoStart >= first) {
            // No logo texture: leave the logo rectangles out rather than draw them with the HUD picture.
            if (logoStart > first) list->DrawInstanced(static_cast<UINT>(logoStart - first), 1, first, 0);
            first = static_cast<UINT>(logoStop);
        }
        if (mainEnd > first) list->DrawInstanced(static_cast<UINT>(mainEnd - first), 1, first, 0);
        if (drawSprite && spriteState == D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE) {
            D3D12_GPU_DESCRIPTOR_HANDLE slot = srvHeap->GetGPUDescriptorHandleForHeapStart();
            slot.ptr += 3 * srvStep;
            list->SetGraphicsRootDescriptorTable(0, slot);
            list->DrawInstanced(6, 1, static_cast<UINT>(spriteFirst), 0);
            list->SetGraphicsRootDescriptorTable(0, srvHeap->GetGPUDescriptorHandleForHeapStart());
        }
        const auto toPresent = Transition(frame.back.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
        list->ResourceBarrier(1, &toPresent);
    }
    hr = list->Close();
    if (FAILED(hr)) { Fail("ID3D12GraphicsCommandList::Close", hr); return; }
    ID3D12CommandList* lists[] = {list.Get()};
    executeOrig(queue, 1, lists);
    static std::atomic<unsigned> signalFailures{0};
    NoteSignal(queue->Signal(fence.Get(), ++fenceValue), "render", signalFailures);
    frame.fenceValue = fenceValue;
}

// ---- Frame Generation (FrameGen.cpp makes the pictures, FrameGenPacing.h decides) ----
// The HUD and the 3D lines are drawn on every picture, after it is made.
MyClientFrameGen::Control fgControl;         // game present thread only
MyClientFrameGen::Pacer pacer;               // game present thread only
MyClientFrameGen::Counter presents;          // Present thread only
std::atomic<bool> fgFilling{false};          // extra pictures are made now (for the HUD)
std::atomic<float> fgAddedFps{0};            // what FG could add on this PC (for the FPS HUD)
std::atomic<uint64_t> gpuId{0};              // vendor << 32 | device of the game's graphics chip, 0 = not known yet
std::atomic<float> presentedFps{0};
std::atomic<uint32_t> frameGenState{MyClientFeatures::FrameGenOff};
std::atomic<uint64_t> presentedAt{0};
HANDLE waitTimer = nullptr;
bool waitTimerTried = false;

double NowMs() {
    static const double perMs = [] { LARGE_INTEGER f{}; QueryPerformanceFrequency(&f); return f.QuadPart / 1000.0; }();
    LARGE_INTEGER c{};
    QueryPerformanceCounter(&c);
    return perMs > 0 ? c.QuadPart / perMs : 0;
}
void CountPresent() {
    const double now = NowMs();
    presents.Event(now);
    presentedFps.store(presents.Value(now));
    presentedAt.store(GetTickCount64());
}
// CPU wall time with FG off. Separate proxy/fence waits from HUD work and the native Present call.
// GPU execution can also show up in the game's interval; these are not GPU timestamp measurements.
void ReportMemoryUsage();
struct PresentTiming {
    double start = 0, lastExit = 0, game = 0, presenter = 0, copy = 0, hud = 0, wait = 0;
    uint32_t frames = 0, sync = 0, flags = 0;
    void Frame(double entry, double presenterDone, double copyDone, double hudDone, double exit,
               UINT s, UINT f, MyClientPresentation::Handover sent, bool proxy, bool uncap) {
        if (start <= 0) start = entry;
        if (lastExit > 0 && entry > lastExit) game += entry - lastExit;
        presenter += presenterDone - entry;
        copy += copyDone - presenterDone;
        hud += hudDone - copyDone;
        wait += exit - hudDone;
        // r57-test39: one Present call (wait for the presenter + copy + HUD + present) over 30 ms is logged.
        if (exit - entry > 30.0) {
            static double loggedAt = 0;
            if (exit - loggedAt > 2000.0) {
                loggedAt = exit;
                char spike[200];
                std::snprintf(spike, sizeof spike, "Stutter: one Present took %.1f ms (waitPresenter=%.1f copy=%.1f hud=%.1f present=%.1f)",
                              exit - entry, presenterDone - entry, copyDone - presenterDone, hudDone - copyDone, exit - hudDone);
                Info(spike);
            }
        }
        lastExit = exit; sync = s; flags = f;
        if (++frames >= 30 && exit - start >= 60000) {   // once a minute
            char text[380];
            std::snprintf(text, sizeof text, "Present timing (1 min, native path): %u frames (%.0f FPS), per frame game=%.2f ms waitPresenter=%.2f ms copy=%.2f ms hud=%.2f ms present=%.2f ms (game asks sync %u flags 0x%X, Windows gets sync %u flags 0x%X; proxy=%s optimizeUncap=%s)",
                          frames, frames * 1000.0 / (exit - start), game / frames, presenter / frames, copy / frames,
                          hud / frames, wait / frames, sync, flags, sent.sync, sent.flags, proxy ? "true" : "false", uncap ? "true" : "false");
            Info(text);
            ReportGpuTimeouts();
            ReportMemoryUsage();
            *this = {};
            lastExit = exit;
        }
    }
};
PresentTiming presentTiming;   // Present thread only
// Waits `ms` precisely: a high-resolution timer for the bulk, then a short spin. With `stop`, the timer sleeps in
// steps of at most 1 ms and the wait ends early once `stop` turns true.
void WaitPrecise(double ms) {   // game thread
    if (ms <= 0) return;
    const double until = NowMs() + ms;
    if (!waitTimerTried) {
        waitTimerTried = true;
        waitTimer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
    }
    for (double bulk = until - 0.5 - NowMs(); waitTimer && bulk > 0; bulk = until - 0.5 - NowMs()) {
        LARGE_INTEGER due{};
        due.QuadPart = -static_cast<LONGLONG>(bulk * 10000.0);   // 100 ns units, relative
        if (!SetWaitableTimer(waitTimer, &due, 0, nullptr, nullptr, FALSE)) break;
        WaitForSingleObject(waitTimer, static_cast<DWORD>(bulk) + 5);
    }
    while (NowMs() < until) YieldProcessor();
}

MyClientFrameGen::Gpu FrameGenGpu() {
    return {device.Get(), gameQueue.load(), executeOrig, &Warn};   // renderMutex held: the bound chain's queue
}

void ReportMemoryUsage() {
    MEMORYSTATUSEX system{}; system.dwLength = sizeof(system);
    PROCESS_MEMORY_COUNTERS_EX process{}; process.cb = sizeof(process);
    using MemoryFn = BOOL(WINAPI*)(HANDLE, PPROCESS_MEMORY_COUNTERS, DWORD);
    static const auto readMemory = Proc<MemoryFn>(GetModuleHandleW(L"kernel32.dll"), "K32GetProcessMemoryInfo");
    const bool haveSystem = GlobalMemoryStatusEx(&system) != FALSE;
    const bool haveProcess = readMemory && readMemory(GetCurrentProcess(),
        reinterpret_cast<PPROCESS_MEMORY_COUNTERS>(&process), sizeof(process));
    uint64_t proxyBytes = 0, hudBytes = 0, fgBytes = 0;
    DXGI_QUERY_VIDEO_MEMORY_INFO local{}, shared{};
    bool haveLocal = false, haveShared = false;
    {
        std::lock_guard guard(renderMutex);
        if (device) {
            const auto allocationBytes = [](ID3D12Device* dev, ID3D12Resource* resource) -> uint64_t {
                if (!dev || !resource) return 0;
                const auto desc = resource->GetDesc();
                const auto info = dev->GetResourceAllocationInfo(0, 1, &desc);
                return info.SizeInBytes != UINT64_MAX ? info.SizeInBytes : 0;
            };
            // proxyMutex is never held while its other callers take renderMutex.
            {
                std::lock_guard proxyGuard(proxyMutex);
                for (const auto& proxy : proxies)
                    for (const auto& buffer : proxy.buffers) proxyBytes += allocationBytes(device.Get(), buffer.Get());
            }
            hudBytes += allocationBytes(device.Get(), texture.Get());
            for (const auto& frame : frames) {
                hudBytes += allocationBytes(device.Get(), frame.upload.Get());
                hudBytes += allocationBytes(device.Get(), frame.vertexBuffer.Get());
            }
            fgBytes = MyClientFrameGen::TextureBytes();
            static ComPtr<IDXGIAdapter3> memoryAdapter;
            if (!memoryAdapter) {
                auto create = Proc<CreateFactoryFn>(GetModuleHandleW(L"dxgi.dll"), "CreateDXGIFactory1");
                ComPtr<IDXGIFactory4> factory;
                if (create && SUCCEEDED(create(IID_PPV_ARGS(&factory))) && factory)
                    factory->EnumAdapterByLuid(device->GetAdapterLuid(), IID_PPV_ARGS(&memoryAdapter));
            }
            if (memoryAdapter) {
                haveLocal = SUCCEEDED(memoryAdapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &local));
                haveShared = SUCCEEDED(memoryAdapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &shared));
            }
        }
    }
    constexpr double mib = 1024.0 * 1024.0;
    char text[640];
    std::snprintf(text, sizeof text,
        "Memory usage (MiB): processKnown=%s private=%.1f workingSet=%.1f systemKnown=%s available=%.1f commitFree=%.1f; ownedGpuBuffers proxy=%.1f hud=%.1f fgTextures=%.1f; localKnown=%s localUsage=%.1f localBudget=%.1f sharedKnown=%s sharedUsage=%.1f sharedBudget=%.1f",
        haveProcess ? "true" : "false", process.PrivateUsage / mib, process.WorkingSetSize / mib,
        haveSystem ? "true" : "false", system.ullAvailPhys / mib, system.ullAvailPageFile / mib,
        proxyBytes / mib, hudBytes / mib, fgBytes / mib,
        haveLocal ? "true" : "false", local.CurrentUsage / mib, local.Budget / mib,
        haveShared ? "true" : "false", shared.CurrentUsage / mib, shared.Budget / mib);
    Info(text);
}

void TrimDisabledFrameGen() {
    if (!MyClientFrameGen::HasResources()) return;
    uint64_t bytes = 0;
    bool trimmed = false;
    {
        std::lock_guard guard(renderMutex);
        bytes = MyClientFrameGen::TextureBytes();
        trimmed = MyClientFrameGen::Trim();
    }
    if (trimmed) Info("Frame Generation OFF: released GPU resources (texture heaps " +
                      std::to_string(bytes / (1024 * 1024)) + " MiB; re-created on next enable).");
}
// The current back buffer of `swap` (renderMutex held, Prepare done).
Frame* CurrentFrame(IDXGISwapChain* swap) {
    ComPtr<IDXGISwapChain3> swap3;
    if (FAILED(swap->QueryInterface(IID_PPV_ARGS(&swap3))) || !swap3) return nullptr;
    const UINT index = RealIndex(swap3.Get());
    if (index >= frames.size() || !frames[index].back) return nullptr;
    if (!WaitFor(frames[index].fenceValue)) return nullptr;   // the HUD's last list on this buffer
    return &frames[index];
}

// Present may reach Present1 inside DXGI (or the other way round): draw once per presented frame.
// OBS may obtain the back buffer from inside the saved Present entry. At that
// point the composed picture lives in the real buffer, including with proxies.
thread_local bool readingPresentedBuffer = false;
struct NativePresentScope {
    const bool previous = readingPresentedBuffer;
    NativePresentScope() { readingPresentedBuffer = true; }
    ~NativePresentScope() { readingPresentedBuffer = previous; }
};

bool GamePresentationChain(IDXGISwapChain* swap) {
    if (!swap || !enabled.load() || *reinterpret_cast<void***>(swap) != presentationTable) return false;
    auto* known = gamePresentationChain.load();
    if (known) return known == swap;
    // Probe bootstrap has no game chain yet. Ignore temporary/windowless chains.
    DXGI_SWAP_CHAIN_DESC info{};
    DWORD pid = 0;
    if (FAILED(swap->GetDesc(&info)) || !info.OutputWindow ||
        !GetWindowThreadProcessId(info.OutputWindow, &pid) || pid != GetCurrentProcessId() ||
        info.BufferDesc.Width < 128 || info.BufferDesc.Height < 128) return false;
    ComPtr<ID3D12Device> device;
    if (FAILED(swap->GetDevice(IID_PPV_ARGS(&device))) || !device) return false;
    if (gamePresentationChain.compare_exchange_strong(known, swap)) {
        gamePresentationWindow.store(info.OutputWindow);
        return true;
    }
    return known == swap;
}

thread_local int presentDepth = 0;

// Copies the proxy the game drew into to the current real back buffer (renderMutex held, Prepare done).
bool CopyDrawn(IDXGISwapChain* swap, ID3D12Resource* drawn) {
    ID3D12CommandQueue* queue = gameQueue.load();
    if (!drawn || !queue || !copyList || !fence || !executeOrig) return false;
    const auto d = drawn->GetDesc();
    if (d.Width != backWidth || d.Height != backHeight || d.Format != backFormat) return false;
    Frame* frame = CurrentFrame(swap);
    if (!frame || !frame->back || !frame->copyAllocator) return false;
    if (!WaitFor(frame->copyFenceValue)) return false;
    if (FAILED(frame->copyAllocator->Reset()) || FAILED(copyList->Reset(frame->copyAllocator.Get(), nullptr))) return false;
    const D3D12_RESOURCE_BARRIER in[2] = {
        Transition(drawn, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_SOURCE),
        Transition(frame->back.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST)};
    copyList->ResourceBarrier(2, in);
    copyList->CopyResource(frame->back.Get(), drawn);
    const D3D12_RESOURCE_BARRIER out[2] = {
        Transition(drawn, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PRESENT),
        Transition(frame->back.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PRESENT)};
    copyList->ResourceBarrier(2, out);
    if (FAILED(copyList->Close())) return false;
    ID3D12CommandList* lists[] = {copyList.Get()};
    executeOrig(queue, 1, lists);
    static std::atomic<unsigned> signalFailures{0};
    NoteSignal(queue->Signal(fence.Get(), ++fenceValue), "copy", signalFailures);
    frame->copyFenceValue = fenceValue;
    return true;
}

// Safety net when the drawing setup failed (Prepare false): the game draws into proxies, so its picture must still
// reach the screen. Needs only the queue; its own allocators, list and fence (renderMutex held).
struct DirectCopy {
    ComPtr<ID3D12CommandAllocator> allocators[4];
    UINT64 done[4] = {};
    UINT next = 0;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Fence> fence;
    HANDLE event = nullptr;
    UINT64 value = 0;
    bool broken = false;
};
DirectCopy direct;
bool WaitDirectIdle() {
    if (!direct.value) return true;
    if (!direct.fence || !direct.event) return false;
    if (direct.fence->GetCompletedValue() < direct.value &&
        SUCCEEDED(direct.fence->SetEventOnCompletion(direct.value, direct.event))) {
        const double start = NowMs();
        const DWORD r = WaitForSingleObject(direct.event, 500);
        NoteGpuWait("proxy copy retire", start, direct.value, direct.fence->GetCompletedValue(), r);
    }
    if (direct.fence->GetCompletedValue() >= direct.value) return true;
    gpuTimeouts.fetch_add(1, std::memory_order_relaxed);
    return false;
}
bool CopyDrawnDirect(IDXGISwapChain* swap, ID3D12Resource* drawn) {
    ID3D12CommandQueue* queue = gameQueue.load();
    if (!swap || !drawn || !queue || !executeOrig || direct.broken) return false;
    ComPtr<IDXGISwapChain3> swap3;
    if (FAILED(swap->QueryInterface(IID_PPV_ARGS(&swap3))) || !swap3) return false;
    ComPtr<ID3D12Resource> back;
    if (FAILED(RealBuffer(swap, RealIndex(swap3.Get()), back)) || !back) return false;
    const auto bd = back->GetDesc(), dd = drawn->GetDesc();
    if (bd.Width != dd.Width || bd.Height != dd.Height || bd.Format != dd.Format) return false;
    if (!direct.fence) {
        ComPtr<ID3D12Device> dev;
        bool ok = SUCCEEDED(back->GetDevice(IID_PPV_ARGS(&dev))) && dev &&
                  SUCCEEDED(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&direct.fence)));
        for (auto& a : direct.allocators)
            ok = ok && SUCCEEDED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&a)));
        ok = ok && SUCCEEDED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, direct.allocators[0].Get(), nullptr,
                                                    IID_PPV_ARGS(&direct.list)));
        if (ok) direct.list->Close();
        if (ok) direct.event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!ok || !direct.event) {
            direct.broken = true;
            direct.fence.Reset();
            return false;
        }
    }
    const UINT slot = direct.next;
    direct.next = (slot + 1) % 4;
    if (direct.fence->GetCompletedValue() < direct.done[slot] &&
        SUCCEEDED(direct.fence->SetEventOnCompletion(direct.done[slot], direct.event))) {
        const double start = NowMs();
        const DWORD r = WaitForSingleObject(direct.event, 500);
        NoteGpuWait("proxy copy slot", start, direct.done[slot], direct.fence->GetCompletedValue(), r);
    }
    if (direct.fence->GetCompletedValue() < direct.done[slot]) { gpuTimeouts.fetch_add(1); return false; }
    if (FAILED(direct.allocators[slot]->Reset()) || FAILED(direct.list->Reset(direct.allocators[slot].Get(), nullptr))) return false;
    const D3D12_RESOURCE_BARRIER in[2] = {
        Transition(drawn, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_SOURCE),
        Transition(back.Get(), D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_DEST)};
    direct.list->ResourceBarrier(2, in);
    direct.list->CopyResource(back.Get(), drawn);
    const D3D12_RESOURCE_BARRIER out[2] = {
        Transition(drawn, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PRESENT),
        Transition(back.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PRESENT)};
    direct.list->ResourceBarrier(2, out);
    if (FAILED(direct.list->Close())) return false;
    ID3D12CommandList* lists[] = {direct.list.Get()};
    executeOrig(queue, 1, lists);
    static std::atomic<unsigned> signalFailures{0};
    NoteSignal(queue->Signal(direct.fence.Get(), ++direct.value), "direct-copy", signalFailures);
    direct.done[slot] = direct.value;
    return true;
}

// ---- Frame Generation presenter thread ----
// While Control is on, the game's Present only takes its picture in and hands a job over; the game goes straight on with
// its next frame. This thread shows one picture for each place the screen has (ScreenGate, the same clock the game's own
// Presents go by): a made-up one of that very moment, or the game's own. (Waiting on the game's own thread made every game
// frame that much longer.)
struct Job {
    ComPtr<IDXGISwapChain> swap;
    UINT flags = 0;
    uint32_t method = 0;
    double startMs = 0;      // when the game's frame arrived
    double intervalMs = 0;   // until its next one, about
    bool pair = false;       // the game frame before it is there too: pictures between the two can be made
    bool hooked = false;     // OBS or Discord is hooked into the game: present as with V-Sync on
};
std::mutex jobMutex;
std::condition_variable jobReady, jobDone;
Job pendingJob;                       // jobMutex
bool hasJob = false, jobBusy = false; // jobMutex
HRESULT presenterResult = S_OK;       // jobMutex; a failed present, handed to the game on its next Present
std::atomic<bool> presenterRunning{false};
std::once_flag presenterOnce;
std::atomic<bool> gameFrameWaiting{false};   // the game's next frame is here: its job takes the next place
HANDLE gameFrameEvent = nullptr;             // set with it, so the presenter wakes at once (made in StartJob)
MyClientFrameGen::ScreenGate screenGate;     // the game thread or the presenter, never both at once (WaitPresenterIdle)
MyClientPresentation::CaptureVsync captureVsync;   // test348; game present thread only

void PresenterWait(double until) {   // or until the game's next frame is here
    static const HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
    for (double bulk = until - 0.3 - NowMs(); bulk > 0 && !gameFrameWaiting.load(); bulk = until - 0.3 - NowMs()) {
        LARGE_INTEGER due{};
        due.QuadPart = -static_cast<LONGLONG>(bulk * 10000.0);   // 100 ns units, relative
        const HANDLE both[2] = {gameFrameEvent, timer};
        const bool timed = timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE);
        WaitForMultipleObjects(timed ? 2 : 1, both, FALSE, static_cast<DWORD>(bulk) + 1);
    }
    while (NowMs() < until && !gameFrameWaiting.load()) YieldProcessor();
}
// test361: false while Windows still keeps the picture to draw into next; it is then left out, and the game goes on. The game's
// present thread or the presenter, never both at once. The log says whether the screen itself went on in that time.
struct PicturesKept { std::atomic<unsigned> times{0}; std::atomic<double> longestMs{0}; } picturesKept;   // for the 10 s line
bool PictureBack(IDXGISwapChain* swap, double now) {
    struct Screen {
        UINT shown = 0, sent = 0, refresh = 0;
        bool known = false;
        void Read(IDXGISwapChain* chain) {
            DXGI_FRAME_STATISTICS at{};
            known = SUCCEEDED(chain->GetFrameStatistics(&at)) && SUCCEEDED(chain->GetLastPresentCount(&sent));
            shown = at.PresentCount;
            refresh = at.SyncRefreshCount;
        }
    };
    static Screen from;
    static bool noted = false;
    static double told = -1e9;
    static int lines = 0;
    ComPtr<ID3D12Fence> fence;
    {
        std::lock_guard guard(pictureReturns.mutex);
        fence = pictureReturns.fence;
    }
    const uint64_t reached = fence ? fence->GetCompletedValue() : UINT64_MAX;
    bool back = false;
    double held = 0;
    MyClientPictureReturn::Hold hold;
    {
        std::lock_guard guard(pictureReturns.mutex);
        back = pictureReturns.gate.Free(reached, now);
        held = pictureReturns.gate.Held(now);
        hold = pictureReturns.gate.TakeHold();
    }
    if (!back) {
        if (held >= 10 && !noted) { noted = true; from.Read(swap); }
        return false;
    }
    const bool compare = std::exchange(noted, false);
    if (!hold.frames) return true;
    picturesKept.times.fetch_add(1);
    if (hold.ms > picturesKept.longestMs.load()) picturesKept.longestMs.store(hold.ms);
    if (hold.ms < 20 || now - told < 3000 || lines >= 60) return true;
    told = now;
    ++lines;
    Screen to;
    if (compare) to.Read(swap);
    char text[320], screen[140] = "the screen's numbers are not known";
    if (compare && from.known && to.known)
        std::snprintf(screen, sizeof screen, "from 10 ms on the screen showed %u new picture(s) in %u refresh(es), %u had been waiting",
                      to.shown - from.shown, to.refresh - from.refresh, from.sent - from.shown);
    std::snprintf(text, sizeof text, "Picture back (test361): Windows kept the next picture %.0f ms; the game went on, %d of its frames left out%s; %s.",
                  hold.ms, hold.frames, hold.gaveUp ? " (it did not come: sent out as before)" : "", screen);
    Info(text);
    return true;
}
HRESULT RunJob(const Job& job) {
    IDXGISwapChain* swap = job.swap.Get();
    if (!swap || !presentOrig.load()) return S_OK;
    for (;;) {
        const unsigned hz = displayHz.load();
        PresenterWait(screenGate.Due(hz));
        if (gameFrameWaiting.load()) return S_OK;
        const double now = NowMs();
        if (now >= screenGate.Due(hz) && !PictureBack(swap, now)) { PresenterWait(now + 0.5); continue; }
        if (!screenGate.Take(now, hz)) continue;
        const auto picture = MyClientFrameGen::PictureFor(now, job.startMs, job.intervalMs, job.pair);
        {
            std::lock_guard guard(renderMutex);
            if (!picture.real && !MyClientFrameGen::MayMake(MyClientFrameGen::Pending())) continue;   // the GPU is behind: this place stays empty
            Frame* frame = Prepare(swap) ? CurrentFrame(swap) : nullptr;
            const bool drawn = frame && (picture.real ? MyClientFrameGen::Restore(FrameGenGpu(), frame->back.Get())
                                                      : MyClientFrameGen::Generate(FrameGenGpu(), frame->back.Get(), frame->rtv, picture.phase, job.method));
            if (!drawn) return S_OK;   // the game's next Present shows its picture itself when Frame Generation failed
        }
        Render(swap);
        const double start = NowMs();
        HRESULT hr;
        {
            NativePresentScope native;
            const auto handed = MyClientPresentation::ToScreen(0, job.flags, job.hooked, true);
            hr = CallPresent(swap, handed.sync, handed.flags);   // Control is only on uncapped (Optimization ON, game in front), without tearing
        }
        screenGate.Shown(start, NowMs());
        CountPresent();
        if (FAILED(hr) || picture.real) return hr;
    }
}
bool CaptureHooked();
void PresenterLoop() {
    presentDepth = 1;   // DXGI may call our Present1 hook from inside Present: it must go straight through
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);   // the spacing needs a prompt wake-up
    for (;;) {
        Job job;
        {
            std::unique_lock lock(jobMutex);
            jobReady.wait(lock, [] { return hasJob; });
            job = std::move(pendingJob);
            pendingJob = Job{};
            hasJob = false;
        }
        const HRESULT hr = RunJob(job);
        job.swap.Reset();   // before going idle: the game may release its swap chain right after
        {
            std::lock_guard lock(jobMutex);
            if (FAILED(hr)) presenterResult = hr;
            jobBusy = false;
        }
        jobDone.notify_all();
    }
}
// Waits until the presenter has shown everything it was given (game thread: Present, ResizeBuffers). False if it is
// still busy after a second; the caller must then not touch what the job uses. `failure` takes its failed present.
bool WaitPresenterIdle(HRESULT* failure = nullptr, int timeoutMs = 1000) {
    std::unique_lock lock(jobMutex);
    const bool idle = jobDone.wait_for(lock, std::chrono::milliseconds(timeoutMs), [] { return !jobBusy; });
    if (failure) { *failure = presenterResult; presenterResult = S_OK; }
    return idle;
}
bool StartJob(Job&& job) {
    std::call_once(presenterOnce, [] {
        try {
            gameFrameEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (!gameFrameEvent) throw std::runtime_error("event");
            std::thread(PresenterLoop).detach();
            presenterRunning.store(true);
        } catch (...) {
            Warn("Frame Generation: its present thread could not be started.");
        }
    });
    if (!presenterRunning.load()) return false;
    {
        std::lock_guard lock(jobMutex);
        pendingJob = std::move(job);
        hasJob = true;
        jobBusy = true;
    }
    jobReady.notify_one();
    return true;
}

// ---- the game's frame-latency object (test256) ----
// The game's swap chain is made with a frame-latency object (flags 0x42) that the game waits on before each frame;
// Windows signals it once per refresh, which held test255 at the display's rate. The game gets OriginX's own
// semaphore from GetFrameLatencyWaitableObject instead, released once per game Present: held to the screen, after the
// chain's own object signalled, so the game is paced exactly as before; with Optimization, at once. Handles are never
// closed: a new chain only adds two.
std::mutex latencyMutex;
IDXGISwapChain* latencyChain = nullptr;   // identity only: the chain the two objects below belong to
HANDLE realLatency = nullptr;             // the chain's own object (OriginX waits on it)
HANDLE gameLatency = nullptr;             // the semaphore the game waits on
bool gameTookLatency = false;             // the game asked for its object (and got gameLatency)
std::atomic<double> lastRelayMs{0};       // when a game Present last let the game through

// Safety net: if no game Present reached us for 250 ms (an overlay bypassing our hook, a hitch), let the game through,
// as the chain's own object would be signalled with nothing queued. The semaphore holds 2 at most, so this never lets
// the game run more than two frames ahead.
// test278: how long the game stays away between its Presents, and whether the watchdog had to let it through.
std::atomic<double> gameExitMs{0}, watchdogFirstMs{0};
std::atomic<int> watchdogSinceExit{0};
// test352 (QueueSteps.h; it takes the place of test279's one mark after the Present): a mark in the game's queue after each step of
// a frame. The watchdog reads how far the GPU came while the game stays away.
std::mutex queueStepsMutex;                 // everything below
MyClientQueueSteps::Marks queueMarks;
MyClientQueueSteps::Stops queueStops;
ComPtr<ID3D12Fence> queueStepsFence;
bool queueStepsBroken = false;
void MarkStep(MyClientQueueSteps::Step step) {
    ID3D12CommandQueue* queue = gameQueue.load();
    if (!queue) return;
    std::lock_guard guard(queueStepsMutex);   // the values must go into the queue in order (Frame Generation presents from its own thread)
    if (queueStepsBroken) return;
    if (!queueStepsFence) {
        ComPtr<ID3D12Device> device;
        if (FAILED(queue->GetDevice(IID_PPV_ARGS(&device))) ||
            FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&queueStepsFence)))) { queueStepsBroken = true; return; }
    }
    const UINT64 value = queueMarks.Put(step, NowMs());
    if (FAILED(signalOrig ? signalOrig(queue, queueStepsFence.Get(), value) : queue->Signal(queueStepsFence.Get(), value))) queueStepsBroken = true;
}
// Where a module lies, looked up on the watchdog thread so that the queue hooks need no lock.
struct ModuleSpan {
    std::atomic<uintptr_t> from{0}, to{0};
    bool Has(void* address) const {
        const auto a = reinterpret_cast<uintptr_t>(address);
        return a >= from.load(std::memory_order_acquire) && a < to.load(std::memory_order_acquire);
    }
    void Find(const wchar_t* name) {
        MODULEINFO info{};
        const HMODULE module = GetModuleHandleW(name);
        const bool found = module && GetModuleInformation(GetCurrentProcess(), module, &info, sizeof info);
        const auto start = found ? reinterpret_cast<uintptr_t>(info.lpBaseOfDll) : 0;
        if (from.load() == start) return;
        to.store(0);
        from.store(start);
        to.store(start ? start + info.SizeOfImage : 0);
    }
};
ModuleSpan dxgiModule, on12Module;
void FindMarkModules() {   // d3d11on12.dll comes and goes with the capture
    static ULONGLONG lookedAt = 0;
    if (lookedAt && GetTickCount64() - lookedAt < 1000) return;
    lookedAt = GetTickCount64();
    dxgiModule.Find(L"dxgi.dll");
    on12Module.Find(L"d3d11on12.dll");
}
void LookAtQueue() {   // watchdog thread, every 20 ms
    const double exit = gameExitMs.load();
    if (exit == 0) return;
    std::lock_guard guard(queueStepsMutex);
    if (!queueStepsFence || queueStepsBroken) return;
    queueStops.Look(exit, NowMs(), queueMarks.FirstOpen(queueStepsFence->GetCompletedValue()));
}
void ReportQueueTally() {   // watchdog thread: at most a line a minute, only when it changed
    static double told = 0;
    static std::string last;
    const double now = NowMs();
    if (now - told < 60000) return;
    told = now;
    std::string text;
    {
        std::lock_guard guard(queueStepsMutex);
        text = queueStops.Tally();
    }
    if (last.empty()) { last = MyClientQueueSteps::Stops().Tally(); }
    if (text != last) { last = text; Info("Queue (test352): " + text); }
}
// test348: the screen's refreshes and the desktop's pictures, for the stops' log line (ScreenWatch.h).
std::mutex screenWatchMutex;
MyClientScreenWatch::Watch screenWatch;
void PollScreen() {   // watchdog thread, every 100 ms
    static const auto read = [] {
        const HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
        return dwm ? reinterpret_cast<decltype(&DwmGetCompositionTimingInfo)>(GetProcAddress(dwm, "DwmGetCompositionTimingInfo")) : nullptr;
    }();
    DWM_TIMING_INFO info{};
    info.cbSize = sizeof info;
    if (!read || FAILED(read(nullptr, &info))) return;
    std::lock_guard guard(screenWatchMutex);
    screenWatch.Add(NowMs(), info.cRefresh, info.cFrame);
}
// Once: which GPU the screen hangs on (the game may draw with the other one) and whether that screen can show a window's
// picture by itself, without Windows mixing the desktop first.
void NoteScreenSetup() {
    using CreateFn = HRESULT(WINAPI*)(REFIID, void**);
    const auto create = reinterpret_cast<CreateFn>(GetProcAddress(GetModuleHandleW(L"dxgi.dll"), "CreateDXGIFactory1"));
    const HMONITOR monitor = MonitorFromWindow(gameWindow, MONITOR_DEFAULTTONEAREST);
    ComPtr<IDXGIFactory1> factory;
    if (!create || FAILED(create(IID_PPV_ARGS(&factory))) || !factory) return;
    ComPtr<IDXGIAdapter1> adapter;
    for (UINT a = 0; a < 8 && SUCCEEDED(factory->EnumAdapters1(a, adapter.ReleaseAndGetAddressOf())); ++a) {
        ComPtr<IDXGIOutput> output;
        for (UINT o = 0; o < 8 && SUCCEEDED(adapter->EnumOutputs(o, output.ReleaseAndGetAddressOf())); ++o) {
            DXGI_OUTPUT_DESC at{};
            if (FAILED(output->GetDesc(&at)) || at.Monitor != monitor) continue;
            DXGI_ADAPTER_DESC1 desc{};
            adapter->GetDesc1(&desc);
            char name[128]{};
            WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, name, sizeof name - 1, nullptr, nullptr);
            ComPtr<IDXGIOutput6> output6;
            UINT can = 0;
            const bool known = SUCCEEDED(output.As(&output6)) && SUCCEEDED(output6->CheckHardwareCompositionSupport(&can));
            const auto yes = [&](UINT flag) { return !known ? "unknown" : can & flag ? "yes" : "no"; };
            Info(std::string("Screen setup (test348): the game's screen hangs on ") + name + "; it shows a picture by itself in full screen=" +
                 yes(DXGI_HARDWARE_COMPOSITION_SUPPORT_FLAG_FULLSCREEN) + " in a window=" + yes(DXGI_HARDWARE_COMPOSITION_SUPPORT_FLAG_WINDOWED) + ".");
            return;
        }
    }
}
std::string ScreenText(double from, double to) {
    std::lock_guard guard(screenWatchMutex);
    return screenWatch.Text(from, to);
}
// test346: the shown windows that lie over the game's, by class (no titles). OriginX's own is taken off the screen while the
// game draws the HUD (OverlayCloak.h); anything of other programs here is one more reason for Windows to mix the picture.
std::string WindowsOver() {
    const HWND game = GetAncestor(gameWindow, GA_ROOT);
    RECT area{};
    if (!game || !GetWindowRect(game, &area)) return "unknown";
    using GetFn = HRESULT(WINAPI*)(HWND, DWORD, PVOID, DWORD);
    static const auto get = [] {
        const HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
        return dwm ? reinterpret_cast<GetFn>(GetProcAddress(dwm, "DwmGetWindowAttribute")) : nullptr;
    }();
    std::string list;
    int steps = 0, named = 0;
    for (HWND h = GetWindow(game, GW_HWNDPREV); h && ++steps < 400 && named < 12; h = GetWindow(h, GW_HWNDPREV)) {
        RECT at{}, both{};
        if (!IsWindowVisible(h) || !GetWindowRect(h, &at) || !IntersectRect(&both, &at, &area)) continue;
        DWORD cloaked = 0;
        constexpr DWORD kCloaked = 14;   // DWMWA_CLOAKED
        if (get) get(h, kCloaked, &cloaked, sizeof cloaked);
        wchar_t name[80]{};
        GetClassNameW(h, name, 80);
        if (cloaked && std::wstring_view(name) != MyClientPresentation::OverlayClass) continue;
        std::string text;
        for (const wchar_t* c = name; *c; ++c) text += *c < 0x80 ? static_cast<char>(*c) : '?';
        list += (list.empty() ? "" : ", ") + text + " " + std::to_string(both.right - both.left) + "x" + std::to_string(both.bottom - both.top) +
                (cloaked ? " (off the screen)" : "");
        ++named;
    }
    return list.empty() ? "none" : list;
}
void NoteGameEntry() {
    const double exit = gameExitMs.load(), now = NowMs(), gap = now - exit;
    std::string stoodAt;
    if (exit != 0) {
        std::lock_guard guard(queueStepsMutex);
        stoodAt = queueStops.Back(exit, gap);
    }
    MarkStep(MyClientQueueSteps::Step::Game);
    if (exit == 0) return;
    if (gap < 200) {   // the short hitch (about 60 ms at the minute change): at most a line in 3 s, 40 in all
        static double toldShort = -1e9;
        static int lines = 0;
        if (stoodAt.empty() || now - toldShort < 3000 || lines >= 40) return;
        toldShort = now;
        ++lines;
        Info("Short stop (test352): the game came back " + std::to_string(static_cast<int>(gap)) + " ms after its last Present. " + stoodAt);
        return;
    }
    static double told = -1e9;
    static int more = 0;      // stops since the last line: at most a line in 3 s, also in a long run of them
    if (now - told < 3000) { ++more; return; }
    told = now;
    const int w = watchdogSinceExit.load();
    const double first = watchdogFirstMs.load();
    bool took = false;
    {
        std::lock_guard guard(latencyMutex);
        took = gameTookLatency;
    }
    char text[320];
    std::snprintf(text, sizeof text, "Stall (test278): the game came back %.0f ms after its last Present (latency object %s); watchdog let it through %d time(s)%s",
                  gap, took ? "ours" : "not ours", w, w ? "" : ".");
    std::string line = text;
    if (w) {
        std::snprintf(text, sizeof text, ", first %.0f ms after the Present, it came back %.0f ms after that.", first - exit, now - first);
        line += text;
    }
    if (more) line += " (" + std::to_string(std::exchange(more, 0)) + " more since the last line)";
    Info(line + " " + (stoodAt.empty() ? std::string("Queue (test352): not looked at.") : stoodAt) + ScreenText(exit, now) + " Over the game (test346): " + WindowsOver() +
         (GetForegroundWindow() == gameWindow ? ", in front." : ", behind another window."));
}
void NoteGameExit() {
    gameExitMs.store(NowMs());
    watchdogSinceExit.store(0);
}
void LatencyWatchdog() {
    for (;;) {
        for (int i = 0; i < 5; ++i) { Sleep(20); LookAtQueue(); }
        FindMarkModules();
        ReportQueueTally();
        PollScreen();
        static int ticks = 0;
        if (gameWindow && ticks < 50 && ++ticks == 50) NoteScreenSetup();   // 5 s after the window is known
        HANDLE fake = nullptr;
        {
            std::lock_guard guard(latencyMutex);
            if (gameTookLatency) fake = gameLatency;
        }
        if (!fake || NowMs() - lastRelayMs.load() < 250) continue;
        lastRelayMs.store(NowMs());
        ReleaseSemaphore(fake, 1, nullptr);
        if (watchdogSinceExit.fetch_add(1) == 0) watchdogFirstMs.store(NowMs());
        static std::atomic<int> told{0};
        if (told.fetch_add(1) < 3) Info("Frame latency: no game Present for 250 ms; the game was let through by the watchdog.");
    }
}

// The chain's two objects (latencyMutex held). False when they cannot be made.
bool MakeLatencyObjects(IDXGISwapChain2* swap) {
    if (latencyChain == swap) return realLatency && gameLatency;
    if (!latencyOrig) return false;
    HANDLE real = latencyOrig(swap);
    if (!real) return false;
    HANDLE fake = CreateSemaphoreW(nullptr, 1, 2, nullptr);
    if (!fake) { CloseHandle(real); return false; }
    latencyChain = swap;
    realLatency = real;
    gameLatency = fake;
    gameTookLatency = false;
    return true;
}
HANDLE STDMETHODCALLTYPE LatencyObjectDetour(IDXGISwapChain2* swap) {
    if (!GamePresentationChain(swap)) return latencyOrig(swap);
    std::lock_guard guard(latencyMutex);
    if (!MakeLatencyObjects(swap)) return latencyOrig(swap);
    if (!gameTookLatency) {
        // The game's first frame passes our semaphore's initial count; take one from the chain's object to match, so
        // the game keeps as many frames in flight as before.
        WaitForSingleObject(realLatency, 0);
        gameTookLatency = true;
        lastRelayMs.store(NowMs());
        static std::once_flag watchdog;
        std::call_once(watchdog, [] { try { std::thread(LatencyWatchdog).detach(); } catch (...) {} });
        UINT frames = 0;
        if (FAILED(swap->GetMaximumFrameLatency(&frames))) frames = 0;
        Info("Frame latency: the game waits on OriginX's object (chain latency " + std::to_string(frames) +
             "), so Optimization can run it above the display's rate without tearing.");
    }
    HANDLE copy = nullptr;   // each call hands out a handle the caller closes
    if (!DuplicateHandle(GetCurrentProcess(), gameLatency, GetCurrentProcess(), &copy, 0, FALSE, DUPLICATE_SAME_ACCESS)) return latencyOrig(swap);
    return copy;
}
// End of every game Present on `swap`: let the game start its next frame (see above).
void RelayGameLatency(IDXGISwapChain* swap, bool uncapped) {
    HANDLE real = nullptr, fake = nullptr;
    {
        std::lock_guard guard(latencyMutex);
        if (!swap || swap != latencyChain || !gameTookLatency) return;
        real = realLatency;
        fake = gameLatency;
    }
    if (!uncapped) WaitForSingleObject(real, 250);   // where the game itself would have waited
    lastRelayMs.store(NowMs());
    ReleaseSemaphore(fake, 1, nullptr);
}

// test264: OBS's capture hook is loaded (checked once a second).
bool CaptureHooked() {
    static std::atomic<double> checkedAt{-1e9};
    static std::atomic<bool> hooked{false};
    const double now = NowMs();
    if (now - checkedAt.load() > 1000) {
        checkedAt.store(now);
        const bool h = GetModuleHandleW(L"graphics-hook64.dll") != nullptr;
        if (h != hooked.exchange(h)) {
            Info(h ? "Present (test264): OBS's capture hook is loaded."
                   : "Present (test264): OBS's capture hook is gone.");
        }
    }
    return hooked.load();
}
thread_local bool frameGenUncapped = false;   // test277: Frame Generation with Optimization: the game is not held to the display
thread_local bool directUncapped = false;     // test264: this Present went out at sync 0 without waiting for a refresh

// A game frame drawn into the proxy `drawn`. Frame Generation filling up: capture it and let the presenter show it.
// Else: copy it into the real back buffer and present it here, as the game asked.
// The game window (or one of its own windows) is the one in front.
bool GameInFrontNow() {
    const HWND front = GetForegroundWindow();
    if (!front) return false;
    if (front == gamePresentationWindow.load()) return true;
    DWORD pid = 0;
    GetWindowThreadProcessId(front, &pid);
    if (pid == GetCurrentProcessId()) return true;
    static HWND asked = nullptr;   // game present thread only
    static bool own = false;
    if (front != asked) {
        wchar_t name[64]{};
        own = MyClientPresentation::IsOwnWindow({name, static_cast<size_t>(std::max(0, GetClassNameW(front, name, 64)))});
        asked = front;
    }
    return own;   // the OriginX menu, open over the game
}
// Temporary (test402): when the game comes to the front or goes behind, to set beside the stops around a switch of windows
// (author 2027-01-01). At most 60 lines a start.
bool GameInFront() {
    const bool now = GameInFrontNow();
    static int was = -1, lines = 0;   // game present thread only
    if (was != int(now)) {
        if (was >= 0 && lines < 60) {
            ++lines;
            Info(now ? "Front (test402): the game is the window in front again." : "Front (test402): another window is in front of the game.");
        }
        was = now;
    }
    return now;
}

// OBS (also Streamlabs) or Discord is hooked into the game's Present. Extra pictures go on: in the author's logs they stopped
// play in 7 of 76 ten-second windows with OBS, 6 of them test312's (it kept making pictures while the GPU was behind), and in
// none of 31 with Discord. Control watches for stops meanwhile.
bool CaptureToolLoaded(double now) {
    static double checkedAt = -1e9;   // game present thread only
    static bool loaded = false;
    if (now - checkedAt < 100) return loaded;
    checkedAt = now;
    const bool is = GetModuleHandleW(L"graphics-hook64.dll") || GetModuleHandleW(L"DiscordHook64.dll");
    if (is != loaded) Info(is ? "Capture: OBS or Discord is hooked into the game; its pictures go to the screen as with V-Sync on (test348)."
                              : "Capture: no capture tool is hooked into the game any more.");
    return loaded = is;
}

std::wstring FrameGenCostFile() {
    wchar_t base[MAX_PATH]{};
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    return n && n < MAX_PATH ? std::wstring(base) + L"\\MyClient\\framegen.txt" : std::wstring();
}
// The number the FPS HUD adds (FrameGenPacing.h AddedFps). Known from the last start at once; measured once per start, with
// twelve pictures that are never shown: the game's own is copied over each right after. The value stays while the game runs.
void UpdateAddedFps(IDXGISwapChain* swap, ID3D12Resource* drawn, double now, bool measure, bool captured) {
    static MyClientFrameGen::SavedCost cost;   // game present thread only, like everything static here
    static bool read = false, done = false, second = false;
    static double since = 0, nextAt = 0;
    static unsigned tries = 0;
    const uint64_t id = gpuId.load();
    if (!id) return;
    const uint32_t vendor = static_cast<uint32_t>(id >> 32), chip = static_cast<uint32_t>(id);
    const auto desc = drawn->GetDesc();
    const uint64_t pixels = desc.Width * desc.Height;
    if (!read) {
        read = true;
        std::string text(127, '\0');
        if (std::FILE* f = _wfopen(FrameGenCostFile().c_str(), L"rb")) { text.resize(std::fread(text.data(), 1, text.size(), f)); std::fclose(f); }
        else text.clear();
        const auto saved = MyClientFrameGen::ReadCost(text);
        if (saved.vendor == vendor && saved.device == chip) cost = saved;
    }
    fgAddedFps.store(static_cast<float>(MyClientFrameGen::AddedFps(displayHz.load(), cost, pixels)));
    if (done) return;
    if (captured && cost.Known()) measure = false;   // the recording shares the GPU: only when there is no value at all yet
    if (!measure) { since = 0; second = false; return; }
    if (since <= 0) since = now;
    if (now - since < 1000 || (!second && now < nextAt)) return;   // the first second of play still loads
    std::lock_guard guard(renderMutex);
    const auto gpu = FrameGenGpu();
    Frame* frame = Prepare(swap) ? CurrentFrame(swap) : nullptr;
    if (!frame || !MyClientFrameGen::Ensure(gpu, backWidth, backHeight, backFormat)) { nextAt = now + 1000; return; }
    if (!second) MyClientFrameGen::Forget();
    const auto got = MyClientFrameGen::Capture(gpu, drawn, true, true);
    second = !second && got == MyClientFrameGen::CaptureResult::First;
    if (second) return;   // the other one on the next frame
    if (got == MyClientFrameGen::CaptureResult::Pair) MyClientFrameGen::GenerateTimed(gpu, frame->back.Get(), frame->rtv);
    MyClientFrameGen::Forget();
    nextAt = now + 150;
    const auto& measured = MyClientFrameGen::Measured();
    done = measured.Ready() || ++tries >= 60;   // 60: no GPU timestamps on this PC
    if (!measured.Ready()) return;
    const MyClientFrameGen::SavedCost fresh{vendor, chip, pixels, measured.MadeMs(), measured.CaptureMs()};
    if (!fresh.Known()) return;
    if (!cost.Known()) cost = fresh;   // else from the next start: the number does not move while playing
    char text[200];
    std::snprintf(text, sizeof text, "Frame Generation: measured %.3f ms per picture, %.3f ms per game frame (GPU); in use %.3f and %.3f: adds %.0f FPS.",
                  fresh.madeMs, fresh.captureMs, cost.madeMs, cost.captureMs, MyClientFrameGen::AddedFps(displayHz.load(), cost, pixels));
    Info(text);
    try {
        std::thread([file = FrameGenCostFile(), line = MyClientFrameGen::WriteCost(fresh)] {   // a virus scanner may hold the file
            if (std::FILE* f = _wfopen(file.c_str(), L"wb")) { std::fwrite(line.data(), 1, line.size(), f); std::fclose(f); }
        }).detach();
    } catch (...) {}
}
void NoteFrameGen(MyClientFrameGen::Control::Change change, bool paused) {   // one line per switch
    using Change = MyClientFrameGen::Control::Change;
    if (change == Change::None) return;
    char text[200];
    if (change == Change::On)
        std::snprintf(text, sizeof text, "Frame Generation: extra pictures on (the game makes %.0f FPS, the screen takes %.0f).",
                      fgControl.FpsBefore(), MyClientFrameGen::ScreenRate(displayHz.load()));
    else if (change == Change::TooHeavy)
        std::snprintf(text, sizeof text, "Frame Generation: extra pictures off: the game itself went from %.0f to %.0f FPS with them.",
                      fgControl.FpsBefore(), fgControl.FpsNow());
    else if (change == Change::Stopped)
        std::snprintf(text, sizeof text, "Frame Generation: extra pictures off: the game stopped twice within 10 s while OBS or Discord captures.");
    else
        std::snprintf(text, sizeof text, "Frame Generation: extra pictures off (%s; the game last made %.0f FPS).",
                      paused ? "menu or loading" : "the game keeps up", fgControl.FpsNow());
    Info(text);
}

template <class PresentCall>
HRESULT PresentProxied(IDXGISwapChain* swap, UINT sync, UINT flags, ID3D12Resource* drawn, PresentCall present) {
    const double entry = NowMs();
    HRESULT failure = S_OK;
    gameFrameWaiting.store(true);   // a presenter still on the previous frame leaves its next place to this one
    const bool wake = fgControl.On() && gameFrameEvent;
    if (wake) SetEvent(gameFrameEvent);
    // test294: wait at most 20 ms (was 1 s): a presenter stuck on the GPU drops this game frame instead of the game
    const bool idle = WaitPresenterIdle(&failure, 20);
    gameFrameWaiting.store(false);
    if (wake) ResetEvent(gameFrameEvent);
    if (!idle) return S_OK;   // stuck in a present: drop this frame rather than race the presenter
    if (FAILED(failure)) return failure;            // e.g. the device was removed: the game must hear of it
    const double waited = NowMs();
    bool paused = false;
    const uint32_t field = MyClientGame::FrameGenField(paused);
    const uint32_t method = MyClientFeatures::FrameGenMethodOf(field);
    const bool wanted = MyClientGame::FrameGenMultiplier(field) >= 2 && enabled.load() && !failed && !MyClientFrameGen::Failed();
    const bool uncapNow = MyClientPresentation::UncapWanted(MyClientGame::UncapFpsWanted(), GameInFront());
    // Extra pictures only while the game is really slower than the screen (FrameGenPacing.h Control). Otherwise the frame
    // takes the same path as with Frame Generation off: nothing captured, no presenter, the game not held.
    const bool hooked = CaptureToolLoaded(entry), captured = wanted && hooked;
    screenGate.LeaveRoom(hooked);
    const bool playing = wanted && !paused && uncapNow;
    NoteFrameGen(fgControl.Frame(entry, playing, displayHz.load(), captured), paused);
    const bool on = fgControl.On();
    fgFilling.store(on);
    CaptureHooked();   // still logs when OBS's hook comes and goes
    // test274: the game presents itself (sync 0, a frame shown once a refresh has passed) with or without OBS.
    directUncapped = uncapNow && !on;
    frameGenUncapped = uncapNow && on;
    // test265: a frame goes out only when the display can take one; otherwise it is left out and the game goes straight
    // on, so Optimization runs it above the display's rate while every Present stays on the game's thread.
    if (directUncapped) {
        // test271: test270's one-frame GPU wait is gone (it did not help and waited up to 100 ms).
        static std::atomic<unsigned> shown{0}, leftOut{0};
        static double since = NowMs();
        // test266: by time, not by the chain's latency object (test265: that object is only signalled after a Present
        // reaches the screen, so once frames were left out it never came back and nothing was shown).
        // test269: back to test266's timing (test268's latency-object gate stalled ~500 ms with OBS): a frame goes out
        // once a refresh period has passed since the last one shown.
        // test361: and only once Windows has given the picture to draw into back.
        const double at = NowMs();
        const unsigned hz = displayHz.load();
        const bool ready = at >= screenGate.Due(hz) && PictureBack(swap, at) && screenGate.Take(at, hz);
        (ready ? shown : leftOut).fetch_add(1);
        if (hooked && captureVsync.Frame(entry, displayHz.load())) {
            char text[200];
            std::snprintf(text, sizeof text, "Capture (test348): V-Sync presents held the game to %.0f FPS (%.0f without them); they stay off until the game is started again.",
                          captureVsync.HeldFps(), captureVsync.FreeFps());
            Warn(text);
        }
        if (NowMs() - since >= 10000) {
            const double secs = (NowMs() - since) / 1000.0;
            since = NowMs();
            const unsigned sh = shown.exchange(0), lo = leftOut.exchange(0);
            char text[280];
            std::snprintf(text, sizeof text, "Present (test277, %.0f s): game %.0f FPS, shown %.0f/s, left out %.0f/s, waited for the screen %u time(s)%s, "
                          "for the next picture %u time(s), longest %.0f ms.",
                          secs, (sh + lo) / secs, sh / secs, lo / secs, screenGate.TakeWaited(),
                          screenGate.Limited(NowMs()) ? " (it takes fewer than its rate)" : "", picturesKept.times.exchange(0), picturesKept.longestMs.exchange(0));
            Info(text);
        }
        if (!ready) return S_OK;
    }
    // test366: behind another window too (docs/obs-stops.md); HoldToScreen has kept this frame to the screen's rate already.
    else if (MyClientPictureReturn::LooksFirst(false, !GameInFront(), on) && !PictureBack(swap, NowMs())) return S_OK;
    if (on) {
        {   // the replay export reads the real back buffer; made-up frames in between would be captured instead
            std::lock_guard guard(captureMutex);
            if (captureCountdown >= 0) { captureCountdown = -1; captureError = "turn Frame Generation off to export a video"; captureState = 2; }
        }
        pacer.Frame(entry);
        Job job;
        bool ready = false;
        {
            std::lock_guard guard(renderMutex);
            const auto gpu = FrameGenGpu();
            if (Prepare(swap) && MyClientFrameGen::Ensure(gpu, backWidth, backHeight, backFormat)) {
                const bool usable = pacer.CanGenerate();
                if (!usable) MyClientFrameGen::Forget();   // after a hitch, start again from this frame
                const auto got = MyClientFrameGen::Capture(gpu, drawn, method == MyClientFeatures::FrameGenMotion);
                ready = got != MyClientFrameGen::CaptureResult::Failed;
                if (!ready) MyClientFrameGen::Forget();
                job.pair = got == MyClientFrameGen::CaptureResult::Pair && usable;
            }
        }
        if (ready) {
            job.swap = swap;
            job.flags = flags;
            job.hooked = hooked && captureVsync.On();
            job.method = method;
            job.startMs = entry;
            job.intervalMs = pacer.AverageMs();
            if (StartJob(std::move(job))) {
                presentTiming = {}; // these intervals must not be charged to the next frame presented here
                frameGenState.store(MyClientFeatures::FrameGenRunning);
                return S_OK;
            }
        }
    }
    const bool broken = on || (MyClientGame::FrameGenMultiplier(field) >= 2 && enabled.load() && MyClientFrameGen::Failed());
    frameGenState.store(broken ? MyClientFeatures::FrameGenUnavailable : !wanted ? MyClientFeatures::FrameGenOff
                        : paused ? MyClientFeatures::FrameGenPaused : MyClientFeatures::FrameGenRunning);
    if (pacer.AverageMs() > 0) { pacer.Reset(); std::lock_guard guard(renderMutex); MyClientFrameGen::Forget(); }
    // Its shaders compile in a menu, not in the middle of play; not while the game starts either (30 s).
    static const double firstEntry = entry;
    if (wanted && paused && entry - firstEntry > 30000 && !MyClientFrameGen::HasResources()) {
        std::lock_guard guard(renderMutex);
        if (Prepare(swap)) MyClientFrameGen::Ensure(FrameGenGpu(), backWidth, backHeight, backFormat);
    }
    if (wanted) UpdateAddedFps(swap, drawn, entry, playing && !on, captured);
    if (!wanted) TrimDisabledFrameGen(); // presenter was joined above; never trim merely for a pause/menu
    UINT tearing = 0;
    bool copied = false;
    {
        std::lock_guard guard(renderMutex);
        copied = Prepare(swap) && CopyDrawn(swap, drawn);
        if (!copied) copied = CopyDrawnDirect(swap, drawn);
        // Uncapped only while Optimization is ON and the game is in front, whatever the game's V-Sync (PresentPolicy.h).
        // boundTearing already checks the chain capability and excludes exclusive fullscreen.
        // test275: no present ever tears.
    }
    static bool toldCopy = false;
    if (!copied && !toldCopy) {
        toldCopy = true;
        Warn("In-game drawing: the game's picture could not be copied to the screen (one frame shows an old picture).");
    }
    const double copyDone = NowMs();
    if (copied) CaptureIfDue(swap);   // the game frame is in the real back buffer now (PRESENT), nothing of OriginX on it yet
    Render(swap);
    const double hudDone = NowMs();
    const bool uncapped = MyClientPresentation::UncapWanted(MyClientGame::UncapFpsWanted(), GameInFront());
    const auto handed = MyClientPresentation::ToScreen(MyClientPresentation::ProxiedSyncInterval(sync, tearing, uncapped), flags | tearing,
                                                       hooked && (!directUncapped || captureVsync.On()), directUncapped);
    const HRESULT hr = present(handed.sync, handed.flags);
    const double presented = NowMs();
    if (directUncapped) screenGate.Shown(hudDone, presented);
    presentTiming.Frame(entry, waited, copyDone, hudDone, presented, sync, flags, handed, true,
                        MyClientGame::UncapFpsWanted());
    CountPresent();
    return hr;
}

// One game frame's Present: `present(sync, flags)` presents the current back buffer with exactly these. Frame Generation needs the game to draw into proxies (PresentProxied). Without them the extra frames
// could only go out by holding the game's thread between them, which left the game slower than with Frame
// Generation off (138 -> 52 FPS), so it then stays off and the HUD shows it as unavailable.
// Behind another app, or in front with Optimization off while Windows does not hold it: wait so the game keeps to the display's
// rate (PresentPolicy.h BackgroundWaitMs, FrontHold). Game present thread only.
void HoldToScreen() {
    static double last = 0;
    static HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
    static MyClientPresentation::FrontHold frontHold;
    const bool front = GameInFront();
    const double now = NowMs();
    double wait = MyClientPresentation::BackgroundWaitMs(front, now - last, displayHz.load());
    wait += frontHold.WaitMs(front && !MyClientGame::UncapFpsWanted(), now, displayHz.load());   // one of the two is always 0
    if (wait > 0) {
        LARGE_INTEGER due{};
        due.QuadPart = -static_cast<LONGLONG>(wait * 10000.0);   // 100 ns units, relative
        if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(timer, static_cast<DWORD>(wait) + 5);
        else Sleep(static_cast<DWORD>(wait));
    }
    last = NowMs();
}

template <class PresentCall>
HRESULT PresentFrame(IDXGISwapChain* swap, UINT sync, UINT flags, PresentCall present) {
    HoldToScreen();
    ComPtr<ID3D12Resource> drawn;   // the proxy the game drew this frame into, when it draws into proxies
    {
        std::lock_guard guard(proxyMutex);
        Proxy* p = FindProxy(swap);
        if (p && !p->buffers.empty()) {
            const UINT i = p->index < p->buffers.size() ? p->index : 0u;
            drawn = p->buffers[i];
            p->index = (i + 1) % static_cast<UINT>(p->buffers.size());
        }
    }
    if (drawn) return PresentProxied(swap, sync, flags, drawn.Get(), present);
    const double entry = NowMs();
    HRESULT failure = S_OK;
    if (!WaitPresenterIdle(&failure)) return S_OK; // do not retire resources used by a busy presenter
    if (FAILED(failure)) return failure;
    const double waited = NowMs();
    bool paused = false;
    const uint32_t field = MyClientGame::FrameGenField(paused);
    const bool on = MyClientGame::FrameGenMultiplier(field) >= 2 && enabled.load() && !failed;
    frameGenState.store(on ? MyClientFeatures::FrameGenUnavailable : MyClientFeatures::FrameGenOff);
    static bool toldNoProxies = false;
    if (on && !toldNoProxies) {
        toldNoProxies = true;
        Info("Frame Generation unavailable: the game took its back buffers before OriginX's hooks. Resizing the game "
             "window once (or F11 twice) turns it on.");
    }
    if (pacer.AverageMs() > 0) { pacer.Reset(); std::lock_guard guard(renderMutex); MyClientFrameGen::Forget(); }
    if (!on) TrimDisabledFrameGen();
    // Uncapped here too (no proxy/FG path) while Optimization is ON and the game is in front.
    UINT tearing = 0;
    {
        std::lock_guard guard(renderMutex);
        // test275: no present ever tears.
    }
    const double copyDone = NowMs(); // includes setup; this path does not copy a proxy image
    CaptureIfDue(swap);   // the replay export's frame: before OriginX draws anything on it
    Render(swap);
    const double hudDone = NowMs();
    const bool uncapped = MyClientPresentation::UncapWanted(MyClientGame::UncapFpsWanted(), GameInFront());
    const auto handed = MyClientPresentation::ToScreen(MyClientPresentation::NativeSyncInterval(sync, tearing, uncapped), flags | tearing,
                                                       CaptureToolLoaded(entry), false);
    const HRESULT hr = present(handed.sync, handed.flags);
    presentTiming.Frame(entry, waited, copyDone, hudDone, NowMs(), sync, flags, handed, false,
                        MyClientGame::UncapFpsWanted());
    CountPresent();
    return hr;
}

// Debug Menu: the GPU and DirectX version of the game's swap chain, looked up once at its first frame.
std::mutex gpuMutex;
MyClientCompositor::Gpu gpu{};
std::atomic<bool> gpuLooked{false}, gpuKnown{false};
void NoteGpu(IDXGISwapChain* swap) {
    if (!swap || gpuLooked.exchange(true)) return;
    MyClientCompositor::Gpu found{};
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D11Device> device11;
    // The device, not the queue: no log ever had the line below, so a D3D12 swap chain does not hand out its queue (test345).
    if (SUCCEEDED(swap->GetDevice(IID_PPV_ARGS(&device))) && device) {
        found.directX = 12;
        const D3D_FEATURE_LEVEL levels[] = {(D3D_FEATURE_LEVEL)0xc200, (D3D_FEATURE_LEVEL)0xc100, (D3D_FEATURE_LEVEL)0xc000,
                                            (D3D_FEATURE_LEVEL)0xb100, (D3D_FEATURE_LEVEL)0xb000};
        D3D12_FEATURE_DATA_FEATURE_LEVELS supported{};
        supported.NumFeatureLevels = (UINT)(sizeof(levels) / sizeof(levels[0]));
        supported.pFeatureLevelsRequested = levels;
        // An older runtime rejects 12_2 in the list: ask again without it.
        if (FAILED(device->CheckFeatureSupport(D3D12_FEATURE_FEATURE_LEVELS, &supported, sizeof(supported)))) {
            supported.NumFeatureLevels--; supported.pFeatureLevelsRequested = levels + 1;
            if (FAILED(device->CheckFeatureSupport(D3D12_FEATURE_FEATURE_LEVELS, &supported, sizeof(supported))))
                supported.MaxSupportedFeatureLevel = (D3D_FEATURE_LEVEL)0;
        }
        found.featureLevel = (uint32_t)supported.MaxSupportedFeatureLevel;
        const LUID luid = device->GetAdapterLuid();
        auto factoryFn = Proc<CreateFactoryFn>(GetModuleHandleW(L"dxgi.dll"), "CreateDXGIFactory1");
        ComPtr<IDXGIFactory4> factory;
        if (factoryFn && SUCCEEDED(factoryFn(IID_PPV_ARGS(&factory))) && factory)
            factory->EnumAdapterByLuid(luid, IID_PPV_ARGS(&adapter));
    } else if (SUCCEEDED(swap->GetDevice(IID_PPV_ARGS(&device11))) && device11) {
        found.directX = 11;
        found.featureLevel = (uint32_t)device11->GetFeatureLevel();
        ComPtr<IDXGIDevice> dxgi;
        if (SUCCEEDED(device11.As(&dxgi)) && dxgi) dxgi->GetAdapter(&adapter);
    }
    DXGI_ADAPTER_DESC desc{};
    if (!adapter || FAILED(adapter->GetDesc(&desc))) return;
    WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, found.name, sizeof found.name - 1, nullptr, nullptr);
    found.videoMb = (uint32_t)(desc.DedicatedVideoMemory >> 20);
    found.vendor = desc.VendorId;
    gpuId.store((static_cast<uint64_t>(desc.VendorId) << 32) | desc.DeviceId);
    LARGE_INTEGER driver{};
    if (SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &driver))) found.driver = (uint64_t)driver.QuadPart;
    {
        std::lock_guard guard(gpuMutex);
        gpu = found;
    }
    gpuKnown.store(true);
    Info(std::string("Debug Menu: the game draws with ") + found.name + ", DirectX " + std::to_string(found.directX) +
         " (feature level 0x" + [&]() { char hex[16]; std::snprintf(hex, sizeof hex, "%x", found.featureLevel); return std::string(hex); }() +
         ", " + std::to_string(found.videoMb) + " MB).");
}

// r57-test42: FPS limit (Optimization). The game's frame is held before its Present until 1/limit s after the last
// one, so the GPU keeps headroom and a sudden heavy frame does not stall a full queue. 0 = no limit.
void FpsLimitPace() {
    const uint32_t limit = MyClientGame::FpsLimitWanted();
    static double next = 0;
    if (!limit) { next = 0; return; }
    const double interval = 1000.0 / limit, now = NowMs();
    if (next > now && next - now < 1000.0) WaitPrecise(next - now);
    const double after = NowMs();
    next = (next > 0 && after - next < interval) ? next + interval : after + interval;
}
// test327 (temporary, remove after optimization phase 2): the game's frame times and the time the game's thread spends in
// OriginX's Present beyond the real Present, read every 10 s by the bottleneck line (StartBottleneckThread).
MyClientBottleneck::FrameHistogram gameFrames;
std::atomic<uint64_t> originxPresentNs{0};
uint64_t QpcNs() {
    static const uint64_t freq = [] { LARGE_INTEGER f{}; QueryPerformanceFrequency(&f); return static_cast<uint64_t>(f.QuadPart); }();
    LARGE_INTEGER c{};
    QueryPerformanceCounter(&c);
    const uint64_t q = static_cast<uint64_t>(c.QuadPart);
    return q / freq * 1'000'000'000ull + q % freq * 1'000'000'000ull / freq;
}
void StartBottleneckThread();
// test311 (temporary, remove once the capture-tool comparison is done): how smooth the game's own frames were in
// each 10 s, with which capture tools loaded, so OBS only / Discord only / neither can be compared.
void NoteSmoothness() {
    static uint64_t last = 0, windowStart = 0;
    static unsigned frames = 0, hitches = 0;
    static uint64_t longest = 0, sumNs = 0;
    static const uint64_t freq = [] { LARGE_INTEGER f{}; QueryPerformanceFrequency(&f); return static_cast<uint64_t>(f.QuadPart); }();
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    const uint64_t now = static_cast<uint64_t>(counter.QuadPart / freq * 1'000'000'000ull + counter.QuadPart % freq * 1'000'000'000ull / freq);
    if (last) {
        const uint64_t gap = now - last;
        sumNs += gap;
        if (gap > longest) longest = gap;
        if (gap > 40'000'000ull) ++hitches;
        gameFrames.Note(gap);
    }
    static bool bottleneckStarted = false;
    if (!bottleneckStarted) { bottleneckStarted = true; StartBottleneckThread(); }
    last = now;
    ++frames;
    if (!windowStart) windowStart = now;
    if (now - windowStart >= 10'000'000'000ull) {
        const double seconds = (now - windowStart) / 1e9;
        char line[320];
        snprintf(line, sizeof(line), "Smoothness (test311, 10 s): game %.0f FPS, average frame %.2f ms, longest %.1f ms, %u over 40 ms; capture tools: %s",
                 frames / seconds, frames ? sumNs / 1e6 / frames : 0.0, longest / 1e6, hitches, CaptureModules().c_str());
        Info(line);
        windowStart = now; frames = 0; hitches = 0; longest = 0; sumNs = 0;
    }
}
// test327 (temporary, remove after optimization phase 2): every 10 s, on this thread only, what limits the FPS
// (docs/superpowers/specs/2026-12-21-optimization-phase1-measure-design.md): each thread's CPU use, this process's GPU
// 3D-engine use (the counter Task Manager shows), the game's frame times and the per-second costs, in two log lines.
std::string Utf8(const wchar_t* text) {
    if (!text || !*text) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) return {};
    std::string out(static_cast<size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), size, nullptr, nullptr);
    return out;
}
class GpuUse {
public:
    explicit GpuUse(DWORD pid) : pid(pid) {
        module = LoadLibraryW(L"pdh.dll");
        if (!module) { Fail("pdh.dll not loaded", 0); return; }
        open = reinterpret_cast<OpenFn>(GetProcAddress(module, "PdhOpenQueryW"));
        add = reinterpret_cast<AddFn>(GetProcAddress(module, "PdhAddEnglishCounterW"));
        collect = reinterpret_cast<CollectFn>(GetProcAddress(module, "PdhCollectQueryData"));
        array = reinterpret_cast<ArrayFn>(GetProcAddress(module, "PdhGetFormattedCounterArrayW"));
        if (!open || !add || !collect || !array) { Fail("PDH functions missing", 0); return; }
        PDH_STATUS status = open(nullptr, 0, &query);
        if (status != ERROR_SUCCESS) { Fail("PdhOpenQuery", status); return; }
        status = add(query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &counter);
        if (status != ERROR_SUCCESS) { Fail("PdhAddEnglishCounter", status); return; }
        collect(query);   // a rate counter: the first value comes from the next collection
    }
    // This process's 3D-engine use since the last call, 0-100 %; nothing when it cannot be read.
    std::optional<double> Take() {
        if (!counter) return std::nullopt;
        if (collect(query) != ERROR_SUCCESS) return std::nullopt;
        DWORD bytes = 0, count = 0;
        PDH_STATUS status = array(counter, PDH_FMT_DOUBLE, &bytes, &count, nullptr);
        if (status != static_cast<PDH_STATUS>(PDH_MORE_DATA) || !bytes) return std::nullopt;
        std::vector<unsigned char> buffer(bytes);
        auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.data());
        status = array(counter, PDH_FMT_DOUBLE, &bytes, &count, items);
        if (status != ERROR_SUCCESS) return std::nullopt;
        double sum = 0;
        bool any = false;
        for (DWORD i = 0; i < count; i++) {
            if (items[i].FmtValue.CStatus != PDH_CSTATUS_VALID_DATA && items[i].FmtValue.CStatus != PDH_CSTATUS_NEW_DATA) continue;
            if (!MyClientBottleneck::Own3dEngine(Utf8(items[i].szName), pid)) continue;
            sum += items[i].FmtValue.doubleValue;
            any = true;
        }
        if (!any) return std::nullopt;
        return std::clamp(sum, 0.0, 100.0);
    }
private:
    using OpenFn = PDH_STATUS(WINAPI*)(LPCWSTR, DWORD_PTR, PDH_HQUERY*);
    using AddFn = PDH_STATUS(WINAPI*)(PDH_HQUERY, LPCWSTR, DWORD_PTR, PDH_HCOUNTER*);
    using CollectFn = PDH_STATUS(WINAPI*)(PDH_HQUERY);
    using ArrayFn = PDH_STATUS(WINAPI*)(PDH_HCOUNTER, DWORD, LPDWORD, LPDWORD, PPDH_FMT_COUNTERVALUE_ITEM_W);
    void Fail(const char* what, PDH_STATUS status) {
        char line[160];
        std::snprintf(line, sizeof line, "Bottleneck (test327): GPU use cannot be read (%s, 0x%08X); the line says gpu unknown.",
                      what, static_cast<unsigned>(status));
        Warn(line);
        counter = nullptr;
    }
    DWORD pid;
    HMODULE module = nullptr;
    OpenFn open = nullptr;
    AddFn add = nullptr;
    CollectFn collect = nullptr;
    ArrayFn array = nullptr;
    PDH_HQUERY query = nullptr;
    PDH_HCOUNTER counter = nullptr;
};
uint64_t FileTime100ns(const FILETIME& t) { return (static_cast<uint64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime; }
void StartBottleneckThread() {
    try { std::thread([] {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        using SetDescFn = HRESULT(WINAPI*)(HANDLE, PCWSTR);
        using GetDescFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
        const HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
        const auto setDesc = kernel ? reinterpret_cast<SetDescFn>(GetProcAddress(kernel, "SetThreadDescription")) : nullptr;
        const auto getDesc = kernel ? reinterpret_cast<GetDescFn>(GetProcAddress(kernel, "GetThreadDescription")) : nullptr;
        if (setDesc) setDesc(GetCurrentThread(), L"OriginX bottleneck");
        const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
        static const double qpcToMs = [] { LARGE_INTEGER f{}; QueryPerformanceFrequency(&f); return 1000.0 / static_cast<double>(f.QuadPart); }();
        GpuUse gpu(pid);
        std::map<DWORD, HANDLE> handles;
        std::map<uint32_t, uint64_t> before;
        uint64_t last = QpcNs();
        for (const auto site : {MyClientProfile::GameFrame, MyClientProfile::UiRender, MyClientProfile::LevelTick, MyClientProfile::Tick})
            MyClientProfile::counters[site].windowTicks.exchange(0, std::memory_order_relaxed);
        originxPresentNs.exchange(0, std::memory_order_relaxed);
        (void)gameFrames.Take();
        (void)MyClientBottleneck::tickParts.Take();
        for (;;) {
            Sleep(10000);
            const uint64_t now = QpcNs();
            const double seconds = (now - last) / 1e9;
            last = now;
            try {
                std::vector<MyClientBottleneck::ThreadTime> times;
                std::map<DWORD, bool> seen;
                const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
                if (snap != INVALID_HANDLE_VALUE) {
                    THREADENTRY32 entry{};
                    entry.dwSize = sizeof entry;
                    for (BOOL ok = Thread32First(snap, &entry); ok; ok = Thread32Next(snap, &entry)) {
                        if (entry.th32OwnerProcessID != pid || entry.th32ThreadID == self) continue;
                        const DWORD id = entry.th32ThreadID;
                        HANDLE& handle = handles[id];
                        DWORD exitCode = 0;
                        if (handle && (!GetExitCodeThread(handle, &exitCode) || exitCode != STILL_ACTIVE)) {   // id reused
                            CloseHandle(handle);
                            handle = nullptr;
                            before.erase(id);
                        }
                        if (!handle) handle = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, id);
                        if (!handle) { handles.erase(id); continue; }
                        seen[id] = true;
                        FILETIME created{}, exited{}, kernelTime{}, userTime{};
                        if (!GetThreadTimes(handle, &created, &exited, &kernelTime, &userTime)) continue;
                        MyClientBottleneck::ThreadTime t;
                        t.id = id;
                        t.cpu100ns = FileTime100ns(kernelTime) + FileTime100ns(userTime);
                        PWSTR name = nullptr;
                        if (getDesc && SUCCEEDED(getDesc(handle, &name)) && name) { t.name = Utf8(name); LocalFree(name); }
                        times.push_back(std::move(t));
                    }
                    CloseHandle(snap);
                }
                for (auto it = handles.begin(); it != handles.end();) {
                    if (seen.count(it->first)) { ++it; continue; }
                    CloseHandle(it->second);
                    before.erase(it->first);
                    it = handles.erase(it);
                }
                auto threads = MyClientBottleneck::Pick(MyClientBottleneck::Deltas(before, times, seconds,
                    MyClientBottleneck::frameThread.load(std::memory_order_relaxed), MyClientBottleneck::tickThread.load(std::memory_order_relaxed)));
                before.clear();
                for (const auto& t : times) before[t.id] = t.cpu100ns;
                const auto gpuPercent = gpu.Take();
                const auto perSecondMs = [&](MyClientProfile::Site site) {
                    return MyClientProfile::counters[site].windowTicks.exchange(0, std::memory_order_relaxed) * qpcToMs / seconds;
                };
                MyClientBottleneck::PerSecond per;
                per.gameFrame = perSecondMs(MyClientProfile::GameFrame);
                per.ui = perSecondMs(MyClientProfile::UiRender);
                per.levelTick = perSecondMs(MyClientProfile::LevelTick);
                per.originxTick = perSecondMs(MyClientProfile::Tick);
                per.originxPresent = originxPresentNs.exchange(0, std::memory_order_relaxed) / 1e6 / seconds;
                const auto frames = MyClientBottleneck::Summarize(gameFrames.Take());
                if (!enabled.load()) continue;
                Info(MyClientBottleneck::FormatBottleneck(MyClientBottleneck::Verdict(gpuPercent, threads), frames, gpuPercent, threads, per));
                const auto tick = MyClientBottleneck::tickParts.Take();
                if (tick.calls) Info(MyClientBottleneck::FormatTickParts(tick, seconds));
                // test366: what the game's thread does in a frame, in a crowded place and once in a light one.
                static MyClientFrameParts::Plan plan;
                const double frameMs = frames.averageFps > 0 ? per.gameFrame / frames.averageFps : 0;
                const auto take = plan.Next(tick.calls && GameInFront(), frameMs, GetTickCount64());
                if (take != MyClientFrameParts::Take::None)
                    MyClientFrameParts::Look(take, frameMs, MyClientBottleneck::frameThread.load(std::memory_order_relaxed),
                                             MyClientBottleneck::frameFunction.load(std::memory_order_relaxed), [](const std::string& line) { Info(line); });
            } catch (...) {}
        }
    }).detach(); } catch (...) {}   // no thread: no bottleneck line, the game goes on
}
// test256: the game's own Present (not a nested or test one). Whatever path it takes, it lets the game start its next
// frame afterwards (RelayGameLatency), also once OriginX's drawing has stopped: the game waits on OriginX's object.
void GamePresentDone(IDXGISwapChain* swap) {
    RelayGameLatency(swap, directUncapped || frameGenUncapped);
    if (GamePresentationChain(swap)) { NoteGameExit(); NoteSmoothness(); }
}
HRESULT STDMETHODCALLTYPE PresentDetour(IDXGISwapChain* swap, UINT sync, UINT flags) {
    HRESULT hr;
    const bool outer = presentDepth == 0 && !readingPresentedBuffer && !(flags & DXGI_PRESENT_TEST);
    if (presentDepth++ == 0 && !readingPresentedBuffer && !(flags & DXGI_PRESENT_TEST) && GamePresentationChain(swap)) {
        NoteGameEntry();
        NoteGpu(swap);
        FpsLimitPace();
        uint64_t realNs = 0;
        const uint64_t entered = QpcNs();
        hr = PresentFrame(swap, sync, flags, [&](UINT interval, UINT handed) {
            NativePresentScope native;
            const uint64_t at = QpcNs();
            const HRESULT result = CallPresent(swap, interval, handed);
            realNs += QpcNs() - at;
            return result;
        });
        if (const uint64_t spent = QpcNs() - entered; spent > realNs) originxPresentNs.fetch_add(spent - realNs, std::memory_order_relaxed);
    } else {
        hr = CallPresent(swap, sync, flags);
    }
    if (outer) GamePresentDone(swap);
    presentDepth--;
    return hr;
}
HRESULT STDMETHODCALLTYPE Present1Detour(IDXGISwapChain1* swap, UINT sync, UINT flags, const DXGI_PRESENT_PARAMETERS* params) {
    HRESULT hr;
    const bool outer = presentDepth == 0 && !readingPresentedBuffer && !(flags & DXGI_PRESENT_TEST);
    if (presentDepth++ == 0 && !readingPresentedBuffer && !(flags & DXGI_PRESENT_TEST) && GamePresentationChain(swap)) {
        NoteGameEntry();
        NoteGpu(swap);
        FpsLimitPace();
        uint64_t realNs = 0;
        const uint64_t entered = QpcNs();
        hr = PresentFrame(swap, sync, flags, [&](UINT interval, UINT handed) {
            NativePresentScope native;
            const uint64_t at = QpcNs();
            const HRESULT result = CallPresent1(swap, interval, handed, params);
            realNs += QpcNs() - at;
            return result;
        });
        if (const uint64_t spent = QpcNs() - entered; spent > realNs) originxPresentNs.fetch_add(spent - realNs, std::memory_order_relaxed);
    } else {
        hr = CallPresent1(swap, sync, flags, params);
    }
    if (outer) GamePresentDone(swap);
    presentDepth--;
    return hr;
}
// Our copies of `swap`'s back buffers, made the first time the game asks for one after the swap chain was made or
// resized; null (the game gets the real buffer) when they cannot be made.
ComPtr<ID3D12Resource> MakeProxies(IDXGISwapChain* swap, UINT index) {
    // The queue that copies the proxies to the screen must be known, or the game's picture would never get there.
    if (!swap || !enabled.load() || failed || !gameQueue.load()) return nullptr;
    DXGI_SWAP_CHAIN_DESC desc{};
    if (FAILED(swap->GetDesc(&desc)) || desc.BufferCount == 0 || desc.BufferCount > 16 || index >= desc.BufferCount) return nullptr;
    ComPtr<ID3D12Resource> real;
    if (FAILED(RealBuffer(swap, 0, real)) || !real) return nullptr;   // not a D3D12 swap chain
    const D3D12_RESOURCE_DESC rd = real->GetDesc();
    ComPtr<ID3D12Device> dev;
    if (FAILED(real->GetDevice(IID_PPV_ARGS(&dev))) || !dev) return nullptr;
    real.Reset();
    Proxy made;
    made.swap = swap;
    const auto heap = HeapOf(D3D12_HEAP_TYPE_DEFAULT);
    for (UINT i = 0; i < desc.BufferCount; i++) {
        ComPtr<ID3D12Resource> buffer;
        const HRESULT hr = dev->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_PRESENT, nullptr,
                                                        IID_PPV_ARGS(&buffer));
        if (FAILED(hr) || !buffer) {
            char code[16];
            std::snprintf(code, sizeof code, "0x%08X", static_cast<uint32_t>(hr));
            Warn(std::string("In-game drawing: copies of the back buffers could not be made (") + code + "); the game keeps the real ones.");
            return nullptr;
        }
        made.buffers.push_back(buffer);
    }
    ComPtr<ID3D12Resource> out = made.buffers[index];
    {
        std::lock_guard guard(proxyMutex);
        if (Proxy* p = FindProxy(swap)) return index < p->buffers.size() ? p->buffers[index] : nullptr;   // made meanwhile
        if (proxies.size() >= 4) proxies.erase(proxies.begin());   // swap chains the game has dropped
        proxies.push_back(std::move(made));
    }
    Info("In-game drawing: the game draws into OriginX's copies of its " + std::to_string(desc.BufferCount) + " back buffers (" +
         std::to_string(rd.Width) + "x" + std::to_string(rd.Height) + "), so Frame Generation does not hold the game.");
    RECT client{};
    const bool haveClient = desc.OutputWindow && GetClientRect(desc.OutputWindow, &client);
    Info("Swap chain: " + std::to_string(rd.Width) + "x" + std::to_string(rd.Height) + " format " +
         std::to_string(static_cast<int>(rd.Format)) + " buffers " + std::to_string(desc.BufferCount) + ", window client " +
         (haveClient ? std::to_string(client.right - client.left) + "x" + std::to_string(client.bottom - client.top) : std::string("unknown")) +
         ", windowed=" + (desc.Windowed ? "yes" : "no") + ".");
    return out;
}
HRESULT STDMETHODCALLTYPE GetBufferDetour(IDXGISwapChain* swap, UINT index, REFIID riid, void** out) {
    void* caller = _ReturnAddress();
    if (!MyClientPresentation::HandOutProxy(FromGame(caller), FromOriginX(caller))) return getBufferOrig(swap, index, riid, out);
    if (readingPresentedBuffer || !out || !GamePresentationChain(swap)) return getBufferOrig(swap, index, riid, out);
    ComPtr<ID3D12Resource> proxy, first;
    size_t count = 0;
    bool known = false;
    {
        std::lock_guard guard(proxyMutex);
        if (Proxy* p = FindProxy(swap); p && !p->buffers.empty()) {
            known = true;
            count = p->buffers.size();
            first = p->buffers[0];
            if (index < count) proxy = p->buffers[index];
        }
    }
    if (known && first) {
        // A swap chain made again at the same address (or resized past our hook): its old proxies no longer fit.
        DXGI_SWAP_CHAIN_DESC d{};
        const auto rd = first->GetDesc();
        if (SUCCEEDED(swap->GetDesc(&d)) && (d.BufferCount != count || d.BufferDesc.Width != rd.Width || d.BufferDesc.Height != rd.Height)) {
            ForgetProxies(swap);
            known = false;
            proxy.Reset();
        }
    }
    if (!known && proxyHooks) {
        proxy = MakeProxies(swap, index);
        if (!proxy) {
            // Swap chain line: a chain the game draws into directly (once per chain).
            static IDXGISwapChain* said = nullptr;
            DXGI_SWAP_CHAIN_DESC d{};
            if (said != swap && SUCCEEDED(swap->GetDesc(&d))) {
                said = swap;
                Info("Swap chain: " + std::to_string(d.BufferDesc.Width) + "x" + std::to_string(d.BufferDesc.Height) +
                     " format " + std::to_string(static_cast<int>(d.BufferDesc.Format)) + " buffers " + std::to_string(d.BufferCount) +
                     " has no proxies (the game draws into the real back buffers).");
            }
        }
    }
    if (proxy) {
        *out = nullptr;
        if (SUCCEEDED(proxy->QueryInterface(riid, out)) && *out) return S_OK;
    }
    return getBufferOrig(swap, index, riid, out);
}
UINT STDMETHODCALLTYPE IndexDetour(IDXGISwapChain3* swap) {
    if (readingPresentedBuffer || !GamePresentationChain(swap)) return indexOrig(swap);
    {
        std::lock_guard guard(proxyMutex);
        if (Proxy* p = FindProxy(swap)) return p->index;
    }
    return indexOrig(swap);
}
// A swap chain made with ALLOW_TEARING must keep it in every ResizeBuffers; the game asks with its own flags.
UINT KeepTearing(IDXGISwapChain* swap, UINT flags) {
    if (!swap) return flags;
    ComPtr<IDXGISwapChain1> swap1;
    DXGI_SWAP_CHAIN_DESC1 desc{};
    if (SUCCEEDED(swap->QueryInterface(IID_PPV_ARGS(&swap1))) && swap1 && SUCCEEDED(swap1->GetDesc1(&desc)) &&
        (desc.Flags & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING))
        flags |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
    return flags;
}
// The game asks for its buffers again after a resize: new proxies are made then, at the new size.
void PrepareResize(IDXGISwapChain* swap, const char* operation) {
    ResizeWait resize(swap, operation);
    // Never hold renderMutex while waiting for the presenter: it needs that lock
    // to finish its job. Removal can also break a presenter stuck in native Present.
    if (!resize.UntilReady("WaitPresenterIdle", 1000, [] { return WaitPresenterIdle(); })) return;
    std::lock_guard guard(renderMutex);
    if (!ReleaseTargets(&resize)) return; // device removed: retain state, let native resize report it
    ForgetProxies(swap);                 // our back-buffer references would make the resize fail
}
thread_local bool insideResize = false;
struct ResizeScope {
    ResizeScope() { insideResize = true; }
    ~ResizeScope() { insideResize = false; }
};
std::string Hex(HRESULT hr);
// Swap chain line: what the game asked for and what the swap chain is after it (B1 needs both).
void LogResize(IDXGISwapChain* swap, const char* method, UINT w, UINT h, DXGI_FORMAT format, UINT count, HRESULT hr) noexcept {
    try {
        DXGI_SWAP_CHAIN_DESC d{};
        RECT client{};
        const bool desc = SUCCEEDED(swap->GetDesc(&d));
        const bool haveClient = desc && d.OutputWindow && GetClientRect(d.OutputWindow, &client);
        Info(std::string("Swap chain: ") + method + " asked " + std::to_string(w) + "x" + std::to_string(h) +
             " (0 = the window's size) format " + std::to_string(static_cast<int>(format)) + " buffers " + std::to_string(count) +
             " -> " + Hex(hr) + ", now " + (desc ? std::to_string(d.BufferDesc.Width) + "x" + std::to_string(d.BufferDesc.Height) +
             " buffers " + std::to_string(d.BufferCount) : std::string("unknown")) + ", window client " +
             (haveClient ? std::to_string(client.right - client.left) + "x" + std::to_string(client.bottom - client.top) : std::string("unknown")) +
             ", proxies " + (proxyHooks ? "come with the next GetBuffer" : "off") + ".");
    } catch (...) {}
}
HRESULT STDMETHODCALLTYPE ResizeDetour(IDXGISwapChain* swap, UINT count, UINT w, UINT h, DXGI_FORMAT format, UINT flags) {
    if (insideResize || !GamePresentationChain(swap)) return CallResize(swap, count, w, h, format, flags);
    ResizeScope resize;
    PrepareResize(swap, "ResizeBuffers");
    const HRESULT hr = CallResize(swap, count, w, h, format, KeepTearing(swap, flags));
    LogResize(swap, "ResizeBuffers", w, h, format, count, hr);
    return hr;
}
HRESULT STDMETHODCALLTYPE Resize1Detour(IDXGISwapChain3* swap, UINT count, UINT w, UINT h, DXGI_FORMAT format, UINT flags,
                                        const UINT* mask, IUnknown* const* queues) {
    if (insideResize || !GamePresentationChain(swap)) return CallResize1(swap, count, w, h, format, flags, mask, queues);
    ResizeScope resize;
    PrepareResize(swap, "ResizeBuffers1");
    const HRESULT hr = CallResize1(swap, count, w, h, format, KeepTearing(swap, flags), mask, queues);
    LogResize(swap, "ResizeBuffers1", w, h, format, count, hr);
    return hr;
}

// A D3D12 swap chain is made on the queue that presents it, the game's direct queue: known before its first
// ExecuteCommandLists, so its first back buffers can already be proxies.
void NoteQueue(IUnknown* maybeQueue) {
    if (!maybeQueue || gameQueue.load()) return;
    ComPtr<ID3D12CommandQueue> queue;
    if (FAILED(maybeQueue->QueryInterface(IID_PPV_ARGS(&queue))) || !queue || queue->GetDesc().Type != D3D12_COMMAND_LIST_TYPE_DIRECT) return;
    ID3D12CommandQueue* expected = nullptr;
    ID3D12CommandQueue* raw = queue.Detach();
    if (!gameQueue.compare_exchange_strong(expected, raw)) raw->Release();
}
void HookFromGameChain(IUnknown* chain, IUnknown* device);
thread_local bool probing = false;   // this thread is making the throw-away swap chain of FindTargets

// The game's chain is made exactly as the game asks and hooked.
template <class Out>
HRESULT HookMade(IUnknown* device, Out** out, HRESULT hr) {
    if (SUCCEEDED(hr) && out && *out) HookFromGameChain(*out, device);
    return hr;
}

HRESULT STDMETHODCALLTYPE CreateChainDetour(IDXGIFactory* factory, IUnknown* device, DXGI_SWAP_CHAIN_DESC* desc, IDXGISwapChain** out) {
    if (probing) return createChainOrig(factory, device, desc, out);
    NoteQueue(device);
    return HookMade(device, out, createChainOrig(factory, device, desc, out));
}
HRESULT STDMETHODCALLTYPE CreateHwndDetour(IDXGIFactory2* factory, IUnknown* device, HWND window, const DXGI_SWAP_CHAIN_DESC1* desc,
                                           const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen, IDXGIOutput* output, IDXGISwapChain1** out) {
    if (probing) return createHwndOrig(factory, device, window, desc, fullscreen, output, out);
    NoteQueue(device);
    return HookMade(device, out, createHwndOrig(factory, device, window, desc, fullscreen, output, out));
}
HRESULT STDMETHODCALLTYPE CreateCoreDetour(IDXGIFactory2* factory, IUnknown* device, IUnknown* window, const DXGI_SWAP_CHAIN_DESC1* desc,
                                           IDXGIOutput* output, IDXGISwapChain1** out) {
    if (probing) return createCoreOrig(factory, device, window, desc, output, out);
    NoteQueue(device);
    return HookMade(device, out, createCoreOrig(factory, device, window, desc, output, out));
}
HRESULT STDMETHODCALLTYPE CreateCompDetour(IDXGIFactory2* factory, IUnknown* device, const DXGI_SWAP_CHAIN_DESC1* desc,
                                           IDXGIOutput* output, IDXGISwapChain1** out) {
    if (probing) return createCompOrig(factory, device, desc, output, out);
    NoteQueue(device);
    return HookMade(device, out, createCompOrig(factory, device, desc, output, out));
}
// test352: two steps are not OriginX's own calls. dxgi.dll puts a Wait into the game's queue for a picture Windows still holds;
// d3d11on12.dll signals once OBS's or Discord's copy is in (only they use it in the game).
HRESULT STDMETHODCALLTYPE SignalDetour(ID3D12CommandQueue* queue, ID3D12Fence* fence, UINT64 value) {
    const HRESULT hr = signalOrig(queue, fence, value);
    if (queue == gameQueue.load() && on12Module.Has(_ReturnAddress())) MarkStep(MyClientQueueSteps::Step::Capture);
    return hr;
}
HRESULT STDMETHODCALLTYPE WaitDetour(ID3D12CommandQueue* queue, ID3D12Fence* fence, UINT64 value) {
    const HRESULT hr = waitOrig(queue, fence, value);
    if (queue == gameQueue.load()) {
        if (dxgiModule.Has(_ReturnAddress())) {
            MarkStep(MyClientQueueSteps::Step::Return);
            NotePictureWait(fence, value);
        } else if (on12Module.Has(_ReturnAddress())) MarkStep(MyClientQueueSteps::Step::Capture);
    }
    return hr;
}
void STDMETHODCALLTYPE ExecuteDetour(ID3D12CommandQueue* queue, UINT count, ID3D12CommandList* const* lists) {
    if (!gameQueue.load() && queue->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT) {
        ID3D12CommandQueue* expected = nullptr;
        queue->AddRef();
        if (!gameQueue.compare_exchange_strong(expected, queue)) queue->Release();
    }
    executeOrig(queue, count, lists);
}

LRESULT CALLBACK DummyProc(HWND w, UINT m, WPARAM a, LPARAM b) { return DefWindowProcW(w, m, a, b); }

std::string Hex(HRESULT hr) {
    char code[16];
    std::snprintf(code, sizeof code, "0x%08X", static_cast<uint32_t>(hr));
    return code;
}

bool TearingOf(IDXGIFactory2* factory) {
    ComPtr<IDXGIFactory5> factory5;
    BOOL allow = FALSE;
    return factory && SUCCEEDED(factory->QueryInterface(IID_PPV_ARGS(&factory5))) && factory5 &&
           SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allow, sizeof allow)) && allow;
}

// The swap chain creation functions, shared by every DXGI factory of the process.
void FactoryTargetsOf(IDXGIFactory2* factory) {
    if (!factory) return;
    tearingSupported = TearingOf(factory);
    void** factoryTable = *reinterpret_cast<void***>(factory);
    createChainTarget = factoryTable[10];   // IDXGIFactory::CreateSwapChain
    createHwndTarget = factoryTable[15];    // IDXGIFactory2::CreateSwapChainForHwnd
    createCoreTarget = factoryTable[16];    // IDXGIFactory2::CreateSwapChainForCoreWindow
    createCompTarget = factoryTable[24];    // IDXGIFactory2::CreateSwapChainForComposition
}

bool HookCreation(IUnknown* made, const char* from);

// A factory of our own: needs dxgi.dll only, no device. At mod load even this can fail (LeviLamina loads mods
// where DXGI refuses to make one), then the factory creation exports are hooked instead (HookFactoryExports).
bool FindFactoryTargets(std::string& why) {
    HMODULE dxgi = LoadLibraryW(L"dxgi.dll");
    auto factoryFn = Proc<CreateFactoryFn>(dxgi, "CreateDXGIFactory1");
    if (!factoryFn) { why = "dxgi.dll not available"; return false; }
    ComPtr<IDXGIFactory2> factory;
    if (const HRESULT hr = factoryFn(IID_PPV_ARGS(&factory)); FAILED(hr) || !factory) {
        why = "CreateDXGIFactory1 failed (" + Hex(hr) + ")";
        return false;
    }
    if (!HookCreation(factory.Get(), "a DXGI factory of OriginX's")) { why = "the creation functions could not be hooked"; return false; }
    return true;
}

// The functions every swap chain and direct queue of the process share, from one of each.
void ChainTargetsOf(IDXGISwapChain3* swap, ID3D12CommandQueue* queue) {
    if (!swap || !queue) return;
    void** swapTable = *reinterpret_cast<void***>(swap);
    presentationTable = swapTable;
    presentTarget = swapTable[8];     // IDXGISwapChain::Present
    getBufferTarget = swapTable[9];   // IDXGISwapChain::GetBuffer
    indexTarget = swapTable[36];      // IDXGISwapChain3::GetCurrentBackBufferIndex
    latencyTarget = swapTable[33];    // IDXGISwapChain2::GetFrameLatencyWaitableObject
    resizeTarget = swapTable[13];     // IDXGISwapChain::ResizeBuffers
    present1Target = swapTable[22];   // IDXGISwapChain1::Present1
    resize1Target = swapTable[39];    // IDXGISwapChain3::ResizeBuffers1
    void** queueTable = *reinterpret_cast<void***>(queue);
    executeTarget = queueTable[10];   // ID3D12CommandQueue::ExecuteCommandLists
    signalTarget = queueTable[14];    // ID3D12CommandQueue::Signal (test352, diagnostics)
    waitTarget = queueTable[15];      // ID3D12CommandQueue::Wait (test352, diagnostics)
}

// The same addresses from a throw-away device and swap chain, for a game that made its swap chain before the
// creation hooks went in.
bool FindTargets(std::string& why) {
    HMODULE d3d12 = LoadLibraryW(L"d3d12.dll"), dxgi = LoadLibraryW(L"dxgi.dll");
    auto create = Proc<CreateDeviceFn>(d3d12, "D3D12CreateDevice");
    auto factoryFn = Proc<CreateFactoryFn>(dxgi, "CreateDXGIFactory1");
    if (!create || !factoryFn) { why = "d3d12.dll / dxgi.dll not available"; return false; }
    ComPtr<ID3D12Device> dummyDevice;
    if (const HRESULT hr = create(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dummyDevice)); FAILED(hr)) {
        why = "D3D12CreateDevice failed (" + Hex(hr) + ")";
        MyClientGraphicsReport::Report([](const std::string& line) { Warn(line); });
        return false;
    }
    D3D12_COMMAND_QUEUE_DESC qd{};
    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> dummyQueue;
    if (FAILED(dummyDevice->CreateCommandQueue(&qd, IID_PPV_ARGS(&dummyQueue)))) { why = "CreateCommandQueue failed"; return false; }
    ComPtr<IDXGIFactory2> factory;
    if (const HRESULT hr = factoryFn(IID_PPV_ARGS(&factory)); FAILED(hr) || !factory) {
        why = "CreateDXGIFactory1 failed (" + Hex(hr) + ")";
        return false;
    }
    tearingSupported = TearingOf(factory.Get());   // FindFactoryTargets may never have run
    WNDCLASSW wc{};
    wc.lpfnWndProc = DummyProc; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"MyClientCompositorProbe";
    RegisterClassW(&wc);
    HWND window = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPED, 0, 0, 64, 64, nullptr, nullptr, wc.hInstance, nullptr);
    if (!window) { why = "probe window"; return false; }
    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width = 64; sd.Height = 64; sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2; sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    ComPtr<IDXGISwapChain1> swap;
    probing = true;   // the creation hooks must not take this swap chain (or its queue) for the game's
    const HRESULT hr = factory->CreateSwapChainForHwnd(dummyQueue.Get(), window, &sd, nullptr, nullptr, &swap);
    probing = false;
    ComPtr<IDXGISwapChain3> swap3;
    if (SUCCEEDED(hr) && SUCCEEDED(swap.As(&swap3)) && swap3) ChainTargetsOf(swap3.Get(), dummyQueue.Get());
    swap3.Reset();
    swap.Reset();
    DestroyWindow(window);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    if (FAILED(hr)) { why = "CreateSwapChainForHwnd failed"; return false; }
    if (!presentTarget) { why = "the probe swap chain has no IDXGISwapChain3"; return false; }
    return true;
}

template <class Fn>
bool Hook(void* target, Fn detour, Fn& original) {
    return target && host.hook && host.hook(target, reinterpret_cast<void*>(detour), reinterpret_cast<void**>(&original)) == 0;
}

std::recursive_mutex startMutex;   // Start (game threads at load and enable) and the creation hooks (the game's render thread)
bool started = false;              // shared memory opened and the creation functions hooked (or tried)
bool chainHooks = false;           // the swap chain creation functions are hooked
bool hooking = false;              // the swap chain hooks went in (some may have failed): never hook twice
std::atomic<bool> creationTried{false};   // HookCreation ran (hooked or failed): the first factory is enough
bool exportHooks = false;          // the DXGI factory creation exports are hooked (no factory could be made at load)

// The creation functions of `made` (any DXGI factory) are hooked: ALLOW_TEARING is added to every swap chain made
// from now on, and the game's first one brings the other hooks in.
bool HookCreation(IUnknown* made, const char* from) {
    if (!made) return false;
    std::lock_guard guard(startMutex);
    if (creationTried.load()) return chainHooks;
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(made->QueryInterface(IID_PPV_ARGS(&factory))) || !factory) return false;   // an old factory: wait for the next
    creationTried.store(true);
    FactoryTargetsOf(factory.Get());
    const bool a = Hook(createChainTarget, &CreateChainDetour, createChainOrig);
    const bool b = Hook(createHwndTarget, &CreateHwndDetour, createHwndOrig);
    const bool c = Hook(createCoreTarget, &CreateCoreDetour, createCoreOrig);
    const bool d = Hook(createCompTarget, &CreateCompDetour, createCompOrig);
    chainHooks = a || b || c || d;
    if (!chainHooks) Warn(std::string("In-game drawing: swap chain creation could not be hooked (from ") + from + ").");
    else if (enabled.load() || hooking) Info(std::string("In-game drawing: swap chain creation hooked from ") + from + " (after the game's swap chain).");
    else Info(std::string("In-game drawing: swap chain creation hooked from ") + from + "; waiting for the game to make its swap chain.");
    return chainHooks;
}

using CreateFactory2Fn = HRESULT(WINAPI*)(UINT, REFIID, void**);
CreateFactoryFn factory0Orig = nullptr, factory1Orig = nullptr;
CreateFactory2Fn factory2Orig = nullptr;
HRESULT WINAPI Factory0Detour(REFIID riid, void** out) {
    const HRESULT hr = factory0Orig(riid, out);
    if (SUCCEEDED(hr) && out && *out && !creationTried.load()) HookCreation(static_cast<IUnknown*>(*out), "the first DXGI factory made");
    return hr;
}
HRESULT WINAPI Factory1Detour(REFIID riid, void** out) {
    const HRESULT hr = factory1Orig(riid, out);
    if (SUCCEEDED(hr) && out && *out && !creationTried.load()) HookCreation(static_cast<IUnknown*>(*out), "the first DXGI factory made");
    return hr;
}
HRESULT WINAPI Factory2Detour(UINT flags, REFIID riid, void** out) {
    const HRESULT hr = factory2Orig(flags, riid, out);
    if (SUCCEEDED(hr) && out && *out && !creationTried.load()) HookCreation(static_cast<IUnknown*>(*out), "the first DXGI factory made");
    return hr;
}

// No factory can be made at load: the game's own first factory (it needs one for its swap chain) brings the
// creation hooks in. Only the export addresses are taken here, nothing in DXGI is called.
bool HookFactoryExports() {
    HMODULE dxgi = LoadLibraryW(L"dxgi.dll");
    if (!dxgi) return false;
    const bool a = Hook(reinterpret_cast<void*>(GetProcAddress(dxgi, "CreateDXGIFactory")), &Factory0Detour, factory0Orig);
    const bool b = Hook(reinterpret_cast<void*>(GetProcAddress(dxgi, "CreateDXGIFactory1")), &Factory1Detour, factory1Orig);
    const bool c = Hook(reinterpret_cast<void*>(GetProcAddress(dxgi, "CreateDXGIFactory2")), &Factory2Detour, factory2Orig);
    return a || b || c;
}

// In case the game made its factory before the mod loaded: a factory of our own as soon as DXGI makes one
// (the load call returns first), until the creation is hooked or the mod is enabled.
void RetryFactoryAfterLoad() {
    std::thread([] {
        const ULONGLONG begin = GetTickCount64();
        std::string why;
        for (int i = 0; i < 4000 && !creationTried.load() && !enabled.load(); ++i) {
            if (FindFactoryTargets(why)) {
                Info("In-game drawing: a DXGI factory could be made " + std::to_string(GetTickCount64() - begin) + " ms after load.");
                return;
            }
            Sleep(5);
        }
        if (!creationTried.load() && !enabled.load()) Warn("In-game drawing: still no DXGI factory 20 s after load (" + why + ").");
    }).detach();
}

// Shared COM table for the swap-chain class discovered at startup. Its image is
// pinned so the maintenance tick can inspect it after the probe chain is released.
struct PresentationSlot { unsigned index; const char* name; void* detour; };
const PresentationSlot presentationSlots[] = {
    {8, "Present", reinterpret_cast<void*>(&PresentDetour)},
    {22, "Present1", reinterpret_cast<void*>(&Present1Detour)},
    {13, "ResizeBuffers", reinterpret_cast<void*>(&ResizeDetour)},
    {39, "ResizeBuffers1", reinterpret_cast<void*>(&Resize1Detour)}
};

void* ReadSlot(const PresentationSlot& slot) {
    void* value = nullptr;
    SIZE_T read = 0;
    return ReadProcessMemory(GetCurrentProcess(), &presentationTable[slot.index], &value, sizeof(value), &read) &&
           read == sizeof(value) ? value : nullptr;
}

bool ReplaceSlot(const PresentationSlot& slot, void* expected, void* replacement) {
    auto* address = &presentationTable[slot.index];
    DWORD protection = 0;
    if (!expected || !VirtualProtect(address, sizeof(*address), PAGE_READWRITE, &protection)) return false;
    const bool replaced = InterlockedCompareExchangePointer(address, replacement, expected) == expected;
    DWORD ignored = 0;
    VirtualProtect(address, sizeof(*address), protection, &ignored);
    return replaced;
}

std::string ModuleLocation(const void* address) {
    MEMORY_BASIC_INFORMATION memory{};
    if (!address || !VirtualQuery(address, &memory, sizeof(memory)) || memory.Type != MEM_IMAGE) return "unknown";
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(static_cast<HMODULE>(memory.AllocationBase), path, MAX_PATH);
    if (!length || length >= MAX_PATH) return "unknown";
    const wchar_t* name = wcsrchr(path, L'\\');
    char module[MAX_PATH]{};
    if (!WideCharToMultiByte(CP_UTF8, 0, name ? name + 1 : path, -1, module, MAX_PATH, nullptr, nullptr)) return "unknown";
    char rva[32]{};
    std::snprintf(rva, sizeof rva, "+0x%llX", static_cast<unsigned long long>(
        reinterpret_cast<uintptr_t>(address) - reinterpret_cast<uintptr_t>(memory.AllocationBase)));
    return std::string(module) + rva;
}

const void* EntryJump(const void* entry) {
    uint8_t bytes[16]{};
    SIZE_T read = 0;
    if (!entry || !ReadProcessMemory(GetCurrentProcess(), entry, bytes, sizeof bytes, &read) || read != sizeof bytes) return nullptr;
    const auto pc = reinterpret_cast<uintptr_t>(entry);
    int32_t rel = 0;
    if (bytes[0] == 0xE9) {
        std::memcpy(&rel, bytes + 1, sizeof rel);
        return reinterpret_cast<const void*>(pc + 5 + rel);
    }
    if (bytes[0] == 0xEB) return reinterpret_cast<const void*>(pc + 2 + static_cast<int8_t>(bytes[1]));
    if (bytes[0] == 0xFF && bytes[1] == 0x25) {
        std::memcpy(&rel, bytes + 2, sizeof rel);
        const void* destination = nullptr;
        if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(pc + 6 + rel),
                              &destination, sizeof destination, &read) && read == sizeof destination)
            return destination;
    }
    if (bytes[0] == 0x48 && bytes[1] == 0xB8 && bytes[10] == 0xFF && bytes[11] == 0xE0) {
        const void* destination = nullptr;
        std::memcpy(&destination, bytes + 2, sizeof destination);
        return destination;
    }
    return nullptr;
}

void MaintainPresentationSlots(bool repair) {
    const bool obs64 = GetModuleHandleW(L"graphics-hook64.dll") != nullptr;
    const bool obs32 = GetModuleHandleW(L"graphics-hook32.dll") != nullptr;
    std::string state = std::string("OBS capture: graphics-hook64.dll=") + (obs64 ? "loaded" : "absent") +
                        " graphics-hook32.dll=" + (obs32 ? "loaded" : "absent");
    if (presentationTable) {
        const void* originals[] = {presentTarget, present1Target, resizeTarget, resize1Target};
        std::atomic<void*>* next[] = {&presentOrig, &present1Orig, &resizeOrig, &resize1Orig};
        for (size_t i = 0; i < std::size(presentationSlots); ++i) {
            const auto& slot = presentationSlots[i];
            void* current = ReadSlot(slot);
            if (i < 2) {
                state += std::string(" ") + slot.name + " slot=" + ModuleLocation(current) +
                         " entry=" + ModuleLocation(originals[i]);
                if (current != slot.detour)
                    state += " slotJump=" + ModuleLocation(EntryJump(current));
                const void* jump = EntryJump(originals[i]);
                state += " jump=" + (jump ? ModuleLocation(jump) : std::string("none/unknown"));
                if (const void* next = EntryJump(jump)) state += " next=" + ModuleLocation(next);
            }
            if (!repair || !current || current == next[i]->load()) continue;
            const void* jump = EntryJump(current);
            const void* secondJump = EntryJump(jump);
            bool ours = false;
            for (const auto& owned : presentationSlots)
                if (current == owned.detour || jump == owned.detour || secondJump == owned.detour) ours = true;
            if (ours) continue;
            void* previousNext = next[i]->exchange(current);
            if (ReplaceSlot(slot, current, slot.detour))
                Info(std::string("OBS capture: ") + slot.name + " chained " + ModuleLocation(current));
            else
                next[i]->store(previousNext);
        }
    }
    // Log the saved next target after an overlay unload or after its entry disappears.
    // The saved target can itself point into unloaded memory. ModuleLocation only queries VAD metadata.
    static std::string previous;
    static bool previousObs64 = false, previousObs32 = false;
    static std::array<std::string, 4> previousModules{};
    static unsigned targetSamples = 0, unloadSamples = 0; // startMutex held
    const bool obsUnloaded = (previousObs64 && !obs64) || (previousObs32 && !obs32);
    previousObs64 = obs64;
    previousObs32 = obs32;
    if (presentationTable && (targetSamples < 3 || unloadSamples < 3)) {
        auto module = [](const void* target) {
            auto location = ModuleLocation(target);
            if (const auto rva = location.rfind("+0x"); rva != std::string::npos) location.resize(rva);
            return location;
        };
        std::array<std::string, 4> modules{module(presentOrig.load()), module(present1Orig.load()),
                                            module(resizeOrig.load()), module(resize1Orig.load())};
        bool targetVanished = false;
        for (size_t i = 0; i < modules.size(); ++i)
            targetVanished |= modules[i] == "unknown" && !previousModules[i].empty() && previousModules[i] != "unknown";
        unsigned& samples = (obsUnloaded || targetVanished) ? unloadSamples : targetSamples;
        if (samples < 3 && (obsUnloaded || targetVanished || modules != previousModules || state != previous)) {
            ++samples;
            MyClientLog::Get().info("Audit: vtable next obsUnloaded={} targetVanished={} Present={} Present1={} ResizeBuffers={} ResizeBuffers1={}",
                obsUnloaded, targetVanished, modules[0], modules[1], modules[2], modules[3]);
        }
        previousModules = std::move(modules);
    }
    if (state != previous) { previous = state; Info(state); }
}

// Hooks the swap chain / queue functions found by ChainTargetsOf or FindTargets (startMutex held).
bool HookChainFunctions(const char* from) {
    hooking = true;
    HMODULE tableImage = nullptr;
    const bool imageTable = presentationTable && GetModuleHandleExW(
        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
        reinterpret_cast<LPCWSTR>(presentationTable), &tableImage);
    if (!imageTable || !presentTarget || !present1Target || !resizeTarget || !resize1Target ||
        !Hook(executeTarget, &ExecuteDetour, executeOrig)) {
        Warn("In-game drawing unavailable: the swap-chain table or queue could not be hooked.");
        hud.Data()->dllState = MyClientHudFrame::Unsupported;
        return false;
    }
    presentOrig.store(presentTarget);
    present1Orig.store(present1Target);
    resizeOrig.store(resizeTarget);
    resize1Orig.store(resize1Target);
    MaintainPresentationSlots(false);
    void* originals[] = {presentTarget, present1Target, resizeTarget, resize1Target};
    size_t installed = 0;
    for (; installed < std::size(presentationSlots); ++installed) {
        const auto& slot = presentationSlots[installed];
        if (!ReplaceSlot(slot, originals[installed], slot.detour)) break;
    }
    if (installed != std::size(presentationSlots)) {
        while (installed) {
            --installed;
            const auto& slot = presentationSlots[installed];
            ReplaceSlot(slot, slot.detour, originals[installed]);
        }
        Warn("In-game drawing unavailable: presentation slots could not all be installed.");
        hud.Data()->dllState = MyClientHudFrame::Unsupported;
        return false;
    }
    // Both or no proxies: a proxy index with the real buffers (or the other way round) would mix the game's pictures.
    // test352: without these two the marks after the Windows and the capture step are missing, nothing else.
    if (!Hook(signalTarget, &SignalDetour, signalOrig)) signalOrig = nullptr;
    if (!Hook(waitTarget, &WaitDetour, waitOrig)) waitOrig = nullptr;
    if (!Hook(getBufferTarget, &GetBufferDetour, getBufferOrig)) getBufferOrig = nullptr;
    if (!Hook(indexTarget, &IndexDetour, indexOrig)) indexOrig = nullptr;
    proxyHooks = getBufferOrig && indexOrig;
    // test256: the game waits on OriginX's frame-latency object, so it is not held to each refresh.
    if (!Hook(latencyTarget, &LatencyObjectDetour, latencyOrig)) latencyOrig = nullptr;
    hud.Data()->dllState = MyClientHudFrame::NotReady;   // a failed earlier attempt may have said Unsupported
    enabled.store(true);
    Info(std::string("In-game drawing hooks installed from ") + from + " (DXGI presentation slots; tearing=" + (tearingSupported ? "supported" : "unsupported") +
         " swapChainCreate=" + (chainHooks ? "hooked" : "not hooked") + " proxyBuffers=" + (proxyHooks ? "hooked" : "not hooked") +
         " latencyObject=" + (latencyOrig ? "hooked" : "not hooked") + ").");
    return true;
}

// Which GPU the game draws with (a laptop may run it on the integrated one).
void LogAdapter(ID3D12CommandQueue* queue) {
    ComPtr<ID3D12Device> dev;
    if (!queue || FAILED(queue->GetDevice(IID_PPV_ARGS(&dev))) || !dev) return;
    const LUID luid = dev->GetAdapterLuid();
    auto factoryFn = Proc<CreateFactoryFn>(GetModuleHandleW(L"dxgi.dll"), "CreateDXGIFactory1");
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter1> adapter;
    DXGI_ADAPTER_DESC1 desc{};
    if (!factoryFn || FAILED(factoryFn(IID_PPV_ARGS(&factory))) || !factory ||
        FAILED(factory->EnumAdapterByLuid(luid, IID_PPV_ARGS(&adapter))) || !adapter || FAILED(adapter->GetDesc1(&desc)))
        return;
    char name[256] = {};
    WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, name, sizeof name - 1, nullptr, nullptr);
    Info(std::string("In-game drawing: the game draws with ") + name + " (" + std::to_string(desc.DedicatedVideoMemory >> 20) +
         " MB video memory).");
}

// The game just made `chain` on `device` (its direct queue for D3D12): its first back buffers have not been asked
// for yet, so with the hooks in now the game draws into proxies from its first frame on.
void HookFromGameChain(IUnknown* chain, IUnknown* device) {
    if (!chain || !device) return;
    ComPtr<IDXGISwapChain3> swap;
    ComPtr<ID3D12CommandQueue> queue;
    if (FAILED(chain->QueryInterface(IID_PPV_ARGS(&swap))) || !swap) return;
    if (FAILED(device->QueryInterface(IID_PPV_ARGS(&queue))) || !queue) {   // a D3D11 swap chain
        MyClientGraphicsReport::NotTwelve(device, [](const std::string& line) { Warn(line); });
        return;
    }
    {   // a chain made at the address of an old one gets its own latency objects (test256)
        std::lock_guard guard(latencyMutex);
        if (latencyChain == static_cast<IDXGISwapChain*>(swap.Get())) { latencyChain = nullptr; gameTookLatency = false; }
    }
    static std::atomic<unsigned> different{0};
    if (const auto* first = gameQueue.load(); first && first != queue.Get() && different.load() < 3 &&
        queue->GetDesc().Type == D3D12_COMMAND_LIST_TYPE_DIRECT && different.fetch_add(1) < 3)
        MyClientLog::Get().warn("Audit: swap-chain DIRECT queue differs from first DIRECT queue");
    std::lock_guard guard(startMutex);
    auto* gameChain = static_cast<IDXGISwapChain*>(swap.Get());
    DXGI_SWAP_CHAIN_DESC description{};
    const HWND window = SUCCEEDED(gameChain->GetDesc(&description)) ? description.OutputWindow : nullptr;
    if (enabled.load()) {
        if (window && window == gamePresentationWindow.load() &&
            *reinterpret_cast<void***>(gameChain) == presentationTable)
            gamePresentationChain.store(gameChain);
        return;
    }
    if (hooking || !started) return;
    gamePresentationWindow.store(window);
    gamePresentationChain.store(gameChain);
    ChainTargetsOf(swap.Get(), queue.Get());
    if (HookChainFunctions("the game's new swap chain")) LogAdapter(queue.Get());
}

// test326: the hooks normally come from the game's own swap chain (dxgi.dll was not loaded at load). The probe
// at enable made OriginX's own D3D12 device and swap chain while the game was still starting and held startMutex
// for it, so the game's own swap chain waited for it (test325 log: 16:09:29 -> 16:09:37, the game's first Present
// right after). Only if the game makes none in 20 s, a probe finds the functions.
bool waitGameChain = false;   // set at load when dxgi.dll was not loaded yet
DWORD WINAPI ProbeFallback(LPVOID) {
    const ULONGLONG begin = GetTickCount64();
    while (GetTickCount64() - begin < 20000) {
        Sleep(250);
        std::lock_guard guard(startMutex);
        if (hooking || enabled.load()) return 0;
    }
    std::lock_guard guard(startMutex);
    if (hooking || enabled.load()) return 0;
    std::string why;
    if (!FindTargets(why)) {
        Warn("In-game drawing unavailable: " + why + ".");
        hud.Data()->dllState = MyClientHudFrame::Unsupported;
        return 0;
    }
    hooksAfterChain.store(true);
    HookChainFunctions("a probe swap chain (test326: the game made none in 20 s)");
    return 0;
}
}  // namespace

bool Start(const Host& h, bool probe) {
    std::lock_guard guard(startMutex);
    if (enabled.load() || hooking) return enabled.load();
    if (!started) {
        host = h;
        if (!hud.Open(GetCurrentProcessId(), true)) {
            Warn("In-game drawing unavailable: shared HUD picture memory could not be created (" + std::to_string(GetLastError()) + ").");
            return false;
        }
        // Without it the HUD draws Shulker Preview's popup into its own picture, as before.
        if (!sprite.Open(GetCurrentProcessId(), true))
            Warn("Shulker Preview: the cursor picture's shared memory could not be created (" + std::to_string(GetLastError()) +
                 "); the popup follows the mouse at the HUD's pace.");
        started = true;
        std::string why;
        // test319: before the game has loaded dxgi.dll it has made no factory, so the factory creation exports are
        // enough and nothing in DXGI is called (making a factory here woke the GPU and held the start ~7 s).
        if (!GetModuleHandleW(L"dxgi.dll") && (exportHooks = HookFactoryExports())) {
            waitGameChain = true;
            Info("In-game drawing: dxgi.dll not loaded yet; the game's first DXGI factory brings the creation hooks in.");
        } else if (!FindFactoryTargets(why)) {
            exportHooks = HookFactoryExports();
            Warn("In-game drawing: no DXGI factory at load (" + why + "); " +
                 (exportHooks ? "the game's first factory is waited for." : "the factory creation could not be hooked either."));
            if (exportHooks) RetryFactoryAfterLoad();
        }
    }
    if (!probe) return chainHooks || exportHooks;
    if (waitGameChain && !hooksAfterChain.load()) {   // test326: no probe at enable, see ProbeFallback
        static bool waiting = false;
        if (!waiting) {
            waiting = true;
            Info("In-game drawing: no probe at enable; the game's own swap chain brings the hooks in "
                 "(a probe follows only if none comes in 20 s).");
            if (HANDLE thread = CreateThread(nullptr, 0, ProbeFallback, nullptr, 0, nullptr)) CloseHandle(thread);
        }
        return true;
    }
    // The game made its swap chain before the creation hooks (or they failed): find the functions another way.
    std::string why;
    if (!FindTargets(why)) {
        Warn("In-game drawing unavailable: " + why + ".");
        hud.Data()->dllState = MyClientHudFrame::Unsupported;
        return false;
    }
    hooksAfterChain.store(true);
    return HookChainFunctions("a probe swap chain (the game's was made earlier)");
}

void PollPresentationHooks() {
    static uint64_t last = 0; // game render thread
    const auto now = GetTickCount64();
    if (last && now - last < 3000) return;
    last = now;
    std::lock_guard guard(startMutex);
    // Independent of Present: this still runs when a replacement bypasses us.
    if (started) MaintainPresentationSlots(enabled.load());
}

void Stop() {
    enabled.store(false);
    std::lock_guard guard(renderMutex);
    ReleaseTargets();
    if (auto* h = hud.Data()) h->dllState = MyClientHudFrame::NotReady;
}

void SetCamera(float x, float y, float z, float yaw, float pitch, float fov) {
    std::lock_guard in(inputMutex);
    camera = Camera{x, y, z, yaw, pitch, fov};
    cameraAt = GetTickCount64();
}

void SetMatrices(const float view[16], const float proj[16], float x, float y, float z, uint64_t frame) {
    uint64_t tagFrame = 0;
    bool warnMismatch;
    {
        std::lock_guard in(inputMutex);
        std::memcpy(matrices.view, view, sizeof matrices.view);
        std::memcpy(matrices.proj, proj, sizeof matrices.proj);
        matricesPos[0] = x; matricesPos[1] = y; matricesPos[2] = z;
        matricesAt = GetTickCount64();
        warnMismatch = nameMarkFrames.Latch(frame);
        if (warnMismatch) tagFrame = nameMarkFrames.ForDraw(true).frame;
    }
    if (warnMismatch)
        Warn("Name tag logo: frame mismatch for 10 consecutive captures (tags=" + std::to_string(tagFrame) +
             ", matrices=" + std::to_string(frame) + ")");
}

void SetBoxes(const MyClientTabList::Box* list, uint32_t count) {
    std::lock_guard in(inputMutex);
    boxes.assign(list, list + count);
    boxShifts.clear();
    boxesAt = GetTickCount64();
}

void SetNameMarks(const NameMark* list, uint32_t count, uint64_t frame) {
    std::lock_guard in(inputMutex);
    nameMarkFrames.Submit(list, count, frame, GetTickCount64());
}

void SetBoxShifts(const float* shifts, uint32_t count) {
    std::lock_guard in(inputMutex);
    if (!shifts || count != boxes.size()) return;
    boxShifts.assign(shifts, shifts + size_t(count) * 3);
}

bool GpuInfo(Gpu& out) {
    if (!gpuKnown.load()) return false;
    std::lock_guard guard(gpuMutex);
    out = gpu;
    return true;
}
void FrameGenStatus(float& fps, uint32_t& state) {
    const bool fresh = MyClientHudFrame::Fresh(presentedAt.load(), GetTickCount64(), 2000);
    const uint32_t now = fresh ? frameGenState.load() : MyClientFeatures::FrameGenOff;
    const bool running = now == MyClientFeatures::FrameGenRunning, filling = running && fgFilling.load();
    fps = running || now == MyClientFeatures::FrameGenPaused ? fgAddedFps.load() : 0.f;
    state = MyClientFeatures::EncodeFrameGenStatus(now, filling ? 2u : running ? 1u : 0u,
                                                   filling ? static_cast<uint32_t>(std::lround(presentedFps.load())) : 0u);
}

void SetCursorSpriteKey(uint64_t key, uint64_t at) {
    spriteKeyAt.store(at);
    spriteKey.store(key);
}
void SetTarget(bool has, int x, int y, int z) {
    std::lock_guard in(inputMutex);
    hasTarget = has; targetX = x; targetY = y; targetZ = z;
    targetAt = GetTickCount64();
}
void SetPreview(bool on, float x, float y, float w, float h) {
    std::lock_guard guard(previewMutex);
    previewOn = on;
    previewBox[0] = x; previewBox[1] = y; previewBox[2] = w; previewBox[3] = h;
}

void SetPreviewFx(uint32_t color, float brightness, float saturation, float vignette) {
    std::lock_guard guard(previewMutex);
    previewFx = MyClientReplayFx::Sane(MyClientReplayFx::Params{color, brightness, saturation, vignette});
}

void ResetCapture() {
    std::lock_guard guard(captureMutex);
    captureCountdown = -1;
    captureState = 0;
    captureError.clear();
    capturePixels.clear();
}

void RequestCapture(uint32_t waitFrames) {
    std::lock_guard guard(captureMutex);
    captureCountdown = static_cast<int>(waitFrames > 30 ? 30 : waitFrames);
    captureState = 0;
    captureError.clear();
}

CaptureResult TakeCapture(std::vector<uint32_t>& bgra, uint32_t& width, uint32_t& height, std::string& error) {
    std::lock_guard guard(captureMutex);
    if (captureState == 1) { bgra.swap(capturePixels); width = captureWidth; height = captureHeight; captureState = 0; return CaptureResult::Ready; }
    if (captureState == 2) { error = captureError; captureState = 0; return CaptureResult::Failed; }
    return CaptureResult::None;
}

unsigned DisplayHz() { return displayHz.load(); }
unsigned ScreenHeight() { return screenHeight.load(std::memory_order_relaxed); }
bool DrainGameGpu() {
    std::lock_guard guard(renderMutex);
    auto* queue = gameQueue.load();
    if (!queue) return false;
    ComPtr<ID3D12Device> dev;
    ComPtr<ID3D12Fence> barrier;
    if (FAILED(queue->GetDevice(IID_PPV_ARGS(&dev))) || !dev ||
        FAILED(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&barrier))) || !barrier) return false;
    HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!event) return false;
    static std::atomic<unsigned> signalFailures{0};
    const bool queued = SUCCEEDED(NoteSignal(queue->Signal(barrier.Get(), 1), "drain", signalFailures)) &&
                        SUCCEEDED(barrier->SetEventOnCompletion(1, event));
    const bool done = queued && WaitForSingleObject(event, 250) == WAIT_OBJECT_0;
    CloseHandle(event);
    return done;
}
}  // namespace MyClientCompositor
