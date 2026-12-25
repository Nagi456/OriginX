#pragma once
// The game's client and world, found by MyClient's own hooks (2026-11-05, step 3 of leaving LeviLamina on 26.51).
//
//   Client()     = GameRenderer::mPrimaryClient, read in the per-frame hook (FeatureAdapter.cpp FrameHook);
//                  ClientInstance's first base is IClientInstance, so the pointer is the same object.
//   WorldLevel() = the ClientLevel whose _subTick last ran (MyClientData.cpp LevelTickHook), cleared when the
//                  client leaves the world (ClientInstance::onLevelExit, LevelExitHook). ClientLevel's first base
//                  is Level. Sample() already checked that the ticked level is getMultiPlayerLevel()'s.
// Both return borrowed pointers to the current game objects.
#include <atomic>

class ClientInstance;
class Level;

namespace MyClientGame {

inline std::atomic<ClientInstance*> ownClient{nullptr};
inline std::atomic<Level*> ownLevel{nullptr};

inline ClientInstance* Client() { return ownClient.load(std::memory_order_acquire); }
inline Level* WorldLevel() { return ownLevel.load(std::memory_order_acquire); }

inline void NoteClient(ClientInstance* client)
{
    if (ownClient.load(std::memory_order_relaxed) == client) return;
    ownClient.store(nullptr, std::memory_order_release);
    if (client) ownClient.store(client, std::memory_order_release);
}
inline void NoteWorldTick(Level* level)
{
    if (level && ownLevel.load(std::memory_order_relaxed) != level) ownLevel.store(level, std::memory_order_release);
}
inline void NoteWorldExit() { ownLevel.store(nullptr, std::memory_order_release); }

}  // namespace MyClientGame
