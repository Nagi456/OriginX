#pragma once
// Small reads of the game's objects (an actor's box, a player's inventory and UUID, item and block names, ...).
// They were LeviLamina's own code on its headers' layouts (step 4 of leaving LeviLamina); since 2026-12-07 MyClient
// does them itself in client/game/ActorRead.h, with no SDK header.
//
// Until 2026-12-08 each read was also done the SDK's way in a second file and compared; the logs of
// r58-test207 on 26.51.1 and 26.62.1 showed no difference, so the comparison is gone (unit 5a-2). The offsets stay
// checked against each pinned SDK by tests/layout_check_actor.h until step 7.
//
// Each returns a pointer (nullptr = not there) where LeviLamina returned a reference, so callers check it.
#include <string>

#include "GameSymbols.h"
#include "game/ActorRead.h"

namespace MyClientGame {

using Uuid = Own::Uuid;

// Actor::getAABB
inline const AABB* AabbOf(const Actor& actor) { return Own::AabbOf(actor); }
// Actor::isPlayer
inline bool IsPlayer(const Actor& actor) { return Own::IsPlayer(actor); }
// Player::getInventory
inline Inventory* InventoryOf(const Player& player) { return Own::InventoryOf(player); }
// Player::getSelectedItem (nullptr where LeviLamina gave ItemStack::EMPTY_ITEM)
inline const ItemStack* SelectedItemOf(const Player& player) { return Own::SelectedItemOf(player); }
// Actor::getOffhandSlot / getArmor
inline const ItemStack* OffhandOf(const Actor& actor) { return Own::OffhandOf(actor); }
inline const ItemStack* ArmorOf(const Actor& actor, int slot) { return Own::ArmorOf(actor, slot); }
// Player::getUuid (zero when the player has none)
inline Uuid UuidOf(const Player& player) { return Own::UuidOf(player); }
// ItemStackBase::getTypeName ("minecraft:stone")
inline std::string TypeNameOf(const ItemStackBase& stack) { return Own::TypeNameOf(stack); }
// The same for an ItemStack seen without the SDK (MyClientData.cpp): ItemStackBase is its first base, at offset 0
// (tests/layout_check_world.h), as ActorRead.h already reads it.
inline std::string TypeNameOf(const ItemStack& stack) { return TypeNameOf(reinterpret_cast<const ItemStackBase&>(stack)); }
// BlockType::getTypeName / Block::getTypeName
inline std::string TypeNameOf(const BlockType& type) { return Own::TypeNameOf(type); }
inline std::string TypeNameOf(const Block& block) { return TypeNameOf(Own::TypeOf(block)); }
// ItemStackBase::isEnchanted (the item's NBT has an "ench" tag)
inline bool IsEnchanted(const ItemStackBase& stack) { return Own::IsEnchanted(stack); }
inline bool IsEnchanted(const ItemStack& stack) { return IsEnchanted(reinterpret_cast<const ItemStackBase&>(stack)); }

// LevelRenderer::rebuildAllRenderChunkGeometry: every dimension's chunks dirty (RenderChunkCoordinator::_setAllDirty,
// the game's code, looked up by name). false = the game function was not found.
inline bool RebuildAllChunks(LevelRenderer& renderer)
{
    using SetAllDirty = void (*)(RenderChunkCoordinator*, bool, bool);
    static const auto setAllDirty = ResolveFunction<SetAllDirty>("?_setAllDirty@RenderChunkCoordinator@@QEAAX_N0@Z");
    if (!setAllDirty) return false;
    bool requested = false;
    for (const auto& [dimension, coordinator] : Own::CoordinatorsOf(renderer)) {
        if (!coordinator) continue;
        setAllDirty(coordinator.get(), true, false);   // immediate: the old meshes point into the old atlas
        requested = true;
    }
    return requested;
}

}  // namespace MyClientGame
