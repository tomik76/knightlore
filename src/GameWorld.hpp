#pragma once

#include "GameTypes.hpp"
#include "CastleData.hpp"
#include <array>
#include <string>
#include <vector>

class GameWorld {
public:
    GameState state = GameState::TitleScreen;
    Player player;
    int currentRoomIndex = 0;
    std::vector<Room> rooms;

    // 40-day curse cycle
    static constexpr int MAX_DAYS = 40;
    static constexpr float SECONDS_PER_DAY = 36.0f;
    float totalElapsedTime = 0.0f;
    float dayTime = 0.0f; // [0..SECONDS_PER_DAY)
    int currentDay = 1;
    float nightFactor = 0.0f; // 0 = Noon, 1 = Midnight

    // State timers & visual feedback
    float stateTimer = 0.0f;
    float cameraShake = 0.0f;
    float roomBannerTimer = 0.0f;
    float transformFlash = 0.0f;
    bool transformParticleBurst = false;
    bool cauldronParticleBurst = false;
    glm::vec3 burstPosition{0.0f};

    // Wizard quest tracking
    static constexpr int TOTAL_ARTIFACTS = 6;
    std::array<ArtifactType, TOTAL_ARTIFACTS> questOrder{
        ArtifactType::GoldenChalice,
        ArtifactType::ArcaneCrystal,
        ArtifactType::RoyalCrown,
        ArtifactType::RunedSkull,
        ArtifactType::MoonElixir,
        ArtifactType::SunAmulet
    };
    int artifactsDelivered = 0;
    std::string statusMessage = "Press SPACE to begin your quest!";

    void init(bool startPlaying = false);
    void update(float deltaTime,
                bool moveUp, bool moveDown, bool moveLeft, bool moveRight,
                bool jumpPressed, bool actionPressed,
                const RenderSettings& settings);

    ArtifactType requestedArtifact() const;
    float dayNormalized() const; // [0..1)
    void forceToggleForm();

private:
    glm::vec3 safeSpawnPos{1.5f, 0.0f, 1.5f};

    void updateDynamicObjects(float dt);
    void resolvePlayerPhysics(float dt, glm::vec3 moveDir, bool jumpPressed);
    void checkRoomTransitions();
    void handleAction();
    void hurtPlayer();
    void resetCrumblingInCurrentRoom();
};
