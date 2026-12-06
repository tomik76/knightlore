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

    // Proceduralny model roweru w lokalnym układzie (+Z przód, +Y góra)
    static void buildBikeMesh(std::vector<DownhillVertex>& outVertices, std::vector<uint32_t>& outIndices) {
        auto addWheel = [&](float zOffset, float radius, glm::vec3 tireCol, glm::vec3 rimCol) {
            const int segs = 18;
            float halfW = 0.055f;
            for (int i = 0; i < segs; ++i) {
                float a0 = (static_cast<float>(i) / segs) * 6.2831853f;
                float a1 = (static_cast<float>(i + 1) / segs) * 6.2831853f;
                float y0 = -0.35f + std::cos(a0) * radius;
                float z0 = zOffset + std::sin(a0) * radius;
                float y1 = -0.35f + std::cos(a1) * radius;
                float z1 = zOffset + std::sin(a1) * radius;

                glm::vec3 minP(-halfW, std::min(y0, y1) - 0.03f, std::min(z0, z1) - 0.03f);
                glm::vec3 maxP( halfW, std::max(y0, y1) + 0.03f, std::max(z0, z1) + 0.03f);
                Terrain::appendBox(outVertices, outIndices, minP, maxP, (i % 3 == 0) ? rimCol : tireCol);
            }
        };

        // Koło tylne i przednie
        addWheel(-0.62f, 0.34f, {0.10f, 0.10f, 0.11f}, {0.75f, 0.22f, 0.10f});
        addWheel( 0.62f, 0.35f, {0.10f, 0.10f, 0.11f}, {0.75f, 0.22f, 0.10f});

        // Rama główna (enduro/DH pomarańczowo-grafitowa)
        Terrain::appendBox(outVertices, outIndices, {-0.04f, -0.15f, -0.62f}, {0.04f, -0.05f, 0.0f}, {0.95f, 0.35f, 0.06f});
        Terrain::appendBox(outVertices, outIndices, {-0.04f, -0.22f, -0.05f}, {0.04f,  0.22f, 0.44f}, {0.95f, 0.35f, 0.06f});
        // Podsiodłówka + siodełko
        Terrain::appendBox(outVertices, outIndices, {-0.03f, -0.15f, -0.24f}, {0.03f, 0.28f, -0.16f}, {0.15f, 0.15f, 0.17f});
        Terrain::appendBox(outVertices, outIndices, {-0.07f,  0.27f, -0.34f}, {0.07f, 0.32f, -0.10f}, {0.12f, 0.12f, 0.12f});
        // Widelec przedni + kierownica (szeroka 780mm!)
        Terrain::appendBox(outVertices, outIndices, {-0.08f, -0.35f, 0.42f}, {-0.04f, 0.40f, 0.63f}, {0.80f, 0.80f, 0.82f});
        Terrain::appendBox(outVertices, outIndices, { 0.04f, -0.35f, 0.42f}, { 0.08f, 0.40f, 0.63f}, {0.80f, 0.80f, 0.82f});
        Terrain::appendBox(outVertices, outIndices, {-0.40f,  0.38f, 0.38f}, { 0.40f, 0.44f, 0.46f}, {0.12f, 0.12f, 0.14f});
        // Gripy
        Terrain::appendBox(outVertices, outIndices, {-0.43f, 0.375f, 0.375f}, {-0.30f, 0.445f, 0.465f}, {0.95f, 0.25f, 0.05f});
        Terrain::appendBox(outVertices, outIndices, { 0.30f, 0.375f, 0.375f}, { 0.43f, 0.445f, 0.465f}, {0.95f, 0.25f, 0.05f});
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
            if (doJumpPressed) {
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
