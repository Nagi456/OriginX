#pragma once
// Draws inside the game's own frame (D3D12): the HUD picture from MyClient.exe and the 3D lines
// (Hitbox, Block Outline). See Compositor.cpp.
#include <cstdint>
#include <string>
#include <vector>
#include "TabListChannel.h"

namespace MyClientCompositor {
// Compositor.cpp includes the real d3d12.h, which clashes with the stand-in D3D12 types of the
// LeviLamina headers, so it includes no LeviLamina header: the caller hands in logging and hooking.
struct Host {
    void (*info)(const std::string& text);
    void (*warn)(const std::string& text);
    int (*hook)(void* target, void* detour, void** original);   // 0 = installed
};
// Hooks the swap chain. At mod load (probe false) only its creation is hooked: the game's first swap chain then
// brings the other hooks in before it hands out its back buffers. At enable (probe true) a game whose swap chain
// already exists is hooked through a throw-away one. False when this game build cannot be drawn into.
bool Start(const Host& host, bool probe);
void Stop();
void PollPresentationHooks(); // game frame tick, including when the Present slot was displaced
// Inputs, from whichever game thread has them; the compositor reads the latest on the render thread.
void SetCamera(float x, float y, float z, float yaw, float pitch, float fov);   // every rendered frame
// The game's own view/projection matrices of the frame (column-major) and the camera position
// (LevelRendererPlayer::setupCamera). Preferred over SetCamera when fresh: exact, bobbing included.
void SetMatrices(const float view[16], const float proj[16], float x, float y, float z, uint64_t frame);
void SetBoxes(const MyClientTabList::Box* boxes, uint32_t count);               // game tick
// Every frame the game builds its name tags: the tags of OriginX users, whose icon is drawn left of the name
// (CompositorGeometry.h NameMark; at most kMaxNameMarks, count 0 = none this frame).
struct NameMark;
void SetNameMarks(const NameMark* marks, uint32_t count, uint64_t frame);
// Every rendered frame: how far each box of the last SetBoxes must move (x, y, z each) to sit where the game
// draws its actor this frame. Ignored unless count matches that list; SetBoxes clears it.
void SetBoxShifts(const float* shifts, uint32_t count);
void SetTarget(bool has, int x, int y, int z);                                  // game tick
// Shulker Preview: the box the game shows under the cursor (MyClientCursorSprite::Key of its HoverBox, 0 = none) and
// when that was last said (GetTickCount64). The HUD's picture of the same box is drawn at the cursor.
void SetCursorSpriteKey(uint64_t key, uint64_t at);
// Frame Generation status for the HUD: what it could add on this PC per second (0 = off or not measured yet) and
// MyClientFeatures::EncodeFrameGenStatus.
void FrameGenStatus(float& addedFps, uint32_t& state);
// Debug Menu: the GPU the game draws with (see MyClientFeatures::Shared.gpuName...); false before its first frame.
struct Gpu { char name[128]; uint32_t directX, featureLevel, videoMb, vendor; uint64_t driver; };
bool GpuInfo(Gpu& out);
// At a pack-switch boundary only: finish commands submitted before resources are replaced.
// Bounded wait; failure means the caller must leave the live resources untouched.
bool DrainGameGpu();
unsigned ScreenHeight();   // of the game picture in pixels (0 = nothing shown yet)
unsigned DisplayHz();   // the display's refresh rate seen when the swap chain was bound (0 = unknown)
// Replay editor (2026-11-12): the game picture shrunk into the box x, y, w, h (0..1 of the picture), under the HUD.
void SetPreview(bool on, float x, float y, float w, float h);
// The replay editor Effect item shown on the preview (colour, brightness, saturation, vignette; ReplayEffects.h).
void SetPreviewFx(uint32_t color, float brightness, float saturation, float vignette);
// Replay video export: the back buffer of the frame `waitFrames` presents from now, before OriginX draws on it.
void RequestCapture(uint32_t waitFrames);
// Forgets a capture asked for or taken (a new, cancelled or failed export).
void ResetCapture();
enum class CaptureResult { None, Ready, Failed };
// The capture once taken: BGRA, width x height, tightly packed; or why it failed.
CaptureResult TakeCapture(std::vector<uint32_t>& bgra, uint32_t& width, uint32_t& height, std::string& error);
}
