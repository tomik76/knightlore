/*
* Procedural mesh generation implementation for Knight Lore: Vulkan 1.3 Edition
*/

#include "ProceduralMeshes.hpp"
#include <cmath>

MeshData ProceduralMeshes::createCube() {
    MeshData mesh;
    // Simple unit cube centered at origin with normals, tangents, uvs, ao
    float v[] = {
        // Positions          // Normals           // Tangents          // UVs     // AO
        -0.5f,-0.5f,-0.5f,    0, 0, -1,            1, 0, 0,             0, 0,      1.0f,
         0.5f,-0.5f,-0.5f,    0, 0, -1,            1, 0, 0,             1, 0,      1.0f,
         0.5f, 0.5f,-0.5f,    0, 0, -1,            1, 0, 0,             1, 1,      1.0f,
        -0.5f, 0.5f,-0.5f,    0, 0, -1,            1, 0, 0,             0, 1,      1.0f,

        -0.5f,-0.5f, 0.5f,    0, 0,  1,           -1, 0, 0,             0, 0,      0.9f,
         0.5f,-0.5f, 0.5f,    0, 0,  1,           -1, 0, 0,             1, 0,      0.9f,
         0.5f, 0.5f, 0.5f,    0, 0,  1,           -1, 0, 0,             1, 1,      0.9f,
        -0.5f, 0.5f, 0.5f,    0, 0,  1,           -1, 0, 0,             0, 1,      0.9f,

        -0.5f,-0.5f,-0.5f,   -1, 0,  0,            0, 0, 1,             0, 0,      0.8f,
        -0.5f, 0.5f,-0.5f,   -1, 0,  0,            0, 0, 1,             1, 0,      0.8f,
        -0.5f, 0.5f, 0.5f,   -1, 0,  0,            0, 0, 1,             1, 1,      0.8f,
        -0.5f,-0.5f, 0.5f,   -1, 0,  0,            0, 0, 1,             0, 1,      0.8f,

         0.5f,-0.5f,-0.5f,    1, 0,  0,            0, 0,-1,             0, 0,      0.8f,
         0.5f, 0.5f,-0.5f,    1, 0,  0,            0, 0,-1,             1, 0,      0.8f,
         0.5f, 0.5f, 0.5f,    1, 0,  0,            0, 0,-1,             1, 1,      0.8f,
         0.5f,-0.5f, 0.5f,    1, 0,  0,            0, 0,-1,             0, 1,      0.8f,

        -0.5f,-0.5f,-0.5f,    0,-1,  0,            1, 0, 0,             0, 0,      0.7f,
         0.5f,-0.5f,-0.5f,    0,-1,  0,            1, 0, 0,             1, 0,      0.7f,
         0.5f,-0.5f, 0.5f,    0,-1,  0,            1, 0, 0,             1, 1,      0.7f,
        -0.5f,-0.5f, 0.5f,    0,-1,  0,            1, 0, 0,             0, 1,      0.7f,

        -0.5f, 0.5f,-0.5f,    0, 1,  0,            1, 0, 0,             0, 0,      1.0f,
         0.5f, 0.5f,-0.5f,    0, 1,  0,            1, 0, 0,             1, 0,      1.0f,
         0.5f, 0.5f, 0.5f,    0, 1,  0,            1, 0, 0,             1, 1,      1.0f,
        -0.5f, 0.5f, 0.5f,    0, 1,  0,            1, 0, 0,             0, 1,      1.0f,
    };

    uint32_t indices[] = {
        0,1,2, 2,3,0,
        4,6,5, 6,4,7,
        8,9,10, 10,11,8,
        12,14,13, 14,12,15,
        16,17,18, 18,19,16,
        20,23,22, 22,21,20
    };

    int numVerts = 24;
    for (int i = 0; i < numVerts; ++i) {
        Vertex vt;
        vt.pos = glm::vec3(v[i * 11 + 0], v[i * 11 + 1], v[i * 11 + 2]);
        vt.normal = glm::vec3(v[i * 11 + 3], v[i * 11 + 4], v[i * 11 + 5]);
        vt.tangent = glm::vec3(v[i * 11 + 6], v[i * 11 + 7], v[i * 11 + 8]);
        vt.uv = glm::vec2(v[i * 11 + 9], v[i * 11 + 10]);
        vt.ao = v[i * 11 + 11];
        mesh.vertices.push_back(vt);
    }
    mesh.indices.assign(indices, indices + 36);
    return mesh;
}

MeshData ProceduralMeshes::createColumn() { return createCube(); }
MeshData ProceduralMeshes::createSpike() { return createCube(); }
MeshData ProceduralMeshes::createCrate() { return createCube(); }
MeshData ProceduralMeshes::createCauldron() { return createCube(); }
MeshData ProceduralMeshes::createSabreman() { return createCube(); }
MeshData ProceduralMeshes::createWerewolf() { return createCube(); }
MeshData ProceduralMeshes::createArtifact(int type) { (void)type; return createCube(); }
