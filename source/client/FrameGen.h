#pragma once
// Frame Generation on the GPU (D3D12): keeps the last two game frames and makes the in-between pictures
// the Compositor presents before each game frame. See FrameGen.cpp; the timing lives in FrameGenPacing.h.
// Like Compositor.cpp, this file includes the real d3d12.h and no LeviLamina header.
#include <d3d12.h>
#include <dxgi1_4.h>
#include <cstdint>
#include <string>

namespace MyClientFrameGen {
struct Gpu {
    ID3D12Device* device;
    ID3D12CommandQueue* queue;   // the game's direct queue
    void(STDMETHODCALLTYPE* execute)(ID3D12CommandQueue*, UINT, ID3D12CommandList* const*);   // the unhooked ExecuteCommandLists
    void (*warn)(const std::string& text);
};
// Every call below runs on the render thread under the Compositor's lock; `back` is a back buffer in the
// PRESENT state, and is left in that state.
bool Ensure(const Gpu& gpu, UINT width, UINT height, DXGI_FORMAT format);   // (re)creates what this size needs
// The game's frame in `back` becomes the newest frame; with `motion`, also measures how the picture moved
// since the previous one. Only a captured pair can produce in-between pictures. `timed`: its GPU time goes to Measured().
enum class CaptureResult;
CaptureResult Capture(const Gpu& gpu, ID3D12Resource* back, bool motion, bool timed = false);
// Writes the picture at `phase` (0 = previous frame, 1 = newest) into `back`. method: MyClientFeatures::FrameGenMethod.
bool Generate(const Gpu& gpu, ID3D12Resource* back, D3D12_CPU_DESCRIPTOR_HANDLE rtv, float phase, uint32_t method);
// The work of one half-size picture, for its GPU time only: `back` holds nothing useful afterwards.
bool GenerateTimed(const Gpu& gpu, ID3D12Resource* back, D3D12_CPU_DESCRIPTOR_HANDLE rtv);
const class CostSamples& Measured();
// Command lists of Frame Generation the GPU has not done yet (FrameGenPacing.h MayMake).
uint64_t Pending();
bool Restore(const Gpu& gpu, ID3D12Resource* back);   // copies the newest game frame into `back`
void Forget();     // the next Capture has no previous frame (after a pause or a hitch)
bool Release();    // frees size-dependent textures; retains pipelines/allocators for resize/reuse
uint64_t TakeGpuTimeouts();
bool Trim();       // FG OFF: retire completed GPU work, then release textures AND pipelines/allocators
bool HasResources(); // cheap atomic check; avoids a render lock on every frame when FG was never used
uint64_t TextureBytes(); // owned texture heap sizes; not process RAM or driver/pipeline memory
bool Failed();     // something could not be created: Frame Generation stays off
}  // namespace MyClientFrameGen
