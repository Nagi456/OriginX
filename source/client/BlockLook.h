#pragma once
// Block Details, the part of Java's Jade that needs the game (author, 2026-12-26; what it means is ../BlockLook.h): the
// states of the block under the crosshair, how far it is mined, the mob there with its health, and what was in a chest when it was
// last open. On the world's tick.
#include "../FeatureData.h"

class ClientInstance;
class HitResult;
class Level;
class Player;

namespace MyClientBlockLook {
MyClientFeatures::LookMore Sample(ClientInstance& client, Player& player, const Level& level, const HitResult& hit);
void LeftWorld();   // the chests are forgotten
}
