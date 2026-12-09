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
    RenderSettings renderSettings;

    // Vulkan 1.2 / 1.3 feature structs must outlive getEnabledFeatures()!
    VkPhysicalDeviceVulkan12Features enabledFeatures12{};
    VkPhysicalDeviceVulkan13Features enabledFeatures13{};
    bool supportsDrawIndirectCount = false;

    // Single-frame action triggers
    bool jumpTriggered = false;
    bool actionTriggered = false;
    bool restartRequested = false;
    bool toggleFormRequested = false;

    KnightLoreApp();
    ~KnightLoreApp() override;

    void getEnabledFeatures() override;
    void prepare() override;
    void render() override;
    void windowResized() override;
    void keyPressed(uint32_t key) override;
    void OnUpdateUIOverlay(vks::UIOverlay* overlay) override;
};
