#pragma once
// Unit 4d-1 of leaving LeviLamina: client/game/GameCalls.h against the pinned SDK of this version.
#include "../client/game/GameCalls.h"
#include "../client/game/TitleSky.h"

#include "mc/client/game/ClientInstance.h"
#include "mc/client/game/IMinecraftGame.h"
#include "mc/client/gui/screens/CubemapBackgroundResources.h"
#include "mc/client/gui/screens/interfaces/ISceneStack.h"
#include "mc/client/gui/screens/models/IContentManager.h"
#include "mc/deps/core/file/Path.h"
#include "mc/deps/core/threading/Async.h"
#include "mc/deps/core/threading/AsyncStatus.h"
#include "mc/deps/core/threading/IAsyncInfo.h"
#include "mc/deps/core/threading/IAsyncResult.h"
#include "mc/deps/minecraft_renderer/renderer/BedrockTextureData.h"
#include "mc/deps/minecraft_renderer/renderer/TexturePtr.h"
#include "mc/platform/UUID.h"
#include "mc/resources/CompositePackSource.h"
#include "mc/resources/DirectoryPackSource.h"
#include "mc/resources/IResourcePackRepository.h"
#include "mc/resources/InvalidPack.h"
#include "mc/deps/core/resource/PackOrigin.h"
#include "mc/resources/PackSourceFactory.h"
#include "mc/deps/core/resource/PackType.h"
#include "mc/resources/RepositorySources.h"
#include "mc/resources/ResourcePackRepository.h"
#include "mc/resources/ResourcePackStack.h"
#include "mc/deps/core/resource/ResourcePackStackType.h"
#include "mc/world/level/ILevel.h"
#include "mc/world/level/storage/LevelData.h"

#include <cstddef>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Winvalid-offsetof"   // offsetof on the game's classes
namespace GameCallsCheck {
namespace Calls = MyClientGame::Calls;
constexpr auto build = MyClientGame::ClientLayout::HeaderIndex;
template <class A, class B>
constexpr bool Same = std::is_same_v<A, B>;
template <class Own, class Game>
constexpr bool SameShape = sizeof(Own) == sizeof(Game) && alignof(Own) == alignof(Game);

// Result types (what ClientLayout::Call is told to expect)
static_assert(Same<decltype(std::declval<const ClientInstance&>().getLocalPlayer()), LocalPlayer*>);
static_assert(Same<decltype(std::declval<ClientInstance&>().getMinecraftGame_DEPRECATED()), IMinecraftGame&>);
static_assert(Same<decltype(std::declval<const IMinecraftGame&>().getResourcePackManager()), ResourcePackManager&>);
static_assert(Same<decltype(std::declval<IMinecraftGame&>().getResourceContentManager()), IContentManager&>);
static_assert(Same<decltype(std::declval<IMinecraftGame&>().getResourceLoadManager()), Bedrock::NotNullNonOwnerPtr<ResourceLoadManager>>);
static_assert(SameShape<MyClientGame::Borrowed<ResourceLoadManager>, Bedrock::NotNullNonOwnerPtr<ResourceLoadManager>>);
static_assert(Same<decltype(std::declval<IMinecraftGame&>().getCubemapBackgroundResources()), Bedrock::NotNullNonOwnerPtr<CubemapBackgroundResources>>);
static_assert(SameShape<MyClientGame::Borrowed<CubemapBackgroundResources>, Bedrock::NotNullNonOwnerPtr<CubemapBackgroundResources>>);
static_assert(Same<decltype(std::declval<const IMinecraftGame&>().getClientInstanceCount()), uint64>);
static_assert(Same<decltype(std::declval<const IMinecraftGame&>().isInServer()), bool>);
static_assert(Same<decltype(std::declval<ILevel&>().getLevelData()), LevelData&>);
static_assert(Same<decltype(std::declval<const IContentManager&>().isInitialized()), bool>);
static_assert(Same<decltype(std::declval<IContentManager&>().reloadSources(false)), Bedrock::Threading::Async<void>>);
static_assert(Same<decltype(std::declval<const IResourcePackRepository&>().getResourcePacksByUUID(mce::UUID{})), std::vector<ResourcePack*>>);
static_assert(Same<decltype(std::declval<const IResourcePackRepository&>().getResourcePacksPath()), const Core::PathBuffer<std::string>>);
static_assert(Same<decltype(std::declval<const IResourcePackRepository&>().getDevelopmentResourcePacksPath()), const Core::PathBuffer<std::string>>);
static_assert(Same<decltype(std::declval<IResourcePackRepository&>().refreshPacksAsync()), Bedrock::Threading::Async<void>>);
static_assert(Same<decltype(std::declval<IResourcePackRepository&>().requestReloadUserPacks()), void>);
static_assert(Same<decltype(std::declval<IResourcePackRepository&>().getPackSourceFactory()), PackSourceFactory&>);
static_assert(Same<decltype(std::declval<const IResourcePackRepository&>().getInvalidPacks()), const std::vector<InvalidPack>&>);
static_assert(Same<decltype(std::declval<const PackSourceFactory&>().getDirectoryPackSource(std::declval<const Core::Path&>(), PackType::Resources)), DirectoryPackSource*>);
static_assert(Same<decltype(std::declval<PackSourceFactory&>().createDirectoryPackSource(std::declval<const Core::Path&>(), PackType::Resources, PackOrigin::Dev, false)), DirectoryPackSource&>);
static_assert(Same<decltype(std::declval<const Bedrock::Threading::IAsyncInfo&>().getStatus()), Bedrock::Threading::AsyncStatus>);

// Shapes of what is passed or returned by value
static_assert(SameShape<Calls::Async, Bedrock::Threading::Async<void>> && offsetof(Bedrock::Threading::Async<void>, mResult) == 0 &&
              sizeof(Bedrock::Threading::Async<void>) == sizeof(std::shared_ptr<void>));
static_assert(SameShape<Calls::GamePath, Core::Path> && SameShape<Calls::GamePath, Core::PathBuffer<std::string>> &&
              offsetof(Core::PathBuffer<std::string>, value) == 0 && Same<decltype(Core::PathBuffer<std::string>::value), std::string>);
static_assert(std::is_base_of_v<Core::PathBuffer<std::string>, Core::Path> && sizeof(Core::Path) == sizeof(std::string));
static_assert(SameShape<Calls::PackUuid, mce::UUID> && offsetof(mce::UUID, a) == offsetof(Calls::PackUuid, a) &&
              offsetof(mce::UUID, b) == offsetof(Calls::PackUuid, b));
static_assert(static_cast<int>(PackType::Resources) == Calls::kPackTypeResources && sizeof(PackType) == 1);
static_assert(static_cast<int>(PackOrigin::Dev) == Calls::kPackOriginDev && sizeof(PackOrigin) == 1);
static_assert(static_cast<int>(Bedrock::Threading::AsyncStatus::Started) == Calls::kAsyncStarted &&
              static_cast<int>(Bedrock::Threading::AsyncStatus::Completed) == Calls::kAsyncCompleted &&
              sizeof(Bedrock::Threading::AsyncStatus) == sizeof(int));
static_assert(std::is_base_of_v<Bedrock::Threading::IAsyncInfo, Bedrock::Threading::IAsyncResult<void>>);

// ResourcePackManager::setStack's argument (SetStackHook): the same as the game's std::unique_ptr, deleted the same way.
using GameStack = std::unique_ptr<ResourcePackStack>;
using OwnStack = Calls::GameUnique<ResourcePackStack>;
static_assert(SameShape<OwnStack, GameStack> && std::is_trivially_copyable_v<OwnStack> == std::is_trivially_copyable_v<GameStack> &&
              std::is_trivially_destructible_v<OwnStack> == std::is_trivially_destructible_v<GameStack> &&
              std::is_copy_constructible_v<OwnStack> == std::is_copy_constructible_v<GameStack>);
static_assert(std::has_virtual_destructor_v<ResourcePackStack> && std::is_polymorphic_v<ResourcePackStack>);
static_assert(static_cast<int>(ResourcePackStackType::Level) == 0 && sizeof(ResourcePackStackType) == sizeof(int));

// Fields
static_assert(offsetof(ResourcePackRepository, mSources) == Calls::RepoSources[build]);
static_assert(sizeof(ResourcePackRepository::mSources) == sizeof(std::shared_ptr<void>));   // not_null<shared_ptr<RepositorySources>>
static_assert(offsetof(RepositorySources, mPackSource) == Calls::SourcesPackSource[build] &&
              sizeof(RepositorySources::mPackSource) == sizeof(void*));                 // unique_ptr<CompositePackSource>
static_assert(offsetof(CompositePackSource, mPackSources) == Calls::CompositeSources[build] &&
              sizeof(CompositePackSource::mPackSources) == sizeof(std::vector<void*>)); // std::vector<PackSource*>
static_assert(offsetof(DirectoryPackSource, mDiscovered) == Calls::DirectoryDiscovered[build] &&
              sizeof(DirectoryPackSource::mDiscovered) == sizeof(bool));
static_assert(sizeof(InvalidPack) == Calls::InvalidPackSize[build]);
static_assert(offsetof(LevelData, mExperiments) == Calls::LevelDataExperiments[build]);
// The title screen's background (TitleSky.h); mce::ClientTexture ends with its shared pointer
constexpr auto sky = MyClientGame::TitleSky::ShapeOf(build);
static_assert(offsetof(CubemapBackgroundResources, mPanoramaImages) == sky.images &&
              sizeof(CubemapBackgroundResources::mPanoramaImages) == sizeof(std::array<MyClientGame::TitleSky::Held, 6>));
static_assert(offsetof(CubemapBackgroundResources, mCubemapTexture) + sizeof(CubemapBackgroundResources::mCubemapTexture) ==
              sky.joined + sizeof(std::shared_ptr<void>));
static_assert(offsetof(CubemapBackgroundResources, mOverlayTexture) == sky.overlay);
static_assert(SameShape<MyClientGame::TitleSky::Held, mce::TexturePtr> && offsetof(mce::TexturePtr, mClientTexture) == 0 &&
              offsetof(mce::TexturePtr, mResourceLocationPtr) == offsetof(MyClientGame::TitleSky::Held, name));
static_assert(offsetof(BedrockTextureData, mClientTexture) == 0 &&
              sizeof(BedrockTextureData::mClientTexture) == sky.resource + sizeof(std::shared_ptr<void>));
// The interfaces are at offset 0 of the objects (each base's first member sits at the same place in the derived class):
static_assert(offsetof(ResourcePackRepository, mControlBlock) == offsetof(IResourcePackRepository, mControlBlock));
static_assert(offsetof(DirectoryPackSource, mControlBlock) == offsetof(PackSource, mControlBlock));

// For the vtable dump (tools/build_client.py checks each CALL slot).
void ProbeGameCalls(IMinecraftGame& game, IContentManager& content, IResourcePackRepository& repository, PackSourceFactory& factory,
                    Bedrock::Threading::IAsyncInfo& async, ISceneStack& scenes)
{
    (void)game.getResourceLoadManager();
    (void)game.getClientInstanceCount();
    (void)game.getResourcePackManager();
    (void)game.getResourceContentManager();
    (void)game.getCubemapBackgroundResources();
    (void)content.isInitialized();
    (void)content.reloadSources(false);
    (void)repository.getResourcePacksByUUID(mce::UUID{});
    (void)repository.getResourcePacksPath();
    (void)repository.getDevelopmentResourcePacksPath();
    (void)repository.refreshPacksAsync();
    repository.requestReloadUserPacks();
    (void)repository.getPackSourceFactory();
    (void)std::as_const(repository).getInvalidPacks();
    (void)factory.getDirectoryPackSource(Core::Path{}, PackType::Resources);
    (void)factory.createDirectoryPackSource(Core::Path{}, PackType::Resources, PackOrigin::Dev, false);
    (void)async.getStatus();
    scenes.schedulePopScreenWithExpectedNames({});
}
void ProbeStackDelete(ResourcePackStack* stack) { delete stack; }
}  // namespace GameCallsCheck
#pragma clang diagnostic pop
