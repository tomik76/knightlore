#pragma once

#include "Terrain.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

struct BikeParams {
    float gravity = 12.0f;
    float pedalForce = 8.0f;
    float brakeForce = 20.0f;
    float suspStiffness = 62.0f;
    float suspDamping = 10.5f;
    float maxTravel = 0.24f;
    float lateralGrip = 11.5f;
    float steerSpeed = 2.0f;
    float bunnyHopVel = 5.2f;
};

struct BikeState {
    glm::vec3 pos{ 0.0f, 0.0f, 0.0f };
    glm::vec3 vel{ 0.0f, 0.0f, 0.0f };

    float yaw = 0.0f;       // 0 = +Z
    float pitch = 0.0f;     // >0 = przód w dół
    float roll = 0.0f;      // przechył w zakręcie
    float steer = 0.0f;

    float frontTravel = 0.0f;
    float rearTravel = 0.0f;
    bool frontGrounded = false;
    bool rearGrounded = false;

    float runTime = 0.0f;
    float bestTime = 0.0f;
    float airTime = 0.0f;
    float lastJumpAirTime = 0.0f;
    bool runActive = false;
    bool finished = false;
    bool onTrail = true;

    float speedKmh() const {
        return glm::length(vel) * 3.6f;
    }

    void reset(const Terrain& terrain) {
        float startZ = Terrain::START_Z - 12.0f;
        float startX = Terrain::trailCenterX(startZ);
        float dx = Terrain::trailDerivativeX(startZ);
        yaw = std::atan2(dx, 1.0f);

        auto s = terrain.sample(startX, startZ);
        pos = glm::vec3(startX, s.height + 0.72f, startZ);
        vel = glm::vec3(0.0f, 0.0f, 0.0f);
        pitch = 0.20f;
        roll = 0.0f;
        steer = 0.0f;
        frontTravel = 0.0f;
        rearTravel = 0.0f;
        frontGrounded = true;
        rearGrounded = true;
        runTime = 0.0f;
        airTime = 0.0f;
        lastJumpAirTime = 0.0f;
        runActive = false;
        finished = false;
        onTrail = true;
    }

    void step(float dt, const Terrain& terrain, const BikeParams& params,
              bool accel, bool brake, bool left, bool right, bool jumpPressed) {
        dt = std::clamp(dt, 0.0f, 0.04f);
        if (dt <= 0.0001f) return;

        // Timery przejazdu
        if (!runActive && !finished && pos.z > Terrain::START_Z) {
            runActive = true;
        }
        if (runActive && !finished) {
            runTime += dt;
            if (pos.z >= Terrain::FINISH_Z) {
                finished = true;
                runActive = false;
                if (bestTime <= 0.0f || runTime < bestTime) {
                    bestTime = runTime;
                }
            }
        }

        const int substeps = std::max(1, static_cast<int>(std::ceil(dt / (1.0f / 120.0f))));
        float subDt = dt / static_cast<float>(substeps);

        for (int s = 0; s < substeps; ++s) {
            bool doJump = (s == 0) && jumpPressed;
            stepSub(subDt, terrain, params, accel, brake, left, right, doJump);
        }

        if (!frontGrounded && !rearGrounded) {
            airTime += dt;
            lastJumpAirTime = airTime;
        } else {
            airTime = 0.0f;
        }
    }

    glm::mat4 getModelMatrix() const {
        glm::mat4 m(1.0f);
        m = glm::translate(m, pos);
        m = glm::rotate(m, yaw, glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::rotate(m, pitch, glm::vec3(1.0f, 0.0f, 0.0f));
        m = glm::rotate(m, roll, glm::vec3(0.0f, 0.0f, 1.0f));
        return m;
    }

    static void appendWheel(std::vector<DownhillVertex>& verts, std::vector<uint32_t>& inds,
                            float zOffset, float tireR, float tubeR, glm::vec3 tireCol, glm::vec3 rimCol) {
        const int rSegs = 24;
        const int tSegs = 10;
        glm::vec3 center(0.0f, -0.35f, zOffset);

        // Opona (torus)
        uint32_t base = static_cast<uint32_t>(verts.size());
        for (int i = 0; i <= rSegs; ++i) {
            float theta = (static_cast<float>(i) / rSegs) * 6.2831853f;
            float ct = std::cos(theta), st = std::sin(theta);
            glm::vec3 ringCenter = center + glm::vec3(0.0f, ct * tireR, st * tireR);

            for (int j = 0; j <= tSegs; ++j) {
                float phi = (static_cast<float>(j) / tSegs) * 6.2831853f;
                float cp = std::cos(phi), sp = std::sin(phi);
                glm::vec3 n(sp, cp * ct, cp * st);
                glm::vec3 pos = ringCenter + n * tubeR;
                verts.push_back({ pos, glm::normalize(n), tireCol, 3.0f });
            }
        }
        int stride = tSegs + 1;
        for (int i = 0; i < rSegs; ++i) {
            for (int j = 0; j < tSegs; ++j) {
                uint32_t a = base + i * stride + j;
                uint32_t b = a + 1;
                uint32_t c = a + stride;
                uint32_t d = c + 1;
                inds.push_back(a); inds.push_back(c); inds.push_back(b);
                inds.push_back(b); inds.push_back(c); inds.push_back(d);
            }
        }

        // Szprychy i tarcza hamulcowa
        for (int i = 0; i < 12; ++i) {
            float a = (static_cast<float>(i) / 12.0f) * 6.2831853f;
            glm::vec3 rimPt = center + glm::vec3(0.0f, std::cos(a) * (tireR - 0.03f), std::sin(a) * (tireR - 0.03f));
            Terrain::appendCylinder(verts, inds, center, rimPt, 0.006f, 0.006f, 4, rimCol, 5.0f, false);
        }
        // Piasta + tarcza hamulcowa
        Terrain::appendCylinder(verts, inds, center + glm::vec3(-0.07f, 0, 0), center + glm::vec3(0.07f, 0, 0), 0.028f, 0.028f, 10, rimCol, 5.0f);
        Terrain::appendCylinder(verts, inds, center + glm::vec3(-0.055f, 0, 0), center + glm::vec3(-0.048f, 0, 0), 0.11f, 0.11f, 16, {0.72f, 0.74f, 0.78f}, 5.0f);
    }

    static void buildBikeMesh(std::vector<DownhillVertex>& outVertices, std::vector<uint32_t>& outIndices) {
        glm::vec3 frameCol(0.92f, 0.30f, 0.05f);
        glm::vec3 darkMetal(0.16f, 0.17f, 0.19f);
        glm::vec3 stanchionCol(0.86f, 0.72f, 0.32f); // złote lagi amortyzatora (Kashima!)

        appendWheel(outVertices, outIndices, -0.62f, 0.31f, 0.045f, {0.10f, 0.10f, 0.11f}, {0.72f, 0.74f, 0.78f});
        appendWheel(outVertices, outIndices,  0.62f, 0.32f, 0.045f, {0.10f, 0.10f, 0.11f}, {0.72f, 0.74f, 0.78f});

        // Trójkąt przedni i tylny wahacz (gładkie rury!)
        glm::vec3 bb(0.0f, -0.32f, -0.04f);
        glm::vec3 headBottom(0.0f, 0.18f, 0.38f);
        glm::vec3 headTop(0.0f, 0.34f, 0.32f);
        glm::vec3 seatTop(0.0f, 0.12f, -0.22f);
        glm::vec3 rearAxleL(-0.06f, -0.35f, -0.62f);
        glm::vec3 rearAxleR( 0.06f, -0.35f, -0.62f);

        Terrain::appendCylinder(outVertices, outIndices, bb, headBottom, 0.032f, 0.036f, 10, frameCol, 5.0f);
        Terrain::appendCylinder(outVertices, outIndices, seatTop, headTop, 0.026f, 0.030f, 10, frameCol, 5.0f);
        Terrain::appendCylinder(outVertices, outIndices, bb, seatTop, 0.028f, 0.026f, 10, frameCol, 5.0f);
        Terrain::appendCylinder(outVertices, outIndices, headBottom, headTop, 0.032f, 0.032f, 10, frameCol, 5.0f);

        // Tylny wahacz
        Terrain::appendCylinder(outVertices, outIndices, bb + glm::vec3(-0.04f, 0, 0), rearAxleL, 0.020f, 0.015f, 8, darkMetal, 5.0f);
        Terrain::appendCylinder(outVertices, outIndices, bb + glm::vec3( 0.04f, 0, 0), rearAxleR, 0.020f, 0.015f, 8, darkMetal, 5.0f);
        Terrain::appendCylinder(outVertices, outIndices, seatTop + glm::vec3(-0.03f, -0.05f, 0), rearAxleL, 0.016f, 0.014f, 8, frameCol, 5.0f);
        Terrain::appendCylinder(outVertices, outIndices, seatTop + glm::vec3( 0.03f, -0.05f, 0), rearAxleR, 0.016f, 0.014f, 8, frameCol, 5.0f);

        // Sztyca i wyprofilowane siodełko
        Terrain::appendCylinder(outVertices, outIndices, seatTop, {0.0f, 0.25f, -0.27f}, 0.018f, 0.018f, 8, darkMetal, 5.0f);
        Terrain::appendSphere(outVertices, outIndices, {0.0f, 0.27f, -0.28f}, {0.075f, 0.032f, 0.14f}, 6, 10, {0.14f, 0.14f, 0.15f}, 3.0f);

        // Widelec dwupółkowy (dolne golenie + złote lagi + korona)
        for (float sx : {-0.068f, 0.068f}) {
            glm::vec3 axle(sx, -0.35f, 0.62f);
            glm::vec3 mid(sx, 0.02f, 0.45f);
            glm::vec3 top(sx, 0.36f, 0.31f);
            Terrain::appendCylinder(outVertices, outIndices, axle, mid, 0.024f, 0.025f, 10, darkMetal, 5.0f);
            Terrain::appendCylinder(outVertices, outIndices, mid, top, 0.019f, 0.019f, 10, stanchionCol, 5.0f);
        }
        Terrain::appendCylinder(outVertices, outIndices, {-0.08f, 0.33f, 0.32f}, {0.08f, 0.33f, 0.32f}, 0.024f, 0.024f, 8, darkMetal, 5.0f);

        // Mostek + gięta kierownica 780mm + gripy
        Terrain::appendCylinder(outVertices, outIndices, headTop, {0.0f, 0.42f, 0.35f}, 0.022f, 0.022f, 8, darkMetal, 5.0f);
        Terrain::appendCylinder(outVertices, outIndices, {-0.38f, 0.43f, 0.31f}, {0.0f, 0.42f, 0.35f}, 0.016f, 0.018f, 8, darkMetal, 5.0f);
        Terrain::appendCylinder(outVertices, outIndices, { 0.38f, 0.43f, 0.31f}, {0.0f, 0.42f, 0.35f}, 0.016f, 0.018f, 8, darkMetal, 5.0f);
        Terrain::appendCylinder(outVertices, outIndices, {-0.40f, 0.43f, 0.305f}, {-0.28f, 0.428f, 0.322f}, 0.020f, 0.020f, 8, {0.92f, 0.25f, 0.05f}, 3.0f);
        Terrain::appendCylinder(outVertices, outIndices, { 0.40f, 0.43f, 0.305f}, { 0.28f, 0.428f, 0.322f}, 0.020f, 0.020f, 8, {0.92f, 0.25f, 0.05f}, 3.0f);
    }

    static void buildRiderMesh(std::vector<DownhillVertex>& outVertices, std::vector<uint32_t>& outIndices) {
        glm::vec3 jerseyCol(0.14f, 0.50f, 0.88f);
        glm::vec3 pantsCol(0.15f, 0.16f, 0.19f);
        glm::vec3 helmetCol(0.90f, 0.20f, 0.10f);

        // Nogi na pedałach w pozycji zjazdowej
        Terrain::appendCylinder(outVertices, outIndices, {-0.11f, -0.30f, -0.05f}, {-0.13f, -0.02f, 0.02f}, 0.06f, 0.075f, 8, pantsCol, 3.0f);
        Terrain::appendCylinder(outVertices, outIndices, {-0.13f, -0.02f,  0.02f}, {-0.11f,  0.34f, -0.24f}, 0.075f, 0.09f, 8, pantsCol, 3.0f);
        Terrain::appendCylinder(outVertices, outIndices, { 0.11f, -0.30f, -0.05f}, { 0.13f, -0.02f, 0.02f}, 0.06f, 0.075f, 8, pantsCol, 3.0f);
        Terrain::appendCylinder(outVertices, outIndices, { 0.13f, -0.02f,  0.02f}, { 0.11f,  0.34f, -0.24f}, 0.075f, 0.09f, 8, pantsCol, 3.0f);

        // Pochylony tułów kolarza + plecak/żółw
        Terrain::appendCylinder(outVertices, outIndices, {0.0f, 0.34f, -0.24f}, {0.0f, 0.78f, 0.05f}, 0.16f, 0.19f, 10, jerseyCol, 3.0f);
        Terrain::appendSphere(outVertices, outIndices, {0.0f, 0.62f, -0.14f}, {0.14f, 0.20f, 0.09f}, 6, 8, {0.12f, 0.12f, 0.13f}, 3.0f);

        // Ramiona na kierownicy
        Terrain::appendCylinder(outVertices, outIndices, {-0.19f, 0.74f, 0.04f}, {-0.27f, 0.56f, 0.19f}, 0.055f, 0.048f, 8, jerseyCol, 3.0f);
        Terrain::appendCylinder(outVertices, outIndices, {-0.27f, 0.56f, 0.19f}, {-0.34f, 0.44f, 0.31f}, 0.048f, 0.040f, 8, {0.18f, 0.18f, 0.20f}, 3.0f);
        Terrain::appendCylinder(outVertices, outIndices, { 0.19f, 0.74f, 0.04f}, { 0.27f, 0.56f, 0.19f}, 0.055f, 0.048f, 8, jerseyCol, 3.0f);
        Terrain::appendCylinder(outVertices, outIndices, { 0.27f, 0.56f, 0.19f}, { 0.34f, 0.44f, 0.31f}, 0.048f, 0.040f, 8, {0.18f, 0.18f, 0.20f}, 3.0f);

        // Kask full-face + gogle
        Terrain::appendSphere(outVertices, outIndices, {0.0f, 0.94f, 0.12f}, {0.135f, 0.145f, 0.155f}, 8, 12, helmetCol, 5.0f);
        Terrain::appendSphere(outVertices, outIndices, {0.0f, 0.94f, 0.21f}, {0.105f, 0.055f, 0.08f}, 5, 8, {0.10f, 0.11f, 0.14f}, 5.0f);
        // Daszek kasku
        Terrain::appendCylinder(outVertices, outIndices, {0.0f, 1.03f, 0.16f}, {0.0f, 1.01f, 0.30f}, 0.11f, 0.08f, 8, {0.15f, 0.15f, 0.16f}, 5.0f);
    }

private:
    void stepSub(float dt, const Terrain& terrain, const BikeParams& params,
                 bool accel, bool brake, bool left, bool right, bool jumpPressed) {
        const float rideHeight = 0.70f;
        const float wheelBaseHalf = 0.62f;

        glm::vec3 fwdXZ(std::sin(yaw), 0.0f, std::cos(yaw));
        glm::vec3 rightXZ = glm::normalize(glm::cross(fwdXZ, glm::vec3(0.0f, 1.0f, 0.0f))); // dla yaw=0: (-1,0,0)

        // Wejście skrętu
        float targetSteer = 0.0f;
        if (left) targetSteer += 1.0f;
        if (right) targetSteer -= 1.0f;
        steer += (targetSteer - steer) * std::min(1.0f, dt * 10.0f);

        // Próbkowanie podłoża pod przednim i tylnym kołem
        glm::vec3 frontPos = pos + fwdXZ * wheelBaseHalf;
        glm::vec3 rearPos  = pos - fwdXZ * wheelBaseHalf;

        auto frontS = terrain.sample(frontPos.x, frontPos.z);
        auto rearS  = terrain.sample(rearPos.x, rearPos.z);
        auto midS   = terrain.sample(pos.x, pos.z);
        onTrail = midS.trailFactor > 0.35f;

        float targetGroundY = 0.5f * (frontS.height + rearS.height);
        float frontClearance = (pos.y - rideHeight) - frontS.height;
        float rearClearance  = (pos.y - rideHeight) - rearS.height;

        frontGrounded = frontClearance <= 0.06f;
        rearGrounded  = rearClearance <= 0.06f;
        bool grounded = frontGrounded || rearGrounded;

        frontTravel = frontGrounded ? std::clamp(-frontClearance, 0.0f, params.maxTravel) : 0.0f;
        rearTravel  = rearGrounded  ? std::clamp(-rearClearance,  0.0f, params.maxTravel) : 0.0f;

        // Grawitacja
        vel.y -= params.gravity * dt;

        if (grounded) {
            // Normalna średnia stoku pod rowerem
            glm::vec3 groundNormal = glm::normalize(frontS.normal + rearS.normal);

            // Zawieszenie pionowe (sprężyna + tłumienie)
            float avgComp = std::max(0.0f, (targetGroundY + rideHeight) - pos.y);
            if (avgComp > 0.0f) {
                float suspForce = avgComp * params.suspStiffness - vel.y * params.suspDamping;
                vel.y += std::max(0.0f, suspForce) * dt;
            }
            // Twardy ogranicznik dobicia amortyzatora
            float minAllowedY = targetGroundY + rideHeight - params.maxTravel;
            if (pos.y < minAllowedY) {
                pos.y = minAllowedY;
                if (vel.y < 0.0f) vel.y = 0.0f;
            }

            // Kierunek stoku wzdłuż przodu roweru
            float slopePitch = std::atan2(rearS.height - frontS.height, wheelBaseHalf * 2.0f);
            pitch += (slopePitch - pitch) * std::min(1.0f, dt * 16.0f);

            // Siła zjazdu z grawitacji po stoku
            glm::vec3 tangentFwd = glm::normalize(fwdXZ - groundNormal * glm::dot(fwdXZ, groundNormal));
            float gravityAlongSlope = glm::dot(glm::vec3(0.0f, -params.gravity, 0.0f), tangentFwd);
            vel += tangentFwd * gravityAlongSlope * dt;

            // Pedałowanie i hamowanie
            float fwdSpeed = glm::dot(vel, fwdXZ);
            if (accel) {
                float pedalingFalloff = std::max(0.15f, 1.0f - fwdSpeed / 30.0f);
                vel += tangentFwd * (params.pedalForce * pedalingFalloff) * dt;
            }
            if (brake) {
                float brakeDir = (fwdSpeed > 0.2f) ? -1.0f : (fwdSpeed < -0.2f ? 1.0f : 0.0f);
                vel += fwdXZ * (brakeDir * params.brakeForce) * dt;
            }

            // Opory toczenia zależne od nawierzchni (ubita ścieżka vs trawa/krzaki)
            float rollingDrag = onTrail ? 0.045f : 0.35f;
            vel.x -= vel.x * rollingDrag * dt;
            vel.z -= vel.z * rollingDrag * dt;

            // Skręcanie i przyczepność boczna opon
            float horizSpeed = glm::length(glm::vec2(vel.x, vel.z));
            float steerFactor = std::clamp(horizSpeed / 6.0f, 0.2f, 1.3f);
            float yawRate = steer * params.steerSpeed * steerFactor;
            yaw += yawRate * dt;

            // Przeliczenie po obrocie
            fwdXZ = glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw));
            rightXZ = glm::normalize(glm::cross(fwdXZ, glm::vec3(0.0f, 1.0f, 0.0f)));

            float latVel = glm::dot(vel, rightXZ);
            float effectiveGrip = params.lateralGrip * (brake ? 0.55f : 1.0f) * (onTrail ? 1.0f : 0.65f);
            vel -= rightXZ * latVel * std::min(1.0f, effectiveGrip * dt);

            // Przechył roweru (lean angle)
            float targetRoll = std::clamp(-yawRate * horizSpeed * 0.025f, -0.58f, 0.58f);
            roll += (targetRoll - roll) * std::min(1.0f, dt * 8.0f);

            // Bunny Hop!
            if (jumpPressed) {
                vel.y += params.bunnyHopVel;
                pos.y += 0.06f;
            }
        } else {
            // Kontrola w powietrzu
            if (accel) pitch += 1.4f * dt;
            if (brake) pitch -= 1.4f * dt;
            pitch = std::clamp(pitch, -0.65f, 0.75f);

            yaw += steer * 0.85f * dt;
            roll += (-steer * 0.35f - roll) * std::min(1.0f, dt * 4.0f);
        }

        // Opór aerodynamiczny
        float speed = glm::length(vel);
        vel -= vel * (0.0085f * speed) * dt;

        // Integracja pozycji
        pos += vel * dt;

        // Utrzymanie w granicach mapy
        float maxHalfW = (Terrain::GRID_X * Terrain::CELL_SIZE) * 0.5f - 8.0f;
        pos.x = std::clamp(pos.x, -maxHalfW, maxHalfW);
        pos.z = std::clamp(pos.z, 5.0f, Terrain::GRID_Z * Terrain::CELL_SIZE - 15.0f);

        // Kolizje z pniami drzew
        const float bikeRadius = 0.55f;
        for (const auto& t : terrain.trees) {
            float dx = pos.x - t.x;
            float dz = pos.z - t.z;
            float minDist = t.radius + bikeRadius;
            float d2 = dx * dx + dz * dz;
            if (d2 < minDist * minDist && d2 > 0.0001f) {
                float d = std::sqrt(d2);
                glm::vec2 n(dx / d, dz / d);
                pos.x = t.x + n.x * minDist;
                pos.z = t.z + n.y * minDist;

                float vn = vel.x * n.x + vel.z * n.y;
                if (vn < 0.0f) {
                    vel.x -= 1.45f * vn * n.x;
                    vel.z -= 1.45f * vn * n.y;
                    vel.x *= 0.55f;
                    vel.z *= 0.55f;
                }
            }
        }
    }
};
