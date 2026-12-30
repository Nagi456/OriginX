#pragma once
#include "ClientInstance.h"
#include <cstring>

class HitResult;
class BlockPos;

namespace MyClientGame::HitResultView {
#define MYCLIENT_HIT_LAYOUT(name, ...) inline constexpr unsigned name[] = {__VA_ARGS__};
#include "Layouts.inc"
#undef MYCLIENT_HIT_LAYOUT

inline bool IsTile(const HitResult& hit)
{
    int type;
    std::memcpy(&type, reinterpret_cast<const unsigned char*>(&hit) + TypeOffset[ClientLayout::VersionIndex], sizeof(type));
    return type == 0;
}

inline bool IsEntity(const HitResult& hit)
{
    int type;
    std::memcpy(&type, reinterpret_cast<const unsigned char*>(&hit) + TypeOffset[ClientLayout::VersionIndex], sizeof(type));
    return type == 1;
}

// Its EntityId (WeakEntityRef: std::weak_ptr<EntityRegistry>, EntityId), the number ActorRead.h's EntityOf gives.
inline unsigned Entity(const HitResult& hit)
{
    unsigned id;
    std::memcpy(&id, reinterpret_cast<const unsigned char*>(&hit) + EntityOffset[ClientLayout::VersionIndex] + 16, sizeof(id));
    return id;
}

inline unsigned char Face(const HitResult& hit)
{
    return reinterpret_cast<const unsigned char*>(&hit)[FacingOffset[ClientLayout::VersionIndex]];
}

inline const BlockPos& Block(const HitResult& hit)
{
    return *reinterpret_cast<const BlockPos*>(reinterpret_cast<const unsigned char*>(&hit) +
                                             BlockOffset[ClientLayout::VersionIndex]);
}
}
