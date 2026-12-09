/*
* Vulkan 1.3 Synchronization2 and Dynamic Rendering helper utilities
* Knight Lore: Vulkan 1.3 Edition
*/

#pragma once

#include <vulkan/vulkan.h>
#include <vector>

namespace vksync2 {

inline VkImageMemoryBarrier2 imageBarrier(
    VkImage image,
    VkAccessFlags2 srcAccessMask,
    VkAccessFlags2 dstAccessMask,
    VkImageLayout oldLayout,
    VkImageLayout newLayout,
    VkImageAspectFlags aspectMask,
    uint32_t baseMipLevel = 0,
    uint32_t levelCount = 1,
    uint32_t baseArrayLayer = 0,
    uint32_t layerCount = 1)
{
    VkImageMemoryBarrier2 barrier{
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .pNext = nullptr,
        .srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
        .srcAccessMask = srcAccessMask,
        .dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
        .dstAccessMask = dstAccessMask,
        .oldLayout = oldLayout,
        .newLayout = newLayout,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = image,
        .subresourceRange = {
            .aspectMask = aspectMask,
            .baseMipLevel = baseMipLevel,
            .levelCount = levelCount,
            .baseArrayLayer = baseArrayLayer,
            .layerCount = layerCount
        }
    };
    return barrier;
}

inline void insertImageBarrier(
    VkCommandBuffer cmdbuf,
    VkImage image,
    VkAccessFlags2 srcAccessMask,
    VkAccessFlags2 dstAccessMask,
    VkImageLayout oldLayout,
    VkImageLayout newLayout,
    VkImageAspectFlags aspectMask,
    uint32_t baseMipLevel = 0,
    uint32_t levelCount = 1,
    uint32_t baseArrayLayer = 0,
    uint32_t layerCount = 1)
{
    VkImageMemoryBarrier2 barrier = imageBarrier(
        image, srcAccessMask, dstAccessMask, oldLayout, newLayout, aspectMask,
        baseMipLevel, levelCount, baseArrayLayer, layerCount);

    VkDependencyInfo dependencyInfo{
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .pNext = nullptr,
        .dependencyFlags = 0,
        .memoryBarrierCount = 0,
        .pMemoryBarriers = nullptr,
        .bufferMemoryBarrierCount = 0,
        .pBufferMemoryBarriers = nullptr,
        .imageMemoryBarrierCount = 1,
        .pImageMemoryBarriers = &barrier
    };

    vkCmdPipelineBarrier2(cmdbuf, &dependencyInfo);
}

inline VkBufferMemoryBarrier2 bufferBarrier(
    VkBuffer buffer,
    VkAccessFlags2 srcAccessMask,
    VkAccessFlags2 dstAccessMask,
    VkDeviceSize offset = 0,
    VkDeviceSize size = VK_WHOLE_SIZE)
{
    VkBufferMemoryBarrier2 barrier{
        .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2,
        .pNext = nullptr,
        .srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
        .srcAccessMask = srcAccessMask,
        .dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
        .dstAccessMask = dstAccessMask,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .buffer = buffer,
        .offset = offset,
        .size = size
    };
    return barrier;
}

inline void insertBufferBarrier(
    VkCommandBuffer cmdbuf,
    VkBuffer buffer,
    VkAccessFlags2 srcAccessMask,
    VkAccessFlags2 dstAccessMask,
    VkDeviceSize offset = 0,
    VkDeviceSize size = VK_WHOLE_SIZE)
{
    VkBufferMemoryBarrier2 barrier = bufferBarrier(buffer, srcAccessMask, dstAccessMask, offset, size);

    VkDependencyInfo dependencyInfo{
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .pNext = nullptr,
        .dependencyFlags = 0,
        .memoryBarrierCount = 0,
        .pMemoryBarriers = nullptr,
        .bufferMemoryBarrierCount = 1,
        .pBufferMemoryBarriers = &barrier,
        .imageMemoryBarrierCount = 0,
        .pImageMemoryBarriers = nullptr
    };

    vkCmdPipelineBarrier2(cmdbuf, &dependencyInfo);
}

} // namespace vksync2
