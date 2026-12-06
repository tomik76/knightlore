#include "vulkanexamplebase.h"
#include "Terrain.hpp"
#include "BikePhysics.hpp"

#include <array>
#include <algorithm>

class VulkanExample : public VulkanExampleBase {
public:
    struct MeshBuffers {
        vks::Buffer vertex;
        vks::Buffer index;
        uint32_t indexCount{ 0 };
        void destroy() {
            vertex.destroy();
            index.destroy();
        }
    };

    MeshBuffers terrainMesh;
    MeshBuffers sceneryMesh;
    MeshBuffers bikeMesh;

    struct UniformData {
        glm::mat4 projection;
        glm::mat4 view;
        glm::vec4 cameraPos;
        glm::vec4 sunDir;
    } uniformData;

    std::array<vks::Buffer, maxConcurrentFrames> uniformBuffers;
    std::array<VkDescriptorSet, maxConcurrentFrames> descriptorSets{};

    VkDescriptorSetLayout descriptorSetLayout{ VK_NULL_HANDLE };
    VkPipelineLayout pipelineLayout{ VK_NULL_HANDLE };
    VkPipeline pipeline{ VK_NULL_HANDLE };

    Terrain terrain;
    BikeParams bikeParams;
    BikeState bike;

    bool chaseCamera{ false };
    bool jumpQueued{ false };
    float baseFov{ 68.0f };
    float maxFov{ 92.0f };
    glm::vec3 smoothedCamPos{ 0.0f };
    glm::vec3 smoothedLookAt{ 0.0f };
    bool camInitialized{ false };

    VulkanExample() : VulkanExampleBase() {
        title = "Vulkan Bike Downhill Simulator";
        defaultClearColor = { { 0.52f, 0.72f, 0.90f, 1.0f } };
        settings.overlay = true;

        // Używamy camera.type = firstperson, żeby VulkanExampleBase automatycznie
        // zbierał wciśnięcia W/A/S/D do camera.keys.* na każdym OS
        camera.type = Camera::CameraType::firstperson;
    }

    ~VulkanExample() override {
        if (device) {
            vkDestroyPipeline(device, pipeline, nullptr);
            vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
            vkDestroyDescriptorSetLayout(device, descriptorSetLayout, nullptr);
            terrainMesh.destroy();
            sceneryMesh.destroy();
            bikeMesh.destroy();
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

    void generateWorld() {
        std::vector<DownhillVertex> tVerts;
        std::vector<uint32_t> tInds;
        terrain.buildMesh(tVerts, tInds);
        uploadMesh(tVerts, tInds, terrainMesh);

        std::vector<DownhillVertex> sVerts;
        std::vector<uint32_t> sInds;
        terrain.buildScenery(sVerts, sInds);
        uploadMesh(sVerts, sInds, sceneryMesh);

        std::vector<DownhillVertex> bVerts;
        std::vector<uint32_t> bInds;
        BikeState::buildBikeMesh(bVerts, bInds);
        uploadMesh(bVerts, bInds, bikeMesh);

        bike.reset(terrain);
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
            vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, maxConcurrentFrames)
        };
        VkDescriptorPoolCreateInfo poolCI = vks::initializers::descriptorPoolCreateInfo(poolSizes, maxConcurrentFrames);
        VK_CHECK_RESULT(vkCreateDescriptorPool(device, &poolCI, nullptr, &descriptorPool));

        std::vector<VkDescriptorSetLayoutBinding> setBindings = {
            vks::initializers::descriptorSetLayoutBinding(
                VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                0)
        };
        VkDescriptorSetLayoutCreateInfo layoutCI = vks::initializers::descriptorSetLayoutCreateInfo(setBindings);
        VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &layoutCI, nullptr, &descriptorSetLayout));

        for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
            VkDescriptorSetAllocateInfo allocInfo = vks::initializers::descriptorSetAllocateInfo(descriptorPool, &descriptorSetLayout, 1);
            VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &allocInfo, &descriptorSets[i]));

            VkWriteDescriptorSet writeSet = vks::initializers::writeDescriptorSet(
                descriptorSets[i], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &uniformBuffers[i].descriptor);
            vkUpdateDescriptorSets(device, 1, &writeSet, 0, nullptr);
        }
    }

    void preparePipelines() {
        VkPushConstantRange pushRange{};
        pushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        pushRange.offset = 0;
        pushRange.size = sizeof(glm::mat4);

        VkPipelineLayoutCreateInfo pipelineLayoutCI = vks::initializers::pipelineLayoutCreateInfo(&descriptorSetLayout, 1);
        pipelineLayoutCI.pushConstantRangeCount = 1;
        pipelineLayoutCI.pPushConstantRanges = &pushRange;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &pipelineLayoutCI, nullptr, &pipelineLayout));

        auto inputAssembly = vks::initializers::pipelineInputAssemblyStateCreateInfo(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, 0, VK_FALSE);
        auto rasterization = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_COUNTER_CLOCKWISE, 0);
        auto blendAttachment = vks::initializers::pipelineColorBlendAttachmentState(0xf, VK_FALSE);
        auto colorBlend = vks::initializers::pipelineColorBlendStateCreateInfo(1, &blendAttachment);
        auto depthStencilState = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto viewportState = vks::initializers::pipelineViewportStateCreateInfo(1, 1, 0);
        auto multisample = vks::initializers::pipelineMultisampleStateCreateInfo(VK_SAMPLE_COUNT_1_BIT, 0);

        std::vector<VkDynamicState> dynamicStates = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        auto dynamicStateCI = vks::initializers::pipelineDynamicStateCreateInfo(dynamicStates);

        VkVertexInputBindingDescription binding = vks::initializers::vertexInputBindingDescription(0, sizeof(DownhillVertex), VK_VERTEX_INPUT_RATE_VERTEX);
        std::vector<VkVertexInputAttributeDescription> attributes = {
            vks::initializers::vertexInputAttributeDescription(0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(DownhillVertex, pos)),
            vks::initializers::vertexInputAttributeDescription(0, 1, VK_FORMAT_R32G32B32_SFLOAT, offsetof(DownhillVertex, normal)),
            vks::initializers::vertexInputAttributeDescription(0, 2, VK_FORMAT_R32G32B32_SFLOAT, offsetof(DownhillVertex, color)),
            vks::initializers::vertexInputAttributeDescription(0, 3, VK_FORMAT_R32_SFLOAT,       offsetof(DownhillVertex, surfaceType))
        };

        auto vertexInput = vks::initializers::pipelineVertexInputStateCreateInfo();
        vertexInput.vertexBindingDescriptionCount = 1;
        vertexInput.pVertexBindingDescriptions = &binding;
        vertexInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes.size());
        vertexInput.pVertexAttributeDescriptions = attributes.data();

        std::array<VkPipelineShaderStageCreateInfo, 2> shaderStages = {
            loadShader(getShadersPath() + "downhill/downhill.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadShader(getShadersPath() + "downhill/downhill.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT)
        };

        VkGraphicsPipelineCreateInfo pipelineCI = vks::initializers::pipelineCreateInfo(pipelineLayout, renderPass, 0);
        pipelineCI.pVertexInputState = &vertexInput;
        pipelineCI.pInputAssemblyState = &inputAssembly;
        pipelineCI.pRasterizationState = &rasterization;
        pipelineCI.pColorBlendState = &colorBlend;
        pipelineCI.pMultisampleState = &multisample;
        pipelineCI.pViewportState = &viewportState;
        pipelineCI.pDepthStencilState = &depthStencilState;
        pipelineCI.pDynamicState = &dynamicStateCI;
        pipelineCI.stageCount = static_cast<uint32_t>(shaderStages.size());
        pipelineCI.pStages = shaderStages.data();

        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pipelineCI, nullptr, &pipeline));
    }

    void prepare() override {
        VulkanExampleBase::prepare();
        generateWorld();
        prepareUniformBuffers();
        setupDescriptors();
        preparePipelines();
        prepared = true;
    }

    void updateSimulationAndCamera() {
        float dt = paused ? 0.0f : std::clamp(frameTimer, 0.0f, 0.033f);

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
            targetCamPos = bike.pos - fwd * 4.4f + glm::vec3(0.0f, 1.85f, 0.0f);
            float groundUnderCam = terrain.sample(targetCamPos.x, targetCamPos.z).height + 0.8f;
            if (targetCamPos.y < groundUnderCam) targetCamPos.y = groundUnderCam;
            targetLookAt = bike.pos + fwd * 6.0f + glm::vec3(0.0f, 0.6f, 0.0f);
        } else {
            // Kamera z kasku (FPP) z lekkim wychyleniem w zakrętach
            targetCamPos = bike.pos + glm::vec3(0.0f, 0.92f, 0.0f) + fwd * 0.15f;
            targetLookAt = targetCamPos + fwd * 14.0f - glm::vec3(0.0f, 1.1f, 0.0f);
            upVec = glm::normalize(glm::vec3(0.0f, 1.0f, 0.0f) + right * (bike.roll * 0.35f));
        }

        if (!camInitialized) {
            smoothedCamPos = targetCamPos;
            smoothedLookAt = targetLookAt;
            camInitialized = true;
        } else {
            float posLerp = std::min(1.0f, dt * (chaseCamera ? 9.0f : 28.0f));
            float lookLerp = std::min(1.0f, dt * 18.0f);
            smoothedCamPos = glm::mix(smoothedCamPos, targetCamPos, posLerp);
            smoothedLookAt = glm::mix(smoothedLookAt, targetLookAt, lookLerp);
        }

        float speedRatio = std::clamp(bike.speedKmh() / 85.0f, 0.0f, 1.0f);
        float fov = glm::mix(baseFov, maxFov, speedRatio);
        float aspect = (height > 0) ? (static_cast<float>(width) / static_cast<float>(height)) : 1.0f;

        uniformData.projection = glm::perspective(glm::radians(fov), aspect, 0.15f, 1600.0f);
        uniformData.projection[1][1] *= -1.0f; // Vulkan clip-space Y flip
        uniformData.view = glm::lookAt(smoothedCamPos, smoothedLookAt, upVec);
        uniformData.cameraPos = glm::vec4(smoothedCamPos, 1.0f);
        uniformData.sunDir = glm::vec4(glm::normalize(glm::vec3(0.45f, 0.78f, -0.42f)), 0.0f);

        memcpy(uniformBuffers[currentBuffer].mapped, &uniformData, sizeof(UniformData));
    }

    void buildCommandBuffer() {
        VkCommandBuffer cmdBuffer = drawCmdBuffers[currentBuffer];
        VkCommandBufferBeginInfo cmdBufInfo = vks::initializers::commandBufferBeginInfo();

        VkClearValue clearValues[2]{};
        clearValues[0].color = defaultClearColor;
        clearValues[1].depthStencil = { 1.0f, 0 };

        VkRenderPassBeginInfo renderPassBI = vks::initializers::renderPassBeginInfo();
        renderPassBI.renderPass = renderPass;
        renderPassBI.renderArea.extent = { width, height };
        renderPassBI.clearValueCount = 2;
        renderPassBI.pClearValues = clearValues;
        renderPassBI.framebuffer = frameBuffers[currentImageIndex];

        VK_CHECK_RESULT(vkBeginCommandBuffer(cmdBuffer, &cmdBufInfo));
        vkCmdBeginRenderPass(cmdBuffer, &renderPassBI, VK_SUBPASS_CONTENTS_INLINE);

        VkViewport viewport = vks::initializers::viewport(static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f);
        vkCmdSetViewport(cmdBuffer, 0, 1, &viewport);
        VkRect2D scissor = vks::initializers::rect2D(width, height, 0, 0);
        vkCmdSetScissor(cmdBuffer, 0, 1, &scissor);

        vkCmdBindPipeline(cmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        vkCmdBindDescriptorSets(cmdBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, 1, &descriptorSets[currentBuffer], 0, nullptr);

        auto drawMesh = [&](const MeshBuffers& mesh, const glm::mat4& model) {
            VkDeviceSize offsets[1] = { 0 };
            vkCmdPushConstants(cmdBuffer, pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(glm::mat4), &model);
            vkCmdBindVertexBuffers(cmdBuffer, 0, 1, &mesh.vertex.buffer, offsets);
            vkCmdBindIndexBuffer(cmdBuffer, mesh.index.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmdBuffer, mesh.indexCount, 1, 0, 0, 0);
        };

        glm::mat4 identity(1.0f);
        drawMesh(terrainMesh, identity);
        drawMesh(sceneryMesh, identity);
        drawMesh(bikeMesh, bike.getModelMatrix());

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
        else if (keyCode == 0x52) { // R - restart
            bike.reset(terrain);
            camInitialized = false;
        } else if (keyCode == 0x43) { // C - zmiana kamery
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
            overlay->text("Front Susp: %.0f %% | Rear: %.0f %%",
                          (bike.frontTravel / bikeParams.maxTravel) * 100.0f,
                          (bike.rearTravel / bikeParams.maxTravel) * 100.0f);
            if (!bike.frontGrounded && !bike.rearGrounded) {
                overlay->text("AIRBORNE! %.2f s", bike.airTime);
            } else if (bike.lastJumpAirTime > 0.25f) {
                overlay->text("Last Jump: %.2f s", bike.lastJumpAirTime);
            }
            if (bike.finished) {
                overlay->text("FINISHED! Press Restart");
            }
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
