#pragma once

#include "GameTypes.hpp"
#include "GameWorld.hpp"
#include "ProceduralMeshes.hpp"
#include "VulkanSync2.hpp"
#include "VulkanDevice.h"
#include "VulkanBuffer.h"

#include <array>
#include <functional>
#include <string>
#include <vector>
#include <vulkan/vulkan.h>

class RenderPipeline {
public:
    static constexpr uint32_t MAX_INSTANCES = 512;
    static constexpr uint32_t MAX_PARTICLES = 2048;
    static constexpr uint32_t MAX_LIGHTS = 16;
    static constexpr uint32_t MAX_EMITTERS = 8;
    static constexpr uint32_t SHADOW_SIZE = 2048;
    static constexpr uint32_t TEX_SIZE = 512;
    static constexpr uint32_t TEX_LAYERS = 18; // 0..7 albedo, 8..15 normal/orm, 16 fire, 17 smoke
    static constexpr uint32_t BLOOM_MIPS = 5;

    struct alignas(16) GPUPointLight {
        glm::vec4 posRadius;
        glm::vec4 colorIntensity;
    };

    struct alignas(16) SceneUBO {
        glm::mat4 view;
        glm::mat4 proj;
        glm::mat4 viewProj;
        glm::mat4 invViewProj;
        glm::mat4 lightViewProj;
        glm::vec4 frustumPlanes[6];
        glm::vec4 cameraPosTime;
        glm::vec4 sunDirIntensity;
        glm::vec4 sunColorNight;
        glm::vec4 ambientSkyColor;
        glm::vec4 ambientGroundColor;
        glm::vec4 screenParams; // x=w, y=h, z=lightCount, w=dt
        glm::uvec4 renderFlags; // x=shadows, y=gtao, z=volumetrics, w=retro
        glm::vec4 burstInfo;    // xyz=pos, w=mode (0=none,1=transform,2=cauldron)
        glm::uvec4 emitterInfo; // x=emitterCount
        GPUPointLight lights[MAX_LIGHTS];
        glm::vec4 fireEmitters[MAX_EMITTERS]; // xyz=wick/cauldron pos, w=1(torch) / 2(cauldron)
    };

    struct alignas(16) GPUInstanceData {
        glm::mat4 model;
        glm::vec4 tintEmissive;
        glm::uvec4 meshMatInfo;
        glm::vec4 boundsSphere;
    };

    struct alignas(16) GPUMeshRange {
        uint32_t firstIndex;
        uint32_t indexCount;
        int32_t  vertexOffset;
        float    boundingRadius;
    };

    struct alignas(16) GPUParticle {
        glm::vec4 posLife;    // xyz=pos, w=life
        glm::vec4 velMaxLife; // xyz=vel, w=maxLife
        glm::vec4 colorSize;  // rgb=color, w=baseSize
        glm::vec4 rotType;    // x=angle, y=angVel, z=type(0=fire/spark,1=smoke), w=alphaScale
    };

    struct ImageResource {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkFormat format = VK_FORMAT_UNDEFINED;
        uint32_t width = 0;
        uint32_t height = 0;
        uint32_t layers = 1;
        VkImageLayout currentLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    };

    void init(vks::VulkanDevice* vksDevice,
              VkQueue graphicsQueue,
              VkRenderPass swapchainRenderPass,
              VkFormat swapchainColorFormat,
              VkFormat baseDepthFormat,
              uint32_t width,
              uint32_t height,
              const std::string& shaderDir,
              bool enableDrawIndirectCount);

    void resize(uint32_t width, uint32_t height);
    void cleanup();

    void recordFrame(VkCommandBuffer cmd,
                     VkFramebuffer swapchainFramebuffer,
                     VkRenderPass swapchainRenderPass,
                     uint32_t width,
                     uint32_t height,
                     float dt,
                     const GameWorld& world,
                     const RenderSettings& settings,
                     const glm::mat4& view,
                     const glm::mat4& proj,
                     const glm::vec3& camPos,
                     const std::function<void(VkCommandBuffer)>& drawUICallback);

private:
    vks::VulkanDevice* vulkanDevice = nullptr;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    std::string shaderBaseDir;
    bool supportsDrawIndirectCount = false;

    uint32_t screenWidth = 1280;
    uint32_t screenHeight = 720;
    VkFormat depthFormat = VK_FORMAT_D32_SFLOAT;
    VkFormat shadowFormat = VK_FORMAT_D32_SFLOAT;
    VkFormat swapColorFormat = VK_FORMAT_B8G8R8A8_UNORM;

    VkSampler linearClampSampler = VK_NULL_HANDLE;
    VkSampler linearRepeatSampler = VK_NULL_HANDLE;
    VkSampler nearestClampSampler = VK_NULL_HANDLE;

    std::vector<MeshRange> meshRanges;
    vks::Buffer vertexBuffer;
    vks::Buffer indexBuffer;
    vks::Buffer meshRangeBuffer;
    vks::Buffer sceneUBOBuffer;
    vks::Buffer instanceBuffer;
    vks::Buffer visibleInstanceBuffer;
    vks::Buffer indirectCmdBuffer;
    vks::Buffer drawCountBuffer;
    vks::Buffer particleBuffer;

    ImageResource pbrAtlas;
    ImageResource shadowMap;
    ImageResource gbufferAlbedoAO;
    ImageResource gbufferNormalRough;
    ImageResource gbufferMetalEmissive;
    ImageResource gbufferDepth;
    ImageResource gtaoRaw;
    ImageResource gtaoBlurred;
    ImageResource hdrColor;
    std::array<ImageResource, BLOOM_MIPS> bloomMips;
    ImageResource ldrOutput;

    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;

    VkDescriptorSetLayout genTexSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout genTexPipeLayout = VK_NULL_HANDLE;
    VkPipeline genTexPipe = VK_NULL_HANDLE;
    VkDescriptorSet genTexSet = VK_NULL_HANDLE;

    VkDescriptorSetLayout cullSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout cullPipeLayout = VK_NULL_HANDLE;
    VkPipeline cullPipe = VK_NULL_HANDLE;
    VkDescriptorSet cullSet = VK_NULL_HANDLE;

    VkDescriptorSetLayout particlesSimSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout particlesSimPipeLayout = VK_NULL_HANDLE;
    VkPipeline particlesSimPipe = VK_NULL_HANDLE;
    VkDescriptorSet particlesSimSet = VK_NULL_HANDLE;

    VkDescriptorSetLayout shadowSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout shadowPipeLayout = VK_NULL_HANDLE;
    VkPipeline shadowPipe = VK_NULL_HANDLE;
    VkDescriptorSet shadowSet = VK_NULL_HANDLE;

    VkDescriptorSetLayout gbufferSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout gbufferPipeLayout = VK_NULL_HANDLE;
    VkPipeline gbufferPipe = VK_NULL_HANDLE;
    VkDescriptorSet gbufferSet = VK_NULL_HANDLE;

    VkDescriptorSetLayout gtaoSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout gtaoPipeLayout = VK_NULL_HANDLE;
    VkPipeline gtaoPipe = VK_NULL_HANDLE;
    VkDescriptorSet gtaoSet = VK_NULL_HANDLE;

    VkDescriptorSetLayout gtaoBlurSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout gtaoBlurPipeLayout = VK_NULL_HANDLE;
    VkPipeline gtaoBlurPipe = VK_NULL_HANDLE;
    VkDescriptorSet gtaoBlurSet = VK_NULL_HANDLE;

    VkDescriptorSetLayout deferredSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout deferredPipeLayout = VK_NULL_HANDLE;
    VkPipeline deferredPipe = VK_NULL_HANDLE;
    VkDescriptorSet deferredSet = VK_NULL_HANDLE;

    VkDescriptorSetLayout particleRenderSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout particleRenderPipeLayout = VK_NULL_HANDLE;
    VkPipeline particleRenderPipe = VK_NULL_HANDLE; // Additive fire & sparks
    VkPipeline smokeRenderPipe = VK_NULL_HANDLE;    // Alpha-blended smoke
    VkDescriptorSet particleRenderSet = VK_NULL_HANDLE;

    VkDescriptorSetLayout bloomDownSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout bloomDownPipeLayout = VK_NULL_HANDLE;
    VkPipeline bloomDownPipe = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, BLOOM_MIPS> bloomDownSets{};

    VkDescriptorSetLayout bloomUpSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout bloomUpPipeLayout = VK_NULL_HANDLE;
    VkPipeline bloomUpPipe = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, BLOOM_MIPS - 1> bloomUpSets{};

    VkDescriptorSetLayout postSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout postPipeLayout = VK_NULL_HANDLE;
    VkPipeline postPipe = VK_NULL_HANDLE;
    VkDescriptorSet postSet = VK_NULL_HANDLE;

    VkDescriptorSetLayout presentSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout presentPipeLayout = VK_NULL_HANDLE;
    VkPipeline presentPipe = VK_NULL_HANDLE;
    VkDescriptorSet presentSet = VK_NULL_HANDLE;

    VkFormat chooseDepthFormat(bool needSampled);
    VkShaderModule loadShaderModule(const std::string& filename);
    void createSamplers();
    void createImage(ImageResource& img, uint32_t w, uint32_t h, uint32_t layers,
                     VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect);
    void destroyImage(ImageResource& img);
    void createScreenResources();
    void destroyScreenResources();
    void createBuffersAndMeshes();
    void createDescriptorLayoutsAndPool();
    void allocateDescriptorSets();
    void updateStaticDescriptorSets();
    void updateScreenDescriptorSets();
    void createPipelines(VkRenderPass swapchainRenderPass);
    void generateProceduralTextures();

    void buildRoomInstances(const GameWorld& world,
                            std::vector<GPUInstanceData>& outInstances,
                            std::vector<GPUPointLight>& outLights,
                            std::vector<glm::vec4>& outEmitters) const;
};
