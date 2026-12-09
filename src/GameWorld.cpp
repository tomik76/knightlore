/*
* Game world implementation for Knight Lore: Vulkan 1.3 Edition
*/

#include "GameWorld.hpp"
#include <algorithm>

void GameWorld::init() {
    rooms = CastleData::getRooms();
    currentRoomIndex = 0;
    player.position = glm::vec3(0.0f, 1.0f, 0.0f);
    player.velocity = glm::vec3(0.0f);
    player.form = CharacterForm::Sabreman;
    player.lives = 3;
    player.curseTimer = 40.0f * 60.0f;
    player.heldArtifact = ArtifactType::None;
    artifactsCollectedCount = 0;
    state = GameState::Playing;
}

void GameWorld::update(float deltaTime, bool moveUp, bool moveDown, bool moveLeft, bool moveRight, bool jump, bool action) {
    if (state != GameState::Playing) return;

    dayNightTime += deltaTime;
    if (dayNightTime > 40.0f * 60.0f) {
        dayNightTime = 0.0f;
    }

    // Transformation check every 20 seconds for demonstration
    int cyclePhase = static_cast<int>(dayNightTime / 20.0f) % 2;
    player.form = (cyclePhase == 1) ? CharacterForm::Werewolf : CharacterForm::Sabreman;

    float speed = (player.form == CharacterForm::Werewolf) ? 6.0f : 4.0f;
    glm::vec3 moveDir(0.0f);
    if (moveUp) moveDir += glm::vec3(-1.0f, 0.0f, -1.0f);
    if (moveDown) moveDir += glm::vec3(1.0f, 0.0f, 1.0f);
    if (moveLeft) moveDir += glm::vec3(-1.0f, 0.0f, 1.0f);
    if (moveRight) moveDir += glm::vec3(1.0f, 0.0f, -1.0f);

    if (glm::length(moveDir) > 0.0f) {
        moveDir = glm::normalize(moveDir);
        player.position += moveDir * speed * deltaTime;
    }

    if (jump && player.grounded) {
        player.velocity.y = (player.form == CharacterForm::Werewolf) ? 7.0f : 5.0f;
        player.grounded = false;
    }

    // Apply gravity
    player.velocity.y -= 9.81f * 2.0f * deltaTime;
    player.position.y += player.velocity.y * deltaTime;

    if (player.position.y <= 0.0f) {
        player.position.y = 0.0f;
        player.velocity.y = 0.0f;
        player.grounded = true;
    }

    // Action handling (pickup/drop artifact)
    Room& room = rooms[currentRoomIndex];
    if (action) {
        for (auto& obj : room.objects) {
            if (obj.interactive && !obj.collected) {
                if (glm::distance(player.position, obj.position) < 2.0f) {
                    if (player.heldArtifact == ArtifactType::None) {
                        player.heldArtifact = obj.artifact;
                        obj.collected = true;
                    } else if (currentRoomIndex == 0) {
                        // Drop in cauldron in Wizard's sanctum
                        artifactsCollectedCount++;
                        player.heldArtifact = ArtifactType::None;
                        if (artifactsCollectedCount >= 5) {
                            state = GameState::GameWin;
                        }
                    }
                }
            }
        }
    }
}

void GameWorld::switchForm() {
    player.form = (player.form == CharacterForm::Sabreman) ? CharacterForm::Werewolf : CharacterForm::Sabreman;
}
