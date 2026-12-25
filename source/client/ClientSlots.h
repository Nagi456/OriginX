#pragma once
// ClientInstance's virtual calls by the per-version slot table (Layouts.inc, MYCLIENT_CLIENT_LAYOUT), with their result
// types written out so that no SDK header is needed (units 5c and 4d-1 of leaving LeviLamina). tests/layout_check.cpp
// checks each result type against the pinned SDK; tools/build_client.py and the existing binary checks the slots.

#include "game/ClientInstance.h"

#include <memory>
#include <string>

class ClientInstance;
class GuiData;
class IOptionRegistry;
class IResourcePackRepository;
class ISceneStack;
class LevelRenderer;
class PacketSender;
class ResourcePackManager;
class ShaderColor;
namespace OreUI {
class Router;
}

namespace MyClientGame {
inline constexpr bool kClientSlotsMinusOne = ClientLayout::VersionIndex == 0;

// The game's Bedrock::NotNullNonOwnerPtr<T> (a NonOwnerPointer: the lifetime control block, then the pointer). The
// value keeps the control block alive while it is held, and gives the pointer only while the block says the object is
// still valid (its first member, mIsValid), as the SDK's borrowed handle did.
template <class T>
struct Borrowed {
    std::shared_ptr<void> control;
    T* pointer;
    T* get() const { return control && *static_cast<const bool*>(control.get()) ? pointer : nullptr; }
    T* operator->() const { return get(); }
    T& operator*() const { return *get(); }
};

inline IResourcePackRepository& getResourcePackRepository(const ClientInstance& client)
{
    return ClientLayout::Call<IResourcePackRepository&>(client, ClientLayout::ResourcePackRepository);
}
inline ResourcePackManager& getResourcePackManager(const ClientInstance& client)
{
    return ClientLayout::Call<ResourcePackManager&>(client, ClientLayout::ResourcePackManager);
}
inline bool isInWorldAndNotShowingAnyMenuScreens(const ClientInstance& client)
{
    return ClientLayout::Call<bool>(client, ClientLayout::InWorldWithoutMenu);
}
inline IOptionRegistry& getOptions(ClientInstance& client)
{
    return ClientLayout::Call<IOptionRegistry&>(client, ClientLayout::Options);
}
inline const IOptionRegistry& getOptions(const ClientInstance& client)
{
    return ClientLayout::Call<const IOptionRegistry&>(client, ClientLayout::ConstOptions);
}
inline void updateChunkRadius(ClientInstance& client)
{
    // 26.70.3 has no ClientInstance::updateChunkRadius any more (its vtable goes from getNormalizedViewportSize straight
    // to setUITexture, 2026-12-09): nothing is asked there.
    if constexpr (ClientLayout::UpdateChunkRadius[ClientLayout::VersionIndex] == ClientLayout::Absent) return;
    else ClientLayout::Call<void>(client, ClientLayout::UpdateChunkRadius);
}
inline LevelRenderer* getLevelRenderer(const ClientInstance& client)
{
    return ClientLayout::Call<LevelRenderer*>(client, ClientLayout::LevelRenderer);
}
inline ShaderColor& getShaderColor(ClientInstance& client)
{
    return ClientLayout::Call<ShaderColor&>(client, ClientLayout::ShaderColor);
}
inline Borrowed<GuiData> getGuiData(ClientInstance& client)
{
    return ClientLayout::Call<Borrowed<GuiData>>(client, ClientLayout::GuiData);
}
inline Borrowed<ISceneStack> getCurrentSceneStack(ClientInstance& client)
{
    return ClientLayout::Call<Borrowed<ISceneStack>>(client, ClientLayout::SceneStack);
}
inline const OreUI::Router& getCurrentUIRouter(const ClientInstance& client)
{
    return ClientLayout::Call<const OreUI::Router&>(client, ClientLayout::UIRouter);
}
inline PacketSender& getPacketSender(ClientInstance& client)
{
    return ClientLayout::Call<PacketSender&>(client, ClientLayout::PacketSender);
}
inline std::string getTopScreenName(const ClientInstance& client)
{
    return ClientLayout::Call<std::string>(client, ClientLayout::TopScreenName);
}
inline bool isInRealm(ClientInstance& client)
{
    return ClientLayout::Call<bool>(client, ClientLayout::InRealm);
}
inline void requestLeaveGame(ClientInstance& client, bool switchScreen, bool sync)
{
    ClientLayout::Call<void, bool, bool>(client, ClientLayout::RequestLeaveGame, switchScreen, sync);
}
}  // namespace MyClientGame
