#pragma once
// Auto Jump / Sneak / Sprint, FOV Changer, Fog Color, Freelook, Paper Doll and Potion Effects in the game (test335).
// The logic is in ../PlayerTools.h. Everything here runs on the game thread.
#include "../FeatureData.h"

namespace MyClientTools {
void Install();                                                      // the two hooks, once
void Request(const MyClientFeatures::Tools& tools, bool fresh);      // once a frame, from the HUD's channel
void Publish(MyClientFeatures::Effects& effects, unsigned long long now);
void BeforeFrame(bool active, bool menuOpen);                        // before the game draws the frame
float Fov(float now);                                                // LevelRendererPlayer::getFov's result
void CameraReady(bool hooked);                                       // LevelRendererPlayer::setupCamera is ours to add to
float CameraLean();                                                  // Camera Tilt: degrees to the right, 0 = leave the view alone
void HoldCameraLevel();                                              // this frame's camera belongs to the replay's path
void BeforeTick();                                                   // around the world's tick
void AfterTick(std::uint32_t health);                                  // EncodeHealth's value
bool WantsHealth();
void LeftWorld();
// Freelook: while one lives, `actor`, if it is the player who looks around, faces where the body does (for drawing it).
class KeepFace {
    void* player_ = nullptr;
public:
    explicit KeepFace(const void* actor);
    ~KeepFace();
    KeepFace(const KeepFace&) = delete;
    KeepFace& operator=(const KeepFace&) = delete;
};
bool KeepsClick(int action, int data);                               // Freelook: no new clicks while looking around
bool PassClick(int action, int data);                                // CPS Limiter; from the mouse's own thread
}
