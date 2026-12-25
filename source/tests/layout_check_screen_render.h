#pragma once

#include "../client/game/RouterView.h"
#include "../client/game/RenderFields.h"
#include "mc/client/gui/oreui/routing/Router.h"
#include "mc/client/gui/oreui/routing/RouterHistory.h"
#include "mc/client/gui/oreui/routing/RouterLocation.h"
#include "mc/client/renderer/chunks/RenderChunkShared.h"
#include "mc/client/renderer/ptexture/BaseLightData.h"
#include "mc/deps/renderer/ShaderColor.h"

namespace ScreenRenderLayoutCheck {
namespace Router = MyClientGame::RouterView;
namespace Render = MyClientGame::RenderFields;
using MyClientGame::ClientLayout::HeaderIndex;

static_assert(offsetof(OreUI::Router, mHistory) == Router::HistoryOffset[HeaderIndex]);
static_assert(offsetof(OreUI::RouterHistory, mEntries) == Router::EntriesOffset[HeaderIndex]);
static_assert(offsetof(OreUI::RouterLocation, mPath) == Router::PathOffset[HeaderIndex]);
static_assert(sizeof(OreUI::RouterLocation) == Router::LocationSize[HeaderIndex]);
static_assert(sizeof(Router::Location) == sizeof(OreUI::RouterLocation) && alignof(Router::Location) == alignof(OreUI::RouterLocation));
static_assert(sizeof(OreUI::RouterHistory::mEntries) == sizeof(std::vector<Router::Location>));   // std::vector<RouterLocation>
static_assert(sizeof(OreUI::RouterLocation::mPath) == sizeof(std::string));
static_assert(offsetof(ShaderColor, color) == Render::ShaderColorOffset[HeaderIndex]);
static_assert(offsetof(ShaderColor, dirty) == Render::ShaderDirtyOffset[HeaderIndex]);
static_assert(sizeof(ShaderColor) == Render::ShaderSize[HeaderIndex]);
static_assert(offsetof(RenderChunkShared, mPosition) == Render::ChunkPositionOffset[HeaderIndex]);
static_assert(sizeof(RenderChunkShared::mPosition) == sizeof(BlockPos));
static_assert(offsetof(BaseLightData, mNightvisionActive) == Render::NightvisionActiveOffset[HeaderIndex]);
static_assert(offsetof(BaseLightData, mNightvisionScale) == Render::NightvisionScaleOffset[HeaderIndex]);
static_assert(sizeof(BaseLightData) == Render::LightDataSize[HeaderIndex]);
}
