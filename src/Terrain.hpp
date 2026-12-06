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
    float surfaceType; // 0=ścieżka, 1=trawa/las, 2=skała, 3=matowy obiekt, 4=widownia, 5=metal/lakier roweru
};

struct InstanceData {
    glm::vec4 posScale; // xyz = pozycja na świecie, w = skala
    glm::vec4 rotColor; // x = obrót Y (rad), yzw = kolor/tint RGB
};

struct TreeCollider {
    float x;
    float z;
    float radius;
};

class Terrain {
public:
    static constexpr int GRID_X = 280;
    static constexpr int GRID_Z = 760;
    static constexpr float CELL_SIZE = 1.75f;
    static constexpr float ORIGIN_X = -(GRID_X * CELL_SIZE) * 0.5f;
    static constexpr float ORIGIN_Z = 0.0f;

    static constexpr float START_Z = 35.0f;
    static constexpr float FINISH_Z = 1220.0f;

    struct SampleResult {
        float height;
        glm::vec3 normal;
        float trailFactor;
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

    static float hash2D(int x, int z) {
        uint32_t h = static_cast<uint32_t>(x * 374761393 + z * 668265263);
        h = (h ^ (h >> 13)) * 1274126177u;
        return static_cast<float>((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
    }

    static float hash3D(int x, int y, int z) {
        uint32_t h = static_cast<uint32_t>(x * 374761393 + y * 668265263 + z * 2147483647);
        h = (h ^ (h >> 13)) * 1274126177u;
        return static_cast<float>((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
    }

private:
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

    static float noise3D(glm::vec3 p) {
        int ix = static_cast<int>(std::floor(p.x));
        int iy = static_cast<int>(std::floor(p.y));
        int iz = static_cast<int>(std::floor(p.z));
        glm::vec3 f = p - glm::vec3(ix, iy, iz);
        glm::vec3 u = f * f * (3.0f - 2.0f * f);

        auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };
        float n000 = hash3D(ix, iy, iz),     n100 = hash3D(ix + 1, iy, iz);
        float n010 = hash3D(ix, iy + 1, iz), n110 = hash3D(ix + 1, iy + 1, iz);
        float n001 = hash3D(ix, iy, iz + 1), n101 = hash3D(ix + 1, iy, iz + 1);
        float n011 = hash3D(ix, iy + 1, iz + 1), n111 = hash3D(ix + 1, iy + 1, iz + 1);

        float nx00 = lerp(n000, n100, u.x), nx10 = lerp(n010, n110, u.x);
        float nx01 = lerp(n001, n101, u.x), nx11 = lerp(n011, n111, u.x);
        return lerp(lerp(nx00, nx10, u.y), lerp(nx01, nx11, u.y), u.z);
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
        static constexpr float jumpPositions[] = { 170.0f, 320.0f, 470.0f, 640.0f, 810.0f, 970.0f, 1110.0f };
        float boost = 0.0f;
        for (float jz : jumpPositions) {
            float dz = z - jz;
            if (dz > -14.0f && dz < 8.0f) {
                if (dz <= 0.0f) {
                    float t = (dz + 14.0f) / 14.0f;
                    boost += 2.6f * std::pow(t, 1.7f);
                } else {
                    float t = dz / 8.0f;
                    boost += 2.6f * std::max(0.0f, 1.0f - t * 2.2f);
                }
            }
        }
        return boost;
    }

    float computeHeightAt(float x, float z, float& outTrail) const {
        float startDrop = std::max(0.0f, 90.0f - z) * 0.10f;
        float baseMountain = 380.0f + startDrop - 0.27f * z - 0.000035f * z * z;
        float hills = fbm(x * 0.007f, z * 0.007f) * 26.0f + fbm(x * 0.025f, z * 0.025f) * 4.5f;

        float cx = trailCenterX(z);
        float distFromCenter = x - cx;
        float absDist = std::abs(distFromCenter);

        float trailHalfWidth = 5.4f;
        outTrail = 1.0f - smoothstep(trailHalfWidth * 0.65f, trailHalfWidth + 4.5f, absDist);

        float trailBase = baseMountain + fbm(cx * 0.006f, z * 0.006f) * 4.5f;

        float curv = trailCurvatureX(z);
        float outerSide = (curv > 0.0f) ? -distFromCenter : distFromCenter;
        float bermFactor = smoothstep(0.0f, trailHalfWidth, outerSide) * (1.0f - smoothstep(trailHalfWidth, trailHalfWidth + 4.0f, absDist));
        float bermHeight = bermFactor * std::min(2.6f, std::abs(curv) * 260.0f);

        float groove = -0.7f * (1.0f - smoothstep(0.0f, trailHalfWidth, absDist));
        float jumps = jumpProfile(z) * (1.0f - smoothstep(trailHalfWidth * 0.8f, trailHalfWidth + 2.5f, absDist));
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
                float x = outVertices[idx].pos.x;
                float z = outVertices[idx].pos.z;

                float colorVar = valueNoise(x * 0.05f, z * 0.05f);
                glm::vec3 dirtColor = glm::mix(glm::vec3(0.32f, 0.22f, 0.14f), glm::vec3(0.42f, 0.29f, 0.19f), colorVar);
                glm::vec3 grassColor = glm::mix(glm::vec3(0.14f, 0.27f, 0.11f), glm::vec3(0.22f, 0.34f, 0.14f), colorVar);
                glm::vec3 rockColor = glm::mix(glm::vec3(0.34f, 0.35f, 0.37f), glm::vec3(0.46f, 0.45f, 0.43f), colorVar);

                float rockBlend = smoothstep(0.18f, 0.38f, slope) * (1.0f - trail * 0.88f);
                glm::vec3 col = glm::mix(grassColor, rockColor, rockBlend);
                col = glm::mix(col, dirtColor, trail);

                if (std::abs(z - START_Z) < 1.4f && trail > 0.45f) {
                    col = glm::vec3(0.92f, 0.85f, 0.18f);
                } else if (std::abs(z - FINISH_Z) < 1.8f && trail > 0.45f) {
                    int checker = ((gx + gz) % 2 == 0) ? 1 : 0;
                    col = checker ? glm::vec3(0.94f) : glm::vec3(0.10f);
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

                outIndices.push_back(i0); outIndices.push_back(i2); outIndices.push_back(i1);
                outIndices.push_back(i1); outIndices.push_back(i2); outIndices.push_back(i3);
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

        float h00 = heights[idx00], h10 = heights[idx10];
        float h01 = heights[idx01], h11 = heights[idx11];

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

    // --- Gładkie prymitywy geometryczne (zero kanciastych klocków!) ---

    static void appendCylinder(std::vector<DownhillVertex>& verts, std::vector<uint32_t>& inds,
                               glm::vec3 p0, glm::vec3 p1, float r0, float r1, int segs,
                               glm::vec3 color, float surfaceType = 3.0f, bool capEnds = true) {
        glm::vec3 diff = p1 - p0;
        float len = glm::length(diff);
        if (len < 1e-5f) return;

        glm::vec3 axis = diff / len;
        glm::vec3 ref = (std::abs(axis.y) > 0.94f) ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
        glm::vec3 u = glm::normalize(glm::cross(axis, ref));
        glm::vec3 v = glm::cross(axis, u);

        uint32_t base = static_cast<uint32_t>(verts.size());
        float slopeTilt = (r0 - r1) / len;

        for (int i = 0; i < segs; ++i) {
            float a = (static_cast<float>(i) / segs) * 6.2831853f;
            float ca = std::cos(a);
            float sa = std::sin(a);
            glm::vec3 radial = u * ca + v * sa;
            glm::vec3 n = glm::normalize(radial + axis * slopeTilt);

            verts.push_back({ p0 + radial * r0, n, color, surfaceType });
            verts.push_back({ p1 + radial * r1, n, color, surfaceType });
        }

        for (int i = 0; i < segs; ++i) {
            int next = (i + 1) % segs;
            uint32_t i0 = base + i * 2;
            uint32_t i1 = base + i * 2 + 1;
            uint32_t i2 = base + next * 2;
            uint32_t i3 = base + next * 2 + 1;
            inds.push_back(i0); inds.push_back(i2); inds.push_back(i1);
            inds.push_back(i1); inds.push_back(i2); inds.push_back(i3);
        }

        if (capEnds) {
            uint32_t c0 = static_cast<uint32_t>(verts.size());
            verts.push_back({ p0, -axis, color, surfaceType });
            uint32_t c1 = static_cast<uint32_t>(verts.size());
            verts.push_back({ p1, axis, color, surfaceType });
            for (int i = 0; i < segs; ++i) {
                int next = (i + 1) % segs;
                inds.push_back(c0); inds.push_back(base + next * 2); inds.push_back(base + i * 2);
                inds.push_back(c1); inds.push_back(base + i * 2 + 1); inds.push_back(base + next * 2 + 1);
            }
        }
    }

    static void appendSphere(std::vector<DownhillVertex>& verts, std::vector<uint32_t>& inds,
                             glm::vec3 center, glm::vec3 radii, int rings, int segs,
                             glm::vec3 color, float surfaceType = 3.0f, float noiseAmp = 0.0f, float seed = 0.0f) {
        uint32_t base = static_cast<uint32_t>(verts.size());
        for (int r = 0; r <= rings; ++r) {
            float phi = (static_cast<float>(r) / rings) * 3.14159265f;
            float sp = std::sin(phi);
            float cp = std::cos(phi);
            for (int s = 0; s <= segs; ++s) {
                float theta = (static_cast<float>(s) / segs) * 6.2831853f;
                glm::vec3 dir(sp * std::cos(theta), cp, sp * std::sin(theta));
                float disp = 1.0f;
                if (noiseAmp > 0.0f) {
                    float n = noise3D(dir * 2.4f + glm::vec3(seed)) * 0.65f + noise3D(dir * 5.2f + glm::vec3(seed * 2.1f)) * 0.35f;
                    disp += (n - 0.5f) * 2.0f * noiseAmp;
                }
                glm::vec3 pos = center + dir * radii * disp;
                glm::vec3 norm = glm::normalize(dir / radii);
                // Delikatne cieniowanie od spodu (fake AO)
                float ao = 0.78f + 0.22f * (dir.y * 0.5f + 0.5f);
                verts.push_back({ pos, norm, color * ao, surfaceType });
            }
        }

        int stride = segs + 1;
        for (int r = 0; r < rings; ++r) {
            for (int s = 0; s < segs; ++s) {
                uint32_t i0 = base + r * stride + s;
                uint32_t i1 = i0 + 1;
                uint32_t i2 = i0 + stride;
                uint32_t i3 = i2 + 1;
                inds.push_back(i0); inds.push_back(i2); inds.push_back(i1);
                inds.push_back(i1); inds.push_back(i2); inds.push_back(i3);
            }
        }
    }

    static void appendBox(std::vector<DownhillVertex>& verts, std::vector<uint32_t>& inds,
                          glm::vec3 minP, glm::vec3 maxP, glm::vec3 color, float surfaceType = 3.0f) {
        glm::vec3 p[8] = {
            {minP.x, minP.y, minP.z}, {maxP.x, minP.y, minP.z},
            {maxP.x, maxP.y, minP.z}, {minP.x, maxP.y, minP.z},
            {minP.x, minP.y, maxP.z}, {maxP.x, minP.y, maxP.z},
            {maxP.x, maxP.y, maxP.z}, {minP.x, maxP.y, maxP.z}
        };
        auto addFace = [&](int a, int b, int c, int d, glm::vec3 n) {
            uint32_t fBase = static_cast<uint32_t>(verts.size());
            verts.push_back({p[a], n, color, surfaceType});
            verts.push_back({p[b], n, color, surfaceType});
            verts.push_back({p[c], n, color, surfaceType});
            verts.push_back({p[d], n, color, surfaceType});
            inds.push_back(fBase + 0); inds.push_back(fBase + 1); inds.push_back(fBase + 2);
            inds.push_back(fBase + 0); inds.push_back(fBase + 2); inds.push_back(fBase + 3);
        };
        addFace(0, 1, 2, 3, {0, 0, -1});
        addFace(5, 4, 7, 6, {0, 0,  1});
        addFace(4, 0, 3, 7, {-1, 0, 0});
        addFace(1, 5, 6, 2, { 1, 0, 0});
        addFace(3, 2, 6, 7, {0,  1, 0});
        addFace(4, 5, 1, 0, {0, -1, 0});
    }

    // --- Meshe pod GPU Instancing ---

    static void buildTreeMesh(std::vector<DownhillVertex>& verts, std::vector<uint32_t>& inds) {
        // Gładki okrągły pień
        appendCylinder(verts, inds, {0.0f, -0.3f, 0.0f}, {0.0f, 8.8f, 0.0f}, 0.34f, 0.08f, 10, {0.26f, 0.16f, 0.10f}, 3.0f, false);

        // 6 gęstych, naturalnie pochylonych warstw gałęzi świerka
        struct Tier { float y; float h; float r; glm::vec3 col; };
        const Tier tiers[] = {
            { 1.8f, 2.8f, 2.55f, {0.08f, 0.21f, 0.09f} },
            { 3.3f, 2.6f, 2.25f, {0.09f, 0.24f, 0.10f} },
            { 4.7f, 2.4f, 1.90f, {0.10f, 0.27f, 0.11f} },
            { 6.0f, 2.2f, 1.50f, {0.11f, 0.30f, 0.12f} },
            { 7.2f, 1.9f, 1.10f, {0.12f, 0.33f, 0.13f} },
            { 8.2f, 1.7f, 0.68f, {0.14f, 0.36f, 0.14f} }
        };

        for (int t = 0; t < 6; ++t) {
            const int segs = 12;
            uint32_t tipIdx = static_cast<uint32_t>(verts.size());
            verts.push_back({{0.0f, tiers[t].y + tiers[t].h, 0.0f}, {0.0f, 1.0f, 0.0f}, tiers[t].col * 1.15f, 3.0f});

            uint32_t ringBase = static_cast<uint32_t>(verts.size());
            for (int i = 0; i < segs; ++i) {
                float a = (static_cast<float>(i) / segs) * 6.2831853f + t * 0.4f;
                // Co druga gałąź delikatnie dłuższa i opuszczona w dół dla naturalnego wyglądu
                float branchVar = (i % 2 == 0) ? 1.08f : 0.84f;
                float dropY = (i % 2 == 0) ? -0.22f : 0.06f;
                float r = tiers[t].r * branchVar;
                glm::vec3 pos(std::cos(a) * r, tiers[t].y + dropY, std::sin(a) * r);
                glm::vec3 n = glm::normalize(glm::vec3(std::cos(a), 0.45f, std::sin(a)));
                verts.push_back({pos, n, tiers[t].col * (0.88f + 0.18f * (i % 2)), 3.0f});
            }
            for (int i = 0; i < segs; ++i) {
                uint32_t next = (i + 1) % segs;
                inds.push_back(tipIdx);
                inds.push_back(ringBase + i);
                inds.push_back(ringBase + next);
            }
        }
    }

    static void buildRockMesh(std::vector<DownhillVertex>& verts, std::vector<uint32_t>& inds) {
        // Realistyczny granitowy głaz z deformowanej sfery + przeliczone normalne
        uint32_t startV = static_cast<uint32_t>(verts.size());
        uint32_t startI = static_cast<uint32_t>(inds.size());
        appendSphere(verts, inds, {0.0f, 0.35f, 0.0f}, {1.05f, 0.68f, 0.90f}, 8, 12, {0.52f, 0.51f, 0.49f}, 2.0f, 0.32f, 3.7f);

        // Przeliczamy normalne z powstałych trójkątów dla wyraźnych krawędzi skały
        std::vector<glm::vec3> accNorm(verts.size() - startV, glm::vec3(0.0f));
        for (size_t i = startI; i < inds.size(); i += 3) {
            uint32_t i0 = inds[i], i1 = inds[i + 1], i2 = inds[i + 2];
            glm::vec3 e1 = verts[i1].pos - verts[i0].pos;
            glm::vec3 e2 = verts[i2].pos - verts[i0].pos;
            glm::vec3 fn = glm::cross(e1, e2);
            accNorm[i0 - startV] += fn;
            accNorm[i1 - startV] += fn;
            accNorm[i2 - startV] += fn;
        }
        for (size_t i = 0; i < accNorm.size(); ++i) {
            if (glm::length(accNorm[i]) > 1e-5f) {
                verts[startV + i].normal = glm::normalize(accNorm[i]);
            }
        }
    }

    static void buildBushMesh(std::vector<DownhillVertex>& verts, std::vector<uint32_t>& inds) {
        // Organiczny krzak z miękkich kęp listowia (elipsoidy z szumem)
        appendSphere(verts, inds, { 0.00f, 0.42f,  0.00f}, {0.78f, 0.58f, 0.72f}, 6, 9, {0.16f, 0.34f, 0.12f}, 3.0f, 0.25f, 1.1f);
        appendSphere(verts, inds, { 0.44f, 0.28f,  0.22f}, {0.55f, 0.42f, 0.52f}, 5, 8, {0.19f, 0.39f, 0.14f}, 3.0f, 0.25f, 2.3f);
        appendSphere(verts, inds, {-0.42f, 0.30f,  0.25f}, {0.52f, 0.40f, 0.50f}, 5, 8, {0.14f, 0.30f, 0.10f}, 3.0f, 0.25f, 4.1f);
        appendSphere(verts, inds, { 0.22f, 0.32f, -0.40f}, {0.54f, 0.44f, 0.50f}, 5, 8, {0.17f, 0.36f, 0.13f}, 3.0f, 0.25f, 5.9f);
        appendSphere(verts, inds, {-0.28f, 0.26f, -0.35f}, {0.48f, 0.38f, 0.46f}, 5, 8, {0.21f, 0.42f, 0.15f}, 3.0f, 0.25f, 7.2f);
    }

    static void buildSpectatorMesh(std::vector<DownhillVertex>& verts, std::vector<uint32_t>& inds) {
        // Gładka sylwetka kibica z cylindrów i sfer (zero pudełek!)
        // Nogi
        appendCylinder(verts, inds, {-0.10f, 0.00f, 0.0f}, {-0.09f, 0.80f, 0.0f}, 0.075f, 0.085f, 8, {0.15f, 0.17f, 0.23f}, 4.0f);
        appendCylinder(verts, inds, { 0.10f, 0.00f, 0.0f}, { 0.09f, 0.80f, 0.0f}, 0.075f, 0.085f, 8, {0.15f, 0.17f, 0.23f}, 4.0f);
        // Tułów (czysty biały -> kolor kurtki z instancji)
        appendCylinder(verts, inds, {0.0f, 0.76f, 0.0f}, {0.0f, 1.42f, 0.0f}, 0.19f, 0.22f, 10, {1.0f, 1.0f, 1.0f}, 4.0f);
        // Ramiona uniesione wiwatujące
        appendCylinder(verts, inds, {-0.20f, 1.35f, 0.0f}, {-0.34f, 1.80f, 0.06f}, 0.06f, 0.048f, 7, {1.0f, 1.0f, 1.0f}, 4.0f);
        appendCylinder(verts, inds, { 0.20f, 1.35f, 0.0f}, { 0.34f, 1.80f, 0.06f}, 0.06f, 0.048f, 7, {1.0f, 1.0f, 1.0f}, 4.0f);
        // Dłonie
        appendSphere(verts, inds, {-0.34f, 1.83f, 0.06f}, {0.055f, 0.055f, 0.055f}, 5, 7, {0.86f, 0.70f, 0.58f}, 4.0f);
        appendSphere(verts, inds, { 0.34f, 1.83f, 0.06f}, {0.055f, 0.055f, 0.055f}, 5, 7, {0.86f, 0.70f, 0.58f}, 4.0f);
        // Głowa + czapka
        appendSphere(verts, inds, {0.0f, 1.58f, 0.0f}, {0.125f, 0.145f, 0.13f}, 7, 10, {0.86f, 0.70f, 0.58f}, 4.0f);
        appendSphere(verts, inds, {0.0f, 1.66f, 0.0f}, {0.132f, 0.09f, 0.14f}, 6, 10, {1.0f, 1.0f, 1.0f}, 4.0f);
    }

    // Bramki oraz słupki z taśmą wyznaczającą trasę
    void buildGatesAndTape(std::vector<DownhillVertex>& outVertices, std::vector<uint32_t>& outIndices) {
        const float gateZs[] = { START_Z, 420.0f, 820.0f, FINISH_Z };
        const glm::vec3 gateColors[] = {
            {0.12f, 0.78f, 0.22f},
            {0.95f, 0.60f, 0.10f},
            {0.95f, 0.60f, 0.10f},
            {0.88f, 0.16f, 0.16f}
        };

        for (int g = 0; g < 4; ++g) {
            float gz = gateZs[g];
            float cx = trailCenterX(gz);
            float dx = trailDerivativeX(gz);
            glm::vec3 fwd = glm::normalize(glm::vec3(dx, 0.0f, 1.0f));
            glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0.0f, 1.0f, 0.0f)));

            glm::vec3 leftPos = glm::vec3(cx, 0.0f, gz) - right * 5.6f;
            glm::vec3 rightPos = glm::vec3(cx, 0.0f, gz) + right * 5.6f;
            leftPos.y = sample(leftPos.x, leftPos.z).height;
            rightPos.y = sample(rightPos.x, rightPos.z).height;

            float topY = std::max(leftPos.y, rightPos.y) + 5.2f;

            // Okrągłe aluminiowe słupy + baner
            appendCylinder(outVertices, outIndices, leftPos - glm::vec3(0, 0.4f, 0), {leftPos.x, topY, leftPos.z}, 0.18f, 0.16f, 10, {0.82f, 0.84f, 0.86f}, 5.0f);
            appendCylinder(outVertices, outIndices, rightPos - glm::vec3(0, 0.4f, 0), {rightPos.x, topY, rightPos.z}, 0.18f, 0.16f, 10, {0.82f, 0.84f, 0.86f}, 5.0f);
            appendCylinder(outVertices, outIndices, {leftPos.x, topY - 0.15f, leftPos.z}, {rightPos.x, topY - 0.15f, rightPos.z}, 0.14f, 0.14f, 8, {0.82f, 0.84f, 0.86f}, 5.0f);
            appendCylinder(outVertices, outIndices, {leftPos.x, topY - 0.85f, leftPos.z}, {rightPos.x, topY - 0.85f, rightPos.z}, 0.36f, 0.36f, 8, gateColors[g], 3.0f);
        }

        // Słupki i pomarańczowo-białe taśmy wyznaczające krawędź trasy co 14 m
        glm::vec3 prevLeft(0.0f), prevRight(0.0f);
        bool hasPrev = false;
        for (float z = 30.0f; z <= FINISH_Z + 10.0f; z += 14.0f) {
            float cx = trailCenterX(z);
            float dx = trailDerivativeX(z);
            glm::vec3 fwd = glm::normalize(glm::vec3(dx, 0.0f, 1.0f));
            glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0.0f, 1.0f, 0.0f)));

            glm::vec3 lp = glm::vec3(cx, 0.0f, z) - right * 5.6f;
            glm::vec3 rp = glm::vec3(cx, 0.0f, z) + right * 5.6f;
            lp.y = sample(lp.x, lp.z).height;
            rp.y = sample(rp.x, rp.z).height;

            appendCylinder(outVertices, outIndices, lp - glm::vec3(0, 0.1f, 0), lp + glm::vec3(0, 1.05f, 0), 0.045f, 0.04f, 6, {0.95f, 0.40f, 0.08f}, 3.0f);
            appendCylinder(outVertices, outIndices, rp - glm::vec3(0, 0.1f, 0), rp + glm::vec3(0, 1.05f, 0), 0.045f, 0.04f, 6, {0.95f, 0.40f, 0.08f}, 3.0f);

            if (hasPrev) {
                glm::vec3 tapeCol = (static_cast<int>(z / 14.0f) % 2 == 0) ? glm::vec3(0.95f, 0.22f, 0.12f) : glm::vec3(0.92f, 0.92f, 0.94f);
                appendCylinder(outVertices, outIndices, prevLeft + glm::vec3(0, 0.92f, 0), lp + glm::vec3(0, 0.92f, 0), 0.03f, 0.03f, 4, tapeCol, 3.0f, false);
                appendCylinder(outVertices, outIndices, prevRight + glm::vec3(0, 0.92f, 0), rp + glm::vec3(0, 0.92f, 0), 0.03f, 0.03f, 4, tapeCol, 3.0f, false);
            }
            prevLeft = lp;
            prevRight = rp;
            hasPrev = true;
        }
    }

    void generateInstances(std::vector<InstanceData>& outTrees,
                           std::vector<InstanceData>& outRocks,
                           std::vector<InstanceData>& outBushes,
                           std::vector<InstanceData>& outSpectators) {
        trees.clear();
        outTrees.clear();
        outRocks.clear();
        outBushes.clear();
        outSpectators.clear();

        // 1. Drzewa (~720 instancji)
        for (int i = 0; i < 720; ++i) {
            float rz = 22.0f + hash2D(i, 11) * (FINISH_Z + 70.0f);
            float side = (hash2D(i, 23) > 0.5f) ? 1.0f : -1.0f;
            float offset = 9.2f + std::pow(hash2D(i, 37), 1.35f) * 145.0f;
            float rx = trailCenterX(rz) + side * offset;
            if (rx < ORIGIN_X + 10.0f || rx > -ORIGIN_X - 10.0f) continue;

            SampleResult s = sample(rx, rz);
            if (s.trailFactor > 0.25f || s.normal.y < 0.72f) continue;

            float scale = 0.85f + hash2D(i, 51) * 0.95f;
            float yaw = hash2D(i, 61) * 6.2831853f;
            float tint = 0.82f + hash2D(i, 73) * 0.34f;
            outTrees.push_back({ {rx, s.height - 0.15f, rz, scale}, {yaw, tint * 0.95f, tint, tint * 0.92f} });
            trees.push_back({ rx, rz, 0.55f * scale });
        }

        // 2. Kamienie i głazy (~800 instancji)
        for (int i = 0; i < 800; ++i) {
            float rz = 20.0f + hash2D(i, 101) * (FINISH_Z + 60.0f);
            float side = (hash2D(i, 103) > 0.5f) ? 1.0f : -1.0f;
            bool nearTrail = (i % 3 != 0);
            float offset = nearTrail
                ? (5.2f + hash2D(i, 107) * 6.5f)
                : (11.5f + std::pow(hash2D(i, 109), 1.4f) * 110.0f);
            float rx = trailCenterX(rz) + side * offset;
            if (rx < ORIGIN_X + 8.0f || rx > -ORIGIN_X - 8.0f) continue;

            SampleResult s = sample(rx, rz);
            if (s.trailFactor > 0.45f) continue;

            float scale = nearTrail
                ? (0.45f + hash2D(i, 113) * 1.05f)
                : (0.90f + hash2D(i, 113) * 2.10f);
            float yaw = hash2D(i, 127) * 6.2831853f;
            float shade = 0.72f + hash2D(i, 131) * 0.38f;
            outRocks.push_back({ {rx, s.height - 0.18f * scale, rz, scale}, {yaw, shade, shade * 0.98f, shade * 0.94f} });

            if (scale > 0.85f && nearTrail) {
                trees.push_back({ rx, rz, 0.75f * scale });
            }
        }

        // 3. Krzaki (~950 instancji)
        for (int i = 0; i < 950; ++i) {
            float rz = 18.0f + hash2D(i, 211) * (FINISH_Z + 70.0f);
            float side = (hash2D(i, 223) > 0.5f) ? 1.0f : -1.0f;
            float offset = 6.0f + std::pow(hash2D(i, 227), 1.6f) * 95.0f;
            float rx = trailCenterX(rz) + side * offset;
            if (rx < ORIGIN_X + 8.0f || rx > -ORIGIN_X - 8.0f) continue;

            SampleResult s = sample(rx, rz);
            if (s.trailFactor > 0.30f || s.normal.y < 0.65f) continue;

            float scale = 0.75f + hash2D(i, 233) * 1.35f;
            float yaw = hash2D(i, 239) * 6.2831853f;
            float gTint = 0.82f + hash2D(i, 241) * 0.36f;
            outBushes.push_back({ {rx, s.height - 0.12f, rz, scale}, {yaw, gTint * 0.94f, gTint, gTint * 0.85f} });
        }

        // 4. Widownia (start, hopki, bramki, meta)
        static constexpr float crowdZones[] = {
            START_Z, 170.0f, 320.0f, 420.0f, 470.0f, 640.0f, 820.0f, 970.0f, 1110.0f, FINISH_Z
        };
        static const glm::vec3 jacketPalette[] = {
            {0.88f, 0.16f, 0.16f}, {0.14f, 0.48f, 0.90f}, {0.92f, 0.76f, 0.12f},
            {0.92f, 0.42f, 0.10f}, {0.18f, 0.76f, 0.42f}, {0.82f, 0.22f, 0.76f},
            {0.90f, 0.90f, 0.92f}
        };

        int specIdx = 0;
        for (size_t zIdx = 0; zIdx < sizeof(crowdZones) / sizeof(crowdZones[0]); ++zIdx) {
            float centerZ = crowdZones[zIdx];
            bool isFinish = (centerZ >= FINISH_Z - 1.0f);
            int count = isFinish ? 140 : 34;
            float zSpread = isFinish ? 28.0f : 18.0f;

            for (int k = 0; k < count; ++k) {
                float dz = (hash2D(specIdx, 307) - 0.5f) * 2.0f * zSpread;
                float rz = centerZ + dz;
                float side = (hash2D(specIdx, 311) > 0.5f) ? 1.0f : -1.0f;
                float distFromTrail = 6.4f + hash2D(specIdx, 313) * (isFinish ? 7.5f : 3.8f);
                float rx = trailCenterX(rz) + side * distFromTrail;

                SampleResult s = sample(rx, rz);
                float lookToTrail = std::atan2(trailCenterX(rz) - rx, 0.0f) + (hash2D(specIdx, 317) - 0.5f) * 0.5f;
                float scale = 0.92f + hash2D(specIdx, 331) * 0.20f;
                glm::vec3 jCol = jacketPalette[specIdx % 7];

                outSpectators.push_back({ {rx, s.height - 0.05f, rz, scale}, {lookToTrail, jCol.r, jCol.g, jCol.b} });
                ++specIdx;
            }
        }
    }
};
