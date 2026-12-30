#pragma once
#include <cstdint>
#include "FeatureData.h"
namespace EarlyPack { struct Held; }
class ItemStack;
namespace MyClientGame {
void InstallTitleVersionHook(); // only after MyClientStart::Load accepts the version and self-check
bool EnableFeatures();
// In-game drawing hooks (MyClientCompositor), from ll_mod_load: before the game makes its swap chain, so it is made
// with ALLOW_TEARING and the game draws into MyClient's copies of its back buffers. EnableFeatures calls it again.
bool StartDrawing(bool probe);
void DisableFeatures();
uint32_t HitboxFilter();  // which hitboxes: 1 players, 2 items, 4 entities, 8 mobs
void HitboxColors(uint32_t out[4]);   // their colours of this moment by kind (player, item, entity, mob), 0xRRGGBB
bool ShulkerHoverWanted();   // Shulker Preview is on: hide the game's tooltip over shulker boxes (bit 26 of command.autoRq)
uint32_t FpsLimitWanted();  // FPS limit from the HUD (Optimization), 0 = none; render thread
uint32_t MotionBlurWanted();  // Shared.motionBlur (MyClientMotionBlur::Encode), 0 while the HUD's lease is stale
bool UncapFpsWanted();       // Optimization is on: presents with V-Sync off use ALLOW_TEARING (Shared.optimize UncapFpsBit)
bool LinesInWorldWanted();   // playing: no menu over the game, no texture packs being changed
uint32_t ChunkLook();     // Shared.chunkLook (Chunk Border), 0 while the HUD's lease is stale
bool HitboxRequested();   // the HUD wants Hitbox data (bit 16 of the command record)
// Frame Generation request: bits 27..31 of command.autoRq (MyClientFeatures::FrameGenMultiplierOf...), 0 = off or
// lease expired. `paused`: not playing right now (menu, loading, title screen) - no made-up frames then.
uint32_t FrameGenField(bool& paused);
// Frames shown per game frame for that request (x2..x10 from Shared.frameGenMultiplier; 1 = off).
uint32_t FrameGenMultiplier(uint32_t field);
// Game tick: the actor of each hitbox just handed to the Compositor and its position (x, y, z each) at that
// moment. Every frame the boxes are then moved to where the game draws those actors (between two ticks).
// Only the first `boxes` of them have such a box: the own player, last, is drawn in the world only (HitboxWorld.h).
void NoteHitboxActors(void* const* actors, const float* positions, uint32_t count, uint32_t boxes);
bool OutlineWanted();     // Block Outline is on (fresh HUD lease)
uint32_t OutlineRgb();    // its colour, 0xRRGGBB
uint32_t AutoRqMode();  // Auto RQ mode requested by the HUD (0 = off or lease expired)
char LocalTeamColor();
void ApplyRenderDistance();  // applies a Render Distance request from the HUD; game thread  // colour code of your own name tag (Hive team colour), 0 = unknown; game thread
void SampleArmor();
// How far an item is worn; 0 when the game's function was not found.
int DamageOf(const ItemStack& stack);
void SampleClock(int time, const MyClientFeatures::Debug& debug, const MyClientFeatures::Look& look, const MyClientFeatures::LookMore& more, uint32_t health);
void ClearArmor();
// A texture reload in a world left your arms transparent (2026-11-03): true once after such a reload, when your skin
// should be handed to the game again so it makes its picture with the new packs.
bool TakeSkinRefresh();
void PacksPlacedEarly(const EarlyPack::Held& held);   // before the game's own code runs: the first reload may not be needed
bool TextureReloadHeld(); // model/atlas resources are being replaced; do not override UI skin builds
bool TitleAvatarRefreshPending();
void SetTitleDollReady(bool ready); // the own title doll shows its final skin (the first title reload waits for it)
bool TakeTitleAvatarRefresh(); // consume once from the own-title doll update after resource completion
uint64_t AvatarResourceEpoch(); // pack/atlas replacement invalidates cached menu model readiness
}
