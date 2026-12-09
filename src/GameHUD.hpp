#pragma once

#include "GameWorld.hpp"
#include "VulkanUIOverlay.h"

class GameHUD {
public:
    void updateOverlay(vks::UIOverlay* overlay,
                       const GameWorld& world,
                       RenderSettings& settings,
                       uint32_t screenW,
                       uint32_t screenH,
                       bool& requestRestart,
                       bool& requestToggleForm);
};
