/*
* Render pipeline implementation for Knight Lore: Vulkan 1.3 Edition
*/

#include "RenderPipeline.hpp"

void RenderPipeline::init(VkDevice dev, VkPhysicalDevice physDev) {
    device = dev;
    (void)physDev;
}

void RenderPipeline::cleanup() {
}
