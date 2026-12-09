#pragma once

#include "GameTypes.hpp"
#include <cstdint>
#include <vector>
#include <vulkan/vulkan.h>

struct Vertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec3 tangent;
    glm::vec2 uv;
    float ao;

    static VkVertexInputBindingDescription getBindingDescription() {
        VkVertexInputBindingDescription binding{};
        binding.binding = 0;
        binding.stride = sizeof(Vertex);
        binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
        return binding;
    }

    static std::vector<VkVertexInputAttributeDescription> getAttributeDescriptions() {
        return {
            { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, pos) },
            { 1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal) },
            { 2, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, tangent) },
            { 3, 0, VK_FORMAT_R32G32_SFLOAT,    offsetof(Vertex, uv) },
            { 4, 0, VK_FORMAT_R32_SFLOAT,       offsetof(Vertex, ao) }
        };
    }
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};

struct MeshRange {
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    int32_t  vertexOffset = 0;
    float    boundingRadius = 1.0f;
};

class ProceduralMeshes {
public:
    static void buildAllMeshes(std::vector<Vertex>& outVertices,
                               std::vector<uint32_t>& outIndices,
                               std::vector<MeshRange>& outRanges);

    static MeshData createBeveledBlock();
    static MeshData createWallPanel();
    static MeshData createColumn();
    static MeshData createGothicArch();
    static MeshData createSpike();
    static MeshData createCrate();
    static MeshData createCauldron();
    static MeshData createSabreman();
    static MeshData createWerewolf();
    static MeshData createWizard();
    static MeshData createSkeleton();
    static MeshData createFloatingSkull();
    static MeshData createTorch();
    static MeshData createStainedGlass();
    static MeshData createArtifact(ArtifactType type);
    static MeshData createFloorTile();
};
