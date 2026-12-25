#pragma once

#include "../client/game/GameOptions.h"
#include "mc/client/options/IOptionRegistry.h"

void ProbeOptionSlots(IOptionRegistry& options, const std::string& language)
{
    (void)options.getViewDistanceChunks();
    (void)options.getLanguage();
    options.setLanguage(language);
    (void)options.getPlayerViewPerspective();
    options.setHideGUI(false);
    (void)options.getRenderClouds();
    options.setRenderClouds(false);
}
