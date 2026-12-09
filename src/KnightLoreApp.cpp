/*
* Knight Lore: Vulkan 1.3 Edition Application Implementation
*/

#include "KnightLoreApp.hpp"

KnightLoreApp::KnightLoreApp() {
    apiVersion = VK_API_VERSION_1_3;
    title = "Knight Lore: Vulkan 1.3 Edition";
    camera.type = Camera::CameraType::lookAt;
    camera.setPerspective(26.0f, (float)width / (float)height, 0.1f, 512.0f);
    camera.rotation = {35.264f, 45.0f, 0.0f};
    camera.setPosition({0.0f, -10.0f, 15.0f});

    gameWorld.init();
}

KnightLoreApp::~KnightLoreApp() {
    renderPipeline.cleanup();
}

void KnightLoreApp::getEnabledFeatures() {
    // Enable Vulkan 1.3 features
    VkPhysicalDeviceVulkan13Features vulkan13Features{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
        .pNext = nullptr,
        .inlineUniformBlock = VK_TRUE,
        .subgroupSizeControl = VK_TRUE,
        .sync2 = VK_TRUE,
        .maintenance4 = VK_TRUE,
        .dynamicRendering = VK_TRUE
    };

    // Enable Vulkan 1.2 features
    VkPhysicalDeviceVulkan12Features vulkan12Features{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
        .pNext = &vulkan13Features,
        .descriptorIndexing = VK_TRUE,
        .shaderSampledImageArrayNonUniformIndexing = VK_TRUE,
        .descriptorBindingVariableDescriptorCount = VK_TRUE,
        .descriptorBindingPartiallyBound = VK_TRUE,
        .scalarBlockLayout = VK_TRUE,
        .timelineSemaphore = VK_TRUE,
        .bufferDeviceAddress = VK_TRUE
    };

    deviceCreatepNextChain = &vulkan12Features;

    if (deviceFeatures.samplerAnisotropy) {
        enabledFeatures.samplerAnisotropy = VK_TRUE;
    }
    if (deviceFeatures.multiDrawIndirect) {
        enabledFeatures.multiDrawIndirect = VK_TRUE;
    }
    if (deviceFeatures.fillModeNonSolid) {
        enabledFeatures.fillModeNonSolid = VK_TRUE;
    }
    if (deviceFeatures.independentBlend) {
        enabledFeatures.independentBlend = VK_TRUE;
    }
}

void KnightLoreApp::prepare() {
    VulkanExampleBase::prepare();
    renderPipeline.init(device, physicalDevice);
}

void KnightLoreApp::render() {
    if (!prepared) return;
    VulkanExampleBase::prepareFrame();

    float frameDelta = 0.016f; // approx 60fps
    gameWorld.update(frameDelta, keyUp, keyDown, keyLeft, keyRight, keyJump, keyAction);

    // Update command buffer and submit
    vulkanDevice.submit(submitInfo);
    VulkanExampleBase::submitFrame();
}

void KnightLoreApp::keyPressed(uint32_t key) {
    if (key == KEY_W || key == KEY_UP) keyUp = true;
    if (key == KEY_S || key == KEY_DOWN) keyDown = true;
    if (key == KEY_A || key == KEY_LEFT) keyLeft = true;
    if (key == KEY_D || key == KEY_RIGHT) keyRight = true;
    if (key == KEY_SPACE) keyJump = true;
    if (key == KEY_E || key == KEY_ENTER) keyAction = true;
    if (key == KEY_F1) showDebugPanel = !showDebugPanel;
    if (key == KEY_R) gameWorld.init();
}

void KnightLoreApp::keyReleased(uint32_t key) {
    if (key == KEY_W || key == KEY_UP) keyUp = false;
    if (key == KEY_S || key == KEY_DOWN) keyDown = false;
    if (key == KEY_A || key == KEY_LEFT) keyLeft = false;
    if (key == KEY_D || key == KEY_RIGHT) keyRight = false;
    if (key == KEY_SPACE) keyJump = false;
    if (key == KEY_E || key == KEY_ENTER) keyAction = false;
}

void KnightLoreApp::OnUpdateUIOverlay(vks::UIOverlay* overlay) {
    gameHUD.render(overlay, gameWorld, showDebugPanel);
}
