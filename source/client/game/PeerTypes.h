#pragma once
// The values the game's network peers pass to the replay's packet hooks (unit 4d-3 of leaving LeviLamina). No SDK
// header: tests/layout_check_late.h checks each type's size and the values used against the pinned SDK.

namespace MyClientGame::Peer {
// NetworkPeer::DataStatus (what _receivePacket returns)
enum class DataStatus : int {
    HasData = 0,
};
// NetworkPeer::Reliability and Compressibility: only passed on.
enum class Reliability : int {};
enum class Compressibility : int {};
}  // namespace MyClientGame::Peer
