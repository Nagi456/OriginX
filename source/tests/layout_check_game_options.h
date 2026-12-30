#pragma once

#include "../client/game/GameOptions.h"
#include "mc/client/options/IOptionRegistry.h"
#include "mc/locale/I18n.h"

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
void ProbeTexts(I18n& texts, const std::string& language) { texts.chooseLanguage(language); }
