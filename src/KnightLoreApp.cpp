#include "KnightLoreApp.hpp"
#include <algorithm>
#include <cmath>

KnightLoreApp::KnightLoreApp() : VulkanExampleBase() {
    apiVersion = VK_API_VERSION_1_3;
    title = "Knight Lore: Vulkan 1.3 Edition";
    name = "knightlore";
    useDynamicRendering = false; // Base renderPass reserved for final swapchain + UIOverlay; scene uses Vulkan 1.3 vkCmdBeginRendering

    camera.type = Camera::CameraType::lookat;
    camera.setPerspective(26.0f, (float)width / (float)height, 0.5f, 128.0f);
    camera.setRotation(glm::vec3(-35.264f, -45.0f, 0.0f));
    camera.setPosition(glm::vec3(0.0f, 0.0f, -22.0f));

    settings.overlay = true;
    gameWorld.init(false);
}

KnightLoreApp::~KnightLoreApp() {
    if (device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device);
        renderPipeline.cleanup();
    }
}

void KnightLoreApp::getEnabledFeatures() {
    VkPhysicalDeviceVulkan13Features supported13{};
    supported13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;

    VkPhysicalDeviceVulkan12Features supported12{};
    supported12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    supported12.pNext = &supported13;

    VkPhysicalDeviceFeatures2 features2{};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &supported12;
    vkGetPhysicalDeviceFeatures2(physicalDevice, &features2);

    enabledFeatures13 = {};
    enabledFeatures13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    enabledFeatures13.dynamicRendering = supported13.dynamicRendering;
    enabledFeatures13.synchronization2 = supported13.synchronization2;
    enabledFeatures13.maintenance4 = supported13.maintenance4;

    enabledFeatures12 = {};
    enabledFeatures12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    enabledFeatures12.pNext = &enabledFeatures13;
    enabledFeatures12.descriptorIndexing = supported12.descriptorIndexing;
    enabledFeatures12.scalarBlockLayout = supported12.scalarBlockLayout;
    enabledFeatures12.drawIndirectCount = supported12.drawIndirectCount;
    enabledFeatures12.bufferDeviceAddress = supported12.bufferDeviceAddress;

    deviceCreatepNextChain = &enabledFeatures12;

    if (deviceFeatures.samplerAnisotropy) enabledFeatures.samplerAnisotropy = VK_TRUE;
    if (deviceFeatures.multiDrawIndirect) enabledFeatures.multiDrawIndirect = VK_TRUE;
    if (deviceFeatures.independentBlend)  enabledFeatures.independentBlend = VK_TRUE;

    supportsDrawIndirectCount = (supported12.drawIndirectCount == VK_TRUE) && (deviceFeatures.multiDrawIndirect == VK_TRUE);
}

void KnightLoreApp::prepare() {
    VulkanExampleBase::prepare();

    renderPipeline.init(
        vulkanDevice,
        queue,
        renderPass,
        swapChain.colorFormat,
        depthFormat,
        width,
        height,
        getShadersPath() + "knightlore/",
        supportsDrawIndirectCount
    );

    prepared = true;
}

void KnightLoreApp::windowResized() {
    if (!prepared) return;
    renderPipeline.resize(width, height);
    camera.updateAspectRatio((float)width / (float)height);
}

void KnightLoreApp::render() {
    if (!prepared) return;

    VulkanExampleBase::prepareFrame();

    float dt = std::min(std::max(frameTimer, 0.0005f), 0.05f);

    if (restartRequested) {
        gameWorld.init(true);
        restartRequested = false;
    }
    if (toggleFormRequested) {
        gameWorld.forceToggleForm();
        toggleFormRequested = false;
    }

    if (!paused) {
        gameWorld.update(
            dt,
            camera.keys.up,
            camera.keys.down,
            camera.keys.left,
            camera.keys.right,
            jumpTriggered,
            actionTriggered,
            renderSettings
        );
    }
    jumpTriggered = false;
    actionTriggered = false;

    // Build isometric view/projection matrices
    glm::mat4 proj = glm::perspective(glm::radians(26.0f), (float)width / (float)height, 0.5f, 128.0f);
    proj[1][1] *= -1.0f;

    glm::mat4 view;
    glm::vec3 camPos;
    if (renderSettings.freeCamera) {
        view = camera.matrices.view;
        camPos = glm::vec3(glm::inverse(view)[3]);
    } else {
        glm::vec3 target = gameWorld.player.position * 0.16f + glm::vec3(0.0f, 1.15f, 0.0f);
        if (gameWorld.cameraShake > 0.0f) {
            float t = gameWorld.totalElapsedTime * 45.0f;
            target.x += std::sin(t) * gameWorld.cameraShake * 0.25f;
            target.y += std::cos(t * 1.3f) * gameWorld.cameraShake * 0.20f;
        }
        camPos = target + glm::vec3(15.0f, 13.8f, 15.0f);
        view = glm::lookAt(camPos, target, glm::vec3(0.0f, 1.0f, 0.0f));
    }

    VkCommandBuffer cmdBuf = drawCmdBuffers[currentBuffer];
    VkCommandBufferBeginInfo cmdBeginInfo{};
    cmdBeginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    VK_CHECK_RESULT(vkBeginCommandBuffer(cmdBuf, &cmdBeginInfo));

    renderPipeline.recordFrame(
        cmdBuf,
        frameBuffers[currentImageIndex],
        renderPass,
        width,
        height,
        dt,
        gameWorld,
        renderSettings,
        view,
        proj,
        camPos,
        [this](VkCommandBuffer cmd) {
            this->drawUI(cmd);
        }
    );

    VK_CHECK_RESULT(vkEndCommandBuffer(cmdBuf));
    VulkanExampleBase::submitFrame();
}

void KnightLoreApp::keyPressed(uint32_t key) {
    if (key == KEY_SPACE) {
        jumpTriggered = true;
    } else if (key == KEY_F) {
        actionTriggered = true;
    } else if (key == KEY_B) {
        renderSettings.zxRetroMode = !renderSettings.zxRetroMode;
    } else if (key == KEY_T) {
        toggleFormRequested = true;
    } else if (key == KEY_N) {
        restartRequested = true;
    } else if (key == KEY_O) {
        renderSettings.freeCamera = !renderSettings.freeCamera;
    }
}

void KnightLoreApp::OnUpdateUIOverlay(vks::UIOverlay* overlay) {
    gameHUD.updateOverlay(
        overlay,
        gameWorld,
        renderSettings,
        width,
        height,
        restartRequested,
        toggleFormRequested
    );
}
