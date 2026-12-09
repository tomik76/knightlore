/*
* Knight Lore: Vulkan 1.3 Edition Application Class
*/

#pragma once

#include "vulkanexamplebase.h"
#include "GameWorld.hpp"
#include "RenderPipeline.hpp"
#include "GameHUD.hpp"

class KnightLoreApp : public VulkanExampleBase {
public:
    GameWorld gameWorld;
    RenderPipeline renderPipeline;
    GameHUD gameHUD;
    bool showDebugPanel = true;

    // Input states
    bool keyUp = false;
    bool keyDown = false;
    bool keyLeft = false;
    bool keyRight = false;
    bool keyJump = false;
    bool keyAction = false;

    KnightLoreApp();
    ~KnightLoreApp();

    void getEnabledFeatures() override;
    void prepare() override;
    void render() override;
    void keyPressed(uint32_t key) override;
    void keyReleased(uint32_t key) override;
    void OnUpdateUIOverlay(vks::UIOverlay* overlay) override;
};
