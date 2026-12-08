#pragma once

#include "VulkanDevice.h"
#include <vulkan/vulkan.h>
#include <glm/glm.hpp>
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <cstring>

struct GpuTexture {
    VkImage image{ VK_NULL_HANDLE };
    VkDeviceMemory memory{ VK_NULL_HANDLE };
    VkImageView view{ VK_NULL_HANDLE };
    VkSampler sampler{ VK_NULL_HANDLE };

    void destroy(VkDevice device) {
        if (sampler) vkDestroySampler(device, sampler, nullptr);
        if (view) vkDestroyImageView(device, view, nullptr);
        if (image) vkDestroyImage(device, image, nullptr);
        if (memory) vkFreeMemory(device, memory, nullptr);
        sampler = VK_NULL_HANDLE;
        view = VK_NULL_HANDLE;
        image = VK_NULL_HANDLE;
        memory = VK_NULL_HANDLE;
    }
};

class ProceduralTextures {
public:
    static constexpr uint32_t TEX_SIZE = 256;
    static constexpr uint32_t MIP_LEVELS = 9; // 256 -> 128 -> ... -> 1

    enum class Kind { Dirt, Grass, Rock, Bark };

private:
    static float hash2(int x, int y, int seed) {
        uint32_t h = static_cast<uint32_t>(x * 374761393 + y * 668265263 + seed * 1442695041);
        h = (h ^ (h >> 13)) * 1274126177u;
        return static_cast<float>((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
    }

    static float tileNoise(float u, float v, int period, int seed) {
        float x = u * period;
        float y = v * period;
        int ix = static_cast<int>(std::floor(x));
        int iy = static_cast<int>(std::floor(y));
        float fx = x - ix;
        float fy = y - iy;
        float ux = fx * fx * (3.0f - 2.0f * fx);
        float uy = fy * fy * (3.0f - 2.0f * fy);

        auto wrap = [period](int c) {
            int r = c % period;
            return (r < 0) ? (r + period) : r;
        };

        int x0 = wrap(ix), x1 = wrap(ix + 1);
        int y0 = wrap(iy), y1 = wrap(iy + 1);

        float a = hash2(x0, y0, seed);
        float b = hash2(x1, y0, seed);
        float c = hash2(x0, y1, seed);
        float d = hash2(x1, y1, seed);

        return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy;
    }

    static float tileFbm(float u, float v, int basePeriod, int octaves, int seed) {
        float sum = 0.0f;
        float amp = 0.5f;
        float norm = 0.0f;
        int p = basePeriod;
        for (int i = 0; i < octaves; ++i) {
            sum += amp * tileNoise(u, v, p, seed + i * 31);
            norm += amp;
            p *= 2;
            amp *= 0.5f;
        }
        return sum / norm;
    }

    static void uploadMipmappedTexture(vks::VulkanDevice* vulkanDevice, VkQueue queue, VkCommandPool cmdPool,
                                       const std::vector<uint8_t>& mip0RGBA, bool isNormalMap,
                                       float maxAniso, GpuTexture& outTex) {
        VkDevice device = vulkanDevice->logicalDevice;

        // Generujemy wszystkie poziomy mipmap w pamięci CPU
        std::vector<std::vector<uint8_t>> mips(MIP_LEVELS);
        mips[0] = mip0RGBA;

        uint32_t w = TEX_SIZE, h = TEX_SIZE;
        size_t totalBytes = mips[0].size();
        for (uint32_t m = 1; m < MIP_LEVELS; ++m) {
            uint32_t nw = std::max(1u, w / 2);
            uint32_t nh = std::max(1u, h / 2);
            mips[m].resize(nw * nh * 4);
            const auto& prev = mips[m - 1];
            auto& curr = mips[m];

            for (uint32_t y = 0; y < nh; ++y) {
                for (uint32_t x = 0; x < nw; ++x) {
                    uint32_t px = std::min(w - 1, x * 2);
                    uint32_t py = std::min(h - 1, y * 2);
                    uint32_t px1 = std::min(w - 1, px + 1);
                    uint32_t py1 = std::min(h - 1, py + 1);

                    uint32_t idx[4] = {
                        (py * w + px) * 4, (py * w + px1) * 4,
                        (py1 * w + px) * 4, (py1 * w + px1) * 4
                    };

                    float c[4]{ 0, 0, 0, 0 };
                    for (int k = 0; k < 4; ++k) {
                        for (int ch = 0; ch < 4; ++ch) {
                            c[ch] += prev[idx[k] + ch] * 0.25f;
                        }
                    }

                    if (isNormalMap) {
                        glm::vec3 n(c[0] / 255.0f * 2.0f - 1.0f,
                                    c[1] / 255.0f * 2.0f - 1.0f,
                                    c[2] / 255.0f * 2.0f - 1.0f);
                        if (glm::length(n) > 1e-5f) n = glm::normalize(n);
                        c[0] = (n.x * 0.5f + 0.5f) * 255.0f;
                        c[1] = (n.y * 0.5f + 0.5f) * 255.0f;
                        c[2] = (n.z * 0.5f + 0.5f) * 255.0f;
                    }

                    uint32_t outIdx = (y * nw + x) * 4;
                    for (int ch = 0; ch < 4; ++ch) {
                        curr[outIdx + ch] = static_cast<uint8_t>(std::clamp(c[ch], 0.0f, 255.0f));
                    }
                }
            }
            w = nw;
            h = nh;
            totalBytes += curr.size();
        }

        // Bufor staging
        vks::Buffer staging;
        VK_CHECK_RESULT(vulkanDevice->createBuffer(
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &staging,
            totalBytes));
        VK_CHECK_RESULT(staging.map());

        std::vector<VkBufferImageCopy> copyRegions(MIP_LEVELS);
        size_t offset = 0;
        w = TEX_SIZE;
        h = TEX_SIZE;
        for (uint32_t m = 0; m < MIP_LEVELS; ++m) {
            std::memcpy(static_cast<uint8_t*>(staging.mapped) + offset, mips[m].data(), mips[m].size());
            copyRegions[m] = {};
            copyRegions[m].bufferOffset = offset;
            copyRegions[m].imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, m, 0, 1 };
            copyRegions[m].imageExtent = { w, h, 1 };
            offset += mips[m].size();
            w = std::max(1u, w / 2);
            h = std::max(1u, h / 2);
        }

        // Obraz docelowy DEVICE_LOCAL
        VkImageCreateInfo imgCI{};
        imgCI.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imgCI.imageType = VK_IMAGE_TYPE_2D;
        imgCI.format = VK_FORMAT_R8G8B8A8_UNORM;
        imgCI.extent = { TEX_SIZE, TEX_SIZE, 1 };
        imgCI.mipLevels = MIP_LEVELS;
        imgCI.arrayLayers = 1;
        imgCI.samples = VK_SAMPLE_COUNT_1_BIT;
        imgCI.tiling = VK_IMAGE_TILING_OPTIMAL;
        imgCI.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        imgCI.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        VK_CHECK_RESULT(vkCreateImage(device, &imgCI, nullptr, &outTex.image));

        VkMemoryRequirements memReqs{};
        vkGetImageMemoryRequirements(device, outTex.image, &memReqs);
        VkMemoryAllocateInfo memAI{};
        memAI.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        memAI.allocationSize = memReqs.size;
        memAI.memoryTypeIndex = vulkanDevice->getMemoryType(memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VK_CHECK_RESULT(vkAllocateMemory(device, &memAI, nullptr, &outTex.memory));
        VK_CHECK_RESULT(vkBindImageMemory(device, outTex.image, outTex.memory, 0));

        // Jednorazowy command buffer kopiujący wszystkie mipy
        VkCommandBufferAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = cmdPool;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = 1;

        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VK_CHECK_RESULT(vkAllocateCommandBuffers(device, &allocInfo, &cmd));

        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VK_CHECK_RESULT(vkBeginCommandBuffer(cmd, &beginInfo));

        VkImageMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = outTex.image;
        barrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, MIP_LEVELS, 0, 1 };
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);

        vkCmdCopyBufferToImage(cmd, staging.buffer, outTex.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, MIP_LEVELS, copyRegions.data());

        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);

        VK_CHECK_RESULT(vkEndCommandBuffer(cmd));

        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmd;
        VK_CHECK_RESULT(vkQueueSubmit(queue, 1, &submitInfo, VK_NULL_HANDLE));
        VK_CHECK_RESULT(vkQueueWaitIdle(queue));

        vkFreeCommandBuffers(device, cmdPool, 1, &cmd);
        staging.destroy();

        VkImageViewCreateInfo viewCI{};
        viewCI.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewCI.image = outTex.image;
        viewCI.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewCI.format = VK_FORMAT_R8G8B8A8_UNORM;
        viewCI.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, MIP_LEVELS, 0, 1 };
        VK_CHECK_RESULT(vkCreateImageView(device, &viewCI, nullptr, &outTex.view));

        VkSamplerCreateInfo samplerCI{};
        samplerCI.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerCI.magFilter = VK_FILTER_LINEAR;
        samplerCI.minFilter = VK_FILTER_LINEAR;
        samplerCI.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        samplerCI.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerCI.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerCI.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        samplerCI.maxLod = static_cast<float>(MIP_LEVELS);
        samplerCI.anisotropyEnable = (maxAniso > 1.0f) ? VK_TRUE : VK_FALSE;
        samplerCI.maxAnisotropy = maxAniso;
        VK_CHECK_RESULT(vkCreateSampler(device, &samplerCI, nullptr, &outTex.sampler));
    }

public:
    static void createMaterialPair(vks::VulkanDevice* vulkanDevice, VkQueue queue, VkCommandPool cmdPool,
                                   Kind kind, float maxAniso, GpuTexture& outAlbedo, GpuTexture& outNormalRough) {
        std::vector<float> heightMap(TEX_SIZE * TEX_SIZE);
        std::vector<float> roughMap(TEX_SIZE * TEX_SIZE);
        std::vector<uint8_t> albedoRGBA(TEX_SIZE * TEX_SIZE * 4);
        std::vector<uint8_t> normalRGBA(TEX_SIZE * TEX_SIZE * 4);

        for (uint32_t y = 0; y < TEX_SIZE; ++y) {
            float v = static_cast<float>(y) / TEX_SIZE;
            for (uint32_t x = 0; x < TEX_SIZE; ++x) {
                float u = static_cast<float>(x) / TEX_SIZE;
                uint32_t i = y * TEX_SIZE + x;

                glm::vec3 col(0.5f);
                float h = 0.5f;
                float rough = 0.85f;

                if (kind == Kind::Dirt) {
                    float f1 = tileFbm(u, v, 6, 4, 11);
                    float pebbles = std::pow(tileNoise(u, v, 28, 17), 3.0f);
                    float ruts = std::sin(u * 6.2831853f * 3.0f + f1 * 2.2f) * 0.5f + 0.5f;
                    h = f1 * 0.55f + ruts * 0.20f + pebbles * 0.45f;
                    rough = std::clamp(0.42f + f1 * 0.35f + pebbles * 0.25f - ruts * 0.12f, 0.28f, 0.96f);

                    glm::vec3 dampMud(0.20f, 0.13f, 0.08f);
                    glm::vec3 drySoil(0.43f, 0.29f, 0.18f);
                    glm::vec3 pebbleCol(0.48f, 0.46f, 0.42f);
                    col = glm::mix(dampMud, drySoil, f1);
                    col = glm::mix(col, pebbleCol, pebbles * 0.85f);
                } else if (kind == Kind::Grass) {
                    float f1 = tileFbm(u, v, 8, 4, 43);
                    float blades = tileNoise(u * 1.0f + f1 * 0.1f, v * 2.0f, 36, 59);
                    float moss = tileFbm(u, v, 4, 3, 71);
                    h = f1 * 0.45f + blades * 0.55f;
                    rough = std::clamp(0.75f + blades * 0.20f, 0.60f, 0.98f);

                    glm::vec3 deepGrass(0.10f, 0.22f, 0.07f);
                    glm::vec3 lushGrass(0.24f, 0.39f, 0.13f);
                    glm::vec3 dryNeedles(0.32f, 0.25f, 0.11f);
                    col = glm::mix(deepGrass, lushGrass, blades);
                    col = glm::mix(col, dryNeedles, std::max(0.0f, moss - 0.55f) * 1.4f);
                } else if (kind == Kind::Rock) {
                    float strata = tileFbm(u * 1.0f, v * 2.5f, 6, 4, 97);
                    float cracks = std::abs(tileFbm(u, v, 8, 4, 109) * 2.0f - 1.0f);
                    float grit = tileNoise(u, v, 32, 127);
                    h = strata * 0.50f + cracks * 0.45f + grit * 0.15f;
                    rough = std::clamp(0.48f + (1.0f - cracks) * 0.40f, 0.38f, 0.95f);

                    glm::vec3 darkCrevice(0.18f, 0.18f, 0.20f);
                    glm::vec3 granite(0.46f, 0.46f, 0.48f);
                    glm::vec3 lichen(0.34f, 0.38f, 0.26f);
                    col = glm::mix(darkCrevice, granite, std::clamp(cracks * 1.3f, 0.0f, 1.0f));
                    col = glm::mix(col, lichen, std::max(0.0f, strata - 0.62f) * 1.5f);
                } else { // Bark
                    float furrows = std::abs(std::sin(u * 6.2831853f * 10.0f + tileFbm(u, v, 4, 3, 151) * 4.5f));
                    float knots = tileFbm(u, v, 12, 3, 163);
                    h = furrows * 0.72f + knots * 0.28f;
                    rough = std::clamp(0.78f + (1.0f - furrows) * 0.20f, 0.70f, 0.98f);

                    glm::vec3 barkDeep(0.13f, 0.08f, 0.05f);
                    glm::vec3 barkRidge(0.33f, 0.21f, 0.13f);
                    col = glm::mix(barkDeep, barkRidge, furrows * 0.85f + knots * 0.15f);
                }

                heightMap[i] = h;
                roughMap[i] = rough;
                albedoRGBA[i * 4 + 0] = static_cast<uint8_t>(std::clamp(col.r * 255.0f, 0.0f, 255.0f));
                albedoRGBA[i * 4 + 1] = static_cast<uint8_t>(std::clamp(col.g * 255.0f, 0.0f, 255.0f));
                albedoRGBA[i * 4 + 2] = static_cast<uint8_t>(std::clamp(col.b * 255.0f, 0.0f, 255.0f));
                albedoRGBA[i * 4 + 3] = 255;
            }
        }

        // Wyliczamy normal mapę z heightmapy (filtr Sobela) + pakujemy roughness do kanału Alpha
        float normalStrength = (kind == Kind::Rock || kind == Kind::Bark) ? 3.2f : 2.1f;
        for (uint32_t y = 0; y < TEX_SIZE; ++y) {
            uint32_t ym = (y + TEX_SIZE - 1) % TEX_SIZE;
            uint32_t yp = (y + 1) % TEX_SIZE;
            for (uint32_t x = 0; x < TEX_SIZE; ++x) {
                uint32_t xm = (x + TEX_SIZE - 1) % TEX_SIZE;
                uint32_t xp = (x + 1) % TEX_SIZE;

                float dX = heightMap[y * TEX_SIZE + xp] - heightMap[y * TEX_SIZE + xm];
                float dY = heightMap[yp * TEX_SIZE + x]  - heightMap[ym * TEX_SIZE + x];
                glm::vec3 n = glm::normalize(glm::vec3(-dX * normalStrength, -dY * normalStrength, 1.0f));

                uint32_t i = y * TEX_SIZE + x;
                normalRGBA[i * 4 + 0] = static_cast<uint8_t>(std::clamp((n.x * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
                normalRGBA[i * 4 + 1] = static_cast<uint8_t>(std::clamp((n.y * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
                normalRGBA[i * 4 + 2] = static_cast<uint8_t>(std::clamp((n.z * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f));
                normalRGBA[i * 4 + 3] = static_cast<uint8_t>(std::clamp(roughMap[i] * 255.0f, 0.0f, 255.0f));
            }
        }

        uploadMipmappedTexture(vulkanDevice, queue, cmdPool, albedoRGBA, false, maxAniso, outAlbedo);
        uploadMipmappedTexture(vulkanDevice, queue, cmdPool, normalRGBA, true, maxAniso, outNormalRough);
    }
};
