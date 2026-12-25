#include "layout_check_game_options.h"
#include "layout_check_pack.h"
#include "../client/game/LevelRead.h"
#include "layout_check_scoreboard.h"
#include "layout_check_inventory.h"
#include "layout_check_hit.h"
#include "layout_check_world_map.h"
#include "../client/ClientSlots.h"
#include "../client/GameState.h"
#include "layout_check_java_chat.h"
#include "layout_check_party.h"
#include "layout_check_block_info.h"
#include "layout_check_paper_doll.h"
#include "layout_check_skin.h"
#include "layout_check_screen_render.h"
#include "layout_check_game_mode.h"
#include "layout_check_actor.h"
#include "layout_check_world.h"
#include "layout_check_nbt.h"
#include "layout_check_game_calls.h"
#include "layout_check_name_tags.h"
#include "layout_check_draw.h"
#include "layout_check_late.h"
#include "layout_check_schem.h"
#include "layout_check_tools.h"

#include "mc/client/game/ClientInstance.h"
#include <type_traits>

static_assert(std::is_same_v<decltype(MyClientGame::Client()), ClientInstance*>);
static_assert(std::is_same_v<decltype(MyClientGame::WorldLevel()), Level*>);

// These are the only class-valued results passed through the MSVC return buffer.
using GuiHandle = decltype(std::declval<ClientInstance&>().getGuiData());
using SceneHandle = decltype(std::declval<ClientInstance&>().getCurrentSceneStack());
static_assert(sizeof(GuiHandle) == 3 * sizeof(void*) && alignof(GuiHandle) == alignof(void*));
static_assert(sizeof(SceneHandle) == sizeof(GuiHandle) && alignof(SceneHandle) == alignof(GuiHandle));
static_assert(!std::is_trivially_destructible_v<GuiHandle>);
static_assert(!std::is_trivially_destructible_v<SceneHandle>);
static_assert(!std::is_trivially_destructible_v<std::string>);

// ClientSlots.h: each call's result type is the SDK's, written out (Borrowed<T> for the borrowed handles).
#include "mc/client/gui/screens/SceneStack.h"
namespace ClientSlotsCheck {
template <class Own, class Game>
constexpr bool SameHandle = sizeof(Own) == sizeof(Game) && alignof(Own) == alignof(Game) &&
    offsetof(Own, control) == offsetof(Bedrock::NonOwnerPointer<typename std::remove_pointer_t<decltype(Own::pointer)>>, mControlBlock) &&
    offsetof(Own, pointer) == offsetof(Bedrock::NonOwnerPointer<typename std::remove_pointer_t<decltype(Own::pointer)>>, mPointer);
using Client = ClientInstance;
template <class Own, class Game>
constexpr bool Same = std::is_same_v<Own, Game>;
static_assert(Same<decltype(MyClientGame::getResourcePackRepository(std::declval<const Client&>())), decltype(std::declval<const Client&>().getResourcePackRepository())>);
static_assert(Same<decltype(MyClientGame::getResourcePackManager(std::declval<const Client&>())), decltype(std::declval<const Client&>().getResourcePackManager())>);
static_assert(Same<decltype(MyClientGame::isInWorldAndNotShowingAnyMenuScreens(std::declval<const Client&>())), decltype(std::declval<const Client&>().isInWorldAndNotShowingAnyMenuScreens())>);
static_assert(Same<decltype(MyClientGame::getOptions(std::declval<Client&>())), decltype(std::declval<Client&>().getOptions())>);
static_assert(Same<decltype(MyClientGame::getOptions(std::declval<const Client&>())), decltype(std::declval<const Client&>().getOptions())>);
static_assert(Same<decltype(MyClientGame::updateChunkRadius(std::declval<Client&>())), decltype(std::declval<Client&>().updateChunkRadius())>);
static_assert(Same<decltype(MyClientGame::getLevelRenderer(std::declval<const Client&>())), decltype(std::declval<const Client&>().getLevelRenderer())>);
static_assert(Same<decltype(MyClientGame::getShaderColor(std::declval<Client&>())), decltype(std::declval<Client&>().getShaderColor())>);
static_assert(Same<decltype(MyClientGame::getCurrentUIRouter(std::declval<const Client&>())), decltype(std::declval<const Client&>().getCurrentUIRouter())>);
static_assert(Same<decltype(MyClientGame::getPacketSender(std::declval<Client&>())), decltype(std::declval<Client&>().getPacketSender())>);
static_assert(Same<decltype(MyClientGame::getTopScreenName(std::declval<const Client&>())), decltype(std::declval<const Client&>().getTopScreenName())>);
static_assert(Same<decltype(MyClientGame::isInRealm(std::declval<Client&>())), decltype(std::declval<Client&>().isInRealm())>);
static_assert(Same<decltype(std::declval<Client&>().getGuiData()), Bedrock::NotNullNonOwnerPtr<GuiData>>);
static_assert(Same<decltype(std::declval<Client&>().getCurrentSceneStack()), Bedrock::NotNullNonOwnerPtr<ISceneStack>>);
static_assert(SameHandle<MyClientGame::Borrowed<GuiData>, Bedrock::NotNullNonOwnerPtr<GuiData>>);
static_assert(SameHandle<MyClientGame::Borrowed<ISceneStack>, Bedrock::NotNullNonOwnerPtr<ISceneStack>>);
static_assert(sizeof(Bedrock::NotNullNonOwnerPtr<ISceneStack>) == sizeof(Bedrock::NonOwnerPointer<ISceneStack>));
static_assert(offsetof(Bedrock::EnableNonOwnerReferences::ControlBlock, mIsValid) == 0 &&
              std::is_same_v<decltype(Bedrock::EnableNonOwnerReferences::ControlBlock::mIsValid), bool>);
}  // namespace ClientSlotsCheck

// Emit the SDK's actual MSVC vtable indices for the new client calls.
#include "mc/network/GameConnectionInfo.h"
#include "mc/network/PacketSender.h"
#include "mc/world/actor/player/Player.h"

void ProbeClientSlots(IClientInstance& client)
{
    (void)client.getLocalPlayer();
    (void)client.getGameConnectionInfo();
}

void ProbePacketSenderSlots(PacketSender& sender, Packet& packet)
{
    (void)sender.isInitialized();
    sender.send(packet);
    sender.sendToServer(packet);
}

void ProbePlayerSlots(Player& player)
{
    (void)player.isAlive();
    (void)player.getXuid();
}

#include "mc/world/level/Level.h"
#include "mc/world/phys/HitResult.h"
#include "mc/world/scores/Scoreboard.h"
#include "mc/world/actor/player/PlayerListEntry.h"
#include "mc/client/game/IMinecraftGame.h"
#include "mc/world/level/BlockSource.h"
#include "mc/world/level/block/Block.h"

void ProbeLevelReadSlots(ILevel& level, IClientInstance& client, IMinecraftGame& game, Actor& actor, IBlockSource const& region, BlockPos const& pos)
{
    (void)level.getPlayerList();
    (void)level.getScoreboard();
    (void)level.getTime();
    (void)level.getHitResult();
    (void)level.getRuntimeActorList();
    (void)level.getLevelId();
    (void)level.getLevelData();
    (void)client.getRegion();
    (void)client.getMinecraftGame_DEPRECATED();
    (void)game.isInServer();
    (void)actor.isInvisible();
    (void)region.getBlock(pos);
    (void)region.getMinHeight();
    (void)region.getAboveTopSolidBlock(0, 0, true, true);
}

static_assert(MyClientGame::LevelRead::PlayerListName[MyClientGame::ClientLayout::HeaderIndex] ==
              offsetof(PlayerListEntry, mName));
static_assert(sizeof(PlayerListEntry::mName) == sizeof(std::string));
static_assert(MyClientGame::LevelRead::PlayerListXuid[MyClientGame::ClientLayout::HeaderIndex] ==
              offsetof(PlayerListEntry, mXUID));
static_assert(sizeof(PlayerListEntry::mXUID) == sizeof(std::string));
static_assert(MyClientGame::LevelRead::PlayerListUuid[MyClientGame::ClientLayout::HeaderIndex] ==
              offsetof(PlayerListEntry, mUUID));
