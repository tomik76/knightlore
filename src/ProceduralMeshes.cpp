#include "ProceduralMeshes.hpp"
#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace {

void appendBox(MeshData& dst, glm::vec3 center, glm::vec3 halfExt, float aoBottom = 0.72f, float aoTop = 1.0f, float uvScale = 1.0f) {
    uint32_t base = static_cast<uint32_t>(dst.vertices.size());

    struct Face {
        glm::vec3 n, t, b;
        float ao0, ao1;
    };
    const Face faces[6] = {
        { { 0, 0, 1}, { 1, 0, 0}, { 0, 1, 0}, aoBottom, aoTop },
        { { 0, 0,-1}, {-1, 0, 0}, { 0, 1, 0}, aoBottom, aoTop },
        { { 1, 0, 0}, { 0, 0,-1}, { 0, 1, 0}, aoBottom, aoTop },
        { {-1, 0, 0}, { 0, 0, 1}, { 0, 1, 0}, aoBottom, aoTop },
        { { 0, 1, 0}, { 1, 0, 0}, { 0, 0,-1}, aoTop,    aoTop },
        { { 0,-1, 0}, { 1, 0, 0}, { 0, 0, 1}, aoBottom, aoBottom }
    };

    const glm::vec2 uvs[4] = { {0,0}, {1,0}, {1,1}, {0,1} };
    const glm::vec2 signs[4] = { {-1,-1}, {1,-1}, {1,1}, {-1,1} };

    for (int f = 0; f < 6; ++f) {
        const auto& fc = faces[f];
        for (int c = 0; c < 4; ++c) {
            glm::vec3 local = fc.n * halfExt + fc.t * (signs[c].x * halfExt) + fc.b * (signs[c].y * halfExt);
            Vertex v{};
            v.pos = center + local;
            v.normal = fc.n;
            v.tangent = fc.t;
            v.uv = uvs[c] * uvScale;
            v.ao = (signs[c].y < 0.0f) ? fc.ao0 : fc.ao1;
            dst.vertices.push_back(v);
        }
        uint32_t o = base + f * 4;
        dst.indices.insert(dst.indices.end(), { o, o + 1, o + 2, o, o + 2, o + 3 });
    }
}

void appendCylinder(MeshData& dst, glm::vec3 baseCenter, float radiusBot, float radiusTop, float height, int segs = 12, float aoBot = 0.78f, float aoTop = 1.0f) {
    uint32_t start = static_cast<uint32_t>(dst.vertices.size());

    for (int i = 0; i <= segs; ++i) {
        float u = float(i) / float(segs);
        float ang = u * glm::two_pi<float>();
        float ca = std::cos(ang), sa = std::sin(ang);
        glm::vec3 n = glm::normalize(glm::vec3(ca, (radiusBot - radiusTop) / std::max(height, 0.01f), sa));
        glm::vec3 t(-sa, 0.0f, ca);

        dst.vertices.push_back({ baseCenter + glm::vec3(ca * radiusBot, 0.0f, sa * radiusBot), n, t, {u * 2.0f, 0.0f}, aoBot });
        dst.vertices.push_back({ baseCenter + glm::vec3(ca * radiusTop, height, sa * radiusTop), n, t, {u * 2.0f, 1.0f}, aoTop });
    }
    for (int i = 0; i < segs; ++i) {
        uint32_t a = start + i * 2;
        dst.indices.insert(dst.indices.end(), { a, a + 3, a + 2, a, a + 1, a + 3 });
    }

    // Top & bottom caps
    uint32_t botCenterIdx = static_cast<uint32_t>(dst.vertices.size());
    dst.vertices.push_back({ baseCenter, {0,-1,0}, {1,0,0}, {0.5f, 0.5f}, aoBot });
    for (int i = 0; i <= segs; ++i) {
        float ang = float(i) / float(segs) * glm::two_pi<float>();
        dst.vertices.push_back({ baseCenter + glm::vec3(std::cos(ang) * radiusBot, 0.0f, std::sin(ang) * radiusBot), {0,-1,0}, {1,0,0}, {0.5f + 0.5f * std::cos(ang), 0.5f + 0.5f * std::sin(ang)}, aoBot });
    }
    for (int i = 0; i < segs; ++i) {
        dst.indices.insert(dst.indices.end(), { botCenterIdx, botCenterIdx + 1 + i, botCenterIdx + 2 + i });
    }

    uint32_t topCenterIdx = static_cast<uint32_t>(dst.vertices.size());
    dst.vertices.push_back({ baseCenter + glm::vec3(0, height, 0), {0,1,0}, {1,0,0}, {0.5f, 0.5f}, aoTop });
    for (int i = 0; i <= segs; ++i) {
        float ang = float(i) / float(segs) * glm::two_pi<float>();
        dst.vertices.push_back({ baseCenter + glm::vec3(std::cos(ang) * radiusTop, height, std::sin(ang) * radiusTop), {0,1,0}, {1,0,0}, {0.5f + 0.5f * std::cos(ang), 0.5f + 0.5f * std::sin(ang)}, aoTop });
    }
    for (int i = 0; i < segs; ++i) {
        dst.indices.insert(dst.indices.end(), { topCenterIdx, topCenterIdx + 2 + i, topCenterIdx + 1 + i });
    }
}

void appendSphere(MeshData& dst, glm::vec3 center, glm::vec3 radii, int rings = 8, int sectors = 12, float ao = 0.95f) {
    uint32_t start = static_cast<uint32_t>(dst.vertices.size());
    for (int r = 0; r <= rings; ++r) {
        float v = float(r) / float(rings);
        float phi = v * glm::pi<float>();
        for (int s = 0; s <= sectors; ++s) {
            float u = float(s) / float(sectors);
            float theta = u * glm::two_pi<float>();
            glm::vec3 dir(std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta));
            glm::vec3 n = glm::normalize(dir / glm::max(radii, glm::vec3(0.001f)));
            glm::vec3 t(-std::sin(theta), 0.0f, std::cos(theta));
            dst.vertices.push_back({ center + dir * radii, n, t, {u, v}, ao * (0.85f + 0.15f * dir.y) });
        }
    }
    int stride = sectors + 1;
    for (int r = 0; r < rings; ++r) {
        for (int s = 0; s < sectors; ++s) {
            uint32_t a = start + r * stride + s;
            uint32_t b = a + stride;
            dst.indices.insert(dst.indices.end(), { a, a + 1, b + 1, a, b + 1, b });
        }
    }
}

void appendCone(MeshData& dst, glm::vec3 baseCenter, float radius, float height, int segs = 10) {
    appendCylinder(dst, baseCenter, radius, 0.004f, height, segs, 0.8f, 1.0f);
}

void appendMesh(MeshData& dst, const MeshData& src) {
    uint32_t base = static_cast<uint32_t>(dst.vertices.size());
    dst.vertices.insert(dst.vertices.end(), src.vertices.begin(), src.vertices.end());
    for (uint32_t idx : src.indices) {
        dst.indices.push_back(base + idx);
    }
}

} // namespace

MeshData ProceduralMeshes::createBeveledBlock() {
    MeshData m;
    appendBox(m, {0.0f, 0.0f, 0.0f}, {0.46f, 0.45f, 0.46f}, 0.72f, 1.0f);
    appendBox(m, {0.0f, 0.44f, 0.0f}, {0.50f, 0.06f, 0.50f}, 0.92f, 1.0f);
    appendBox(m, {0.0f,-0.44f, 0.0f}, {0.50f, 0.06f, 0.50f}, 0.65f, 0.85f);
    return m;
}

MeshData ProceduralMeshes::createWallPanel() {
    MeshData m;
    appendBox(m, {0.0f, 0.0f, 0.0f}, {0.50f, 0.50f, 0.50f}, 0.70f, 1.0f, 2.0f);
    return m;
}

MeshData ProceduralMeshes::createColumn() {
    MeshData m;
    // Plinth base
    appendBox(m, {0.0f, -0.44f, 0.0f}, {0.48f, 0.06f, 0.48f}, 0.65f, 0.85f);
    appendBox(m, {0.0f, -0.35f, 0.0f}, {0.38f, 0.04f, 0.38f}, 0.78f, 0.90f);
    // Fluted/cylindrical shaft
    appendCylinder(m, {0.0f, -0.31f, 0.0f}, 0.28f, 0.24f, 0.65f, 10, 0.85f, 0.98f);
    // Gothic capital
    appendCylinder(m, {0.0f, 0.34f, 0.0f}, 0.25f, 0.40f, 0.09f, 8, 0.9f, 1.0f);
    appendBox(m, {0.0f, 0.46f, 0.0f}, {0.46f, 0.04f, 0.46f}, 0.92f, 1.0f);
    return m;
}

MeshData ProceduralMeshes::createGothicArch() {
    MeshData m;
    appendBox(m, {-0.40f, -0.15f, 0.0f}, {0.12f, 0.35f, 0.48f}, 0.7f, 0.95f);
    appendBox(m, { 0.40f, -0.15f, 0.0f}, {0.12f, 0.35f, 0.48f}, 0.7f, 0.95f);
    appendBox(m, {-0.24f, 0.32f, 0.0f}, {0.22f, 0.14f, 0.48f}, 0.9f, 1.0f);
    appendBox(m, { 0.24f, 0.32f, 0.0f}, {0.22f, 0.14f, 0.48f}, 0.9f, 1.0f);
    appendBox(m, { 0.00f, 0.44f, 0.0f}, {0.16f, 0.08f, 0.50f}, 0.95f, 1.0f);
    return m;
}

MeshData ProceduralMeshes::createSpike() {
    MeshData m;
    appendBox(m, {0.0f, -0.42f, 0.0f}, {0.46f, 0.08f, 0.46f}, 0.65f, 0.85f);
    const glm::vec2 offsets[4] = { {-0.22f,-0.22f}, {0.22f,-0.22f}, {-0.22f,0.22f}, {0.22f,0.22f} };
    for (auto o : offsets) {
        appendCone(m, {o.x, -0.34f, o.y}, 0.14f, 0.78f, 6);
    }
    appendCone(m, {0.0f, -0.34f, 0.0f}, 0.16f, 0.90f, 6);
    return m;
}

MeshData ProceduralMeshes::createCrate() {
    MeshData m;
    appendBox(m, {0.0f, 0.0f, 0.0f}, {0.44f, 0.44f, 0.44f}, 0.75f, 0.98f);
    // Raised wood framing slats
    appendBox(m, {0.0f,  0.42f, 0.0f}, {0.49f, 0.06f, 0.49f}, 0.88f, 1.0f);
    appendBox(m, {0.0f, -0.42f, 0.0f}, {0.49f, 0.06f, 0.49f}, 0.68f, 0.85f);
    appendBox(m, { 0.42f, 0.0f,  0.42f}, {0.07f, 0.48f, 0.07f}, 0.82f, 1.0f);
    appendBox(m, {-0.42f, 0.0f,  0.42f}, {0.07f, 0.48f, 0.07f}, 0.82f, 1.0f);
    appendBox(m, { 0.42f, 0.0f, -0.42f}, {0.07f, 0.48f, 0.07f}, 0.82f, 1.0f);
    appendBox(m, {-0.42f, 0.0f, -0.42f}, {0.07f, 0.48f, 0.07f}, 0.82f, 1.0f);
    return m;
}

MeshData ProceduralMeshes::createCauldron() {
    MeshData m;
    // Pot belly & flared lip
    appendSphere(m, {0.0f, -0.05f, 0.0f}, {0.46f, 0.36f, 0.46f}, 10, 14, 0.85f);
    appendCylinder(m, {0.0f, 0.22f, 0.0f}, 0.36f, 0.44f, 0.14f, 14, 0.9f, 1.0f);
    // Feet
    appendCylinder(m, {-0.26f,-0.48f,-0.26f}, 0.07f, 0.09f, 0.22f, 6, 0.65f, 0.8f);
    appendCylinder(m, { 0.26f,-0.48f,-0.26f}, 0.07f, 0.09f, 0.22f, 6, 0.65f, 0.8f);
    appendCylinder(m, { 0.00f,-0.48f, 0.32f}, 0.07f, 0.09f, 0.22f, 6, 0.65f, 0.8f);
    // Bubbling brew surface inside
    appendSphere(m, {0.0f, 0.30f, 0.0f}, {0.34f, 0.05f, 0.34f}, 4, 12, 1.0f);
    appendSphere(m, {0.10f, 0.36f, 0.06f}, {0.07f, 0.07f, 0.07f}, 5, 8, 1.0f);
    appendSphere(m, {-0.12f, 0.35f, -0.08f}, {0.05f, 0.05f, 0.05f}, 5, 8, 1.0f);
    return m;
}

MeshData ProceduralMeshes::createSabreman() {
    MeshData m;
    // Feet at y=0, total height ~1.45
    // Boots
    appendBox(m, {-0.12f, 0.14f, 0.02f}, {0.09f, 0.14f, 0.13f}, 0.7f, 0.9f);
    appendBox(m, { 0.12f, 0.14f, 0.02f}, {0.09f, 0.14f, 0.13f}, 0.7f, 0.9f);
    // Legs
    appendCylinder(m, {-0.12f, 0.28f, 0.0f}, 0.08f, 0.09f, 0.34f, 8);
    appendCylinder(m, { 0.12f, 0.28f, 0.0f}, 0.08f, 0.09f, 0.34f, 8);
    // Tunic & belt
    appendCylinder(m, {0.0f, 0.58f, 0.0f}, 0.22f, 0.24f, 0.48f, 10, 0.85f, 1.0f);
    appendBox(m, {0.0f, 0.74f, -0.18f}, {0.22f, 0.32f, 0.08f}, 0.8f, 0.95f); // Explorer backpack/cloak
    // Arms
    appendCylinder(m, {-0.28f, 0.72f, 0.04f}, 0.06f, 0.07f, 0.34f, 8);
    appendCylinder(m, { 0.28f, 0.72f, 0.10f}, 0.06f, 0.07f, 0.34f, 8);
    // Carried lantern on right hand
    appendCylinder(m, { 0.30f, 0.56f, 0.24f}, 0.09f, 0.09f, 0.18f, 8, 1.0f, 1.0f);
    // Head
    appendSphere(m, {0.0f, 1.18f, 0.0f}, {0.16f, 0.17f, 0.16f}, 7, 10);
    // Iconic Pith Helmet
    appendCylinder(m, {0.0f, 1.28f, 0.0f}, 0.27f, 0.25f, 0.05f, 12, 0.95f, 1.0f);
    appendSphere(m, {0.0f, 1.32f, 0.0f}, {0.20f, 0.14f, 0.20f}, 6, 12);
    return m;
}

MeshData ProceduralMeshes::createWerewolf() {
    MeshData m;
    // Hunched muscular werewolf silhouette (~1.55 tall)
    appendBox(m, {-0.15f, 0.15f, 0.04f}, {0.10f, 0.15f, 0.14f}, 0.7f, 0.9f);
    appendBox(m, { 0.15f, 0.15f, 0.04f}, {0.10f, 0.15f, 0.14f}, 0.7f, 0.9f);
    appendCylinder(m, {-0.15f, 0.30f, 0.0f}, 0.09f, 0.12f, 0.36f, 8);
    appendCylinder(m, { 0.15f, 0.30f, 0.0f}, 0.09f, 0.12f, 0.36f, 8);
    // Broad chest & hunched upper back
    appendSphere(m, {0.0f, 0.88f, 0.02f}, {0.30f, 0.28f, 0.24f}, 8, 12);
    appendCylinder(m, {0.0f, 0.60f, 0.0f}, 0.20f, 0.28f, 0.34f, 10);
    // Long clawed arms
    appendCylinder(m, {-0.34f, 0.56f, 0.12f}, 0.07f, 0.10f, 0.44f, 8);
    appendCylinder(m, { 0.34f, 0.56f, 0.12f}, 0.07f, 0.10f, 0.44f, 8);
    appendCone(m, {-0.34f, 0.42f, 0.14f}, 0.05f, 0.14f, 5);
    appendCone(m, { 0.34f, 0.42f, 0.14f}, 0.05f, 0.14f, 5);
    // Wolf head + snout + pointed ears
    appendSphere(m, {0.0f, 1.24f, 0.10f}, {0.18f, 0.17f, 0.19f}, 7, 10);
    appendBox(m, {0.0f, 1.20f, 0.28f}, {0.09f, 0.07f, 0.14f}, 0.9f, 1.0f);
    appendCone(m, {-0.11f, 1.38f, 0.08f}, 0.06f, 0.18f, 6);
    appendCone(m, { 0.11f, 1.38f, 0.08f}, 0.06f, 0.18f, 6);
    // Tail
    appendCone(m, {0.0f, 0.62f, -0.24f}, 0.08f, 0.32f, 6);
    return m;
}

MeshData ProceduralMeshes::createWizard() {
    MeshData m;
    // Flowing robes (grounded around y=-0.5..+0.5 in normalized unit space when scaled by (1,1.8,1))
    appendCylinder(m, {0.0f, -0.50f, 0.0f}, 0.36f, 0.18f, 0.70f, 12, 0.72f, 0.96f);
    // Head + beard
    appendSphere(m, {0.0f, 0.26f, 0.0f}, {0.16f, 0.14f, 0.16f}, 6, 10);
    appendCone(m, {0.0f, 0.05f, 0.14f}, 0.11f, 0.18f, 6);
    // Tall pointed wizard hat
    appendCylinder(m, {0.0f, 0.33f, 0.0f}, 0.32f, 0.30f, 0.03f, 12);
    appendCone(m, {0.0f, 0.35f, 0.0f}, 0.19f, 0.38f, 10);
    // Staff + glowing crystal orb
    appendCylinder(m, {0.34f, -0.50f, 0.14f}, 0.035f, 0.035f, 0.85f, 8);
    appendSphere(m, {0.34f, 0.38f, 0.14f}, {0.09f, 0.09f, 0.09f}, 6, 8);
    return m;
}

MeshData ProceduralMeshes::createSkeleton() {
    MeshData m;
    appendCylinder(m, {-0.14f,-0.50f, 0.0f}, 0.06f, 0.06f, 0.44f, 6);
    appendCylinder(m, { 0.14f,-0.50f, 0.0f}, 0.06f, 0.06f, 0.44f, 6);
    appendBox(m, {0.0f, 0.06f, 0.0f}, {0.22f, 0.20f, 0.14f}, 0.8f, 0.95f);
    appendCylinder(m, {-0.28f,-0.08f, 0.08f}, 0.05f, 0.05f, 0.34f, 6);
    appendCylinder(m, { 0.28f,-0.08f, 0.08f}, 0.05f, 0.05f, 0.34f, 6);
    appendSphere(m, {0.0f, 0.36f, 0.02f}, {0.16f, 0.16f, 0.16f}, 6, 10);
    return m;
}

MeshData ProceduralMeshes::createFloatingSkull() {
    MeshData m;
    appendSphere(m, {0.0f, 0.08f, 0.0f}, {0.32f, 0.32f, 0.32f}, 8, 12);
    appendBox(m, {0.0f, -0.22f, 0.14f}, {0.16f, 0.14f, 0.16f}, 0.8f, 0.95f);
    appendCone(m, {-0.24f, 0.32f, 0.0f}, 0.08f, 0.26f, 6);
    appendCone(m, { 0.24f, 0.32f, 0.0f}, 0.08f, 0.26f, 6);
    return m;
}

MeshData ProceduralMeshes::createTorch() {
    MeshData m;
    appendBox(m, {0.0f, 0.0f, -0.15f}, {0.12f, 0.18f, 0.14f}, 0.7f, 0.9f);
    appendCylinder(m, {0.0f, -0.30f, 0.08f}, 0.07f, 0.12f, 0.52f, 8);
    appendCone(m, {0.0f, 0.22f, 0.08f}, 0.14f, 0.30f, 8);
    return m;
}

MeshData ProceduralMeshes::createStainedGlass() {
    MeshData m;
    appendBox(m, {0.0f, 0.0f, 0.0f}, {0.48f, 0.48f, 0.22f}, 0.9f, 1.0f);
    appendBox(m, {-0.44f, 0.0f, 0.0f}, {0.08f, 0.50f, 0.35f}, 0.75f, 0.9f);
    appendBox(m, { 0.44f, 0.0f, 0.0f}, {0.08f, 0.50f, 0.35f}, 0.75f, 0.9f);
    return m;
}

MeshData ProceduralMeshes::createArtifact(ArtifactType type) {
    MeshData m;
    switch (type) {
        case ArtifactType::GoldenChalice:
            appendCylinder(m, {0.0f, -0.40f, 0.0f}, 0.24f, 0.08f, 0.12f, 12);
            appendCylinder(m, {0.0f, -0.28f, 0.0f}, 0.07f, 0.07f, 0.30f, 10);
            appendCylinder(m, {0.0f,  0.02f, 0.0f}, 0.14f, 0.32f, 0.38f, 12);
            break;
        case ArtifactType::ArcaneCrystal:
            appendCone(m, {0.0f, 0.0f, 0.0f}, 0.28f, 0.48f, 6);
            appendCylinder(m, {0.0f, -0.44f, 0.0f}, 0.02f, 0.28f, 0.44f, 6);
            break;
        case ArtifactType::RoyalCrown:
            appendCylinder(m, {0.0f, -0.24f, 0.0f}, 0.34f, 0.38f, 0.28f, 12);
            for (int i = 0; i < 6; ++i) {
                float a = float(i) / 6.0f * glm::two_pi<float>();
                appendCone(m, {std::cos(a) * 0.32f, 0.04f, std::sin(a) * 0.32f}, 0.08f, 0.26f, 5);
            }
            break;
        case ArtifactType::RunedSkull:
            return createFloatingSkull();
        case ArtifactType::MoonElixir:
            appendSphere(m, {0.0f, -0.14f, 0.0f}, {0.30f, 0.28f, 0.30f}, 8, 12);
            appendCylinder(m, {0.0f, 0.12f, 0.0f}, 0.11f, 0.11f, 0.22f, 10);
            appendCylinder(m, {0.0f, 0.34f, 0.0f}, 0.16f, 0.14f, 0.06f, 10);
            break;
        case ArtifactType::SunAmulet:
        default:
            appendCylinder(m, {0.0f, -0.05f, 0.0f}, 0.36f, 0.36f, 0.10f, 16);
            appendSphere(m, {0.0f, 0.0f, 0.0f}, {0.18f, 0.18f, 0.18f}, 6, 10);
            for (int i = 0; i < 8; ++i) {
                float a = float(i) / 8.0f * glm::two_pi<float>();
                appendCone(m, {std::cos(a) * 0.32f, -0.02f, std::sin(a) * 0.32f}, 0.06f, 0.16f, 4);
            }
            break;
    }
    return m;
}

MeshData ProceduralMeshes::createFloorTile() {
    MeshData m;
    appendBox(m, {0.0f, -0.12f, 0.0f}, {0.50f, 0.12f, 0.50f}, 0.85f, 1.0f, 4.0f);
    return m;
}

void ProceduralMeshes::buildAllMeshes(std::vector<Vertex>& outVertices,
                                      std::vector<uint32_t>& outIndices,
                                      std::vector<MeshRange>& outRanges)
{
    outVertices.clear();
    outIndices.clear();
    outRanges.resize(static_cast<size_t>(MeshId::Count));

    auto add = [&](MeshId id, const MeshData& mesh) {
        MeshRange r{};
        r.firstIndex = static_cast<uint32_t>(outIndices.size());
        r.indexCount = static_cast<uint32_t>(mesh.indices.size());
        r.vertexOffset = static_cast<int32_t>(outVertices.size());

        float maxR2 = 0.0f;
        for (const auto& v : mesh.vertices) {
            maxR2 = std::max(maxR2, glm::dot(v.pos, v.pos));
        }
        r.boundingRadius = std::sqrt(maxR2);

        outVertices.insert(outVertices.end(), mesh.vertices.begin(), mesh.vertices.end());
        outIndices.insert(outIndices.end(), mesh.indices.begin(), mesh.indices.end());
        outRanges[static_cast<size_t>(id)] = r;
    };

    add(MeshId::BeveledBlock,    createBeveledBlock());
    add(MeshId::WallPanel,       createWallPanel());
    add(MeshId::Column,          createColumn());
    add(MeshId::GothicArch,      createGothicArch());
    add(MeshId::Spike,           createSpike());
    add(MeshId::Crate,           createCrate());
    add(MeshId::Cauldron,        createCauldron());
    add(MeshId::Sabreman,        createSabreman());
    add(MeshId::Werewolf,        createWerewolf());
    add(MeshId::Wizard,          createWizard());
    add(MeshId::Skeleton,        createSkeleton());
    add(MeshId::FloatingSkull,   createFloatingSkull());
    add(MeshId::Torch,           createTorch());
    add(MeshId::StainedGlass,    createStainedGlass());
    add(MeshId::ArtifactChalice, createArtifact(ArtifactType::GoldenChalice));
    add(MeshId::ArtifactCrystal, createArtifact(ArtifactType::ArcaneCrystal));
    add(MeshId::ArtifactCrown,   createArtifact(ArtifactType::RoyalCrown));
    add(MeshId::ArtifactSkull,   createArtifact(ArtifactType::RunedSkull));
    add(MeshId::ArtifactElixir,  createArtifact(ArtifactType::MoonElixir));
    add(MeshId::ArtifactSun,     createArtifact(ArtifactType::SunAmulet));
    add(MeshId::FloorTile,       createFloorTile());
}
