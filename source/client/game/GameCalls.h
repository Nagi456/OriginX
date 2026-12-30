#pragma once
#include "VtableProbe.h"
// The game's virtual calls and fields that FeatureAdapter.cpp's texture-pack and screen code uses, without the SDK's
// headers (unit 4d-1 of leaving LeviLamina). Slots and offsets are per version in Layouts.inc (MYCLIENT_CALL_LAYOUT):
// tools/build_client.py checks every slot against the vtable dump of each version, tests/layout_check_game_calls.h
// every offset, size, enum value and result type against the pinned SDK, and tools/build_client.py's base check that
// each interface used below sits at offset 0 of the object it is called on.
#include "ClientInstance.h"
#include "../ClientSlots.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

class DirectoryPackSource;
class IContentManager;
class IMinecraftGame;
class IResourcePackRepository;
class ISceneStack;
class Level;
class LevelData;
class LocalPlayer;
class PackSourceFactory;
class ResourceLoadManager;
class CubemapBackgroundResources;
class ResourcePack;
class ResourcePackManager;
class RepositorySources;

namespace MyClientGame::Calls {
#define MYCLIENT_CALL_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_CALL_LAYOUT
namespace MapSlots {
#define MYCLIENT_MAP_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_MAP_LAYOUT
}  // namespace MapSlots

inline constexpr std::uint8_t kPackTypeResources = 6;   // PackType::Resources
inline constexpr std::uint8_t kPackOriginDev = 4;       // PackOrigin::Dev
inline constexpr int kAsyncStarted = 0, kAsyncCompleted = 1;   // Bedrock::Threading::AsyncStatus

template <class T>
T& Field(void* object, const unsigned (&offsets)[5])
{
    return *reinterpret_cast<T*>(static_cast<std::byte*>(object) + offsets[ClientLayout::VersionIndex]);
}
template <class T>
const T& Field(const void* object, const unsigned (&offsets)[5])
{
    return *reinterpret_cast<const T*>(static_cast<const std::byte*>(object) + offsets[ClientLayout::VersionIndex]);
}

// A game object owned through a std::unique_ptr whose class has a virtual destructor: deleting it is the vtable's
// first entry (the MSVC scalar deleting destructor) with 1, as `delete` on the SDK's class compiled to. The same size and
// argument passing as the game's std::unique_ptr<T> (tests/layout_check_game_calls.h).
struct VirtualDelete {
    void operator()(void* object) const
    {
        void* const* table = *static_cast<void* const* const*>(object);
        reinterpret_cast<void* (*)(void*, unsigned)>(MyClientGame::SlotEntry(const_cast<void* const*>(table), StackDeleteSlot[ClientLayout::VersionIndex]))(object, 1);
    }
};
template <class T>
using GameUnique = std::unique_ptr<T, VirtualDelete>;

// ---- ClientInstance ----
inline LocalPlayer* LocalPlayerOf(const ClientInstance& client)
{
    return ClientLayout::Call<LocalPlayer*>(client, ClientLayout::LocalPlayer);
}
// getMinecraftGame_DEPRECATED
inline IMinecraftGame& GameOf(const ClientInstance& client)
{
    return ClientLayout::Call<IMinecraftGame&>(client, MapSlots::ClientGameSlot);
}

// ---- IMinecraftGame ----
inline ResourcePackManager& PackManager(const IMinecraftGame& game)
{
    return ClientLayout::Call<ResourcePackManager&>(game, GamePackManager);
}
inline IContentManager& ContentManager(IMinecraftGame& game)
{
    return ClientLayout::Call<IContentManager&>(game, GameContentManager);
}
inline Borrowed<ResourceLoadManager> LoadManager(IMinecraftGame& game)
{
    return ClientLayout::Call<Borrowed<ResourceLoadManager>>(game, GameLoadManager);
}
// The title screen's background (TitleSky.h).
inline Borrowed<CubemapBackgroundResources> TitleBackground(IMinecraftGame& game)
{
    return ClientLayout::Call<Borrowed<CubemapBackgroundResources>>(game, GameTitleSky);
}
inline std::uint64_t ClientInstanceCount(const IMinecraftGame& game)
{
    return ClientLayout::Call<std::uint64_t>(game, GameClientCount);
}
inline bool InServer(const IMinecraftGame& game) { return ClientLayout::Call<bool>(game, MapSlots::InServerSlot); }

// ---- Level ----
inline LevelData& DataOf(Level& level) { return ClientLayout::Call<LevelData&>(level, MapSlots::LevelDataSlot); }
// LevelData::mExperiments (an ExperimentStorage, passed to the game by address only)
inline const std::byte* ExperimentsOf(const LevelData& data) { return &Field<std::byte>(&data, LevelDataExperiments); }

// ---- Bedrock::Threading ----
// Bedrock::Threading::Async<T>: its one member, the shared IAsyncResult<T>.
struct Async {
    std::shared_ptr<void> result;
};
// IAsyncInfo::getStatus (an AsyncStatus) of the IAsyncResult<void> an Async holds. IAsyncInfo is a base of it, at
// offset 0 up to 26.51 and after the polymorphic AsyncBase from 26.60 (AsyncInfoOffset; tools/build_client.py).
inline int StatusOf(const std::shared_ptr<void>& result)
{
    const auto* info = static_cast<const std::byte*>(result.get()) + AsyncInfoOffset[ClientLayout::VersionIndex];
    void* const* table = *reinterpret_cast<void* const* const*>(info);
    return reinterpret_cast<int (*)(const void*)>(MyClientGame::SlotEntry(const_cast<void* const*>(table), AsyncStatus[ClientLayout::VersionIndex]))(info);
}

// ---- IContentManager ----
inline bool IsInitialized(const IContentManager& content) { return ClientLayout::Call<bool>(content, ContentInitialized); }
inline Async ReloadSources(IContentManager& content, bool saveSources)
{
    return ClientLayout::Call<Async, bool>(content, ContentReloadSources, saveSources);
}

// ---- IResourcePackRepository ----
struct PackUuid {   // mce::UUID
    std::uint64_t a = 0, b = 0;
};
// Core::PathBuffer<std::string> and Core::Path: one std::string.
struct GamePath {
    std::string value;
    GamePath() = default;
    explicit GamePath(const std::filesystem::path& path)
    {
        const std::u8string text = path.u8string();   // Core::Path(std::filesystem::path) keeps the UTF-8 bytes
        value.assign(reinterpret_cast<const char*>(text.data()), text.size());
    }
};
inline std::vector<ResourcePack*> PacksByUuid(const IResourcePackRepository& repository, const PackUuid& id)
{
    return ClientLayout::Call<std::vector<ResourcePack*>, const PackUuid&>(repository, RepoPacksByUuid, id);
}
inline std::string PacksPath(const IResourcePackRepository& repository)
{
    return ClientLayout::Call<GamePath>(repository, RepoPacksPath).value;
}
inline std::string DevelopmentPacksPath(const IResourcePackRepository& repository)
{
    return ClientLayout::Call<GamePath>(repository, RepoDevPacksPath).value;
}
inline Async RefreshPacksAsync(IResourcePackRepository& repository)
{
    return ClientLayout::Call<Async>(repository, RepoRefreshAsync);
}
inline void RequestReloadUserPacks(IResourcePackRepository& repository)
{
    ClientLayout::Call<void>(repository, RepoReloadUserPacks);
}
inline PackSourceFactory& FactoryOf(IResourcePackRepository& repository)
{
    return ClientLayout::Call<PackSourceFactory&>(repository, RepoFactory);
}
// getInvalidPacks() const: a std::vector<InvalidPack>; only its length is read.
inline std::size_t InvalidPackCount(const IResourcePackRepository& repository)
{
    const auto& packs = ClientLayout::Call<const std::byte&>(repository, RepoInvalidPacks);
    const std::byte* bounds[2];
    std::memcpy(bounds, &packs, sizeof bounds);
    return bounds[0] && bounds[1] > bounds[0] ? static_cast<std::size_t>(bounds[1] - bounds[0]) / InvalidPackSize[ClientLayout::VersionIndex] : 0;
}
// ResourcePackRepository::mSources (a not_null<shared_ptr<RepositorySources>>); the interface is its first base.
inline RepositorySources* SourcesOf(IResourcePackRepository& repository)
{
    return static_cast<RepositorySources*>(Field<std::shared_ptr<void>>(&repository, RepoSources).get());
}
// RepositorySources::mPackSource (unique_ptr<CompositePackSource>) -> CompositePackSource::mPackSources
// (std::vector<PackSource*>; a DirectoryPackSource is its PackSource, the first base).
inline std::vector<void*>* PackSourcesOf(RepositorySources& sources)
{
    void* composite = Field<void*>(&sources, SourcesPackSource);
    return composite ? &Field<std::vector<void*>>(composite, CompositeSources) : nullptr;
}
// DirectoryPackSource::mDiscovered
inline bool& Discovered(DirectoryPackSource& source) { return Field<bool>(&source, DirectoryDiscovered); }

// ---- PackSourceFactory ----
inline DirectoryPackSource* GetDirectorySource(const PackSourceFactory& factory, const GamePath& path, std::uint8_t type)
{
    return ClientLayout::Call<DirectoryPackSource*, const GamePath&, std::uint8_t>(factory, FactoryGetDirectory, path, type);
}
inline DirectoryPackSource& CreateDirectorySource(PackSourceFactory& factory, const GamePath& path, std::uint8_t type,
                                                  std::uint8_t origin, bool isDependent)
{
    return ClientLayout::Call<DirectoryPackSource&, const GamePath&, std::uint8_t, std::uint8_t, bool>(
        factory, FactoryCreateDirectory, path, type, origin, isDependent);
}

// ---- ISceneStack ----
inline void PopScreenWithExpectedNames(ISceneStack& stack, const std::vector<std::string>& names)
{
    ClientLayout::Call<void, const std::vector<std::string>&>(stack, ScenePopExpected, names);
}

}  // namespace MyClientGame::Calls
