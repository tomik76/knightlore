#pragma once

#include <vector>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <glm/glm.hpp>

struct DownhillVertex {
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec3 color;
    float surfaceType; // 0 = ubita trasa, 1 = trawa/las, 2 = skała, 3 = obiekt/rower/bramka
};

struct TreeCollider {
    float x;
    float z;
    float radius;
};

class Terrain {
public:
    static constexpr int GRID_X = 220;
    static constexpr int GRID_Z = 540;
    static constexpr float CELL_SIZE = 2.5f;
    static constexpr float ORIGIN_X = -(GRID_X * CELL_SIZE) * 0.5f;
    static constexpr float ORIGIN_Z = 0.0f;

    static constexpr float START_Z = 35.0f;
    static constexpr float FINISH_Z = 1220.0f;

    struct SampleResult {
        float height;
        glm::vec3 normal;
        float trailFactor; // 1.0 = środek ścieżki, 0.0 = poza trasą
    };

    std::vector<float> heights;
    std::vector<float> trailMask;
    std::vector<TreeCollider> trees;

    static float trailCenterX(float z) {
        return 44.0f * std::sin(z * 0.0105f) + 19.0f * std::sin(z * 0.026f + 0.8f);
    }

    static float trailDerivativeX(float z) {
        return 44.0f * 0.0105f * std::cos(z * 0.0105f) + 19.0f * 0.026f * std::cos(z * 0.026f + 0.8f);
    }

    static float trailCurvatureX(float z) {
        return -44.0f * 0.0105f * 0.0105f * std::sin(z * 0.0105f)
               - 19.0f * 0.026f * 0.026f * std::sin(z * 0.026f + 0.8f);
    }

private:
    static float hash2D(int x, int z) {
        uint32_t h = static_cast<uint32_t>(x * 374761393 + z * 668265263);
        h = (h ^ (h >> 13)) * 1274126177u;
        return static_cast<float>((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
    }

    static float valueNoise(float x, float z) {
        int ix = static_cast<int>(std::floor(x));
        int iz = static_cast<int>(std::floor(z));
        float fx = x - ix;
        float fz = z - iz;
        float ux = fx * fx * (3.0f - 2.0f * fx);
        float uz = fz * fz * (3.0f - 2.0f * fz);

        float a = hash2D(ix, iz);
        float b = hash2D(ix + 1, iz);
        float c = hash2D(ix, iz + 1);
        float d = hash2D(ix + 1, iz + 1);

        return a + (b - a) * ux + (c - a) * uz + (a - b - c + d) * ux * uz;
    }

    static float fbm(float x, float z) {
        float sum = 0.0f;
        float amp = 0.5f;
        float freq = 1.0f;
        for (int i = 0; i < 4; ++i) {
            sum += amp * (valueNoise(x * freq, z * freq) * 2.0f - 1.0f);
            freq *= 2.07f;
            amp *= 0.48f;
        }
        return sum;
    }

    static float smoothstep(float e0, float e1, float x) {
        float t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    static float jumpProfile(float z) {
        // Strefy hopek wzdłuż trasy
        static constexpr float jumpPositions[] = { 170.0f, 320.0f, 470.0f, 640.0f, 810.0f, 970.0f, 1110.0f };
        float boost = 0.0f;
        for (float jz : jumpPositions) {
            float dz = z - jz;
            if (dz > -14.0f && dz < 8.0f) {
                if (dz <= 0.0f) {
                    // Płynny najazd (lip)
                    float t = (dz + 14.0f) / 14.0f;
                    boost += 2.6f * std::pow(t, 1.7f);
                } else {
                    // Przepaść / lądowisko
                    float t = dz / 8.0f;
                    boost += 2.6f * std::max(0.0f, 1.0f - t * 2.2f);
                }
            }
        }
        return boost;
    }

    float computeHeightAt(float x, float z, float& outTrail) const {
        // Główny spadek góry w dół +Z
        float baseMountain = 320.0f - 0.21f * z - 0.000035f * z * z;
        float hills = fbm(x * 0.007f, z * 0.007f) * 26.0f + fbm(x * 0.025f, z * 0.025f) * 4.5f;

        // Korytarz trasy
        float cx = trailCenterX(z);
        float distFromCenter = x - cx;
        float absDist = std::abs(distFromCenter);

        float trailHalfWidth = 5.2f;
        outTrail = 1.0f - smoothstep(trailHalfWidth * 0.65f, trailHalfWidth + 4.5f, absDist);

        // Wygładzona wysokość osi trasy (bez ostrych bocznych wzgórz)
        float trailBase = baseMountain + fbm(cx * 0.007f, z * 0.007f) * 18.0f;

        // Bandy na zakrętach (berms) podnoszą zewnętrzną krawędź ścieżki
        float curv = trailCurvatureX(z);
        float outerSide = (curv > 0.0f) ? -distFromCenter : distFromCenter;
        float bermFactor = smoothstep(0.0f, trailHalfWidth, outerSide) * (1.0f - smoothstep(trailHalfWidth, trailHalfWidth + 4.0f, absDist));
        float bermHeight = bermFactor * std::min(2.6f, std::abs(curv) * 260.0f);

        // Delikatne wyżłobienie koryta trasy + wybicia (hopki)
        float groove = -0.7f * (1.0f - smoothstep(0.0f, trailHalfWidth, absDist));
        float jumps = jumpProfile(z) * (1.0f - smoothstep(trailHalfWidth * 0.8f, trailHalfWidth + 2.5f, absDist));

        // Ściany kanionu / zbocza po bokach
        float valleyWall = std::pow(std::max(0.0f, absDist - 12.0f) * 0.032f, 1.5f) * 8.0f;

        float trailElevation = trailBase + groove + bermHeight + jumps;
        float wildElevation = baseMountain + hills + valleyWall;

        return glm::mix(wildElevation, trailElevation, outTrail);
    }

public:
    void buildMesh(std::vector<DownhillVertex>& outVertices, std::vector<uint32_t>& outIndices) {
        heights.resize((GRID_X + 1) * (GRID_Z + 1));
        trailMask.resize((GRID_X + 1) * (GRID_Z + 1));

        outVertices.resize((GRID_X + 1) * (GRID_Z + 1));

        for (int gz = 0; gz <= GRID_Z; ++gz) {
            float z = ORIGIN_Z + gz * CELL_SIZE;
            for (int gx = 0; gx <= GRID_X; ++gx) {
                float x = ORIGIN_X + gx * CELL_SIZE;
                float trail = 0.0f;
                float y = computeHeightAt(x, z, trail);

                int idx = gz * (GRID_X + 1) + gx;
                heights[idx] = y;
                trailMask[idx] = trail;

                outVertices[idx].pos = glm::vec3(x, y, z);
                outVertices[idx].normal = glm::vec3(0.0f, 1.0f, 0.0f);
                outVertices[idx].surfaceType = 1.0f;
            }
        }

        // Wyliczanie normalnych i kolorów nawierzchni
        for (int gz = 0; gz <= GRID_Z; ++gz) {
            for (int gx = 0; gx <= GRID_X; ++gx) {
                int idx = gz * (GRID_X + 1) + gx;
                int xL = std::max(0, gx - 1);
                int xR = std::min(GRID_X, gx + 1);
                int zD = std::max(0, gz - 1);
                int zU = std::min(GRID_Z, gz + 1);

                float hL = heights[gz * (GRID_X + 1) + xL];
                float hR = heights[gz * (GRID_X + 1) + xR];
                float hD = heights[zD * (GRID_X + 1) + gx];
                float hU = heights[zU * (GRID_X + 1) + gx];

                glm::vec3 n = glm::normalize(glm::vec3(
                    (hL - hR) / ((xR - xL) * CELL_SIZE),
                    1.0f,
                    (hD - hU) / ((zU - zD) * CELL_SIZE)
                ));
                outVertices[idx].normal = n;

                float trail = trailMask[idx];
                float slope = 1.0f - n.y;
                float z = outVertices[idx].pos.z;

                glm::vec3 dirtColor(0.36f, 0.25f, 0.16f);
                glm::vec3 grassColor(0.14f, 0.30f, 0.13f);
                glm::vec3 rockColor(0.38f, 0.39f, 0.41f);

                float rockBlend = smoothstep(0.18f, 0.40f, slope) * (1.0f - trail * 0.85f);
                glm::vec3 col = glm::mix(grassColor, rockColor, rockBlend);
                col = glm::mix(col, dirtColor, trail);

                // Pasy startu i mety na ziemi
                if (std::abs(z - START_Z) < 1.8f && trail > 0.45f) {
                    col = glm::vec3(0.92f, 0.88f, 0.20f);
                } else if (std::abs(z - FINISH_Z) < 2.2f && trail > 0.45f) {
                    int checker = ((gx + gz) % 2 == 0) ? 1 : 0;
                    col = checker ? glm::vec3(0.95f) : glm::vec3(0.1f);
                }

                outVertices[idx].color = col;
                outVertices[idx].surfaceType = (trail > 0.45f) ? 0.0f : (rockBlend > 0.5f ? 2.0f : 1.0f);
            }
        }

        outIndices.reserve(GRID_X * GRID_Z * 6);
        for (int gz = 0; gz < GRID_Z; ++gz) {
            for (int gx = 0; gx < GRID_X; ++gx) {
                uint32_t i0 = gz * (GRID_X + 1) + gx;
                uint32_t i1 = i0 + 1;
                uint32_t i2 = i0 + (GRID_X + 1);
                uint32_t i3 = i2 + 1;

                outIndices.push_back(i0);
                outIndices.push_back(i2);
                outIndices.push_back(i1);

                outIndices.push_back(i1);
                outIndices.push_back(i2);
                outIndices.push_back(i3);
            }
        }
    }

    SampleResult sample(float x, float z) const {
        float fx = (x - ORIGIN_X) / CELL_SIZE;
        float fz = (z - ORIGIN_Z) / CELL_SIZE;

        int gx = std::clamp(static_cast<int>(std::floor(fx)), 0, GRID_X - 1);
        int gz = std::clamp(static_cast<int>(std::floor(fz)), 0, GRID_Z - 1);

        float tx = std::clamp(fx - gx, 0.0f, 1.0f);
        float tz = std::clamp(fz - gz, 0.0f, 1.0f);

        int idx00 = gz * (GRID_X + 1) + gx;
        int idx10 = idx00 + 1;
        int idx01 = idx00 + (GRID_X + 1);
        int idx11 = idx01 + 1;

        float h00 = heights[idx00];
        float h10 = heights[idx10];
        float h01 = heights[idx01];
        float h11 = heights[idx11];

        float h0 = h00 + (h10 - h00) * tx;
        float h1 = h01 + (h11 - h01) * tx;
        float height = h0 + (h1 - h0) * tz;

        float dhdx = ((h10 - h00) * (1.0f - tz) + (h11 - h01) * tz) / CELL_SIZE;
        float dhdz = ((h01 - h00) * (1.0f - tx) + (h11 - h10) * tx) / CELL_SIZE;
        glm::vec3 normal = glm::normalize(glm::vec3(-dhdx, 1.0f, -dhdz));

        float t0 = trailMask[idx00] + (trailMask[idx10] - trailMask[idx00]) * tx;
        float t1 = trailMask[idx01] + (trailMask[idx11] - trailMask[idx01]) * tx;
        float trail = t0 + (t1 - t0) * tz;

        return { height, normal, trail };
    }

    static void appendBox(std::vector<DownhillVertex>& verts, std::vector<uint32_t>& inds,
                          glm::vec3 minP, glm::vec3 maxP, glm::vec3 color) {
        uint32_t base = static_cast<uint32_t>(verts.size());
        glm::vec3 p[8] = {
            {minP.x, minP.y, minP.z}, {maxP.x, minP.y, minP.z},
            {maxP.x, maxP.y, minP.z}, {minP.x, maxP.y, minP.z},
            {minP.x, minP.y, maxP.z}, {maxP.x, minP.y, maxP.z},
            {maxP.x, maxP.y, maxP.z}, {minP.x, maxP.y, maxP.z}
        };
        auto addFace = [&](int a, int b, int c, int d, glm::vec3 n) {
            uint32_t fBase = static_cast<uint32_t>(verts.size());
            verts.push_back({p[a], n, color, 3.0f});
            verts.push_back({p[b], n, color, 3.0f});
            verts.push_back({p[c], n, color, 3.0f});
            verts.push_back({p[d], n, color, 3.0f});
            inds.push_back(fBase + 0); inds.push_back(fBase + 1); inds.push_back(fBase + 2);
            inds.push_back(fBase + 0); inds.push_back(fBase + 2); inds.push_back(fBase + 3);
        };
        (void)base;
        addFace(0, 1, 2, 3, {0, 0, -1});
        addFace(5, 4, 7, 6, {0, 0,  1});
        addFace(4, 0, 3, 7, {-1, 0, 0});
        addFace(1, 5, 6, 2, { 1, 0, 0});
        addFace(3, 2, 6, 7, {0,  1, 0});
        addFace(4, 5, 1, 0, {0, -1, 0});
    }

    static void appendCone(std::vector<DownhillVertex>& verts, std::vector<uint32_t>& inds,
                           glm::vec3 baseCenter, float radius, float height, int segs, glm::vec3 color) {
        uint32_t tipIdx = static_cast<uint32_t>(verts.size());
        verts.push_back({baseCenter + glm::vec3(0.0f, height, 0.0f), {0, 1, 0}, color * 1.15f, 3.0f});

        uint32_t ringStart = static_cast<uint32_t>(verts.size());
        for (int i = 0; i < segs; ++i) {
            float ang = (static_cast<float>(i) / segs) * 6.2831853f;
            float cx = std::cos(ang);
            float cz = std::sin(ang);
            glm::vec3 pos = baseCenter + glm::vec3(cx * radius, 0.0f, cz * radius);
            glm::vec3 n = glm::normalize(glm::vec3(cx, radius / height, cz));
            verts.push_back({pos, n, color, 3.0f});
        }
        for (int i = 0; i < segs; ++i) {
            uint32_t next = (i + 1) % segs;
            inds.push_back(tipIdx);
            inds.push_back(ringStart + i);
            inds.push_back(ringStart + next);
        }
    }

    void buildScenery(std::vector<DownhillVertex>& outVertices, std::vector<uint32_t>& outIndices) {
        trees.clear();

        // Świerki wzdłuż trasy i zboczy
        for (int i = 0; i < 650; ++i) {
            float rz = 25.0f + hash2D(i, 11) * (FINISH_Z + 60.0f);
            float side = (hash2D(i, 23) > 0.5f) ? 1.0f : -1.0f;
            float offset = 8.5f + std::pow(hash2D(i, 37), 1.3f) * 140.0f;
            float rx = trailCenterX(rz) + side * offset;

            if (rx < ORIGIN_X + 10.0f || rx > -ORIGIN_X - 10.0f) continue;

            SampleResult s = sample(rx, rz);
            if (s.trailFactor > 0.25f || s.normal.y < 0.72f) continue;

            float scale = 0.85f + hash2D(i, 51) * 0.9f;
            glm::vec3 basePos(rx, s.height - 0.3f, rz);

            // Pień
            appendBox(outVertices, outIndices,
                      basePos + glm::vec3(-0.28f * scale, 0.0f, -0.28f * scale),
                      basePos + glm::vec3( 0.28f * scale, 2.8f * scale,  0.28f * scale),
                      glm::vec3(0.26f, 0.16f, 0.09f));

            // 3 piętra korony świerka
            appendCone(outVertices, outIndices, basePos + glm::vec3(0.0f, 2.2f * scale, 0.0f), 2.5f * scale, 4.2f * scale, 7, glm::vec3(0.07f, 0.24f, 0.09f));
            appendCone(outVertices, outIndices, basePos + glm::vec3(0.0f, 4.6f * scale, 0.0f), 2.0f * scale, 3.8f * scale, 7, glm::vec3(0.08f, 0.28f, 0.11f));
            appendCone(outVertices, outIndices, basePos + glm::vec3(0.0f, 6.8f * scale, 0.0f), 1.3f * scale, 3.2f * scale, 7, glm::vec3(0.10f, 0.33f, 0.13f));

            trees.push_back({ rx, rz, 0.65f * scale });
        }

        // Bramki trasy (Start, Międzyczas 1, Międzyczas 2, Meta)
        const float gateZs[] = { START_Z, 420.0f, 820.0f, FINISH_Z };
        const glm::vec3 gateColors[] = {
            {0.15f, 0.85f, 0.25f},
            {0.95f, 0.65f, 0.10f},
            {0.95f, 0.65f, 0.10f},
            {0.92f, 0.18f, 0.18f}
        };

        for (int g = 0; g < 4; ++g) {
            float gz = gateZs[g];
            float cx = trailCenterX(gz);
            float dx = trailDerivativeX(gz);
            glm::vec3 fwd = glm::normalize(glm::vec3(dx, 0.0f, 1.0f));
            glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0.0f, 1.0f, 0.0f)));

            glm::vec3 leftPos = glm::vec3(cx, 0.0f, gz) - right * 5.2f;
            glm::vec3 rightPos = glm::vec3(cx, 0.0f, gz) + right * 5.2f;
            leftPos.y = sample(leftPos.x, leftPos.z).height;
            rightPos.y = sample(rightPos.x, rightPos.z).height;

            float topY = std::max(leftPos.y, rightPos.y) + 4.2f;

            appendBox(outVertices, outIndices, leftPos - glm::vec3(0.25f, 0.5f, 0.25f), glm::vec3(leftPos.x + 0.25f, topY, leftPos.z + 0.25f), glm::vec3(0.9f));
            appendBox(outVertices, outIndices, rightPos - glm::vec3(0.25f, 0.5f, 0.25f), glm::vec3(rightPos.x + 0.25f, topY, rightPos.z + 0.25f), glm::vec3(0.9f));

            glm::vec3 minBanner(std::min(leftPos.x, rightPos.x) - 0.3f, topY - 0.7f, std::min(leftPos.z, rightPos.z) - 0.3f);
            glm::vec3 maxBanner(std::max(leftPos.x, rightPos.x) + 0.3f, topY + 0.2f, std::max(leftPos.z, rightPos.z) + 0.3f);
            appendBox(outVertices, outIndices, minBanner, maxBanner, gateColors[g]);
        }
    }
};
