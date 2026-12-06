#include "vulkanexamplebase.h"
#include "Terrain.hpp"
#include "BikePhysics.hpp"

#include <array>
#include <algorithm>
#include <cstring>

class VulkanExample : public VulkanExampleBase {
public:
    static constexpr uint32_t SHADOW_MAP_DIM = 2048;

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

    MeshBuffers terrainMesh;
    MeshBuffers gatesMesh;
    MeshBuffers bikeMesh;
    MeshBuffers riderMesh;

    InstancedMesh treesMesh;
    InstancedMesh rocksMesh;
    InstancedMesh bushesMesh;
    InstancedMesh spectatorsMesh;

    struct UniformData {
        glm::mat4 projection;
        glm::mat4 view;
        glm::mat4 invViewProj;
        glm::mat4 lightSpaceMatrix;
        glm::vec4 cameraPos;
        glm::vec4 sunDir;       // xyz = sun dir, w = elapsed time
        glm::vec4 shadowParams; // x = shadow strength
    } uniformData;

    std::array<vks::Buffer, maxConcurrentFrames> uniformBuffers;

    struct ShadowPass {
        VkFormat depthFormat{ VK_FORMAT_D32_SFLOAT };
        VkImage image{ VK_NULL_HANDLE };
        VkDeviceMemory memory{ VK_NULL_HANDLE };
        VkImageView imageView{ VK_NULL_HANDLE };
        VkSampler sampler{ VK_NULL_HANDLE };
        VkRenderPass renderPass{ VK_NULL_HANDLE };
        VkFramebuffer framebuffer{ VK_NULL_HANDLE };
        VkDescriptorSetLayout descriptorSetLayout{ VK_NULL_HANDLE };
        VkPipelineLayout pipelineLayout{ VK_NULL_HANDLE };
        VkPipeline pipeline{ VK_NULL_HANDLE };
        VkPipeline instancedPipeline{ VK_NULL_HANDLE };
        std::array<VkDescriptorSet, maxConcurrentFrames> descriptorSets{};
    } shadow;

    VkDescriptorSetLayout descriptorSetLayout{ VK_NULL_HANDLE };
    VkPipelineLayout pipelineLayout{ VK_NULL_HANDLE };
    VkPipeline mainPipeline{ VK_NULL_HANDLE };
    VkPipeline instancedPipeline{ VK_NULL_HANDLE };
    VkPipeline skyPipeline{ VK_NULL_HANDLE };
    std::array<VkDescriptorSet, maxConcurrentFrames> descriptorSets{};

    Terrain terrain;
    BikeParams bikeParams;
    BikeState bike;

    bool chaseCamera{ true };
    bool jumpQueued{ false };
    bool enableShadows{ true };
    float sunElevation{ 40.0f };
    float sunAzimuth{ -42.0f };
    float elapsedTime{ 0.0f };
    float baseFov{ 68.0f };
    float maxFov{ 92.0f };
    glm::vec3 smoothedCamPos{ 0.0f };
    glm::vec3 smoothedLookAt{ 0.0f };
    bool camInitialized{ false };

    VulkanExample() : VulkanExampleBase() {
        title = "Vulkan Bike Downhill Simulator (Realistic)";
        defaultClearColor = { { 0.46f, 0.64f, 0.84f, 1.0f } };
        settings.overlay = true;
        camera.type = Camera::CameraType::firstperson;
    }

    ~VulkanExample() override {
        if (device) {
            vkDestroyPipeline(device, mainPipeline, nullptr);
            vkDestroyPipeline(device, instancedPipeline, nullptr);
            vkDestroyPipeline(device, skyPipeline, nullptr);
            vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
            vkDestroyDescriptorSetLayout(device, descriptorSetLayout, nullptr);

            vkDestroyPipeline(device, shadow.pipeline, nullptr);
            vkDestroyPipeline(device, shadow.instancedPipeline, nullptr);
            vkDestroyPipelineLayout(device, shadow.pipelineLayout, nullptr);
            vkDestroyDescriptorSetLayout(device, shadow.descriptorSetLayout, nullptr);
            vkDestroyFramebuffer(device, shadow.framebuffer, nullptr);
            vkDestroyRenderPass(device, shadow.renderPass, nullptr);
            vkDestroySampler(device, shadow.sampler, nullptr);
            vkDestroyImageView(device, shadow.imageView, nullptr);
            vkDestroyImage(device, shadow.image, nullptr);
            vkFreeMemory(device, shadow.memory, nullptr);

            terrainMesh.destroy();
            gatesMesh.destroy();
            bikeMesh.destroy();
            riderMesh.destroy();
            treesMesh.destroy();
            rocksMesh.destroy();
            bushesMesh.destroy();
            spectatorsMesh.destroy();

            for (auto& buf : uniformBuffers) {
                buf.destroy();
            }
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

    void generateWorld() {
        std::vector<DownhillVertex> tVerts, gVerts, bVerts, riVerts;
        std::vector<uint32_t> tInds, gInds, bInds, riInds;

        terrain.buildMesh(tVerts, tInds);
        uploadMesh(tVerts, tInds, terrainMesh);

        terrain.buildGatesAndTape(gVerts, gInds);
        uploadMesh(gVerts, gInds, gatesMesh);

        BikeState::buildBikeMesh(bVerts, bInds);
        uploadMesh(bVerts, bInds, bikeMesh);

        BikeState::buildRiderMesh(riVerts, riInds);
        uploadMesh(riVerts, riInds, riderMesh);

        std::vector<DownhillVertex> trVerts, rVerts, buVerts, spVerts;
        std::vector<uint32_t> trInds, rInds, buInds, spInds;
        Terrain::buildTreeMesh(trVerts, trInds);
        Terrain::buildRockMesh(rVerts, rInds);
        Terrain::buildBushMesh(buVerts, buInds);
        Terrain::buildSpectatorMesh(spVerts, spInds);

        uploadMesh(trVerts, trInds, treesMesh.mesh);
        uploadMesh(rVerts, rInds, rocksMesh.mesh);
        uploadMesh(buVerts, buInds, bushesMesh.mesh);
        uploadMesh(spVerts, spInds, spectatorsMesh.mesh);

        std::vector<InstanceData> treeInsts, rockInsts, bushInsts, specInsts;
        terrain.generateInstances(treeInsts, rockInsts, bushInsts, specInsts);
        uploadInstances(treeInsts, treesMesh);
        uploadInstances(rockInsts, rocksMesh);
        uploadInstances(bushInsts, bushesMesh);
        uploadInstances(specInsts, spectatorsMesh);

        bike.reset(terrain);
    }

    VkFormat chooseShadowDepthFormat() {
        const VkFormat candidates[] = { VK_FORMAT_D32_SFLOAT, VK_FORMAT_D16_UNORM };
        for (VkFormat fmt : candidates) {
            VkFormatProperties props{};
            vkGetPhysicalDeviceFormatProperties(physicalDevice, fmt, &props);
            VkFormatFeatureFlags needed = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
            if ((props.optimalTilingFeatures & needed) == needed) {
                return fmt;
            }
        }
        return VK_FORMAT_D16_UNORM;
    }

    void prepareShadowResources() {
        shadow.depthFormat = chooseShadowDepthFormat();

        VkImageCreateInfo imageCI = vks::initializers::imageCreateInfo();
        imageCI.imageType = VK_IMAGE_TYPE_2D;
        imageCI.extent = { SHADOW_MAP_DIM, SHADOW_MAP_DIM, 1 };
        imageCI.mipLevels = 1;
        imageCI.arrayLayers = 1;
        imageCI.samples = VK_SAMPLE_COUNT_1_BIT;
        imageCI.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageCI.format = shadow.depthFormat;
        imageCI.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        VK_CHECK_RESULT(vkCreateImage(device, &imageCI, nullptr, &shadow.image));

        VkMemoryRequirements memReqs{};
        vkGetImageMemoryRequirements(device, shadow.image, &memReqs);
        VkMemoryAllocateInfo memAlloc = vks::initializers::memoryAllocateInfo();
        memAlloc.allocationSize = memReqs.size;
        memAlloc.memoryTypeIndex = vulkanDevice->getMemoryType(memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VK_CHECK_RESULT(vkAllocateMemory(device, &memAlloc, nullptr, &shadow.memory));
        VK_CHECK_RESULT(vkBindImageMemory(device, shadow.image, shadow.memory, 0));

        VkImageViewCreateInfo viewCI = vks::initializers::imageViewCreateInfo();
        viewCI.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewCI.format = shadow.depthFormat;
        viewCI.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
        viewCI.image = shadow.image;
        VK_CHECK_RESULT(vkCreateImageView(device, &viewCI, nullptr, &shadow.imageView));

        VkSamplerCreateInfo samplerCI = vks::initializers::samplerCreateInfo();
        samplerCI.magFilter = VK_FILTER_NEAREST;
        samplerCI.minFilter = VK_FILTER_NEAREST;
        samplerCI.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        samplerCI.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        samplerCI.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        samplerCI.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        samplerCI.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
        samplerCI.maxAnisotropy = 1.0f;
        VK_CHECK_RESULT(vkCreateSampler(device, &samplerCI, nullptr, &shadow.sampler));

        VkAttachmentDescription depthAttachment{};
        depthAttachment.format = shadow.depthFormat;
        depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
        depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        depthAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

        VkAttachmentReference depthRef{ 0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };

        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 0;
        subpass.pDepthStencilAttachment = &depthRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        deps[0].dstSubpass = 0;
        deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        deps[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        deps[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        deps[0].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;

        deps[1].srcSubpass = 0;
        deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        deps[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        deps[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        deps[1].dependencyFlags = VK_DEPENDENCY_BY_REGION_BIT;

        VkRenderPassCreateInfo rpCI = vks::initializers::renderPassCreateInfo();
        rpCI.attachmentCount = 1;
        rpCI.pAttachments = &depthAttachment;
        rpCI.subpassCount = 1;
        rpCI.pSubpasses = &subpass;
        rpCI.dependencyCount = static_cast<uint32_t>(deps.size());
        rpCI.pDependencies = deps.data();
        VK_CHECK_RESULT(vkCreateRenderPass(device, &rpCI, nullptr, &shadow.renderPass));

        VkFramebufferCreateInfo fbCI = vks::initializers::framebufferCreateInfo();
        fbCI.renderPass = shadow.renderPass;
        fbCI.attachmentCount = 1;
        fbCI.pAttachments = &shadow.imageView;
        fbCI.width = SHADOW_MAP_DIM;
        fbCI.height = SHADOW_MAP_DIM;
        fbCI.layers = 1;
        VK_CHECK_RESULT(vkCreateFramebuffer(device, &fbCI, nullptr, &shadow.framebuffer));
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

    void setupDescriptors() {
        std::vector<VkDescriptorPoolSize> poolSizes = {
            vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, maxConcurrentFrames * 2),
            vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, maxConcurrentFrames)
        };
        VkDescriptorPoolCreateInfo poolCI = vks::initializers::descriptorPoolCreateInfo(poolSizes, maxConcurrentFrames * 2);
        VK_CHECK_RESULT(vkCreateDescriptorPool(device, &poolCI, nullptr, &descriptorPool));

        std::vector<VkDescriptorSetLayoutBinding> shadowBindings = {
            vks::initializers::descriptorSetLayoutBinding(
                VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                VK_SHADER_STAGE_VERTEX_BIT,
                0)
        };
        VkDescriptorSetLayoutCreateInfo shadowLayoutCI = vks::initializers::descriptorSetLayoutCreateInfo(shadowBindings);
        VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &shadowLayoutCI, nullptr, &shadow.descriptorSetLayout));

        std::vector<VkDescriptorSetLayoutBinding> mainBindings = {
            vks::initializers::descriptorSetLayoutBinding(
                VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                0),
            vks::initializers::descriptorSetLayoutBinding(
                VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                VK_SHADER_STAGE_FRAGMENT_BIT,
                1)
        };
        VkDescriptorSetLayoutCreateInfo mainLayoutCI = vks::initializers::descriptorSetLayoutCreateInfo(mainBindings);
        VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &mainLayoutCI, nullptr, &descriptorSetLayout));

        VkDescriptorImageInfo shadowImgInfo{};
        shadowImgInfo.sampler = shadow.sampler;
        shadowImgInfo.imageView = shadow.imageView;
        shadowImgInfo.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

        for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
            VkDescriptorSetAllocateInfo sAlloc = vks::initializers::descriptorSetAllocateInfo(descriptorPool, &shadow.descriptorSetLayout, 1);
            VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &sAlloc, &shadow.descriptorSets[i]));
            VkWriteDescriptorSet sWrite = vks::initializers::writeDescriptorSet(
                shadow.descriptorSets[i], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &uniformBuffers[i].descriptor);
            vkUpdateDescriptorSets(device, 1, &sWrite, 0, nullptr);

            VkDescriptorSetAllocateInfo mAlloc = vks::initializers::descriptorSetAllocateInfo(descriptorPool, &descriptorSetLayout, 1);
            VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &mAlloc, &descriptorSets[i]));
            std::array<VkWriteDescriptorSet, 2> mWrites = {
                vks::initializers::writeDescriptorSet(descriptorSets[i], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &uniformBuffers[i].descriptor),
                vks::initializers::writeDescriptorSet(descriptorSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, &shadowImgInfo)
            };
            vkUpdateDescriptorSets(device, static_cast<uint32_t>(mWrites.size()), mWrites.data(), 0, nullptr);
        }
    }

    void preparePipelines() {
        VkPushConstantRange pushRange{ VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(glm::mat4) };

        VkPipelineLayoutCreateInfo shadowPLCI = vks::initializers::pipelineLayoutCreateInfo(&shadow.descriptorSetLayout, 1);
        shadowPLCI.pushConstantRangeCount = 1;
        shadowPLCI.pPushConstantRanges = &pushRange;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &shadowPLCI, nullptr, &shadow.pipelineLayout));

        VkPipelineLayoutCreateInfo mainPLCI = vks::initializers::pipelineLayoutCreateInfo(&descriptorSetLayout, 1);
        mainPLCI.pushConstantRangeCount = 1;
        mainPLCI.pPushConstantRanges = &pushRange;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &mainPLCI, nullptr, &pipelineLayout));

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
        auto depthStencil = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);

        auto mainRaster = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_COUNTER_CLOCKWISE, 0);
        auto blendAttachment = vks::initializers::pipelineColorBlendAttachmentState(0xf, VK_FALSE);
        auto mainColorBlend = vks::initializers::pipelineColorBlendStateCreateInfo(1, &blendAttachment);
        std::vector<VkDynamicState> mainDynStates = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        auto mainDynCI = vks::initializers::pipelineDynamicStateCreateInfo(mainDynStates);

        std::array<VkPipelineShaderStageCreateInfo, 2> mainStages = {
            loadShader(getShadersPath() + "downhill/downhill.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadShader(getShadersPath() + "downhill/downhill.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT)
        };

        VkGraphicsPipelineCreateInfo pipelineCI = vks::initializers::pipelineCreateInfo(pipelineLayout, renderPass, 0);
        pipelineCI.pVertexInputState = &viBase;
        pipelineCI.pInputAssemblyState = &inputAssembly;
        pipelineCI.pRasterizationState = &mainRaster;
        pipelineCI.pColorBlendState = &mainColorBlend;
        pipelineCI.pMultisampleState = &multisample;
        pipelineCI.pViewportState = &viewportState;
        pipelineCI.pDepthStencilState = &depthStencil;
        pipelineCI.pDynamicState = &mainDynCI;
        pipelineCI.stageCount = static_cast<uint32_t>(mainStages.size());
        pipelineCI.pStages = mainStages.data();
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pipelineCI, nullptr, &mainPipeline));

        std::array<VkPipelineShaderStageCreateInfo, 2> instStages = {
            loadShader(getShadersPath() + "downhill/downhill_instanced.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            mainStages[1]
        };
        pipelineCI.pVertexInputState = &viInst;
        pipelineCI.pStages = instStages.data();
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pipelineCI, nullptr, &instancedPipeline));

        // Sky Pipeline (fullscreen triangle na końcu głównego renderpassa)
        auto skyDepth = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_FALSE, VK_COMPARE_OP_LESS_OR_EQUAL);
        std::array<VkPipelineShaderStageCreateInfo, 2> skyStages = {
            loadShader(getShadersPath() + "downhill/sky.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadShader(getShadersPath() + "downhill/sky.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT)
        };
        pipelineCI.pVertexInputState = &viEmpty;
        pipelineCI.pDepthStencilState = &skyDepth;
        pipelineCI.pStages = skyStages.data();
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pipelineCI, nullptr, &skyPipeline));

        // Shadow Pass Pipelines
        auto shadowRaster = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_COUNTER_CLOCKWISE, 0);
        shadowRaster.depthBiasEnable = VK_TRUE;

        VkPipelineColorBlendStateCreateInfo shadowColorBlend = vks::initializers::pipelineColorBlendStateCreateInfo(0, nullptr);
        std::vector<VkDynamicState> shadowDynStates = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS };
        auto shadowDynCI = vks::initializers::pipelineDynamicStateCreateInfo(shadowDynStates);

        VkPipelineShaderStageCreateInfo shadowVertStage = loadShader(getShadersPath() + "downhill/shadow.vert.spv", VK_SHADER_STAGE_VERTEX_BIT);
        VkPipelineShaderStageCreateInfo shadowInstVertStage = loadShader(getShadersPath() + "downhill/shadow_instanced.vert.spv", VK_SHADER_STAGE_VERTEX_BIT);

        VkGraphicsPipelineCreateInfo shadowCI = vks::initializers::pipelineCreateInfo(shadow.pipelineLayout, shadow.renderPass, 0);
        shadowCI.pVertexInputState = &viBase;
        shadowCI.pInputAssemblyState = &inputAssembly;
        shadowCI.pRasterizationState = &shadowRaster;
        shadowCI.pColorBlendState = &shadowColorBlend;
        shadowCI.pMultisampleState = &multisample;
        shadowCI.pViewportState = &viewportState;
        shadowCI.pDepthStencilState = &depthStencil;
        shadowCI.pDynamicState = &shadowDynCI;
        shadowCI.stageCount = 1;
        shadowCI.pStages = &shadowVertStage;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &shadowCI, nullptr, &shadow.pipeline));

        shadowCI.pVertexInputState = &viInst;
        shadowCI.pStages = &shadowInstVertStage;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &shadowCI, nullptr, &shadow.instancedPipeline));
    }

    void prepare() override {
        VulkanExampleBase::prepare();
        generateWorld();
        prepareShadowResources();
        prepareUniformBuffers();
        setupDescriptors();
        preparePipelines();
        prepared = true;
    }

    void updateSimulationAndCamera() {
        float dt = paused ? 0.0f : std::clamp(frameTimer, 0.0f, 0.033f);
        elapsedTime += dt;

        bike.step(dt, terrain, bikeParams,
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
            targetCamPos = bike.pos + glm::vec3(0.0f, 0.96f, 0.0f) + fwd * 0.22f;
            targetLookAt = targetCamPos + fwd * 14.0f - glm::vec3(0.0f, 1.15f, 0.0f);
            upVec = glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) + right * (bike.roll * 0.35f));
        }

        if (!camInitialized) {
            smoothedCamPos = targetCamPos;
            smoothedLookAt = targetLookAt;
            camInitialized = true;
        } else {
            float posLerp = std::min(1.0f, dt * (chaseCamera ? 10.0f : 28.0f));
            float lookLerp = std::min(1.0f, dt * 18.0f);
            smoothedCamPos = glm::mix(smoothedCamPos, targetCamPos, posLerp);
            smoothedLookAt = glm::mix(smoothedLookAt, targetLookAt, lookLerp);
        }

        float speedRatio = std::clamp(bike.speedKmh() / 85.0f, 0.0f, 1.0f);
        float fov = glm::mix(baseFov, maxFov, speedRatio);
        float aspect = (height > 0) ? (static_cast<float>(width) / static_cast<float>(height)) : 1.0f;

        uniformData.projection = glm::perspective(glm::radians(fov), aspect, 0.15f, 1600.0f);
        uniformData.projection[1][1] *= -1.0f;
        uniformData.view = glm::lookAt(smoothedCamPos, smoothedLookAt, upVec);
        uniformData.invViewProj = glm::inverse(uniformData.projection * uniformData.view);
        uniformData.cameraPos = glm::vec4(smoothedCamPos, 1.0f);

        float elRad = glm::radians(sunElevation);
        float azRad = glm::radians(sunAzimuth);
        glm::vec3 sunDir = glm::normalize(glm::vec3(
            std::cos(elRad) * std::sin(azRad),
            std::sin(elRad),
            std::cos(elRad) * std::cos(azRad)
        ));
        uniformData.sunDir = glm::vec4(sunDir, elapsedTime);
        uniformData.shadowParams = glm::vec4(enableShadows ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);

        glm::vec3 focus = bike.pos + glm::vec3(std::sin(bike.yaw), 0.0f, std::cos(bike.yaw)) * 28.0f;
        float halfExtent = 95.0f;
        glm::mat4 lightView = glm::lookAt(focus + sunDir * 190.0f, focus, glm::vec3(0.0f, 1.0f, 0.0f));
        glm::mat4 lightProj = glm::ortho(-halfExtent, halfExtent, -halfExtent, halfExtent, 10.0f, 390.0f);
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
        memcpy(uniformBuffers[currentBuffer].mapped, &uniformData, sizeof(UniformData));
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
        VkCommandBuffer cmdBuffer = drawCmdBuffers[currentBuffer];
        VkCommandBufferBeginInfo cmdBufInfo = vks::initializers::commandBufferBeginInfo();
        VK_CHECK_RESULT(vkBeginCommandBuffer(cmdBuffer, &cmdBufInfo));

        glm::mat4 identity(1.0f);
        glm::mat4 bikeMat = bike.getModelMatrix();

        // --- PASS 1: Shadow Map ---
        if (enableShadows) {
            VkClearValue shadowClear{};
            shadowClear.depthStencil = { 1.0f, 0 };

            VkRenderPassBeginInfo shadowRPBI = vks::initializers::renderPassBeginInfo();
            shadowRPBI.renderPass = shadow.renderPass;
            shadowRPBI.framebuffer = shadow.framebuffer;
            shadowRPBI.renderArea.extent = { SHADOW_MAP_DIM, SHADOW_MAP_DIM };
            shadowRPBI.clearValueCount = 1;
            shadowRPBI.pClearValues = &shadowClear;

            vkCmdBeginRenderPass(cmdBuffer, &shadowRPBI, VK_SUBPASS_CONTENTS_INLINE);

            VkViewport sViewport = vks::initializers::viewport(static_cast<float>(SHADOW_MAP_DIM), static_cast<float>(SHADOW_MAP_DIM), 0.0f, 1.0f);
            vkCmdSetViewport(cmdBuffer, 0, 1, &sViewport);
            VkRect2D sScissor = vks::initializers::rect2D(SHADOW_MAP_DIM, SHADOW_MAP_DIM, 0, 0);
            vkCmdSetScissor(cmdBuffer, 0, 1, &sScissor);
            vkCmdSetDepthBias(cmdBuffer, 1.25f, 0.0f, 1.75f);

            vkCmdBindDescriptorSets(cmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, shadow.pipelineLayout, 0, 1, &shadow.descriptorSets[currentBuffer], 0, nullptr);

            vkCmdBindPipeline(cmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, shadow.pipeline);
            drawNonInstanced(cmdBuffer, shadow.pipelineLayout, terrainMesh, identity);
            drawNonInstanced(cmdBuffer, shadow.pipelineLayout, gatesMesh, identity);
            drawNonInstanced(cmdBuffer, shadow.pipelineLayout, bikeMesh, bikeMat);
            drawNonInstanced(cmdBuffer, shadow.pipelineLayout, riderMesh, bikeMat);

            vkCmdBindPipeline(cmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, shadow.instancedPipeline);
            drawInstanced(cmdBuffer, treesMesh);
            drawInstanced(cmdBuffer, rocksMesh);
            drawInstanced(cmdBuffer, bushesMesh);
            drawInstanced(cmdBuffer, spectatorsMesh);

            vkCmdEndRenderPass(cmdBuffer);
        }

        // --- PASS 2: Główna scena + niebo + HUD ---
        VkClearValue clearValues[2]{};
        clearValues[0].color = defaultClearColor;
        clearValues[1].depthStencil = { 1.0f, 0 };

        VkRenderPassBeginInfo renderPassBI = vks::initializers::renderPassBeginInfo();
        renderPassBI.renderPass = renderPass;
        renderPassBI.renderArea.extent = { width, height };
        renderPassBI.clearValueCount = 2;
        renderPassBI.pClearValues = clearValues;
        renderPassBI.framebuffer = frameBuffers[currentImageIndex];

        vkCmdBeginRenderPass(cmdBuffer, &renderPassBI, VK_SUBPASS_CONTENTS_INLINE);

        VkViewport viewport = vks::initializers::viewport(static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f);
        vkCmdSetViewport(cmdBuffer, 0, 1, &viewport);
        VkRect2D scissor = vks::initializers::rect2D(width, height, 0, 0);
        vkCmdSetScissor(cmdBuffer, 0, 1, &scissor);

        vkCmdBindDescriptorSets(cmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, 1, &descriptorSets[currentBuffer], 0, nullptr);

        vkCmdBindPipeline(cmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, mainPipeline);
        drawNonInstanced(cmdBuffer, pipelineLayout, terrainMesh, identity);
        drawNonInstanced(cmdBuffer, pipelineLayout, gatesMesh, identity);
        drawNonInstanced(cmdBuffer, pipelineLayout, bikeMesh, bikeMat);
        if (chaseCamera) {
            drawNonInstanced(cmdBuffer, pipelineLayout, riderMesh, bikeMat);
        }

        vkCmdBindPipeline(cmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, instancedPipeline);
        drawInstanced(cmdBuffer, treesMesh);
        drawInstanced(cmdBuffer, rocksMesh);
        drawInstanced(cmdBuffer, bushesMesh);
        drawInstanced(cmdBuffer, spectatorsMesh);

        // Niebo na końcu (early-Z pomija zasłonięte piksele!)
        vkCmdBindPipeline(cmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, skyPipeline);
        vkCmdDraw(cmdBuffer, 3, 1, 0, 0);

        drawUI(cmdBuffer);
        vkCmdEndRenderPass(cmdBuffer);

        VK_CHECK_RESULT(vkEndCommandBuffer(cmdBuffer));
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
            overlay->text("Instanced: %u trees, %u rocks, %u bushes, %u fans",
                          treesMesh.instanceCount, rocksMesh.instanceCount,
                          bushesMesh.instanceCount, spectatorsMesh.instanceCount);
            if (!bike.frontGrounded && !bike.rearGrounded) {
                overlay->text("AIRBORNE! %.2f s", bike.airTime);
            } else if (bike.lastJumpAirTime > 0.25f) {
                overlay->text("Last Jump: %.2f s", bike.lastJumpAirTime);
            }
            if (bike.finished) {
                overlay->text("FINISHED!");
            }
        }
        if (overlay->header("Sun & Shadows")) {
            overlay->checkBox("Enable Shadows", &enableShadows);
            overlay->sliderFloat("Sun Elevation", &sunElevation, 12.0f, 82.0f);
            overlay->sliderFloat("Sun Azimuth", &sunAzimuth, -180.0f, 180.0f);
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
