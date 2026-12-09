/*
* Game HUD overlay for Knight Lore: Vulkan 1.3 Edition
*/

#pragma once

#include "GameWorld.hpp"
#include "VulkanUIOverlay.h"

class GameHUD {
public:
    void render(vks::UIOverlay* uiOverlay, const GameWorld& world, bool showDebugPanel);
};
