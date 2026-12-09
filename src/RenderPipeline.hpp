/*
* Render pipeline wrapper for Knight Lore: Vulkan 1.3 Edition
*/

#pragma once

#include <vulkan/vulkan.h>
#include "VulkanDevice.h"

class RenderPipeline {
public:
    VkDevice device{VK_NULL_HANDLE};

    void init(VkDevice dev, VkPhysicalDevice physDev);
    void cleanup();
};
