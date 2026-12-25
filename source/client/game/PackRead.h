#pragma once

#include "ClientInstance.h"
#include <cstddef>
#include <memory>
#include <vector>

class ResourcePack;
class ResourcePackStack;
class ResourcePackManager;

namespace MyClientGame::PackRead {
inline constexpr unsigned Absent = ~0u;
#define MYCLIENT_PACK_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_PACK_LAYOUT

// A PackInstance, read by offset (unit 4d-1 of leaving LeviLamina: no SDK header). Never copied or destroyed here.
struct PackEntry {
    alignas(8) std::byte raw[PackInstanceSize[ClientLayout::VersionIndex]];
};

// ResourcePackStack::mStack (std::vector<PackInstance>)
inline const std::vector<PackEntry>& Entries(const ResourcePackStack& stack)
{
    const auto* bytes = reinterpret_cast<const std::byte*>(&stack);
    return *reinterpret_cast<const std::vector<PackEntry>*>(bytes + StackEntries[ClientLayout::VersionIndex]);
}
inline std::vector<PackEntry>& Entries(ResourcePackStack& stack)
{
    auto* bytes = reinterpret_cast<std::byte*>(&stack);
    return *reinterpret_cast<std::vector<PackEntry>*>(bytes + StackEntries[ClientLayout::VersionIndex]);
}

inline int Subpack(const PackEntry& pack)
{
    return *reinterpret_cast<const int*>(pack.raw + SubpackIndex[ClientLayout::VersionIndex]);
}

// PackInstance::mPack (a not_null<shared_ptr<ResourcePack>>): the pack, read without a call
inline const ResourcePack* PackOf(const PackEntry& pack)
{
    return *reinterpret_cast<const ResourcePack* const*>(pack.raw + PackPointer[ClientLayout::VersionIndex]);
}

template <class T>
const T& ManagerField(const ResourcePackManager& manager, const unsigned (&offsets)[5])
{
    const auto* bytes = reinterpret_cast<const std::byte*>(&manager);
    return *reinterpret_cast<const T*>(bytes + offsets[ClientLayout::VersionIndex]);
}

inline const ResourcePackStack* LevelStack(const ResourcePackManager& manager)
{
    return ManagerField<std::unique_ptr<ResourcePackStack>>(manager, LevelStackOffset).get();
}
inline ResourcePackStack* LevelStack(ResourcePackManager& manager)
{
    return ManagerField<std::unique_ptr<ResourcePackStack>>(manager, LevelStackOffset).get();
}

inline const ResourcePackStack* GlobalStack(const ResourcePackManager& manager)
{
    return ManagerField<std::unique_ptr<ResourcePackStack>>(manager, GlobalStackOffset).get();
}

inline const ResourcePackStack* TreatmentStack(const ResourcePackManager& manager)
{
    return ManagerField<std::unique_ptr<ResourcePackStack>>(manager, TreatmentStackOffset).get();
}

inline const ResourcePackStack* BaseGameStack(const ResourcePackManager& manager)
{
    return ManagerField<std::unique_ptr<ResourcePackStack>>(manager, BaseGameStackOffset).get();
}

// ResourcePackManager::mFullStack exists only before 26.60.
inline constexpr bool kHasFullStack = FullStackOffset[ClientLayout::VersionIndex] != Absent;
inline const ResourcePackStack* FullStack(const ResourcePackManager& manager)
{
    if constexpr (!kHasFullStack) return nullptr;
    return ManagerField<std::unique_ptr<ResourcePackStack>>(manager, FullStackOffset).get();
}

inline bool PendingRestack(const ResourcePackManager& manager)
{
    return ManagerField<bool>(manager, PendingRestackOffset);
}

inline bool UseGlobal(const ResourcePackManager& manager)
{
    return ManagerField<bool>(manager, UseGlobalOffset);
}
}
