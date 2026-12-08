#include "vulkanexamplebase.h"
#include "TextureGen.hpp"
#include "Terrain.hpp"
#include "BikePhysics.hpp"

#include <array>
#include <algorithm>
#include <cstring>

class VulkanExample : public VulkanExampleBase {
public:
    static constexpr uint32_t SHADOW_MAP_DIM = 2048;
    static constexpr uint32_t MAX_PARTICLES = 1024;
    static constexpr VkFormat HDR_FORMAT = VK_FORMAT_R16G16B16A16_SFLOAT;

    struct MeshBuffers {
        vks::Buffer vertex;
        vks::Buffer index;
        uint32_t indexCount{ 0 };
        void destroy() {
            vertex.destroy();
            index.destroy();
        }
    };

    struct InstancedMesh {
        MeshBuffers mesh;
        vks::Buffer instances;
        uint32_t instanceCount{ 0 };
        void destroy() {
            mesh.destroy();
            instances.destroy();
        }
    };

    struct DustParticle {
        glm::vec4 posLife;
        glm::vec4 velSize;
        glm::vec4 color;
    };

    struct RenderTarget {
        VkImage image{ VK_NULL_HANDLE };
        VkDeviceMemory memory{ VK_NULL_HANDLE };
        VkImageView view{ VK_NULL_HANDLE };
        VkSampler sampler{ VK_NULL_HANDLE };
        uint32_t width{ 0 };
        uint32_t height{ 0 };
        VkImageLayout currentLayout{ VK_IMAGE_LAYOUT_UNDEFINED };

        void destroy(VkDevice device) {
            if (sampler) vkDestroySampler(device, sampler, nullptr);
            if (view) vkDestroyImageView(device, view, nullptr);
            if (image) vkDestroyImage(device, image, nullptr);
            if (memory) vkFreeMemory(device, memory, nullptr);
            sampler = VK_NULL_HANDLE;
            view = VK_NULL_HANDLE;
            image = VK_NULL_HANDLE;
            memory = VK_NULL_HANDLE;
            currentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        }
    };

    // Vulkan 1.3 Dynamic Rendering + Synchronization2
    VkPhysicalDeviceVulkan13Features enabledFeatures13{};
    PFN_vkCmdBeginRendering pfnCmdBeginRendering{ nullptr };
    PFN_vkCmdEndRendering pfnCmdEndRendering{ nullptr };
    PFN_vkCmdPipelineBarrier2 pfnCmdPipelineBarrier2{ nullptr };

    // Meshe sceny
    MeshBuffers terrainMesh;
    MeshBuffers mountainsMesh;
    MeshBuffers gatesMesh;
    MeshBuffers bikeMesh;
    MeshBuffers riderMesh;

    InstancedMesh treesMesh;
    InstancedMesh rocksMesh;
    InstancedMesh bushesMesh;
    InstancedMesh grassTuftsMesh;
    InstancedMesh spectatorsMesh;

    // 8 proceduralnych tekstur PBR (albedo + normal/roughness)
    GpuTexture dirtAlbedo, dirtNormal;
    GpuTexture grassAlbedo, grassNormal;
    GpuTexture rockAlbedo, rockNormal;
    GpuTexture barkAlbedo, barkNormal;

    // GPU Cząsteczki
    vks::Buffer particleBuffer;

    struct UniformData {
        glm::mat4 projection;
        glm::mat4 view;
        glm::mat4 invViewProj;
        glm::mat4 lightSpaceMatrix;
        glm::vec4 cameraPos;
        glm::vec4 sunDir;
        glm::vec4 shadowParams;
        glm::vec4 emitterPos;
        glm::vec4 emitterVel;
        glm::vec4 renderParams;
    } uniformData;

    std::array<vks::Buffer, maxConcurrentFrames> uniformBuffers;

    // Render targets
    VkFormat depthFormat{ VK_FORMAT_D32_SFLOAT };
    bool shadowLinearFilter{ false };
    RenderTarget shadowTarget;
    RenderTarget hdrColorTarget;
    RenderTarget hdrDepthTarget;
    RenderTarget bloomTargetA;
    RenderTarget bloomTargetB;

    // Layouts & Descriptor Sets
    VkDescriptorSetLayout shadowSetLayout{ VK_NULL_HANDLE };
    VkPipelineLayout shadowPipelineLayout{ VK_NULL_HANDLE };
    std::array<VkDescriptorSet, maxConcurrentFrames> shadowSets{};

    VkDescriptorSetLayout computeSetLayout{ VK_NULL_HANDLE };
    VkPipelineLayout computePipelineLayout{ VK_NULL_HANDLE };
    std::array<VkDescriptorSet, maxConcurrentFrames> computeSets{};

    VkDescriptorSetLayout sceneSetLayout{ VK_NULL_HANDLE };
    VkPipelineLayout scenePipelineLayout{ VK_NULL_HANDLE };
    std::array<VkDescriptorSet, maxConcurrentFrames> sceneSets{};

    VkDescriptorSetLayout postSetLayout{ VK_NULL_HANDLE };
    VkPipelineLayout postPipelineLayout{ VK_NULL_HANDLE };
    std::array<VkDescriptorSet, maxConcurrentFrames> bloomExtractSets{};
    std::array<VkDescriptorSet, maxConcurrentFrames> bloomBlurHSets{};
    std::array<VkDescriptorSet, maxConcurrentFrames> bloomBlurVSets{};
    std::array<VkDescriptorSet, maxConcurrentFrames> compositeSets{};

    // Pipelines
    VkPipeline shadowPipeline{ VK_NULL_HANDLE };
    VkPipeline shadowInstancedPipeline{ VK_NULL_HANDLE };
    VkPipeline computeParticlesPipeline{ VK_NULL_HANDLE };
    VkPipeline scenePipeline{ VK_NULL_HANDLE };
    VkPipeline sceneInstancedPipeline{ VK_NULL_HANDLE };
    VkPipeline skyPipeline{ VK_NULL_HANDLE };
    VkPipeline particlePipeline{ VK_NULL_HANDLE };
    VkPipeline bloomExtractPipeline{ VK_NULL_HANDLE };
    VkPipeline bloomBlurPipeline{ VK_NULL_HANDLE };
    VkPipeline compositePipeline{ VK_NULL_HANDLE };

    // Symulacja i ustawienia graficzne
    Terrain terrain;
    BikeParams bikeParams;
    BikeState bike;

    bool chaseCamera{ true };
    bool jumpQueued{ false };
    bool enableShadows{ true };
    bool enableBloom{ true };
    bool enableGodRays{ true };
    bool enableFXAA{ true };
    bool enableParticles{ true };
    bool enableWind{ true };

    float sunElevation{ 24.0f };
    float sunAzimuth{ -32.0f };
    float bloomStrength{ 0.42f };
    float godRayStrength{ 0.65f };
    float elapsedTime{ 0.0f };
    float lastDt{ 0.016f };
    float baseFov{ 68.0f };
    float maxFov{ 94.0f };
    glm::vec3 smoothedCamPos{ 0.0f };
    glm::vec3 smoothedLookAt{ 0.0f };
    bool camInitialized{ false };

    VulkanExample() : VulkanExampleBase() {
        title = "Vulkan 1.3 Bike Downhill Simulator (HDR + PBR + Compute + God Rays)";
        defaultClearColor = { { 0.0f, 0.0f, 0.0f, 1.0f } };
        settings.overlay = true;
        camera.type = Camera::CameraType::firstperson;

        apiVersion = VK_API_VERSION_1_3;
        enabledFeatures13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
        enabledFeatures13.dynamicRendering = VK_TRUE;
        enabledFeatures13.synchronization2 = VK_TRUE;
        deviceCreatepNextChain = &enabledFeatures13;
    }

    ~VulkanExample() override {
        if (device) {
            vkDeviceWaitIdle(device);

            vkDestroyPipeline(device, shadowPipeline, nullptr);
            vkDestroyPipeline(device, shadowInstancedPipeline, nullptr);
            vkDestroyPipeline(device, computeParticlesPipeline, nullptr);
            vkDestroyPipeline(device, scenePipeline, nullptr);
            vkDestroyPipeline(device, sceneInstancedPipeline, nullptr);
            vkDestroyPipeline(device, skyPipeline, nullptr);
            vkDestroyPipeline(device, particlePipeline, nullptr);
            vkDestroyPipeline(device, bloomExtractPipeline, nullptr);
            vkDestroyPipeline(device, bloomBlurPipeline, nullptr);
            vkDestroyPipeline(device, compositePipeline, nullptr);

            vkDestroyPipelineLayout(device, shadowPipelineLayout, nullptr);
            vkDestroyPipelineLayout(device, computePipelineLayout, nullptr);
            vkDestroyPipelineLayout(device, scenePipelineLayout, nullptr);
            vkDestroyPipelineLayout(device, postPipelineLayout, nullptr);

            vkDestroyDescriptorSetLayout(device, shadowSetLayout, nullptr);
            vkDestroyDescriptorSetLayout(device, computeSetLayout, nullptr);
            vkDestroyDescriptorSetLayout(device, sceneSetLayout, nullptr);
            vkDestroyDescriptorSetLayout(device, postSetLayout, nullptr);

            shadowTarget.destroy(device);
            hdrColorTarget.destroy(device);
            hdrDepthTarget.destroy(device);
            bloomTargetA.destroy(device);
            bloomTargetB.destroy(device);

            dirtAlbedo.destroy(device);   dirtNormal.destroy(device);
            grassAlbedo.destroy(device);  grassNormal.destroy(device);
            rockAlbedo.destroy(device);   rockNormal.destroy(device);
            barkAlbedo.destroy(device);   barkNormal.destroy(device);

            terrainMesh.destroy();
            mountainsMesh.destroy();
            gatesMesh.destroy();
            bikeMesh.destroy();
            riderMesh.destroy();
            treesMesh.destroy();
            rocksMesh.destroy();
            bushesMesh.destroy();
            grassTuftsMesh.destroy();
            spectatorsMesh.destroy();
            particleBuffer.destroy();

            for (auto& buf : uniformBuffers) {
                buf.destroy();
            }
        }
    }

    void getEnabledFeatures() override {
        if (deviceFeatures.samplerAnisotropy) {
            enabledFeatures.samplerAnisotropy = VK_TRUE;
        }
    }

    void loadVulkan13Functions() {
        pfnCmdBeginRendering = reinterpret_cast<PFN_vkCmdBeginRendering>(vkGetDeviceProcAddr(device, "vkCmdBeginRendering"));
        if (!pfnCmdBeginRendering) {
            pfnCmdBeginRendering = reinterpret_cast<PFN_vkCmdBeginRendering>(vkGetDeviceProcAddr(device, "vkCmdBeginRenderingKHR"));
        }
        pfnCmdEndRendering = reinterpret_cast<PFN_vkCmdEndRendering>(vkGetDeviceProcAddr(device, "vkCmdEndRendering"));
        if (!pfnCmdEndRendering) {
            pfnCmdEndRendering = reinterpret_cast<PFN_vkCmdEndRendering>(vkGetDeviceProcAddr(device, "vkCmdEndRenderingKHR"));
        }
        pfnCmdPipelineBarrier2 = reinterpret_cast<PFN_vkCmdPipelineBarrier2>(vkGetDeviceProcAddr(device, "vkCmdPipelineBarrier2"));
        if (!pfnCmdPipelineBarrier2) {
            pfnCmdPipelineBarrier2 = reinterpret_cast<PFN_vkCmdPipelineBarrier2>(vkGetDeviceProcAddr(device, "vkCmdPipelineBarrier2KHR"));
        }
    }

    void uploadMesh(const std::vector<DownhillVertex>& verts, const std::vector<uint32_t>& inds, MeshBuffers& out) {
        out.indexCount = static_cast<uint32_t>(inds.size());
        VK_CHECK_RESULT(vulkanDevice->createBuffer(
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &out.vertex,
            verts.size() * sizeof(DownhillVertex),
            const_cast<DownhillVertex*>(verts.data())));

        VK_CHECK_RESULT(vulkanDevice->createBuffer(
            VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &out.index,
            inds.size() * sizeof(uint32_t),
            const_cast<uint32_t*>(inds.data())));
    }

    void uploadInstances(const std::vector<InstanceData>& insts, InstancedMesh& out) {
        out.instanceCount = static_cast<uint32_t>(insts.size());
        if (out.instanceCount == 0) return;
        VK_CHECK_RESULT(vulkanDevice->createBuffer(
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &out.instances,
            insts.size() * sizeof(InstanceData),
            const_cast<InstanceData*>(insts.data())));
    }

    void generateWorldAndTextures() {
        float maxAniso = enabledFeatures.samplerAnisotropy ? std::min(8.0f, deviceProperties.limits.maxSamplerAnisotropy) : 1.0f;
        ProceduralTextures::createMaterialPair(vulkanDevice, queue, cmdPool, ProceduralTextures::Kind::Dirt,  maxAniso, dirtAlbedo,  dirtNormal);
        ProceduralTextures::createMaterialPair(vulkanDevice, queue, cmdPool, ProceduralTextures::Kind::Grass, maxAniso, grassAlbedo, grassNormal);
        ProceduralTextures::createMaterialPair(vulkanDevice, queue, cmdPool, ProceduralTextures::Kind::Rock,  maxAniso, rockAlbedo,  rockNormal);
        ProceduralTextures::createMaterialPair(vulkanDevice, queue, cmdPool, ProceduralTextures::Kind::Bark,  maxAniso, barkAlbedo,  barkNormal);

        std::vector<DownhillVertex> tVerts, mVerts, gVerts, bVerts, riVerts;
        std::vector<uint32_t> tInds, mInds, gInds, bInds, riInds;

        terrain.buildMesh(tVerts, tInds);
        uploadMesh(tVerts, tInds, terrainMesh);

        terrain.buildDistantMountains(mVerts, mInds);
        uploadMesh(mVerts, mInds, mountainsMesh);

        terrain.buildGatesAndTape(gVerts, gInds);
        uploadMesh(gVerts, gInds, gatesMesh);

        BikeState::buildBikeMesh(bVerts, bInds);
        uploadMesh(bVerts, bInds, bikeMesh);

        BikeState::buildRiderMesh(riVerts, riInds);
        uploadMesh(riVerts, riInds, riderMesh);

        std::vector<DownhillVertex> trVerts, rVerts, buVerts, gtVerts, spVerts;
        std::vector<uint32_t> trInds, rInds, buInds, gtInds, spInds;
        Terrain::buildTreeMesh(trVerts, trInds);
        Terrain::buildRockMesh(rVerts, rInds);
        Terrain::buildBushMesh(buVerts, buInds);
        Terrain::buildGrassTuftMesh(gtVerts, gtInds);
        Terrain::buildSpectatorMesh(spVerts, spInds);

        uploadMesh(trVerts, trInds, treesMesh.mesh);
        uploadMesh(rVerts, rInds, rocksMesh.mesh);
        uploadMesh(buVerts, buInds, bushesMesh.mesh);
        uploadMesh(gtVerts, gtInds, grassTuftsMesh.mesh);
        uploadMesh(spVerts, spInds, spectatorsMesh.mesh);

        std::vector<InstanceData> treeInsts, rockInsts, bushInsts, grassInsts, specInsts;
        terrain.generateInstances(treeInsts, rockInsts, bushInsts, grassInsts, specInsts);
        uploadInstances(treeInsts, treesMesh);
        uploadInstances(rockInsts, rocksMesh);
        uploadInstances(bushInsts, bushesMesh);
        uploadInstances(grassInsts, grassTuftsMesh);
        uploadInstances(specInsts, spectatorsMesh);

        std::vector<DustParticle> initParticles(MAX_PARTICLES);
        for (uint32_t i = 0; i < MAX_PARTICLES; ++i) {
            initParticles[i].posLife = glm::vec4(0.0f, 0.0f, 0.0f, -1.0f);
            initParticles[i].velSize = glm::vec4(0.0f);
            initParticles[i].color = glm::vec4(0.0f);
        }
        VK_CHECK_RESULT(vulkanDevice->createBuffer(
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &particleBuffer,
            initParticles.size() * sizeof(DustParticle),
            initParticles.data()));

        bike.reset(terrain);
    }

    VkFormat chooseDepthFormat() {
        const VkFormat candidates[] = { VK_FORMAT_D32_SFLOAT, VK_FORMAT_D16_UNORM };
        for (VkFormat fmt : candidates) {
            VkFormatProperties props{};
            vkGetPhysicalDeviceFormatProperties(physicalDevice, fmt, &props);
            VkFormatFeatureFlags needed = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
            if ((props.optimalTilingFeatures & needed) == needed) {
                shadowLinearFilter = (props.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) != 0;
                return fmt;
            }
        }
        return VK_FORMAT_D16_UNORM;
    }

    void createRenderTarget(uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage,
                            VkImageAspectFlags aspect, bool linear, bool shadowCompare, RenderTarget& out) {
        out.width = std::max(1u, w);
        out.height = std::max(1u, h);
        out.currentLayout = VK_IMAGE_LAYOUT_UNDEFINED;

        VkImageCreateInfo imgCI = vks::initializers::imageCreateInfo();
        imgCI.imageType = VK_IMAGE_TYPE_2D;
        imgCI.extent = { out.width, out.height, 1 };
        imgCI.mipLevels = 1;
        imgCI.arrayLayers = 1;
        imgCI.samples = VK_SAMPLE_COUNT_1_BIT;
        imgCI.tiling = VK_IMAGE_TILING_OPTIMAL;
        imgCI.format = fmt;
        imgCI.usage = usage;
        VK_CHECK_RESULT(vkCreateImage(device, &imgCI, nullptr, &out.image));

        VkMemoryRequirements memReqs{};
        vkGetImageMemoryRequirements(device, out.image, &memReqs);
        VkMemoryAllocateInfo memAI = vks::initializers::memoryAllocateInfo();
        memAI.allocationSize = memReqs.size;
        memAI.memoryTypeIndex = vulkanDevice->getMemoryType(memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VK_CHECK_RESULT(vkAllocateMemory(device, &memAI, nullptr, &out.memory));
        VK_CHECK_RESULT(vkBindImageMemory(device, out.image, out.memory, 0));

        VkImageViewCreateInfo viewCI = vks::initializers::imageViewCreateInfo();
        viewCI.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewCI.format = fmt;
        viewCI.subresourceRange = { aspect, 0, 1, 0, 1 };
        viewCI.image = out.image;
        VK_CHECK_RESULT(vkCreateImageView(device, &viewCI, nullptr, &out.view));

        VkSamplerCreateInfo samplerCI = vks::initializers::samplerCreateInfo();
        samplerCI.magFilter = linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
        samplerCI.minFilter = linear ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
        samplerCI.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        samplerCI.addressModeU = shadowCompare ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerCI.addressModeV = shadowCompare ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerCI.addressModeW = shadowCompare ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerCI.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
        samplerCI.compareEnable = shadowCompare ? VK_TRUE : VK_FALSE;
        samplerCI.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        samplerCI.maxAnisotropy = 1.0f;
        VK_CHECK_RESULT(vkCreateSampler(device, &samplerCI, nullptr, &out.sampler));
    }

    void prepareScreenTargets() {
        uint32_t w = std::max(1u, width);
        uint32_t h = std::max(1u, height);
        uint32_t bw = std::max(1u, w / 2);
        uint32_t bh = std::max(1u, h / 2);

        hdrColorTarget.destroy(device);
        hdrDepthTarget.destroy(device);
        bloomTargetA.destroy(device);
        bloomTargetB.destroy(device);

        createRenderTarget(w, h, HDR_FORMAT,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT, true, false, hdrColorTarget);

        createRenderTarget(w, h, depthFormat,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_DEPTH_BIT, false, false, hdrDepthTarget);

        createRenderTarget(bw, bh, HDR_FORMAT,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT, true, false, bloomTargetA);

        createRenderTarget(bw, bh, HDR_FORMAT,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT, true, false, bloomTargetB);
    }

    void prepareUniformBuffers() {
        for (auto& buf : uniformBuffers) {
            VK_CHECK_RESULT(vulkanDevice->createBuffer(
                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                &buf,
                sizeof(UniformData)));
            VK_CHECK_RESULT(buf.map());
        }
    }

    void updatePostDescriptorSets() {
        for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
            VkDescriptorImageInfo hdrC{ hdrColorTarget.sampler, hdrColorTarget.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            VkDescriptorImageInfo hdrD{ hdrDepthTarget.sampler, hdrDepthTarget.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
            VkDescriptorImageInfo blmA{ bloomTargetA.sampler,   bloomTargetA.view,   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            VkDescriptorImageInfo blmB{ bloomTargetB.sampler,   bloomTargetB.view,   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };

            auto writePost = [&](VkDescriptorSet dst, VkDescriptorImageInfo* i1, VkDescriptorImageInfo* i2, VkDescriptorImageInfo* i3) {
                std::array<VkWriteDescriptorSet, 4> w = {
                    vks::initializers::writeDescriptorSet(dst, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &uniformBuffers[i].descriptor),
                    vks::initializers::writeDescriptorSet(dst, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, i1),
                    vks::initializers::writeDescriptorSet(dst, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2, i2),
                    vks::initializers::writeDescriptorSet(dst, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3, i3)
                };
                vkUpdateDescriptorSets(device, static_cast<uint32_t>(w.size()), w.data(), 0, nullptr);
            };

            writePost(bloomExtractSets[i], &hdrC, &hdrD, &hdrC);
            writePost(bloomBlurHSets[i],   &blmA, &blmA, &blmA);
            writePost(bloomBlurVSets[i],   &blmB, &blmB, &blmB);
            writePost(compositeSets[i],    &hdrC, &hdrD, &blmA);
        }
    }

    void setupDescriptors() {
        uint32_t totalSets = maxConcurrentFrames * 7;
        std::vector<VkDescriptorPoolSize> poolSizes = {
            vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, totalSets),
            vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, maxConcurrentFrames * 21),
            vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, maxConcurrentFrames * 2)
        };
        VkDescriptorPoolCreateInfo poolCI = vks::initializers::descriptorPoolCreateInfo(poolSizes, totalSets);
        VK_CHECK_RESULT(vkCreateDescriptorPool(device, &poolCI, nullptr, &descriptorPool));

        // 1. Shadow set layout
        std::vector<VkDescriptorSetLayoutBinding> shadowBindings = {
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT, 0)
        };
        VkDescriptorSetLayoutCreateInfo shadowLCI = vks::initializers::descriptorSetLayoutCreateInfo(shadowBindings);
        VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &shadowLCI, nullptr, &shadowSetLayout));

        // 2. Compute set layout
        std::vector<VkDescriptorSetLayoutBinding> compBindings = {
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_COMPUTE_BIT, 0),
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_SHADER_STAGE_COMPUTE_BIT, 1)
        };
        VkDescriptorSetLayoutCreateInfo compLCI = vks::initializers::descriptorSetLayoutCreateInfo(compBindings);
        VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &compLCI, nullptr, &computeSetLayout));

        // 3. Scene set layout (UBO + ShadowMap + 8 PBR textures + Particle SSBO)
        std::vector<VkDescriptorSetLayoutBinding> sceneBindings = {
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0),
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 1),
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 2),
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 3),
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 4),
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 5),
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 6),
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 7),
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 8),
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 9),
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_SHADER_STAGE_VERTEX_BIT, 10)
        };
        VkDescriptorSetLayoutCreateInfo sceneLCI = vks::initializers::descriptorSetLayoutCreateInfo(sceneBindings);
        VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &sceneLCI, nullptr, &sceneSetLayout));

        // 4. Post-process set layout
        std::vector<VkDescriptorSetLayoutBinding> postBindings = {
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_FRAGMENT_BIT, 0),
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 1),
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 2),
            vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 3)
        };
        VkDescriptorSetLayoutCreateInfo postLCI = vks::initializers::descriptorSetLayoutCreateInfo(postBindings);
        VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &postLCI, nullptr, &postSetLayout));

        auto allocSet = [&](VkDescriptorSetLayout layout) {
            VkDescriptorSet s = VK_NULL_HANDLE;
            VkDescriptorSetAllocateInfo ai = vks::initializers::descriptorSetAllocateInfo(descriptorPool, &layout, 1);
            VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &ai, &s));
            return s;
        };

        VkDescriptorImageInfo shadowInfo{ shadowTarget.sampler, shadowTarget.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo texInfos[8] = {
            { dirtAlbedo.sampler,  dirtAlbedo.view,  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { dirtNormal.sampler,  dirtNormal.view,  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { grassAlbedo.sampler, grassAlbedo.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { grassNormal.sampler, grassNormal.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { rockAlbedo.sampler,  rockAlbedo.view,  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { rockNormal.sampler,  rockNormal.view,  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { barkAlbedo.sampler,  barkAlbedo.view,  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { barkNormal.sampler,  barkNormal.view,  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL }
        };

        for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
            shadowSets[i] = allocSet(shadowSetLayout);
            VkWriteDescriptorSet wS = vks::initializers::writeDescriptorSet(shadowSets[i], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &uniformBuffers[i].descriptor);
            vkUpdateDescriptorSets(device, 1, &wS, 0, nullptr);

            computeSets[i] = allocSet(computeSetLayout);
            std::array<VkWriteDescriptorSet, 2> wC = {
                vks::initializers::writeDescriptorSet(computeSets[i], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &uniformBuffers[i].descriptor),
                vks::initializers::writeDescriptorSet(computeSets[i], VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, &particleBuffer.descriptor)
            };
            vkUpdateDescriptorSets(device, static_cast<uint32_t>(wC.size()), wC.data(), 0, nullptr);

            sceneSets[i] = allocSet(sceneSetLayout);
            std::vector<VkWriteDescriptorSet> wSc = {
                vks::initializers::writeDescriptorSet(sceneSets[i], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &uniformBuffers[i].descriptor),
                vks::initializers::writeDescriptorSet(sceneSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, &shadowInfo)
            };
            for (uint32_t t = 0; t < 8; ++t) {
                wSc.push_back(vks::initializers::writeDescriptorSet(sceneSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 + t, &texInfos[t]));
            }
            wSc.push_back(vks::initializers::writeDescriptorSet(sceneSets[i], VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 10, &particleBuffer.descriptor));
            vkUpdateDescriptorSets(device, static_cast<uint32_t>(wSc.size()), wSc.data(), 0, nullptr);

            bloomExtractSets[i] = allocSet(postSetLayout);
            bloomBlurHSets[i]   = allocSet(postSetLayout);
            bloomBlurVSets[i]   = allocSet(postSetLayout);
            compositeSets[i]    = allocSet(postSetLayout);
        }
        updatePostDescriptorSets();
    }

    void preparePipelines() {
        VkPushConstantRange pushModel{ VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(glm::mat4) };
        VkPushConstantRange pushBlur{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(glm::vec4) };

        VkPipelineLayoutCreateInfo shadowPLCI = vks::initializers::pipelineLayoutCreateInfo(&shadowSetLayout, 1);
        shadowPLCI.pushConstantRangeCount = 1;
        shadowPLCI.pPushConstantRanges = &pushModel;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &shadowPLCI, nullptr, &shadowPipelineLayout));

        VkPipelineLayoutCreateInfo compPLCI = vks::initializers::pipelineLayoutCreateInfo(&computeSetLayout, 1);
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &compPLCI, nullptr, &computePipelineLayout));

        VkPipelineLayoutCreateInfo scenePLCI = vks::initializers::pipelineLayoutCreateInfo(&sceneSetLayout, 1);
        scenePLCI.pushConstantRangeCount = 1;
        scenePLCI.pPushConstantRanges = &pushModel;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &scenePLCI, nullptr, &scenePipelineLayout));

        VkPipelineLayoutCreateInfo postPLCI = vks::initializers::pipelineLayoutCreateInfo(&postSetLayout, 1);
        postPLCI.pushConstantRangeCount = 1;
        postPLCI.pPushConstantRanges = &pushBlur;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &postPLCI, nullptr, &postPipelineLayout));

        // 1. Compute Pipeline (GPU Particles)
        VkComputePipelineCreateInfo compCI = vks::initializers::computePipelineCreateInfo(computePipelineLayout, 0);
        compCI.stage = loadShader(getShadersPath() + "downhill/particles.comp.spv", VK_SHADER_STAGE_COMPUTE_BIT);
        VK_CHECK_RESULT(vkCreateComputePipelines(device, pipelineCache, 1, &compCI, nullptr, &computeParticlesPipeline));

        // Vertex Inputs
        VkVertexInputBindingDescription vertBinding = vks::initializers::vertexInputBindingDescription(0, sizeof(DownhillVertex), VK_VERTEX_INPUT_RATE_VERTEX);
        VkVertexInputBindingDescription instBinding = vks::initializers::vertexInputBindingDescription(1, sizeof(InstanceData), VK_VERTEX_INPUT_RATE_INSTANCE);

        std::vector<VkVertexInputAttributeDescription> baseAttrs = {
            vks::initializers::vertexInputAttributeDescription(0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(DownhillVertex, pos)),
            vks::initializers::vertexInputAttributeDescription(0, 1, VK_FORMAT_R32G32B32_SFLOAT, offsetof(DownhillVertex, normal)),
            vks::initializers::vertexInputAttributeDescription(0, 2, VK_FORMAT_R32G32B32_SFLOAT, offsetof(DownhillVertex, color)),
            vks::initializers::vertexInputAttributeDescription(0, 3, VK_FORMAT_R32_SFLOAT,       offsetof(DownhillVertex, surfaceType))
        };

        std::array<VkVertexInputBindingDescription, 2> instBindings = { vertBinding, instBinding };
        std::vector<VkVertexInputAttributeDescription> instAttrs = baseAttrs;
        instAttrs.push_back(vks::initializers::vertexInputAttributeDescription(1, 4, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, posScale)));
        instAttrs.push_back(vks::initializers::vertexInputAttributeDescription(1, 5, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(InstanceData, rotColor)));

        auto viEmpty = vks::initializers::pipelineVertexInputStateCreateInfo();

        auto viBase = vks::initializers::pipelineVertexInputStateCreateInfo();
        viBase.vertexBindingDescriptionCount = 1;
        viBase.pVertexBindingDescriptions = &vertBinding;
        viBase.vertexAttributeDescriptionCount = static_cast<uint32_t>(baseAttrs.size());
        viBase.pVertexAttributeDescriptions = baseAttrs.data();

        auto viInst = vks::initializers::pipelineVertexInputStateCreateInfo();
        viInst.vertexBindingDescriptionCount = static_cast<uint32_t>(instBindings.size());
        viInst.pVertexBindingDescriptions = instBindings.data();
        viInst.vertexAttributeDescriptionCount = static_cast<uint32_t>(instAttrs.size());
        viInst.pVertexAttributeDescriptions = instAttrs.data();

        auto inputAssembly = vks::initializers::pipelineInputAssemblyStateCreateInfo(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, 0, VK_FALSE);
        auto viewportState = vks::initializers::pipelineViewportStateCreateInfo(1, 1, 0);
        auto multisample = vks::initializers::pipelineMultisampleStateCreateInfo(VK_SAMPLE_COUNT_1_BIT, 0);
        auto depthWrite = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto depthReadOnly = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_FALSE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto depthNone = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_FALSE, VK_FALSE, VK_COMPARE_OP_ALWAYS);

        auto rasterNoCull = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_COUNTER_CLOCKWISE, 0);
        auto blendOpaque = vks::initializers::pipelineColorBlendAttachmentState(0xf, VK_FALSE);
        auto colorBlendOpaque = vks::initializers::pipelineColorBlendStateCreateInfo(1, &blendOpaque);

        std::vector<VkDynamicState> stdDynStates = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        auto stdDynCI = vks::initializers::pipelineDynamicStateCreateInfo(stdDynStates);

        // --- 2. Shadow Pipelines (Vulkan 1.3 Dynamic Rendering, depth-only) ---
        VkPipelineRenderingCreateInfo shadowRenderingCI{};
        shadowRenderingCI.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
        shadowRenderingCI.colorAttachmentCount = 0;
        shadowRenderingCI.pColorAttachmentFormats = nullptr;
        shadowRenderingCI.depthAttachmentFormat = depthFormat;

        auto shadowRaster = rasterNoCull;
        shadowRaster.depthBiasEnable = VK_TRUE;
        auto shadowColorBlend = vks::initializers::pipelineColorBlendStateCreateInfo(0, nullptr);
        std::vector<VkDynamicState> shadowDynStates = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS };
        auto shadowDynCI = vks::initializers::pipelineDynamicStateCreateInfo(shadowDynStates);

        VkPipelineShaderStageCreateInfo shadowVert = loadShader(getShadersPath() + "downhill/shadow.vert.spv", VK_SHADER_STAGE_VERTEX_BIT);
        VkPipelineShaderStageCreateInfo shadowInstVert = loadShader(getShadersPath() + "downhill/shadow_instanced.vert.spv", VK_SHADER_STAGE_VERTEX_BIT);

        VkGraphicsPipelineCreateInfo shadowCI = vks::initializers::pipelineCreateInfo(shadowPipelineLayout, VK_NULL_HANDLE, 0);
        shadowCI.pNext = &shadowRenderingCI;
        shadowCI.pVertexInputState = &viBase;
        shadowCI.pInputAssemblyState = &inputAssembly;
        shadowCI.pRasterizationState = &shadowRaster;
        shadowCI.pColorBlendState = &shadowColorBlend;
        shadowCI.pMultisampleState = &multisample;
        shadowCI.pViewportState = &viewportState;
        shadowCI.pDepthStencilState = &depthWrite;
        shadowCI.pDynamicState = &shadowDynCI;
        shadowCI.stageCount = 1;
        shadowCI.pStages = &shadowVert;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &shadowCI, nullptr, &shadowPipeline));

        shadowCI.pVertexInputState = &viInst;
        shadowCI.pStages = &shadowInstVert;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &shadowCI, nullptr, &shadowInstancedPipeline));

        // --- 3. HDR Scene Pipelines (Vulkan 1.3 Dynamic Rendering) ---
        VkFormat hdrFmt = HDR_FORMAT;
        VkPipelineRenderingCreateInfo hdrRenderingCI{};
        hdrRenderingCI.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
        hdrRenderingCI.colorAttachmentCount = 1;
        hdrRenderingCI.pColorAttachmentFormats = &hdrFmt;
        hdrRenderingCI.depthAttachmentFormat = depthFormat;

        std::array<VkPipelineShaderStageCreateInfo, 2> sceneStages = {
            loadShader(getShadersPath() + "downhill/downhill.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadShader(getShadersPath() + "downhill/downhill.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT)
        };

        VkGraphicsPipelineCreateInfo hdrCI = vks::initializers::pipelineCreateInfo(scenePipelineLayout, VK_NULL_HANDLE, 0);
        hdrCI.pNext = &hdrRenderingCI;
        hdrCI.pVertexInputState = &viBase;
        hdrCI.pInputAssemblyState = &inputAssembly;
        hdrCI.pRasterizationState = &rasterNoCull;
        hdrCI.pColorBlendState = &colorBlendOpaque;
        hdrCI.pMultisampleState = &multisample;
        hdrCI.pViewportState = &viewportState;
        hdrCI.pDepthStencilState = &depthWrite;
        hdrCI.pDynamicState = &stdDynCI;
        hdrCI.stageCount = static_cast<uint32_t>(sceneStages.size());
        hdrCI.pStages = sceneStages.data();
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &hdrCI, nullptr, &scenePipeline));

        std::array<VkPipelineShaderStageCreateInfo, 2> instStages = {
            loadShader(getShadersPath() + "downhill/downhill_instanced.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            sceneStages[1]
        };
        hdrCI.pVertexInputState = &viInst;
        hdrCI.pStages = instStages.data();
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &hdrCI, nullptr, &sceneInstancedPipeline));

        std::array<VkPipelineShaderStageCreateInfo, 2> skyStages = {
            loadShader(getShadersPath() + "downhill/sky.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadShader(getShadersPath() + "downhill/sky.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT)
        };
        hdrCI.pVertexInputState = &viEmpty;
        hdrCI.pDepthStencilState = &depthReadOnly;
        hdrCI.pStages = skyStages.data();
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &hdrCI, nullptr, &skyPipeline));

        // Particle Pipeline (Alpha Blend na HDR buforze)
        VkPipelineColorBlendAttachmentState particleBlend = vks::initializers::pipelineColorBlendAttachmentState(0xf, VK_TRUE);
        particleBlend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        particleBlend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        particleBlend.colorBlendOp = VK_BLEND_OP_ADD;
        particleBlend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        particleBlend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        particleBlend.alphaBlendOp = VK_BLEND_OP_ADD;
        auto particleBlendState = vks::initializers::pipelineColorBlendStateCreateInfo(1, &particleBlend);

        std::array<VkPipelineShaderStageCreateInfo, 2> partStages = {
            loadShader(getShadersPath() + "downhill/particle.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadShader(getShadersPath() + "downhill/particle.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT)
        };
        hdrCI.pColorBlendState = &particleBlendState;
        hdrCI.pStages = partStages.data();
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &hdrCI, nullptr, &particlePipeline));

        // --- 4. Bloom Pipelines (Dynamic Rendering half-res, bez depth) ---
        VkPipelineRenderingCreateInfo bloomRenderingCI{};
        bloomRenderingCI.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
        bloomRenderingCI.colorAttachmentCount = 1;
        bloomRenderingCI.pColorAttachmentFormats = &hdrFmt;
        bloomRenderingCI.depthAttachmentFormat = VK_FORMAT_UNDEFINED;

        VkPipelineShaderStageCreateInfo fsVert = loadShader(getShadersPath() + "downhill/fullscreen.vert.spv", VK_SHADER_STAGE_VERTEX_BIT);
        std::array<VkPipelineShaderStageCreateInfo, 2> bloomExStages = {
            fsVert,
            loadShader(getShadersPath() + "downhill/bloom_extract.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT)
        };
        std::array<VkPipelineShaderStageCreateInfo, 2> bloomBlurStages = {
            fsVert,
            loadShader(getShadersPath() + "downhill/bloom_blur.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT)
        };

        VkGraphicsPipelineCreateInfo postCI = vks::initializers::pipelineCreateInfo(postPipelineLayout, VK_NULL_HANDLE, 0);
        postCI.pNext = &bloomRenderingCI;
        postCI.pVertexInputState = &viEmpty;
        postCI.pInputAssemblyState = &inputAssembly;
        postCI.pRasterizationState = &rasterNoCull;
        postCI.pColorBlendState = &colorBlendOpaque;
        postCI.pMultisampleState = &multisample;
        postCI.pViewportState = &viewportState;
        postCI.pDepthStencilState = &depthNone;
        postCI.pDynamicState = &stdDynCI;
        postCI.stageCount = static_cast<uint32_t>(bloomExStages.size());
        postCI.pStages = bloomExStages.data();
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &postCI, nullptr, &bloomExtractPipeline));

        postCI.pStages = bloomBlurStages.data();
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &postCI, nullptr, &bloomBlurPipeline));

        // --- 5. Final Composite Pipeline (Swapchain renderPass + ImGui UI) ---
        std::array<VkPipelineShaderStageCreateInfo, 2> compStages = {
            fsVert,
            loadShader(getShadersPath() + "downhill/composite.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT)
        };
        postCI.pNext = nullptr;
        postCI.renderPass = renderPass;
        postCI.pStages = compStages.data();
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &postCI, nullptr, &compositePipeline));
    }

    void prepare() override {
        VulkanExampleBase::prepare();
        loadVulkan13Functions();
        depthFormat = chooseDepthFormat();

        createRenderTarget(SHADOW_MAP_DIM, SHADOW_MAP_DIM, depthFormat,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_DEPTH_BIT, shadowLinearFilter, true, shadowTarget);
        prepareScreenTargets();

        generateWorldAndTextures();
        prepareUniformBuffers();
        setupDescriptors();
        preparePipelines();
        prepared = true;
    }

    void windowResized() override {
        if (!prepared) return;
        vkDeviceWaitIdle(device);
        prepareScreenTargets();
        updatePostDescriptorSets();
    }

    void transitionImage2(VkCommandBuffer cmd, RenderTarget& rt,
                          VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                          VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess,
                          VkImageLayout newLayout, VkImageAspectFlags aspect) {
        if (rt.currentLayout == newLayout) return;

        VkImageMemoryBarrier2 barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        barrier.srcStageMask = srcStage;
        barrier.srcAccessMask = srcAccess;
        barrier.dstStageMask = dstStage;
        barrier.dstAccessMask = dstAccess;
        barrier.oldLayout = rt.currentLayout;
        barrier.newLayout = newLayout;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = rt.image;
        barrier.subresourceRange = { aspect, 0, 1, 0, 1 };

        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.imageMemoryBarrierCount = 1;
        dep.pImageMemoryBarriers = &barrier;
        pfnCmdPipelineBarrier2(cmd, &dep);

        rt.currentLayout = newLayout;
    }

    void updateSimulationAndCamera() {
        lastDt = paused ? 0.0f : std::clamp(frameTimer, 0.0f, 0.033f);
        elapsedTime += lastDt;

        bike.step(lastDt, terrain, bikeParams,
                  camera.keys.up, camera.keys.down,
                  camera.keys.left, camera.keys.right,
                  jumpQueued);
        jumpQueued = false;

        glm::vec3 fwd(std::sin(bike.yaw), -std::sin(bike.pitch) * 0.65f, std::cos(bike.yaw));
        fwd = glm::normalize(fwd);
        glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0.0f, 1.0f, 0.0f)));

        glm::vec3 targetCamPos;
        glm::vec3 targetLookAt;
        glm::vec3 upVec(0.0f, 1.0f, 0.0f);

        if (chaseCamera) {
            targetCamPos = bike.pos - fwd * 3.8f + glm::vec3(0.0f, 1.45f, 0.0f);
            float groundUnderCam = terrain.sample(targetCamPos.x, targetCamPos.z).height + 0.7f;
            if (targetCamPos.y < groundUnderCam) targetCamPos.y = groundUnderCam;
            targetLookAt = bike.pos + fwd * 6.5f + glm::vec3(0.0f, 0.55f, 0.0f);
        } else {
            targetCamPos = bike.pos + glm::vec3(0.0f, 0.82f, 0.0f) - fwd * 0.05f;
            targetLookAt = targetCamPos + fwd * 14.0f - glm::vec3(0.0f, 2.35f, 0.0f);
            upVec = glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) + right * (bike.roll * 0.35f));
        }

        if (!camInitialized) {
            smoothedCamPos = targetCamPos;
            smoothedLookAt = targetLookAt;
            camInitialized = true;
        } else {
            float posLerp = std::min(1.0f, lastDt * (chaseCamera ? 10.0f : 28.0f));
            float lookLerp = std::min(1.0f, lastDt * 18.0f);
            smoothedCamPos = glm::mix(smoothedCamPos, targetCamPos, posLerp);
            smoothedLookAt = glm::mix(smoothedLookAt, targetLookAt, lookLerp);
        }

        float speedRatio = std::clamp(bike.speedKmh() / 85.0f, 0.0f, 1.0f);
        float fov = glm::mix(baseFov, maxFov, speedRatio);
        float aspect = (height > 0) ? (static_cast<float>(width) / static_cast<float>(height)) : 1.0f;

        uniformData.projection = glm::perspective(glm::radians(fov), aspect, 0.15f, 2200.0f);
        uniformData.projection[1][1] *= -1.0f;
        uniformData.view = glm::lookAt(smoothedCamPos, smoothedLookAt, upVec);
        uniformData.invViewProj = glm::inverse(uniformData.projection * uniformData.view);
        uniformData.cameraPos = glm::vec4(smoothedCamPos, bike.speedKmh());

        float elRad = glm::radians(sunElevation);
        float azRad = glm::radians(sunAzimuth);
        glm::vec3 sunDir = glm::normalize(glm::vec3(
            std::cos(elRad) * std::sin(azRad),
            std::sin(elRad),
            std::cos(elRad) * std::cos(azRad)
        ));
        uniformData.sunDir = glm::vec4(sunDir, elapsedTime);

        // Pozycja słońca na ekranie dla Screen-Space God Rays
        glm::vec3 sunFar = smoothedCamPos + sunDir * 1000.0f;
        glm::vec4 sunClip = uniformData.projection * uniformData.view * glm::vec4(sunFar, 1.0f);
        glm::vec2 sunUV(0.5f, 0.5f);
        float sunVisible = 0.0f;
        if (sunClip.w > 0.001f) {
            sunUV = (glm::vec2(sunClip.x, sunClip.y) / sunClip.w) * 0.5f + 0.5f;
            float fwdDot = glm::dot(glm::normalize(smoothedLookAt - smoothedCamPos), sunDir);
            sunVisible = std::clamp((fwdDot - 0.05f) / 0.45f, 0.0f, 1.0f);
        }
        uniformData.shadowParams = glm::vec4(enableShadows ? 1.0f : 0.0f, sunUV.x, sunUV.y, sunVisible);

        uniformData.emitterPos = glm::vec4(bike.rearWheelContact, enableParticles ? bike.roostIntensity : 0.0f);
        uniformData.emitterVel = glm::vec4(bike.vel, lastDt);
        uniformData.renderParams = glm::vec4(
            enableBloom ? bloomStrength : 0.0f,
            enableGodRays ? godRayStrength : 0.0f,
            enableFXAA ? 1.0f : 0.0f,
            enableWind ? 1.0f : 0.0f
        );

        // Macierz światła z texel snappingiem (ostrzejszy 58 m kadr wokół rowerzysty)
        glm::vec3 focus = bike.pos + glm::vec3(std::sin(bike.yaw), 0.0f, std::cos(bike.yaw)) * 22.0f;
        float halfExtent = 58.0f;
        glm::mat4 lightView = glm::lookAt(focus + sunDir * 185.0f, focus, glm::vec3(0.0f, 1.0f, 0.0f));
        glm::mat4 lightProj = glm::ortho(-halfExtent, halfExtent, -halfExtent, halfExtent, 10.0f, 380.0f);
        lightProj[1][1] *= -1.0f;

        glm::mat4 shadowMat = lightProj * lightView;
        glm::vec4 shadowOrigin = shadowMat * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
        shadowOrigin *= (static_cast<float>(SHADOW_MAP_DIM) * 0.5f);
        glm::vec4 roundedOrigin = glm::round(shadowOrigin);
        glm::vec4 roundOffset = (roundedOrigin - shadowOrigin) * (2.0f / static_cast<float>(SHADOW_MAP_DIM));
        roundOffset.z = 0.0f;
        roundOffset.w = 0.0f;
        lightProj[3] += roundOffset;

        uniformData.lightSpaceMatrix = lightProj * lightView;
        std::memcpy(uniformBuffers[currentBuffer].mapped, &uniformData, sizeof(UniformData));
    }

    void drawNonInstanced(VkCommandBuffer cmdBuffer, VkPipelineLayout layout, const MeshBuffers& mesh, const glm::mat4& model) {
        VkDeviceSize offsets[1] = { 0 };
        vkCmdPushConstants(cmdBuffer, layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(glm::mat4), &model);
        vkCmdBindVertexBuffers(cmdBuffer, 0, 1, &mesh.vertex.buffer, offsets);
        vkCmdBindIndexBuffer(cmdBuffer, mesh.index.buffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmdBuffer, mesh.indexCount, 1, 0, 0, 0);
    }

    void drawInstanced(VkCommandBuffer cmdBuffer, const InstancedMesh& inst) {
        if (inst.instanceCount == 0) return;
        VkBuffer vbs[2] = { inst.mesh.vertex.buffer, inst.instances.buffer };
        VkDeviceSize offsets[2] = { 0, 0 };
        vkCmdBindVertexBuffers(cmdBuffer, 0, 2, vbs, offsets);
        vkCmdBindIndexBuffer(cmdBuffer, inst.mesh.index.buffer, 0, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(cmdBuffer, inst.mesh.indexCount, inst.instanceCount, 0, 0, 0);
    }

    void buildCommandBuffer() {
        VkCommandBuffer cmd = drawCmdBuffers[currentBuffer];
        VkCommandBufferBeginInfo cmdBufInfo = vks::initializers::commandBufferBeginInfo();
        VK_CHECK_RESULT(vkBeginCommandBuffer(cmd, &cmdBufInfo));

        glm::mat4 identity(1.0f);
        glm::mat4 bikeMat = bike.getModelMatrix();

        // --- PASS 0: Compute Shader GPU Particles + Barrier2 ---
        if (enableParticles) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, computeParticlesPipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, computePipelineLayout, 0, 1, &computeSets[currentBuffer], 0, nullptr);
            vkCmdDispatch(cmd, (MAX_PARTICLES + 63) / 64, 1, 1);

            VkBufferMemoryBarrier2 bufBarrier{};
            bufBarrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
            bufBarrier.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            bufBarrier.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
            bufBarrier.dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
            bufBarrier.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
            bufBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            bufBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            bufBarrier.buffer = particleBuffer.buffer;
            bufBarrier.offset = 0;
            bufBarrier.size = VK_WHOLE_SIZE;

            VkDependencyInfo dep{};
            dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
            dep.bufferMemoryBarrierCount = 1;
            dep.pBufferMemoryBarriers = &bufBarrier;
            pfnCmdPipelineBarrier2(cmd, &dep);
        }

        // --- PASS 1: Sun Shadow Map (Vulkan 1.3 Dynamic Rendering) ---
        if (enableShadows || shadowTarget.currentLayout == VK_IMAGE_LAYOUT_UNDEFINED) {
            transitionImage2(cmd, shadowTarget,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);

            VkRenderingAttachmentInfo shadowDepthAtt{};
            shadowDepthAtt.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            shadowDepthAtt.imageView = shadowTarget.view;
            shadowDepthAtt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            shadowDepthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            shadowDepthAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            shadowDepthAtt.clearValue.depthStencil = { 1.0f, 0 };

            VkRenderingInfo shadowRI{};
            shadowRI.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
            shadowRI.renderArea = { {0, 0}, {SHADOW_MAP_DIM, SHADOW_MAP_DIM} };
            shadowRI.layerCount = 1;
            shadowRI.pDepthAttachment = &shadowDepthAtt;

            pfnCmdBeginRendering(cmd, &shadowRI);
            if (enableShadows) {
                VkViewport vp = vks::initializers::viewport(static_cast<float>(SHADOW_MAP_DIM), static_cast<float>(SHADOW_MAP_DIM), 0.0f, 1.0f);
                VkRect2D sc = vks::initializers::rect2D(SHADOW_MAP_DIM, SHADOW_MAP_DIM, 0, 0);
                vkCmdSetViewport(cmd, 0, 1, &vp);
                vkCmdSetScissor(cmd, 0, 1, &sc);
                vkCmdSetDepthBias(cmd, 1.25f, 0.0f, 1.75f);

                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipelineLayout, 0, 1, &shadowSets[currentBuffer], 0, nullptr);

                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipeline);
                drawNonInstanced(cmd, shadowPipelineLayout, terrainMesh, identity);
                drawNonInstanced(cmd, shadowPipelineLayout, gatesMesh, identity);
                drawNonInstanced(cmd, shadowPipelineLayout, bikeMesh, bikeMat);
                drawNonInstanced(cmd, shadowPipelineLayout, riderMesh, bikeMat);

                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowInstancedPipeline);
                drawInstanced(cmd, treesMesh);
                drawInstanced(cmd, rocksMesh);
                drawInstanced(cmd, bushesMesh);
                drawInstanced(cmd, spectatorsMesh);
            }
            pfnCmdEndRendering(cmd);

            transitionImage2(cmd, shadowTarget,
                VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);
        }

        // --- PASS 2: HDR Scene + Sky + Particles (Vulkan 1.3 Dynamic Rendering) ---
        transitionImage2(cmd, hdrColorTarget,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);

        transitionImage2(cmd, hdrDepthTarget,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);

        VkRenderingAttachmentInfo hdrColorAtt{};
        hdrColorAtt.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        hdrColorAtt.imageView = hdrColorTarget.view;
        hdrColorAtt.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        hdrColorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        hdrColorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        hdrColorAtt.clearValue.color = { { 0.0f, 0.0f, 0.0f, 1.0f } };

        VkRenderingAttachmentInfo hdrDepthAtt{};
        hdrDepthAtt.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        hdrDepthAtt.imageView = hdrDepthTarget.view;
        hdrDepthAtt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        hdrDepthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        hdrDepthAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        hdrDepthAtt.clearValue.depthStencil = { 1.0f, 0 };

        VkRenderingInfo hdrRI{};
        hdrRI.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        hdrRI.renderArea = { {0, 0}, {hdrColorTarget.width, hdrColorTarget.height} };
        hdrRI.layerCount = 1;
        hdrRI.colorAttachmentCount = 1;
        hdrRI.pColorAttachments = &hdrColorAtt;
        hdrRI.pDepthAttachment = &hdrDepthAtt;

        pfnCmdBeginRendering(cmd, &hdrRI);
        {
            VkViewport vp = vks::initializers::viewport(static_cast<float>(hdrColorTarget.width), static_cast<float>(hdrColorTarget.height), 0.0f, 1.0f);
            VkRect2D sc = vks::initializers::rect2D(hdrColorTarget.width, hdrColorTarget.height, 0, 0);
            vkCmdSetViewport(cmd, 0, 1, &vp);
            vkCmdSetScissor(cmd, 0, 1, &sc);

            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, scenePipelineLayout, 0, 1, &sceneSets[currentBuffer], 0, nullptr);

            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, scenePipeline);
            drawNonInstanced(cmd, scenePipelineLayout, mountainsMesh, identity);
            drawNonInstanced(cmd, scenePipelineLayout, terrainMesh, identity);
            drawNonInstanced(cmd, scenePipelineLayout, gatesMesh, identity);
            drawNonInstanced(cmd, scenePipelineLayout, bikeMesh, bikeMat);
            if (chaseCamera) {
                drawNonInstanced(cmd, scenePipelineLayout, riderMesh, bikeMat);
            }

            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, sceneInstancedPipeline);
            drawInstanced(cmd, treesMesh);
            drawInstanced(cmd, rocksMesh);
            drawInstanced(cmd, bushesMesh);
            drawInstanced(cmd, grassTuftsMesh);
            drawInstanced(cmd, spectatorsMesh);

            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skyPipeline);
            vkCmdDraw(cmd, 3, 1, 0, 0);

            if (enableParticles) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, particlePipeline);
                vkCmdDraw(cmd, 6, MAX_PARTICLES, 0, 0);
            }
        }
        pfnCmdEndRendering(cmd);

        transitionImage2(cmd, hdrColorTarget,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);

        transitionImage2(cmd, hdrDepthTarget,
            VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);

        // --- PASS 3: Half-Res HDR Bloom Pyramid ---
        if (enableBloom || bloomTargetA.currentLayout == VK_IMAGE_LAYOUT_UNDEFINED) {
            auto runBloomPass = [&](RenderTarget& dst, VkPipeline pip, VkDescriptorSet set, glm::vec4 pushDir) {
                transitionImage2(cmd, dst,
                    VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);

                VkRenderingAttachmentInfo bAtt{};
                bAtt.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
                bAtt.imageView = dst.view;
                bAtt.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                bAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
                bAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
                bAtt.clearValue.color = { { 0.0f, 0.0f, 0.0f, 0.0f } };

                VkRenderingInfo bRI{};
                bRI.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
                bRI.renderArea = { {0, 0}, {dst.width, dst.height} };
                bRI.layerCount = 1;
                bRI.colorAttachmentCount = 1;
                bRI.pColorAttachments = &bAtt;

                pfnCmdBeginRendering(cmd, &bRI);
                if (enableBloom) {
                    VkViewport vp = vks::initializers::viewport(static_cast<float>(dst.width), static_cast<float>(dst.height), 0.0f, 1.0f);
                    VkRect2D sc = vks::initializers::rect2D(dst.width, dst.height, 0, 0);
                    vkCmdSetViewport(cmd, 0, 1, &vp);
                    vkCmdSetScissor(cmd, 0, 1, &sc);
                    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pip);
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postPipelineLayout, 0, 1, &set, 0, nullptr);
                    vkCmdPushConstants(cmd, postPipelineLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(glm::vec4), &pushDir);
                    vkCmdDraw(cmd, 3, 1, 0, 0);
                }
                pfnCmdEndRendering(cmd);

                transitionImage2(cmd, dst,
                    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
            };

            runBloomPass(bloomTargetA, bloomExtractPipeline, bloomExtractSets[currentBuffer], glm::vec4(0.0f));
            if (enableBloom) {
                runBloomPass(bloomTargetB, bloomBlurPipeline, bloomBlurHSets[currentBuffer], glm::vec4(1.0f, 0.0f, 0.0f, 0.0f));
                runBloomPass(bloomTargetA, bloomBlurPipeline, bloomBlurVSets[currentBuffer], glm::vec4(0.0f, 1.0f, 0.0f, 0.0f));
            }
        }

        // --- PASS 4: Final Composite (God Rays + Bloom + ACES + FXAA + ImGui HUD) ---
        VkClearValue clearValues[2]{};
        clearValues[0].color = defaultClearColor;
        clearValues[1].depthStencil = { 1.0f, 0 };

        VkRenderPassBeginInfo renderPassBI = vks::initializers::renderPassBeginInfo();
        renderPassBI.renderPass = renderPass;
        renderPassBI.renderArea.extent = { width, height };
        renderPassBI.clearValueCount = 2;
        renderPassBI.pClearValues = clearValues;
        renderPassBI.framebuffer = frameBuffers[currentImageIndex];

        vkCmdBeginRenderPass(cmd, &renderPassBI, VK_SUBPASS_CONTENTS_INLINE);
        {
            VkViewport vp = vks::initializers::viewport(static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f);
            VkRect2D sc = vks::initializers::rect2D(width, height, 0, 0);
            vkCmdSetViewport(cmd, 0, 1, &vp);
            vkCmdSetScissor(cmd, 0, 1, &sc);

            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, compositePipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postPipelineLayout, 0, 1, &compositeSets[currentBuffer], 0, nullptr);
            vkCmdDraw(cmd, 3, 1, 0, 0);

            drawUI(cmd);
        }
        vkCmdEndRenderPass(cmd);

        VK_CHECK_RESULT(vkEndCommandBuffer(cmd));
    }

    void render() override {
        if (!prepared) return;
        VulkanExampleBase::prepareFrame();
        updateSimulationAndCamera();
        buildCommandBuffer();
        VulkanExampleBase::submitFrame();
    }

    void keyPressed(uint32_t keyCode) override {
        if (keyCode == KEY_SPACE) {
            jumpQueued = true;
        } else if (keyCode == KEY_KPADD) {
            chaseCamera = !chaseCamera;
        }
#if defined(_WIN32)
        else if (keyCode == 0x52) {
            bike.reset(terrain);
            camInitialized = false;
        } else if (keyCode == 0x43) {
            chaseCamera = !chaseCamera;
        }
#endif
    }

    void OnUpdateUIOverlay(vks::UIOverlay* overlay) override {
        if (overlay->header("Telemetry")) {
            overlay->text("Speed: %.1f km/h", bike.speedKmh());
            overlay->text("Run Time: %.2f s", bike.runTime);
            if (bike.bestTime > 0.0f) {
                overlay->text("Best Time: %.2f s", bike.bestTime);
            }
            float progress = std::clamp((bike.pos.z - Terrain::START_Z) / (Terrain::FINISH_Z - Terrain::START_Z) * 100.0f, 0.0f, 100.0f);
            overlay->text("Track: %.0f %% (%s)", progress, bike.onTrail ? "TRAIL" : "OFF-TRAIL");
            overlay->text("Instances: %u trees, %u rocks, %u grass, %u fans",
                          treesMesh.instanceCount, rocksMesh.instanceCount,
                          grassTuftsMesh.instanceCount, spectatorsMesh.instanceCount);
            if (!bike.frontGrounded && !bike.rearGrounded) {
                overlay->text("AIRBORNE! %.2f s", bike.airTime);
            } else if (bike.lastJumpAirTime > 0.25f) {
                overlay->text("Last Jump: %.2f s", bike.lastJumpAirTime);
            }
            if (bike.finished) {
                overlay->text("FINISHED!");
            }
        }
        if (overlay->header("Vulkan 1.3 Ultra Graphics")) {
            if (overlay->button("Preset: Fast (60fps)")) {
                enableShadows = false;
                enableBloom = false;
                enableGodRays = false;
                enableFXAA = true;
                enableParticles = true;
                enableWind = true;
            }
            if (overlay->button("Preset: Balanced")) {
                enableShadows = true;
                enableBloom = true;
                enableGodRays = false;
                enableFXAA = true;
                enableParticles = true;
                enableWind = true;
            }
            if (overlay->button("Preset: Ultra (All)")) {
                enableShadows = true;
                enableBloom = true;
                enableGodRays = true;
                enableFXAA = true;
                enableParticles = true;
                enableWind = true;
            }
            overlay->checkBox("Shadows (2048px PCF)", &enableShadows);
            overlay->checkBox("HDR Bloom", &enableBloom);
            overlay->checkBox("God Rays (Sun Shafts)", &enableGodRays);
            overlay->checkBox("FXAA Anti-Aliasing", &enableFXAA);
            overlay->checkBox("Compute Dirt Particles", &enableParticles);
            overlay->checkBox("Wind Sway", &enableWind);
            overlay->sliderFloat("Sun Elevation", &sunElevation, 10.0f, 82.0f);
            overlay->sliderFloat("Sun Azimuth", &sunAzimuth, -180.0f, 180.0f);
            overlay->sliderFloat("Bloom Strength", &bloomStrength, 0.0f, 1.0f);
            overlay->sliderFloat("God Rays Strength", &godRayStrength, 0.0f, 1.5f);
        }
        if (overlay->header("Controls & Physics")) {
            overlay->text("W/S: Pedal/Brake | A/D: Steer | Space: Hop");
            overlay->checkBox("Chase Camera (TPP)", &chaseCamera);
            if (overlay->button("Restart Run")) {
                bike.reset(terrain);
                camInitialized = false;
            }
            overlay->sliderFloat("Gravity", &bikeParams.gravity, 6.0f, 20.0f);
            overlay->sliderFloat("Lateral Grip", &bikeParams.lateralGrip, 4.0f, 20.0f);
            overlay->sliderFloat("Max FOV", &maxFov, 70.0f, 110.0f);
        }
    }
};

VULKAN_EXAMPLE_MAIN()
