#include "RenderPipeline.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace {

void createDeviceBufferWithStaging(vks::VulkanDevice* dev,
                                   VkQueue queue,
                                   VkBufferUsageFlags usage,
                                   VkDeviceSize size,
                                   const void* srcData,
                                   vks::Buffer& dstBuffer)
{
    if (srcData) {
        vks::Buffer staging;
        VK_CHECK_RESULT(dev->createBuffer(
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &staging, size, const_cast<void*>(srcData)));
        VK_CHECK_RESULT(dev->createBuffer(
            usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            &dstBuffer, size));
        dev->copyBuffer(&staging, &dstBuffer, queue);
        staging.destroy();
    } else {
        VK_CHECK_RESULT(dev->createBuffer(
            usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            &dstBuffer, size));
    }
}

void extractFrustumPlanes(const glm::mat4& vp, glm::vec4 planes[6]) {
    glm::mat4 m = glm::transpose(vp);
    planes[0] = m[3] + m[0];
    planes[1] = m[3] - m[0];
    planes[2] = m[3] + m[1];
    planes[3] = m[3] - m[1];
    planes[4] = m[2];
    planes[5] = m[3] - m[2];
    for (int i = 0; i < 6; ++i) {
        float len = glm::length(glm::vec3(planes[i]));
        if (len > 1e-6f) planes[i] /= len;
    }
}

void transitionImage(VkCommandBuffer cmd,
                     RenderPipeline::ImageResource& img,
                     VkPipelineStageFlags2 srcStage,
                     VkAccessFlags2 srcAccess,
                     VkPipelineStageFlags2 dstStage,
                     VkAccessFlags2 dstAccess,
                     VkImageLayout newLayout,
                     VkImageAspectFlags aspect)
{
    vksync2::insertImageBarrier(
        cmd, img.image,
        srcStage, srcAccess,
        dstStage, dstAccess,
        img.currentLayout, newLayout,
        aspect, 0, 1, 0, img.layers);
    img.currentLayout = newLayout;
}

VkDescriptorSetLayoutBinding makeBinding(uint32_t binding, VkDescriptorType type, VkShaderStageFlags stages) {
    VkDescriptorSetLayoutBinding b{};
    b.binding = binding;
    b.descriptorType = type;
    b.descriptorCount = 1;
    b.stageFlags = stages;
    return b;
}

} // namespace

VkFormat RenderPipeline::chooseDepthFormat(bool needSampled) {
    const std::array<VkFormat, 3> candidates = {
        VK_FORMAT_D32_SFLOAT,
        VK_FORMAT_D24_UNORM_S8_UINT,
        VK_FORMAT_D16_UNORM
    };
    VkFormatFeatureFlags req = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT;
    if (needSampled) req |= VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;

    for (VkFormat fmt : candidates) {
        VkFormatProperties props{};
        vkGetPhysicalDeviceFormatProperties(vulkanDevice->physicalDevice, fmt, &props);
        if ((props.optimalTilingFeatures & req) == req) {
            return fmt;
        }
    }
    return VK_FORMAT_D32_SFLOAT;
}

VkShaderModule RenderPipeline::loadShaderModule(const std::string& filename) {
    std::ifstream file(filename, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open SPIR-V shader: " + filename);
    }
    size_t size = static_cast<size_t>(file.tellg());
    file.seekg(0, std::ios::beg);
    std::vector<char> code(size);
    file.read(code.data(), size);

    VkShaderModuleCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    ci.codeSize = size;
    ci.pCode = reinterpret_cast<const uint32_t*>(code.data());

    VkShaderModule mod = VK_NULL_HANDLE;
    VK_CHECK_RESULT(vkCreateShaderModule(device, &ci, nullptr, &mod));
    return mod;
}

void RenderPipeline::createSamplers() {
    auto mk = [&](VkFilter filter, VkSamplerAddressMode mode) {
        VkSamplerCreateInfo sci{};
        sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        sci.magFilter = filter;
        sci.minFilter = filter;
        sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        sci.addressModeU = mode;
        sci.addressModeV = mode;
        sci.addressModeW = mode;
        sci.maxLod = 1.0f;
        sci.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
        VkSampler s = VK_NULL_HANDLE;
        VK_CHECK_RESULT(vkCreateSampler(device, &sci, nullptr, &s));
        return s;
    };
    linearClampSampler  = mk(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    linearRepeatSampler = mk(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT);
    nearestClampSampler = mk(VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
}

void RenderPipeline::createImage(ImageResource& img, uint32_t w, uint32_t h, uint32_t layers,
                                 VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect)
{
    img.width = std::max(1u, w);
    img.height = std::max(1u, h);
    img.layers = layers;
    img.format = fmt;
    img.currentLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = fmt;
    ici.extent = { img.width, img.height, 1 };
    ici.mipLevels = 1;
    ici.arrayLayers = layers;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = usage;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK_RESULT(vkCreateImage(device, &ici, nullptr, &img.image));

    VkMemoryRequirements memReq{};
    vkGetImageMemoryRequirements(device, img.image, &memReq);
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = memReq.size;
    mai.memoryTypeIndex = vulkanDevice->getMemoryType(memReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK_RESULT(vkAllocateMemory(device, &mai, nullptr, &img.memory));
    VK_CHECK_RESULT(vkBindImageMemory(device, img.image, img.memory, 0));

    VkImageViewCreateInfo ivci{};
    ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ivci.image = img.image;
    ivci.viewType = (layers > 1) ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
    ivci.format = fmt;
    ivci.subresourceRange.aspectMask = aspect;
    ivci.subresourceRange.baseMipLevel = 0;
    ivci.subresourceRange.levelCount = 1;
    ivci.subresourceRange.baseArrayLayer = 0;
    ivci.subresourceRange.layerCount = layers;
    VK_CHECK_RESULT(vkCreateImageView(device, &ivci, nullptr, &img.view));
}

void RenderPipeline::destroyImage(ImageResource& img) {
    if (img.view != VK_NULL_HANDLE) vkDestroyImageView(device, img.view, nullptr);
    if (img.image != VK_NULL_HANDLE) vkDestroyImage(device, img.image, nullptr);
    if (img.memory != VK_NULL_HANDLE) vkFreeMemory(device, img.memory, nullptr);
    img = ImageResource{};
}

void RenderPipeline::createScreenResources() {
    const uint32_t w = std::max(1u, screenWidth);
    const uint32_t h = std::max(1u, screenHeight);

    createImage(gbufferAlbedoAO, w, h, 1, VK_FORMAT_R8G8B8A8_UNORM,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage(gbufferNormalRough, w, h, 1, VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage(gbufferMetalEmissive, w, h, 1, VK_FORMAT_R8G8B8A8_UNORM,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage(gbufferDepth, w, h, 1, depthFormat,
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);

    createImage(gtaoRaw, w, h, 1, VK_FORMAT_R8G8B8A8_UNORM,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage(gtaoBlurred, w, h, 1, VK_FORMAT_R8G8B8A8_UNORM,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);

    createImage(hdrColor, w, h, 1, VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                VK_IMAGE_ASPECT_COLOR_BIT);

    uint32_t bw = w, bh = h;
    for (uint32_t i = 0; i < BLOOM_MIPS; ++i) {
        bw = std::max(1u, bw / 2);
        bh = std::max(1u, bh / 2);
        createImage(bloomMips[i], bw, bh, 1, VK_FORMAT_R16G16B16A16_SFLOAT,
                    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    }

    createImage(ldrOutput, w, h, 1, VK_FORMAT_R8G8B8A8_UNORM,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
}

void RenderPipeline::destroyScreenResources() {
    destroyImage(gbufferAlbedoAO);
    destroyImage(gbufferNormalRough);
    destroyImage(gbufferMetalEmissive);
    destroyImage(gbufferDepth);
    destroyImage(gtaoRaw);
    destroyImage(gtaoBlurred);
    destroyImage(hdrColor);
    for (auto& b : bloomMips) destroyImage(b);
    destroyImage(ldrOutput);
}

void RenderPipeline::createBuffersAndMeshes() {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    ProceduralMeshes::buildAllMeshes(vertices, indices, meshRanges);

    createDeviceBufferWithStaging(vulkanDevice, queue, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                  vertices.size() * sizeof(Vertex), vertices.data(), vertexBuffer);
    createDeviceBufferWithStaging(vulkanDevice, queue, VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                  indices.size() * sizeof(uint32_t), indices.data(), indexBuffer);

    std::vector<GPUMeshRange> gpuRanges(meshRanges.size());
    for (size_t i = 0; i < meshRanges.size(); ++i) {
        gpuRanges[i] = { meshRanges[i].firstIndex, meshRanges[i].indexCount,
                         meshRanges[i].vertexOffset, meshRanges[i].boundingRadius };
    }
    createDeviceBufferWithStaging(vulkanDevice, queue, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                  gpuRanges.size() * sizeof(GPUMeshRange), gpuRanges.data(), meshRangeBuffer);

    createDeviceBufferWithStaging(vulkanDevice, queue, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                  sizeof(SceneUBO), nullptr, sceneUBOBuffer);
    createDeviceBufferWithStaging(vulkanDevice, queue, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                  MAX_INSTANCES * sizeof(GPUInstanceData), nullptr, instanceBuffer);
    createDeviceBufferWithStaging(vulkanDevice, queue, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                  MAX_INSTANCES * sizeof(GPUInstanceData), nullptr, visibleInstanceBuffer);
    createDeviceBufferWithStaging(vulkanDevice, queue,
                                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT,
                                  MAX_INSTANCES * sizeof(VkDrawIndexedIndirectCommand), nullptr, indirectCmdBuffer);
    createDeviceBufferWithStaging(vulkanDevice, queue,
                                  VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT,
                                  sizeof(uint32_t) * 4, nullptr, drawCountBuffer);

    std::vector<GPUParticle> initParticles(MAX_PARTICLES);
    for (uint32_t i = 0; i < MAX_PARTICLES; ++i) {
        initParticles[i].posLife    = glm::vec4(0.0f, -10.0f, 0.0f, -float(i % 90) * 0.03f);
        initParticles[i].velMaxLife = glm::vec4(0.0f, 0.5f, 0.0f, 1.0f);
        initParticles[i].colorSize  = glm::vec4(1.0f, 0.5f, 0.1f, 0.1f);
        initParticles[i].rotType    = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    }
    createDeviceBufferWithStaging(vulkanDevice, queue, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                  initParticles.size() * sizeof(GPUParticle), initParticles.data(), particleBuffer);
}

void RenderPipeline::createDescriptorLayoutsAndPool() {
    auto mkLayout = [&](const std::vector<VkDescriptorSetLayoutBinding>& bindings) {
        VkDescriptorSetLayoutCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        ci.bindingCount = static_cast<uint32_t>(bindings.size());
        ci.pBindings = bindings.data();
        VkDescriptorSetLayout l = VK_NULL_HANDLE;
        VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &ci, nullptr, &l));
        return l;
    };

    genTexSetLayout = mkLayout({
        makeBinding(0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_SHADER_STAGE_COMPUTE_BIT)
    });
    cullSetLayout = mkLayout({
        makeBinding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_SHADER_STAGE_COMPUTE_BIT)
    });
    particlesSimSetLayout = mkLayout({
        makeBinding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_SHADER_STAGE_COMPUTE_BIT)
    });
    shadowSetLayout = mkLayout({
        makeBinding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT),
        makeBinding(1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_SHADER_STAGE_VERTEX_BIT)
    });
    gbufferSetLayout = mkLayout({
        makeBinding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT),
        makeBinding(1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT),
        makeBinding(2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT)
    });
    gtaoSetLayout = mkLayout({
        makeBinding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_SHADER_STAGE_COMPUTE_BIT)
    });
    gtaoBlurSetLayout = mkLayout({
        makeBinding(0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_SHADER_STAGE_COMPUTE_BIT)
    });
    deferredSetLayout = mkLayout({
        makeBinding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(5, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(6, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(7, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_SHADER_STAGE_COMPUTE_BIT)
    });
    particleRenderSetLayout = mkLayout({
        makeBinding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT),
        makeBinding(1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_SHADER_STAGE_VERTEX_BIT),
        makeBinding(2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT)
    });
    bloomDownSetLayout = mkLayout({
        makeBinding(0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_SHADER_STAGE_COMPUTE_BIT)
    });
    bloomUpSetLayout = mkLayout({
        makeBinding(0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_SHADER_STAGE_COMPUTE_BIT)
    });
    postSetLayout = mkLayout({
        makeBinding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_COMPUTE_BIT),
        makeBinding(3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_SHADER_STAGE_COMPUTE_BIT)
    });
    presentSetLayout = mkLayout({
        makeBinding(0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT)
    });

    const std::array<VkDescriptorPoolSize, 4> poolSizes = {{
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 16 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 24 },
        { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 24 },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 56 }
    }};
    VkDescriptorPoolCreateInfo pci{};
    pci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pci.maxSets = 32;
    pci.poolSizeCount = static_cast<uint32_t>(poolSizes.size());
    pci.pPoolSizes = poolSizes.data();
    VK_CHECK_RESULT(vkCreateDescriptorPool(device, &pci, nullptr, &descriptorPool));
}

void RenderPipeline::allocateDescriptorSets() {
    auto alloc = [&](VkDescriptorSetLayout layout) {
        VkDescriptorSetAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        ai.descriptorPool = descriptorPool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &layout;
        VkDescriptorSet s = VK_NULL_HANDLE;
        VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &ai, &s));
        return s;
    };

    genTexSet         = alloc(genTexSetLayout);
    cullSet           = alloc(cullSetLayout);
    particlesSimSet   = alloc(particlesSimSetLayout);
    shadowSet         = alloc(shadowSetLayout);
    gbufferSet        = alloc(gbufferSetLayout);
    gtaoSet           = alloc(gtaoSetLayout);
    gtaoBlurSet       = alloc(gtaoBlurSetLayout);
    deferredSet       = alloc(deferredSetLayout);
    particleRenderSet = alloc(particleRenderSetLayout);
    for (uint32_t i = 0; i < BLOOM_MIPS; ++i) bloomDownSets[i] = alloc(bloomDownSetLayout);
    for (uint32_t i = 0; i < BLOOM_MIPS - 1; ++i) bloomUpSets[i] = alloc(bloomUpSetLayout);
    postSet           = alloc(postSetLayout);
    presentSet        = alloc(presentSetLayout);
}

void RenderPipeline::updateStaticDescriptorSets() {
    std::vector<VkWriteDescriptorSet> writes;
    std::vector<VkDescriptorBufferInfo> bufInfos;
    std::vector<VkDescriptorImageInfo> imgInfos;
    bufInfos.reserve(32);
    imgInfos.reserve(16);

    auto writeBuf = [&](VkDescriptorSet set, uint32_t binding, VkDescriptorType type, const vks::Buffer& buf) {
        bufInfos.push_back({ buf.buffer, 0, buf.size });
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = set;
        w.dstBinding = binding;
        w.descriptorCount = 1;
        w.descriptorType = type;
        w.pBufferInfo = &bufInfos.back();
        writes.push_back(w);
    };
    auto writeImg = [&](VkDescriptorSet set, uint32_t binding, VkDescriptorType type, VkSampler sampler, VkImageView view, VkImageLayout layout) {
        imgInfos.push_back({ sampler, view, layout });
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = set;
        w.dstBinding = binding;
        w.descriptorCount = 1;
        w.descriptorType = type;
        w.pImageInfo = &imgInfos.back();
        writes.push_back(w);
    };

    writeImg(genTexSet, 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, pbrAtlas.view, VK_IMAGE_LAYOUT_GENERAL);

    writeBuf(cullSet, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sceneUBOBuffer);
    writeBuf(cullSet, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, instanceBuffer);
    writeBuf(cullSet, 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, meshRangeBuffer);
    writeBuf(cullSet, 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, visibleInstanceBuffer);
    writeBuf(cullSet, 4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, indirectCmdBuffer);
    writeBuf(cullSet, 5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, drawCountBuffer);

    writeBuf(particlesSimSet, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sceneUBOBuffer);
    writeBuf(particlesSimSet, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, particleBuffer);

    writeBuf(shadowSet, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sceneUBOBuffer);
    writeBuf(shadowSet, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, visibleInstanceBuffer);

    writeBuf(gbufferSet, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sceneUBOBuffer);
    writeBuf(gbufferSet, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, visibleInstanceBuffer);
    writeImg(gbufferSet, 2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, linearRepeatSampler, pbrAtlas.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    writeBuf(particleRenderSet, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sceneUBOBuffer);
    writeBuf(particleRenderSet, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, particleBuffer);
    writeImg(particleRenderSet, 2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, linearClampSampler, pbrAtlas.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    vkUpdateDescriptorSets(device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
}

void RenderPipeline::updateScreenDescriptorSets() {
    std::vector<VkWriteDescriptorSet> writes;
    std::vector<VkDescriptorBufferInfo> bufInfos;
    std::vector<VkDescriptorImageInfo> imgInfos;
    bufInfos.reserve(8);
    imgInfos.reserve(40);

    auto writeBuf = [&](VkDescriptorSet set, uint32_t binding, const vks::Buffer& buf) {
        bufInfos.push_back({ buf.buffer, 0, buf.size });
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = set;
        w.dstBinding = binding;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        w.pBufferInfo = &bufInfos.back();
        writes.push_back(w);
    };
    auto writeImg = [&](VkDescriptorSet set, uint32_t binding, VkDescriptorType type, VkSampler sampler, VkImageView view, VkImageLayout layout) {
        imgInfos.push_back({ sampler, view, layout });
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = set;
        w.dstBinding = binding;
        w.descriptorCount = 1;
        w.descriptorType = type;
        w.pImageInfo = &imgInfos.back();
        writes.push_back(w);
    };

    writeBuf(gtaoSet, 0, sceneUBOBuffer);
    writeImg(gtaoSet, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nearestClampSampler, gbufferDepth.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    writeImg(gtaoSet, 2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nearestClampSampler, gbufferNormalRough.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    writeImg(gtaoSet, 3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, gtaoRaw.view, VK_IMAGE_LAYOUT_GENERAL);

    writeImg(gtaoBlurSet, 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, linearClampSampler, gtaoRaw.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    writeImg(gtaoBlurSet, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nearestClampSampler, gbufferDepth.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    writeImg(gtaoBlurSet, 2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, gtaoBlurred.view, VK_IMAGE_LAYOUT_GENERAL);

    writeBuf(deferredSet, 0, sceneUBOBuffer);
    writeImg(deferredSet, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nearestClampSampler, gbufferAlbedoAO.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    writeImg(deferredSet, 2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nearestClampSampler, gbufferNormalRough.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    writeImg(deferredSet, 3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nearestClampSampler, gbufferMetalEmissive.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    writeImg(deferredSet, 4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nearestClampSampler, gbufferDepth.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    writeImg(deferredSet, 5, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, linearClampSampler, gtaoBlurred.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    writeImg(deferredSet, 6, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nearestClampSampler, shadowMap.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    writeImg(deferredSet, 7, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, hdrColor.view, VK_IMAGE_LAYOUT_GENERAL);

    for (uint32_t i = 0; i < BLOOM_MIPS; ++i) {
        VkImageView srcView = (i == 0) ? hdrColor.view : bloomMips[i - 1].view;
        writeImg(bloomDownSets[i], 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, linearClampSampler, srcView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        writeImg(bloomDownSets[i], 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, bloomMips[i].view, VK_IMAGE_LAYOUT_GENERAL);
    }

    for (uint32_t i = 0; i < BLOOM_MIPS - 1; ++i) {
        writeImg(bloomUpSets[i], 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, linearClampSampler, bloomMips[i + 1].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        writeImg(bloomUpSets[i], 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, bloomMips[i].view, VK_IMAGE_LAYOUT_GENERAL);
    }

    writeBuf(postSet, 0, sceneUBOBuffer);
    writeImg(postSet, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, linearClampSampler, hdrColor.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    writeImg(postSet, 2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, linearClampSampler, bloomMips[0].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    writeImg(postSet, 3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_NULL_HANDLE, ldrOutput.view, VK_IMAGE_LAYOUT_GENERAL);

    writeImg(presentSet, 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, linearClampSampler, ldrOutput.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    vkUpdateDescriptorSets(device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
}

void RenderPipeline::createPipelines(VkRenderPass swapchainRenderPass) {
    auto mkCompute = [&](VkDescriptorSetLayout setLayout, uint32_t pushBytes, const std::string& spv,
                         VkPipelineLayout& outLayout, VkPipeline& outPipe) {
        VkPushConstantRange pcr{ VK_SHADER_STAGE_COMPUTE_BIT, 0, pushBytes };
        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.setLayoutCount = 1;
        plci.pSetLayouts = &setLayout;
        if (pushBytes > 0) {
            plci.pushConstantRangeCount = 1;
            plci.pPushConstantRanges = &pcr;
        }
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &plci, nullptr, &outLayout));

        VkShaderModule mod = loadShaderModule(shaderBaseDir + spv);
        VkComputePipelineCreateInfo cpci{};
        cpci.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        cpci.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cpci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cpci.stage.module = mod;
        cpci.stage.pName = "main";
        cpci.layout = outLayout;
        VK_CHECK_RESULT(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &cpci, nullptr, &outPipe));
        vkDestroyShaderModule(device, mod, nullptr);
    };

    mkCompute(genTexSetLayout,        0, "gen_textures.comp.spv",     genTexPipeLayout,       genTexPipe);
    mkCompute(cullSetLayout,         16, "cull_indirect.comp.spv",   cullPipeLayout,         cullPipe);
    mkCompute(particlesSimSetLayout,  0, "particles.comp.spv",       particlesSimPipeLayout, particlesSimPipe);
    mkCompute(gtaoSetLayout,          0, "gtao.comp.spv",            gtaoPipeLayout,         gtaoPipe);
    mkCompute(gtaoBlurSetLayout,      0, "gtao_blur.comp.spv",       gtaoBlurPipeLayout,     gtaoBlurPipe);
    mkCompute(deferredSetLayout,      0, "deferred_pbr.comp.spv",    deferredPipeLayout,     deferredPipe);
    mkCompute(bloomDownSetLayout,    16, "bloom_downsample.comp.spv",bloomDownPipeLayout,    bloomDownPipe);
    mkCompute(bloomUpSetLayout,      16, "bloom_upsample.comp.spv",  bloomUpPipeLayout,      bloomUpPipe);
    mkCompute(postSetLayout,          0, "postprocess.comp.spv",     postPipeLayout,         postPipe);

    const std::array<VkDynamicState, 7> dynStates = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR,
        VK_DYNAMIC_STATE_CULL_MODE,
        VK_DYNAMIC_STATE_FRONT_FACE,
        VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE,
        VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE,
        VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY
    };
    VkPipelineDynamicStateCreateInfo dynCI{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
    dynCI.dynamicStateCount = static_cast<uint32_t>(dynStates.size());
    dynCI.pDynamicStates = dynStates.data();

    VkPipelineViewportStateCreateInfo vpCI{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
    vpCI.viewportCount = 1;
    vpCI.scissorCount = 1;

    VkPipelineInputAssemblyStateCreateInfo iaCI{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
    iaCI.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineMultisampleStateCreateInfo msCI{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
    msCI.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineRasterizationStateCreateInfo rastCI{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
    rastCI.polygonMode = VK_POLYGON_MODE_FILL;
    rastCI.lineWidth = 1.0f;

    VkPipelineDepthStencilStateCreateInfo dsCI{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    dsCI.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

    auto vertBinding = Vertex::getBindingDescription();
    auto vertAttribs = Vertex::getAttributeDescriptions();

    // 1. Shadow Pipeline
    {
        VkPipelineLayoutCreateInfo plci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        plci.setLayoutCount = 1;
        plci.pSetLayouts = &shadowSetLayout;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &plci, nullptr, &shadowPipeLayout));

        VkShaderModule vs = loadShaderModule(shaderBaseDir + "shadow.vert.spv");
        VkShaderModule fs = loadShaderModule(shaderBaseDir + "shadow.frag.spv");
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main" };
        stages[1] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main" };

        VkVertexInputAttributeDescription posAttr = vertAttribs[0];
        VkPipelineVertexInputStateCreateInfo viCI{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        viCI.vertexBindingDescriptionCount = 1;
        viCI.pVertexBindingDescriptions = &vertBinding;
        viCI.vertexAttributeDescriptionCount = 1;
        viCI.pVertexAttributeDescriptions = &posAttr;

        VkPipelineColorBlendStateCreateInfo cbCI{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };

        VkPipelineRasterizationStateCreateInfo shadowRast = rastCI;
        shadowRast.depthBiasEnable = VK_TRUE;
        shadowRast.depthBiasConstantFactor = 1.8f;
        shadowRast.depthBiasSlopeFactor = 2.0f;

        VkPipelineRenderingCreateInfo rendCI{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
        rendCI.depthAttachmentFormat = shadowFormat;

        VkGraphicsPipelineCreateInfo gpci{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
        gpci.pNext = &rendCI;
        gpci.stageCount = 2;
        gpci.pStages = stages;
        gpci.pVertexInputState = &viCI;
        gpci.pInputAssemblyState = &iaCI;
        gpci.pViewportState = &vpCI;
        gpci.pRasterizationState = &shadowRast;
        gpci.pMultisampleState = &msCI;
        gpci.pDepthStencilState = &dsCI;
        gpci.pColorBlendState = &cbCI;
        gpci.pDynamicState = &dynCI;
        gpci.layout = shadowPipeLayout;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gpci, nullptr, &shadowPipe));
        vkDestroyShaderModule(device, vs, nullptr);
        vkDestroyShaderModule(device, fs, nullptr);
    }

    // 2. G-Buffer MRT Pipeline
    {
        VkPipelineLayoutCreateInfo plci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        plci.setLayoutCount = 1;
        plci.pSetLayouts = &gbufferSetLayout;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &plci, nullptr, &gbufferPipeLayout));

        VkShaderModule vs = loadShaderModule(shaderBaseDir + "gbuffer.vert.spv");
        VkShaderModule fs = loadShaderModule(shaderBaseDir + "gbuffer.frag.spv");
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main" };
        stages[1] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main" };

        VkPipelineVertexInputStateCreateInfo viCI{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        viCI.vertexBindingDescriptionCount = 1;
        viCI.pVertexBindingDescriptions = &vertBinding;
        viCI.vertexAttributeDescriptionCount = static_cast<uint32_t>(vertAttribs.size());
        viCI.pVertexAttributeDescriptions = vertAttribs.data();

        VkPipelineColorBlendAttachmentState blends[3]{};
        for (auto& b : blends) b.colorWriteMask = 0xF;
        VkPipelineColorBlendStateCreateInfo cbCI{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
        cbCI.attachmentCount = 3;
        cbCI.pAttachments = blends;

        const VkFormat colorFormats[3] = {
            VK_FORMAT_R8G8B8A8_UNORM,
            VK_FORMAT_R16G16B16A16_SFLOAT,
            VK_FORMAT_R8G8B8A8_UNORM
        };
        VkPipelineRenderingCreateInfo rendCI{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
        rendCI.colorAttachmentCount = 3;
        rendCI.pColorAttachmentFormats = colorFormats;
        rendCI.depthAttachmentFormat = depthFormat;

        VkGraphicsPipelineCreateInfo gpci{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
        gpci.pNext = &rendCI;
        gpci.stageCount = 2;
        gpci.pStages = stages;
        gpci.pVertexInputState = &viCI;
        gpci.pInputAssemblyState = &iaCI;
        gpci.pViewportState = &vpCI;
        gpci.pRasterizationState = &rastCI;
        gpci.pMultisampleState = &msCI;
        gpci.pDepthStencilState = &dsCI;
        gpci.pColorBlendState = &cbCI;
        gpci.pDynamicState = &dynCI;
        gpci.layout = gbufferPipeLayout;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gpci, nullptr, &gbufferPipe));
        vkDestroyShaderModule(device, vs, nullptr);
        vkDestroyShaderModule(device, fs, nullptr);
    }

    // 3. HDR Smoke (Alpha) & Fire (Additive) Pipelines
    {
        VkPushConstantRange pcr{ VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 16 };
        VkPipelineLayoutCreateInfo plci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        plci.setLayoutCount = 1;
        plci.pSetLayouts = &particleRenderSetLayout;
        plci.pushConstantRangeCount = 1;
        plci.pPushConstantRanges = &pcr;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &plci, nullptr, &particleRenderPipeLayout));

        VkShaderModule vs = loadShaderModule(shaderBaseDir + "particle.vert.spv");
        VkShaderModule fs = loadShaderModule(shaderBaseDir + "particle.frag.spv");
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main" };
        stages[1] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main" };

        VkPipelineVertexInputStateCreateInfo viCI{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };

        VkFormat hdrFmt = VK_FORMAT_R16G16B16A16_SFLOAT;
        VkPipelineRenderingCreateInfo rendCI{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
        rendCI.colorAttachmentCount = 1;
        rendCI.pColorAttachmentFormats = &hdrFmt;
        rendCI.depthAttachmentFormat = depthFormat;

        // 3A. Additive Fire Pipeline
        {
            VkPipelineColorBlendAttachmentState blend{};
            blend.blendEnable = VK_TRUE;
            blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
            blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
            blend.colorBlendOp = VK_BLEND_OP_ADD;
            blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            blend.alphaBlendOp = VK_BLEND_OP_ADD;
            blend.colorWriteMask = 0xF;

            VkPipelineColorBlendStateCreateInfo cbCI{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
            cbCI.attachmentCount = 1;
            cbCI.pAttachments = &blend;

            VkGraphicsPipelineCreateInfo gpci{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
            gpci.pNext = &rendCI;
            gpci.stageCount = 2;
            gpci.pStages = stages;
            gpci.pVertexInputState = &viCI;
            gpci.pInputAssemblyState = &iaCI;
            gpci.pViewportState = &vpCI;
            gpci.pRasterizationState = &rastCI;
            gpci.pMultisampleState = &msCI;
            gpci.pDepthStencilState = &dsCI;
            gpci.pColorBlendState = &cbCI;
            gpci.pDynamicState = &dynCI;
            gpci.layout = particleRenderPipeLayout;
            VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gpci, nullptr, &particleRenderPipe));
        }

        // 3B. Alpha-Blended Smoke Pipeline
        {
            VkPipelineColorBlendAttachmentState blend{};
            blend.blendEnable = VK_TRUE;
            blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
            blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            blend.colorBlendOp = VK_BLEND_OP_ADD;
            blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            blend.alphaBlendOp = VK_BLEND_OP_ADD;
            blend.colorWriteMask = 0xF;

            VkPipelineColorBlendStateCreateInfo cbCI{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
            cbCI.attachmentCount = 1;
            cbCI.pAttachments = &blend;

            VkGraphicsPipelineCreateInfo gpci{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
            gpci.pNext = &rendCI;
            gpci.stageCount = 2;
            gpci.pStages = stages;
            gpci.pVertexInputState = &viCI;
            gpci.pInputAssemblyState = &iaCI;
            gpci.pViewportState = &vpCI;
            gpci.pRasterizationState = &rastCI;
            gpci.pMultisampleState = &msCI;
            gpci.pDepthStencilState = &dsCI;
            gpci.pColorBlendState = &cbCI;
            gpci.pDynamicState = &dynCI;
            gpci.layout = particleRenderPipeLayout;
            VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gpci, nullptr, &smokeRenderPipe));
        }

        vkDestroyShaderModule(device, vs, nullptr);
        vkDestroyShaderModule(device, fs, nullptr);
    }

    // 4. Final Swapchain Present Pipeline
    {
        VkPipelineLayoutCreateInfo plci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        plci.setLayoutCount = 1;
        plci.pSetLayouts = &presentSetLayout;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &plci, nullptr, &presentPipeLayout));

        VkShaderModule vs = loadShaderModule(shaderBaseDir + "present.vert.spv");
        VkShaderModule fs = loadShaderModule(shaderBaseDir + "present.frag.spv");
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main" };
        stages[1] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main" };

        VkPipelineVertexInputStateCreateInfo viCI{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        VkPipelineColorBlendAttachmentState blend{};
        blend.colorWriteMask = 0xF;
        VkPipelineColorBlendStateCreateInfo cbCI{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
        cbCI.attachmentCount = 1;
        cbCI.pAttachments = &blend;

        VkGraphicsPipelineCreateInfo gpci{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
        gpci.stageCount = 2;
        gpci.pStages = stages;
        gpci.pVertexInputState = &viCI;
        gpci.pInputAssemblyState = &iaCI;
        gpci.pViewportState = &vpCI;
        gpci.pRasterizationState = &rastCI;
        gpci.pMultisampleState = &msCI;
        gpci.pDepthStencilState = &dsCI;
        gpci.pColorBlendState = &cbCI;
        gpci.pDynamicState = &dynCI;
        gpci.layout = presentPipeLayout;
        gpci.renderPass = swapchainRenderPass;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gpci, nullptr, &presentPipe));
        vkDestroyShaderModule(device, vs, nullptr);
        vkDestroyShaderModule(device, fs, nullptr);
    }
}

void RenderPipeline::generateProceduralTextures() {
    VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);

    transitionImage(cmd, pbrAtlas,
                    VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                    VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_ASPECT_COLOR_BIT);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, genTexPipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, genTexPipeLayout, 0, 1, &genTexSet, 0, nullptr);
    // z=0..7 -> PBR material pairs, z=8 -> Fire (16) & Smoke (17) sprites
    vkCmdDispatch(cmd, TEX_SIZE / 16, TEX_SIZE / 16, 9);

    transitionImage(cmd, pbrAtlas,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);

    vulkanDevice->flushCommandBuffer(cmd, queue, true);
}

void RenderPipeline::init(vks::VulkanDevice* vksDevice,
                          VkQueue graphicsQueue,
                          VkRenderPass swapchainRenderPass,
                          VkFormat swapchainColorFormat,
                          VkFormat baseDepthFormat,
                          uint32_t width,
                          uint32_t height,
                          const std::string& shaderDir,
                          bool enableDrawIndirectCount)
{
    vulkanDevice = vksDevice;
    device = vksDevice->logicalDevice;
    queue = graphicsQueue;
    swapColorFormat = swapchainColorFormat;
    screenWidth = width;
    screenHeight = height;
    shaderBaseDir = shaderDir;
    supportsDrawIndirectCount = enableDrawIndirectCount;
    (void)baseDepthFormat;

    depthFormat = chooseDepthFormat(true);
    shadowFormat = chooseDepthFormat(true);

    createSamplers();
    createImage(pbrAtlas, TEX_SIZE, TEX_SIZE, TEX_LAYERS, VK_FORMAT_R8G8B8A8_UNORM,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage(shadowMap, SHADOW_SIZE, SHADOW_SIZE, 1, shadowFormat,
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);

    createScreenResources();
    createBuffersAndMeshes();
    createDescriptorLayoutsAndPool();
    allocateDescriptorSets();
    updateStaticDescriptorSets();
    updateScreenDescriptorSets();
    createPipelines(swapchainRenderPass);
    generateProceduralTextures();
}

void RenderPipeline::resize(uint32_t width, uint32_t height) {
    if (device == VK_NULL_HANDLE) return;
    vkDeviceWaitIdle(device);
    screenWidth = std::max(1u, width);
    screenHeight = std::max(1u, height);
    destroyScreenResources();
    createScreenResources();
    updateScreenDescriptorSets();
}

void RenderPipeline::cleanup() {
    if (device == VK_NULL_HANDLE) return;

    auto destroyPipe = [&](VkPipeline& p, VkPipelineLayout& pl, VkDescriptorSetLayout& dl) {
        if (p != VK_NULL_HANDLE) vkDestroyPipeline(device, p, nullptr);
        if (pl != VK_NULL_HANDLE) vkDestroyPipelineLayout(device, pl, nullptr);
        if (dl != VK_NULL_HANDLE) vkDestroyDescriptorSetLayout(device, dl, nullptr);
        p = VK_NULL_HANDLE; pl = VK_NULL_HANDLE; dl = VK_NULL_HANDLE;
    };

    if (smokeRenderPipe != VK_NULL_HANDLE) vkDestroyPipeline(device, smokeRenderPipe, nullptr);
    smokeRenderPipe = VK_NULL_HANDLE;

    destroyPipe(genTexPipe, genTexPipeLayout, genTexSetLayout);
    destroyPipe(cullPipe, cullPipeLayout, cullSetLayout);
    destroyPipe(particlesSimPipe, particlesSimPipeLayout, particlesSimSetLayout);
    destroyPipe(shadowPipe, shadowPipeLayout, shadowSetLayout);
    destroyPipe(gbufferPipe, gbufferPipeLayout, gbufferSetLayout);
    destroyPipe(gtaoPipe, gtaoPipeLayout, gtaoSetLayout);
    destroyPipe(gtaoBlurPipe, gtaoBlurPipeLayout, gtaoBlurSetLayout);
    destroyPipe(deferredPipe, deferredPipeLayout, deferredSetLayout);
    destroyPipe(particleRenderPipe, particleRenderPipeLayout, particleRenderSetLayout);
    destroyPipe(bloomDownPipe, bloomDownPipeLayout, bloomDownSetLayout);
    destroyPipe(bloomUpPipe, bloomUpPipeLayout, bloomUpSetLayout);
    destroyPipe(postPipe, postPipeLayout, postSetLayout);
    destroyPipe(presentPipe, presentPipeLayout, presentSetLayout);

    if (descriptorPool != VK_NULL_HANDLE) vkDestroyDescriptorPool(device, descriptorPool, nullptr);
    descriptorPool = VK_NULL_HANDLE;

    if (linearClampSampler != VK_NULL_HANDLE) vkDestroySampler(device, linearClampSampler, nullptr);
    if (linearRepeatSampler != VK_NULL_HANDLE) vkDestroySampler(device, linearRepeatSampler, nullptr);
    if (nearestClampSampler != VK_NULL_HANDLE) vkDestroySampler(device, nearestClampSampler, nullptr);
    linearClampSampler = linearRepeatSampler = nearestClampSampler = VK_NULL_HANDLE;

    destroyScreenResources();
    destroyImage(shadowMap);
    destroyImage(pbrAtlas);

    vertexBuffer.destroy();
    indexBuffer.destroy();
    meshRangeBuffer.destroy();
    sceneUBOBuffer.destroy();
    instanceBuffer.destroy();
    visibleInstanceBuffer.destroy();
    indirectCmdBuffer.destroy();
    drawCountBuffer.destroy();
    particleBuffer.destroy();
}

void RenderPipeline::buildRoomInstances(const GameWorld& world,
                                        std::vector<GPUInstanceData>& out,
                                        std::vector<GPUPointLight>& outLights,
                                        std::vector<glm::vec4>& outEmitters) const
{
    out.clear();
    outLights.clear();
    outEmitters.clear();

    const Room& room = world.rooms[world.currentRoomIndex];
    auto push = [&](MeshId mesh, MaterialId mat, const glm::mat4& m, glm::vec3 tint, float emissive, uint32_t flags = 0) {
        if (out.size() >= MAX_INSTANCES) return;
        GPUInstanceData d{};
        d.model = m;
        d.tintEmissive = glm::vec4(tint, emissive);
        d.meshMatInfo = glm::uvec4(static_cast<uint32_t>(mesh), static_cast<uint32_t>(mat), flags, 0);
        glm::vec3 col0(m[0]), col1(m[1]), col2(m[2]);
        float maxScale = std::max({ glm::length(col0), glm::length(col1), glm::length(col2) });
        d.boundsSphere = glm::vec4(glm::vec3(m[3]), meshRanges[static_cast<size_t>(mesh)].boundingRadius * maxScale);
        out.push_back(d);
    };

    // Floor slab
    {
        glm::mat4 m = glm::scale(glm::mat4(1.0f), glm::vec3(10.6f, 1.0f, 10.6f));
        push(MeshId::FloorTile, room.floorMaterial, m, room.floorTint, 0.0f, 1u);
    }

    // Back-Left (-X) and Back-Right (-Z) Cutaway Gothic Walls
    const float H = 4.4f;
    auto buildCutawayWall = [&](bool isXWall, bool hasDoor) {
        if (hasDoor) {
            for (float s : {-3.25f, 3.25f}) {
                glm::mat4 m = isXWall
                    ? glm::translate(glm::mat4(1.0f), glm::vec3(-5.25f, H * 0.5f, s)) * glm::scale(glm::mat4(1.0f), glm::vec3(0.55f, H, 3.8f))
                    : glm::translate(glm::mat4(1.0f), glm::vec3(s, H * 0.5f, -5.25f)) * glm::scale(glm::mat4(1.0f), glm::vec3(3.8f, H, 0.55f));
                push(MeshId::WallPanel, MaterialId::Limestone, m, room.wallTint, 0.0f);
            }
            glm::mat4 lintel = isXWall
                ? glm::translate(glm::mat4(1.0f), glm::vec3(-5.25f, 3.55f, 0.0f)) * glm::scale(glm::mat4(1.0f), glm::vec3(0.65f, 1.7f, 2.7f))
                : glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 3.55f, -5.25f)) * glm::scale(glm::mat4(1.0f), glm::vec3(2.7f, 1.7f, 0.65f));
            push(MeshId::WallPanel, MaterialId::Limestone, lintel, room.wallTint * 0.9f, 0.0f);

            glm::mat4 arch = isXWall
                ? glm::translate(glm::mat4(1.0f), glm::vec3(-5.05f, 1.55f, 0.0f)) * glm::rotate(glm::mat4(1.0f), glm::half_pi<float>(), glm::vec3(0,1,0)) * glm::scale(glm::mat4(1.0f), glm::vec3(2.8f, 2.9f, 0.7f))
                : glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.55f, -5.05f)) * glm::scale(glm::mat4(1.0f), glm::vec3(2.8f, 2.9f, 0.7f));
            push(MeshId::GothicArch, MaterialId::Limestone, arch, room.wallTint * 1.04f, 0.0f);
        } else {
            glm::mat4 m = isXWall
                ? glm::translate(glm::mat4(1.0f), glm::vec3(-5.25f, H * 0.5f, 0.0f)) * glm::scale(glm::mat4(1.0f), glm::vec3(0.55f, H, 10.6f))
                : glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, H * 0.5f, -5.25f)) * glm::scale(glm::mat4(1.0f), glm::vec3(10.6f, H, 0.55f));
            push(MeshId::WallPanel, MaterialId::Limestone, m, room.wallTint, 0.0f);
        }
    };
    buildCutawayWall(true,  room.westRoom  >= 0);
    buildCutawayWall(false, room.northRoom >= 0);

    // Corner pillar
    push(MeshId::Column, MaterialId::Limestone,
         glm::translate(glm::mat4(1.0f), glm::vec3(-5.1f, 2.3f, -5.1f)) * glm::scale(glm::mat4(1.0f), glm::vec3(1.1f, 4.6f, 1.1f)),
         room.wallTint, 0.0f);

    // Low foreground curbs (+X and +Z) with subtle amber/blue carved exit thresholds
    auto buildFrontCurb = [&](bool isXWall, bool hasDoor) {
        if (hasDoor) {
            for (float s : {-3.25f, 3.25f}) {
                glm::mat4 m = isXWall
                    ? glm::translate(glm::mat4(1.0f), glm::vec3(5.2f, 0.18f, s)) * glm::scale(glm::mat4(1.0f), glm::vec3(0.45f, 0.36f, 3.8f))
                    : glm::translate(glm::mat4(1.0f), glm::vec3(s, 0.18f, 5.2f)) * glm::scale(glm::mat4(1.0f), glm::vec3(3.8f, 0.36f, 0.45f));
                push(MeshId::BeveledBlock, MaterialId::Limestone, m, room.wallTint * 0.85f, 0.0f);
            }
            glm::mat4 threshold = isXWall
                ? glm::translate(glm::mat4(1.0f), glm::vec3(5.05f, 0.02f, 0.0f)) * glm::scale(glm::mat4(1.0f), glm::vec3(0.55f, 0.06f, 2.3f))
                : glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.02f, 5.05f)) * glm::scale(glm::mat4(1.0f), glm::vec3(2.3f, 0.06f, 0.55f));
            push(MeshId::BeveledBlock, MaterialId::ForgedIron, threshold, glm::vec3(0.45f, 0.72f, 0.95f), 0.55f);
        } else {
            glm::mat4 m = isXWall
                ? glm::translate(glm::mat4(1.0f), glm::vec3(5.2f, 0.18f, 0.0f)) * glm::scale(glm::mat4(1.0f), glm::vec3(0.45f, 0.36f, 10.6f))
                : glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.18f, 5.2f)) * glm::scale(glm::mat4(1.0f), glm::vec3(10.6f, 0.36f, 0.45f));
            push(MeshId::BeveledBlock, MaterialId::Limestone, m, room.wallTint * 0.85f, 0.0f);
        }
    };
    buildFrontCurb(true,  room.eastRoom  >= 0);
    buildFrontCurb(false, room.southRoom >= 0);

    // Room objects + dedicated fire/cauldron particle emitters
    for (const auto& obj : room.objects) {
        if (obj.collected || (obj.fallen && obj.position.y < -3.0f)) continue;
        glm::mat4 m = glm::translate(glm::mat4(1.0f), obj.position)
                    * glm::rotate(glm::mat4(1.0f), obj.rotationY, glm::vec3(0, 1, 0))
                    * glm::scale(glm::mat4(1.0f), obj.scale);
        push(obj.mesh, obj.material, m, obj.tint, obj.emissive);

        if (obj.kind == ObjectKind::Torch && outEmitters.size() < MAX_EMITTERS) {
            glm::vec3 offset(std::sin(obj.rotationY) * 0.06f, 0.25f, std::cos(obj.rotationY) * 0.06f);
            outEmitters.push_back(glm::vec4(obj.position + offset, 1.0f));
        } else if (obj.kind == ObjectKind::Cauldron && outEmitters.size() < MAX_EMITTERS) {
            outEmitters.push_back(glm::vec4(obj.position + glm::vec3(0.0f, 0.42f, 0.0f), 2.0f));
        }
    }

    // Player (Sabreman or Werewolf)
    bool blinkHide = (world.player.invulnTimer > 0.0f) && (std::fmod(world.player.invulnTimer * 16.0f, 2.0f) < 1.0f);
    if (!blinkHide) {
        bool isWolf = (world.player.form == CharacterForm::Werewolf);
        float bob = world.player.grounded ? std::abs(std::sin(world.player.walkPhase)) * 0.05f : 0.0f;
        glm::mat4 pm = glm::translate(glm::mat4(1.0f), world.player.position + glm::vec3(0.0f, bob, 0.0f))
                     * glm::rotate(glm::mat4(1.0f), world.player.yaw, glm::vec3(0, 1, 0))
                     * glm::scale(glm::mat4(1.0f), isWolf ? glm::vec3(1.12f) : glm::vec3(1.0f));
        push(isWolf ? MeshId::Werewolf : MeshId::Sabreman,
             MaterialId::ClothFur,
             pm,
             isWolf ? glm::vec3(0.55f, 0.48f, 0.46f) : glm::vec3(0.95f, 0.85f, 0.68f),
             isWolf ? 0.45f : 0.20f);

        if (world.player.heldArtifact != ArtifactType::None) {
            glm::mat4 am = glm::translate(glm::mat4(1.0f), world.player.position + glm::vec3(0.0f, 1.85f, 0.0f))
                         * glm::rotate(glm::mat4(1.0f), world.totalElapsedTime * 2.5f, glm::vec3(0, 1, 0))
                         * glm::scale(glm::mat4(1.0f), glm::vec3(0.55f));
            push(artifactMesh(world.player.heldArtifact), MaterialId::GoldArcane, am, glm::vec3(1.0f, 0.86f, 0.35f), 1.6f);
        }
    }

    // Lights: room lights + player lantern/aura
// Lights: room lights with organic 3-harmonic fire flicker + player lantern/aura
    float t = world.totalElapsedTime;
    for (size_t i = 0; i < room.lights.size() && outLights.size() < MAX_LIGHTS - 1; ++i) {
        const auto& l = room.lights[i];
        glm::vec3 pos = l.position;
        float flick = 1.0f;
        if (l.flicker) {
            float p = float(i) * 3.7f;
            float wave = 0.55f * std::sin(t * 7.3f + p)
                       + 0.30f * std::sin(t * 16.9f + p * 1.7f)
                       + 0.15f * std::cos(t * 29.3f + p * 2.3f);
            flick = std::clamp(0.90f + wave * 0.32f, 0.56f, 1.26f);
            pos.x += std::sin(t * 13.1f + p) * 0.06f;
            pos.y += std::cos(t * 19.7f + p) * 0.05f;
            pos.z += std::cos(t * 11.3f + p) * 0.06f;
        }
        outLights.push_back({ glm::vec4(pos, l.radius), glm::vec4(l.color, l.intensity * flick) });
    }
    if (outLights.size() < MAX_LIGHTS) {
        bool isWolf = (world.player.form == CharacterForm::Werewolf);
        glm::vec3 pLightCol = isWolf ? glm::vec3(0.45f, 0.65f, 1.0f) : glm::vec3(1.0f, 0.72f, 0.35f);
        outLights.push_back({
            glm::vec4(world.player.position + glm::vec3(0.0f, 1.1f, 0.0f), 6.5f),
            glm::vec4(pLightCol, isWolf ? 3.5f : 5.2f)
        });
    }
}

void RenderPipeline::recordFrame(VkCommandBuffer cmd,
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
                                 const std::function<void(VkCommandBuffer)>& drawUICallback)
{
    std::vector<GPUInstanceData> instances;
    std::vector<GPUPointLight> lights;
    std::vector<glm::vec4> emitters;
    buildRoomInstances(world, instances, lights, emitters);
    uint32_t instCount = static_cast<uint32_t>(instances.size());

    SceneUBO ubo{};
    ubo.view = view;
    ubo.proj = proj;
    ubo.viewProj = proj * view;
    ubo.invViewProj = glm::inverse(ubo.viewProj);

    // Światło kierunkowe pada pod wyraźnym kątem zza tylnych murów/łuków (-X/-Z), rzucając długie cienie i promienie przez drzwi
    float dayAngle = world.dayNormalized() * glm::two_pi<float>();
    glm::vec3 keyDir = glm::normalize(glm::vec3(-0.72f + 0.18f * std::cos(dayAngle),
                                                0.78f,
                                                -0.55f + 0.18f * std::sin(dayAngle)));
    glm::mat4 lightView = glm::lookAt(keyDir * 22.0f, glm::vec3(0.0f, 0.8f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 lightProj = glm::ortho(-10.5f, 10.5f, -10.5f, 10.5f, 1.0f, 45.0f);
    lightProj[1][1] *= -1.0f;
    ubo.lightViewProj = lightProj * lightView;
    extractFrustumPlanes(ubo.viewProj, ubo.frustumPlanes);

    float nf = world.nightFactor;
    glm::vec3 keyCol = glm::mix(glm::vec3(1.0f, 0.90f, 0.72f), glm::vec3(0.42f, 0.60f, 1.0f), nf);
    float keyInt = glm::mix(4.6f, 2.3f, nf);

    ubo.cameraPosTime = glm::vec4(camPos, world.totalElapsedTime);
    ubo.sunDirIntensity = glm::vec4(keyDir, keyInt);
    ubo.sunColorNight = glm::vec4(keyCol, nf);
    ubo.ambientSkyColor = glm::vec4(glm::mix(glm::vec3(0.16f, 0.20f, 0.28f), glm::vec3(0.05f, 0.08f, 0.16f), nf),
                                    settings.fogDensity);
    ubo.ambientGroundColor = glm::vec4(glm::mix(glm::vec3(0.08f, 0.06f, 0.05f), glm::vec3(0.03f, 0.03f, 0.05f), nf),
                                       settings.enableBloom ? settings.bloomIntensity : 0.0f);

    ubo.screenParams = glm::vec4(float(width), float(height), float(lights.size()), dt);
    ubo.renderFlags = glm::uvec4(
        settings.enableShadows ? 1u : 0u,
        settings.enableGTAO ? 1u : 0u,
        settings.enableVolumetricFog ? 1u : 0u,
        settings.zxRetroMode ? 1u : 0u
    );
    uint32_t burstMode = world.transformParticleBurst ? 1u : (world.cauldronParticleBurst ? 2u : 0u);
    ubo.burstInfo = glm::vec4(world.burstPosition, float(burstMode));
    ubo.emitterInfo = glm::uvec4(static_cast<uint32_t>(emitters.size()), 0u, 0u, 0u);
    for (size_t i = 0; i < lights.size(); ++i) ubo.lights[i] = lights[i];
    for (size_t i = 0; i < emitters.size(); ++i) ubo.fireEmitters[i] = emitters[i];

    vkCmdUpdateBuffer(cmd, sceneUBOBuffer.buffer, 0, sizeof(SceneUBO), &ubo);
    if (instCount > 0) {
        vkCmdUpdateBuffer(cmd, instanceBuffer.buffer, 0, instCount * sizeof(GPUInstanceData), instances.data());
    }
    vkCmdFillBuffer(cmd, drawCountBuffer.buffer, 0, 16, 0);
    if (!supportsDrawIndirectCount) {
        vkCmdFillBuffer(cmd, indirectCmdBuffer.buffer, 0, MAX_INSTANCES * sizeof(VkDrawIndexedIndirectCommand), 0);
    }

    const std::array<VkBufferMemoryBarrier2, 4> uploadBarriers = {{
        vksync2::bufferBarrier(sceneUBOBuffer.buffer, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                               VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, VK_ACCESS_2_UNIFORM_READ_BIT),
        vksync2::bufferBarrier(instanceBuffer.buffer, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                               VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT),
        vksync2::bufferBarrier(drawCountBuffer.buffer, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                               VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT),
        vksync2::bufferBarrier(indirectCmdBuffer.buffer, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                               VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT)
    }};
    VkDependencyInfo uploadDep{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    uploadDep.bufferMemoryBarrierCount = static_cast<uint32_t>(uploadBarriers.size());
    uploadDep.pBufferMemoryBarriers = uploadBarriers.data();
    vkCmdPipelineBarrier2(cmd, &uploadDep);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, cullPipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, cullPipeLayout, 0, 1, &cullSet, 0, nullptr);
    uint32_t cullPush[4] = { instCount, 0, 0, 0 };
    vkCmdPushConstants(cmd, cullPipeLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(cullPush), cullPush);
    if (instCount > 0) {
        vkCmdDispatch(cmd, (instCount + 63) / 64, 1, 1);
    }

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, particlesSimPipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, particlesSimPipeLayout, 0, 1, &particlesSimSet, 0, nullptr);
    vkCmdDispatch(cmd, (MAX_PARTICLES + 63) / 64, 1, 1);

    const std::array<VkBufferMemoryBarrier2, 4> postComputeBarriers = {{
        vksync2::bufferBarrier(visibleInstanceBuffer.buffer, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                               VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT),
        vksync2::bufferBarrier(indirectCmdBuffer.buffer, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                               VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT, VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT),
        vksync2::bufferBarrier(drawCountBuffer.buffer, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                               VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT, VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT),
        vksync2::bufferBarrier(particleBuffer.buffer, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                               VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT)
    }};
    VkDependencyInfo compDep{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    compDep.bufferMemoryBarrierCount = static_cast<uint32_t>(postComputeBarriers.size());
    compDep.pBufferMemoryBarriers = postComputeBarriers.data();
    vkCmdPipelineBarrier2(cmd, &compDep);

    auto issueIndirectDraw = [&]() {
        VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &vertexBuffer.buffer, &offset);
        vkCmdBindIndexBuffer(cmd, indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
        if (supportsDrawIndirectCount) {
            vkCmdDrawIndexedIndirectCount(cmd, indirectCmdBuffer.buffer, 0, drawCountBuffer.buffer, 0,
                                          MAX_INSTANCES, sizeof(VkDrawIndexedIndirectCommand));
        } else {
            vkCmdDrawIndexedIndirect(cmd, indirectCmdBuffer.buffer, 0, instCount, sizeof(VkDrawIndexedIndirectCommand));
        }
    };

    // Shadow Pass
    transitionImage(cmd, shadowMap,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0,
                    VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                    VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                    VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);
    {
        VkRenderingAttachmentInfo depthAtt{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        depthAtt.imageView = shadowMap.view;
        depthAtt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depthAtt.clearValue.depthStencil = { 1.0f, 0 };

        VkRenderingInfo rendInfo{ VK_STRUCTURE_TYPE_RENDERING_INFO };
        rendInfo.renderArea = { {0, 0}, {SHADOW_SIZE, SHADOW_SIZE} };
        rendInfo.layerCount = 1;
        rendInfo.pDepthAttachment = &depthAtt;

        vkCmdBeginRendering(cmd, &rendInfo);
        VkViewport vp{ 0.0f, 0.0f, float(SHADOW_SIZE), float(SHADOW_SIZE), 0.0f, 1.0f };
        VkRect2D sc{ {0, 0}, {SHADOW_SIZE, SHADOW_SIZE} };
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdSetCullMode(cmd, VK_CULL_MODE_BACK_BIT);
        vkCmdSetFrontFace(cmd, VK_FRONT_FACE_COUNTER_CLOCKWISE);
        vkCmdSetDepthTestEnable(cmd, VK_TRUE);
        vkCmdSetDepthWriteEnable(cmd, VK_TRUE);
        vkCmdSetPrimitiveTopology(cmd, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);

        if (settings.enableShadows && instCount > 0) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipeLayout, 0, 1, &shadowSet, 0, nullptr);
            issueIndirectDraw();
        }
        vkCmdEndRendering(cmd);
    }
    transitionImage(cmd, shadowMap,
                    VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);

    // G-Buffer MRT Pass
    transitionImage(cmd, gbufferAlbedoAO, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0,
                    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
    transitionImage(cmd, gbufferNormalRough, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0,
                    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
    transitionImage(cmd, gbufferMetalEmissive, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0,
                    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
    transitionImage(cmd, gbufferDepth, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0,
                    VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                    VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                    VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);
    {
        VkRenderingAttachmentInfo colorAtts[3]{};
        colorAtts[0] = { VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        colorAtts[0].imageView = gbufferAlbedoAO.view;
        colorAtts[0].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAtts[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colorAtts[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAtts[0].clearValue.color = { {0.0f, 0.0f, 0.0f, 1.0f} };

        colorAtts[1] = colorAtts[0];
        colorAtts[1].imageView = gbufferNormalRough.view;
        colorAtts[1].clearValue.color = { {0.0f, 1.0f, 0.0f, 1.0f} };

        colorAtts[2] = colorAtts[0];
        colorAtts[2].imageView = gbufferMetalEmissive.view;
        colorAtts[2].clearValue.color = { {0.0f, 0.0f, 0.0f, 0.0f} };

        VkRenderingAttachmentInfo depthAtt{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        depthAtt.imageView = gbufferDepth.view;
        depthAtt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depthAtt.clearValue.depthStencil = { 1.0f, 0 };

        VkRenderingInfo rendInfo{ VK_STRUCTURE_TYPE_RENDERING_INFO };
        rendInfo.renderArea = { {0, 0}, {screenWidth, screenHeight} };
        rendInfo.layerCount = 1;
        rendInfo.colorAttachmentCount = 3;
        rendInfo.pColorAttachments = colorAtts;
        rendInfo.pDepthAttachment = &depthAtt;

        vkCmdBeginRendering(cmd, &rendInfo);
        VkViewport vp{ 0.0f, 0.0f, float(screenWidth), float(screenHeight), 0.0f, 1.0f };
        VkRect2D sc{ {0, 0}, {screenWidth, screenHeight} };
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdSetCullMode(cmd, VK_CULL_MODE_BACK_BIT);
        vkCmdSetFrontFace(cmd, VK_FRONT_FACE_COUNTER_CLOCKWISE);
        vkCmdSetDepthTestEnable(cmd, VK_TRUE);
        vkCmdSetDepthWriteEnable(cmd, VK_TRUE);
        vkCmdSetPrimitiveTopology(cmd, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);

        if (instCount > 0) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, gbufferPipe);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, gbufferPipeLayout, 0, 1, &gbufferSet, 0, nullptr);
            issueIndirectDraw();
        }
        vkCmdEndRendering(cmd);
    }

    transitionImage(cmd, gbufferAlbedoAO, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
    transitionImage(cmd, gbufferNormalRough, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
    transitionImage(cmd, gbufferMetalEmissive, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
    transitionImage(cmd, gbufferDepth, VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);

    const uint32_t gx = (screenWidth + 15) / 16;
    const uint32_t gy = (screenHeight + 15) / 16;

    // GTAO + Blur
    transitionImage(cmd, gtaoRaw, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                    VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_ASPECT_COLOR_BIT);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, gtaoPipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, gtaoPipeLayout, 0, 1, &gtaoSet, 0, nullptr);
    vkCmdDispatch(cmd, gx, gy, 1);

    transitionImage(cmd, gtaoRaw, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
    transitionImage(cmd, gtaoBlurred, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                    VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_ASPECT_COLOR_BIT);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, gtaoBlurPipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, gtaoBlurPipeLayout, 0, 1, &gtaoBlurSet, 0, nullptr);
    vkCmdDispatch(cmd, gx, gy, 1);

    transitionImage(cmd, gtaoBlurred, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);

    // Deferred PBR + Volumetric Rays
    transitionImage(cmd, hdrColor, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                    VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_ASPECT_COLOR_BIT);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, deferredPipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, deferredPipeLayout, 0, 1, &deferredSet, 0, nullptr);
    vkCmdDispatch(cmd, gx, gy, 1);

    // Smoke (Alpha) + Fire/Sparks (Additive) over HDR buffer
    transitionImage(cmd, hdrColor, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
    transitionImage(cmd, gbufferDepth, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                    VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
                    VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_DEPTH_BIT);
    {
        VkRenderingAttachmentInfo colorAtt{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        colorAtt.imageView = hdrColor.view;
        colorAtt.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;

        VkRenderingAttachmentInfo depthAtt{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
        depthAtt.imageView = gbufferDepth.view;
        depthAtt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL;
        depthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        depthAtt.storeOp = VK_ATTACHMENT_STORE_OP_NONE;

        VkRenderingInfo rendInfo{ VK_STRUCTURE_TYPE_RENDERING_INFO };
        rendInfo.renderArea = { {0, 0}, {screenWidth, screenHeight} };
        rendInfo.layerCount = 1;
        rendInfo.colorAttachmentCount = 1;
        rendInfo.pColorAttachments = &colorAtt;
        rendInfo.pDepthAttachment = &depthAtt;

        vkCmdBeginRendering(cmd, &rendInfo);
        VkViewport vp{ 0.0f, 0.0f, float(screenWidth), float(screenHeight), 0.0f, 1.0f };
        VkRect2D sc{ {0, 0}, {screenWidth, screenHeight} };
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdSetCullMode(cmd, VK_CULL_MODE_NONE);
        vkCmdSetFrontFace(cmd, VK_FRONT_FACE_COUNTER_CLOCKWISE);
        vkCmdSetDepthTestEnable(cmd, VK_TRUE);
        vkCmdSetDepthWriteEnable(cmd, VK_FALSE);
        vkCmdSetPrimitiveTopology(cmd, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);

        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, particleRenderPipeLayout, 0, 1, &particleRenderSet, 0, nullptr);

        // Pass A: Smoke (alpha-blended dark billowing plumes behind flames)
        uint32_t smokePC[4] = { 1u, 0u, 0u, 0u };
        vkCmdPushConstants(cmd, particleRenderPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(smokePC), smokePC);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, smokeRenderPipe);
        vkCmdDraw(cmd, 6, MAX_PARTICLES, 0, 0);

        // Pass B: Fire & Embers (additive golden-orange flame tongues)
        uint32_t firePC[4] = { 0u, 0u, 0u, 0u };
        vkCmdPushConstants(cmd, particleRenderPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(firePC), firePC);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, particleRenderPipe);
        vkCmdDraw(cmd, 6, MAX_PARTICLES, 0, 0);

        vkCmdEndRendering(cmd);
    }

    transitionImage(cmd, hdrColor, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);

    // Bloom
    for (uint32_t i = 0; i < BLOOM_MIPS; ++i) {
        transitionImage(cmd, bloomMips[i], VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0,
                        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                        VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_ASPECT_COLOR_BIT);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, bloomDownPipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, bloomDownPipeLayout, 0, 1, &bloomDownSets[i], 0, nullptr);
        uint32_t pc[4] = { bloomMips[i].width, bloomMips[i].height, i, 0 };
        vkCmdPushConstants(cmd, bloomDownPipeLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), pc);
        vkCmdDispatch(cmd, (bloomMips[i].width + 15) / 16, (bloomMips[i].height + 15) / 16, 1);

        transitionImage(cmd, bloomMips[i], VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
    }

    for (int i = int(BLOOM_MIPS) - 2; i >= 0; --i) {
        transitionImage(cmd, bloomMips[i], VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT,
                        VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_ASPECT_COLOR_BIT);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, bloomUpPipe);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, bloomUpPipeLayout, 0, 1, &bloomUpSets[i], 0, nullptr);
        uint32_t pc[4] = { bloomMips[i].width, bloomMips[i].height, 0, 0 };
        vkCmdPushConstants(cmd, bloomUpPipeLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), pc);
        vkCmdDispatch(cmd, (bloomMips[i].width + 15) / 16, (bloomMips[i].height + 15) / 16, 1);

        transitionImage(cmd, bloomMips[i], VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);
    }

    // Postprocess
    transitionImage(cmd, ldrOutput, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0,
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                    VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_ASPECT_COLOR_BIT);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, postPipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, postPipeLayout, 0, 1, &postSet, 0, nullptr);
    vkCmdDispatch(cmd, gx, gy, 1);

    transitionImage(cmd, ldrOutput, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT);

    // Swapchain Present + UIOverlay
    VkClearValue clearValues[2]{};
    clearValues[0].color = { {0.0f, 0.0f, 0.0f, 1.0f} };
    clearValues[1].depthStencil = { 1.0f, 0 };

    VkRenderPassBeginInfo rpbi{ VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
    rpbi.renderPass = swapchainRenderPass;
    rpbi.framebuffer = swapchainFramebuffer;
    rpbi.renderArea = { {0, 0}, {width, height} };
    rpbi.clearValueCount = 2;
    rpbi.pClearValues = clearValues;

    vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport vp{ 0.0f, 0.0f, float(width), float(height), 0.0f, 1.0f };
    VkRect2D sc{ {0, 0}, {width, height} };
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdSetCullMode(cmd, VK_CULL_MODE_NONE);
    vkCmdSetFrontFace(cmd, VK_FRONT_FACE_COUNTER_CLOCKWISE);
    vkCmdSetDepthTestEnable(cmd, VK_FALSE);
    vkCmdSetDepthWriteEnable(cmd, VK_FALSE);
    vkCmdSetPrimitiveTopology(cmd, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, presentPipe);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, presentPipeLayout, 0, 1, &presentSet, 0, nullptr);
    vkCmdDraw(cmd, 3, 1, 0, 0);

    if (drawUICallback) {
        drawUICallback(cmd);
    }
    vkCmdEndRenderPass(cmd);
}
