#include "GameWorld.hpp"
#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace {

bool aabbOverlap(glm::vec3 cA, glm::vec3 hA, glm::vec3 cB, glm::vec3 hB) {
    return (std::abs(cA.x - cB.x) < (hA.x + hB.x)) &&
           (std::abs(cA.y - cB.y) < (hA.y + hB.y)) &&
           (std::abs(cA.z - cB.z) < (hA.z + hB.z));
}

bool aabbOverlapXZ(glm::vec3 cA, glm::vec3 hA, glm::vec3 cB, glm::vec3 hB) {
    return (std::abs(cA.x - cB.x) < (hA.x + hB.x)) &&
           (std::abs(cA.z - cB.z) < (hA.z + hB.z));
}

} // namespace

void GameWorld::init(bool startPlaying) {
    rooms = CastleData::createCastleRooms();
    currentRoomIndex = 0;
    safeSpawnPos = glm::vec3(1.6f, 0.0f, 1.6f);

    player = Player{};
    player.position = safeSpawnPos;
    player.yaw = glm::radians(225.0f);
    player.form = CharacterForm::Sabreman;

    totalElapsedTime = 0.0f;
    dayTime = SECONDS_PER_DAY * 0.15f; // Start in bright morning
    currentDay = 1;
    nightFactor = 0.0f;

    stateTimer = 0.0f;
    cameraShake = 0.0f;
    roomBannerTimer = 3.0f;
    transformFlash = 0.0f;
    transformParticleBurst = false;
    cauldronParticleBurst = false;

    artifactsDelivered = 0;
    state = startPlaying ? GameState::Playing : GameState::TitleScreen;
    statusMessage = "Seek the Golden Chalice for the Wizard's Cauldron!";
}

float GameWorld::dayNormalized() const {
    return dayTime / SECONDS_PER_DAY;
}

ArtifactType GameWorld::requestedArtifact() const {
    if (artifactsDelivered >= TOTAL_ARTIFACTS) return ArtifactType::None;
    return questOrder[artifactsDelivered];
}

void GameWorld::forceToggleForm() {
    if (state != GameState::Playing) return;
    // Jump time across dusk/dawn boundary
    dayTime = (player.form == CharacterForm::Sabreman)
        ? SECONDS_PER_DAY * 0.52f
        : SECONDS_PER_DAY * 0.05f;
    player.form = (player.form == CharacterForm::Sabreman) ? CharacterForm::Werewolf : CharacterForm::Sabreman;
    state = GameState::Transforming;
    stateTimer = 1.15f;
    cameraShake = 0.45f;
    transformFlash = 1.0f;
    transformParticleBurst = true;
    burstPosition = player.position + glm::vec3(0.0f, 0.9f, 0.0f);
    statusMessage = (player.form == CharacterForm::Werewolf)
        ? "The Full Moon awakens the Beast!"
        : "Dawn breaks - Sabreman returns!";
}

void GameWorld::update(float dt,
                       bool moveUp, bool moveDown, bool moveLeft, bool moveRight,
                       bool jumpPressed, bool actionPressed,
                       const RenderSettings& settings)
{
    totalElapsedTime += dt;
    transformParticleBurst = false;
    cauldronParticleBurst = false;
    cameraShake = std::max(0.0f, cameraShake - dt * 1.4f);
    transformFlash = std::max(0.0f, transformFlash - dt * 1.2f);
    roomBannerTimer = std::max(0.0f, roomBannerTimer - dt);

    if (state == GameState::TitleScreen) {
        if (jumpPressed || actionPressed) {
            state = GameState::Playing;
            roomBannerTimer = 2.5f;
        }
        return;
    }

    if (state == GameState::GameWin || state == GameState::GameOver) {
        return;
    }

    if (state == GameState::Transforming || state == GameState::CauldronSuccess) {
        stateTimer -= dt;
        if (stateTimer <= 0.0f) {
            state = GameState::Playing;
        }
        return;
    }

    // Advance 40-day Day/Night curse timer
    dayTime += dt * settings.dayNightSpeed;
    if (dayTime >= SECONDS_PER_DAY) {
        dayTime -= SECONDS_PER_DAY;
        currentDay++;
        if (currentDay > MAX_DAYS) {
            state = GameState::GameOver;
            statusMessage = "40 Days expired! The Werewolf curse is permanent.";
            return;
        }
    }

    float norm = dayNormalized(); // 0..0.5 = Day, 0.5..1.0 = Night
    // Smooth cosine curve: 0 at noon (0.25), 1 at midnight (0.75)
    nightFactor = 0.5f - 0.5f * std::sin(norm * glm::two_pi<float>());

    CharacterForm desiredForm = (norm >= 0.5f) ? CharacterForm::Werewolf : CharacterForm::Sabreman;
    if (desiredForm != player.form) {
        player.form = desiredForm;
        state = GameState::Transforming;
        stateTimer = 1.25f;
        cameraShake = 0.5f;
        transformFlash = 1.0f;
        transformParticleBurst = true;
        burstPosition = player.position + glm::vec3(0.0f, 0.9f, 0.0f);
        statusMessage = (player.form == CharacterForm::Werewolf)
            ? "Night falls! You transform into the Werewolf!"
            : "Daylight returns! You resume human form.";
        return;
    }

    if (player.invulnTimer > 0.0f) {
        player.invulnTimer = std::max(0.0f, player.invulnTimer - dt);
    }

    // Compute movement direction from isometric axes
    glm::vec3 moveDir(0.0f);
    if (settings.classicTankControls) {
        float turnSpeed = 3.2f;
        if (moveLeft)  player.yaw += turnSpeed * dt;
        if (moveRight) player.yaw -= turnSpeed * dt;
        glm::vec3 forward(std::sin(player.yaw), 0.0f, std::cos(player.yaw));
        if (moveUp)   moveDir += forward;
        if (moveDown) moveDir -= forward;
    } else {
        // Screen-aligned isometric directions (-X,-Z = screen UP; +X,-Z = screen RIGHT)
        if (moveUp)    moveDir += glm::vec3(-1.0f, 0.0f, -1.0f);
        if (moveDown)  moveDir += glm::vec3( 1.0f, 0.0f,  1.0f);
        if (moveLeft)  moveDir += glm::vec3(-1.0f, 0.0f,  1.0f);
        if (moveRight) moveDir += glm::vec3( 1.0f, 0.0f, -1.0f);
    }

    if (glm::length(moveDir) > 0.001f) {
        moveDir = glm::normalize(moveDir);
        if (!settings.classicTankControls) {
            player.yaw = std::atan2(moveDir.x, moveDir.z);
        }
        player.walkPhase += dt * ((player.form == CharacterForm::Werewolf) ? 13.0f : 10.0f);
    }

    updateDynamicObjects(dt);
    resolvePlayerPhysics(dt, moveDir, jumpPressed);

    if (actionPressed) {
        handleAction();
    }

    checkRoomTransitions();
}

void GameWorld::updateDynamicObjects(float dt) {
    Room& room = rooms[currentRoomIndex];
    for (auto& obj : room.objects) {
        if (obj.kind == ObjectKind::MovingPlatform) {
            obj.timer += dt * obj.speed;
            float t = 0.5f - 0.5f * std::cos(obj.timer);
            glm::vec3 prev = obj.position;
            obj.position = glm::mix(obj.startPosition, obj.endPosition, t);
            // Carry player if standing on top of this platform
            glm::vec3 pCenter = player.position + glm::vec3(0.0f, player.halfExtents.y, 0.0f);
            if (player.grounded &&
                aabbOverlapXZ(pCenter, player.halfExtents * 0.95f, prev, obj.halfExtents) &&
                std::abs(player.position.y - (prev.y + obj.halfExtents.y)) < 0.22f) {
                player.position += (obj.position - prev);
            }
        } else if (obj.kind == ObjectKind::EnemySkeleton || obj.kind == ObjectKind::EnemySkull) {
            obj.timer += dt * obj.speed;
            float t = 0.5f - 0.5f * std::cos(obj.timer);
            glm::vec3 prev = obj.position;
            obj.position = glm::mix(obj.startPosition, obj.endPosition, t);
            glm::vec3 delta = obj.position - prev;
            if (glm::length(delta) > 0.0001f) {
                obj.rotationY = std::atan2(delta.x, delta.z);
            }
        } else if (obj.kind == ObjectKind::CrumblingTile) {
            if (obj.crumbling && !obj.fallen) {
                obj.timer += dt;
                float shake = std::sin(obj.timer * 48.0f) * 0.05f;
                obj.position.x = obj.startPosition.x + shake;
                if (obj.timer > 0.65f) {
                    obj.fallen = true;
                    obj.solid = false;
                }
            } else if (obj.fallen) {
                obj.position.y = std::max(-4.0f, obj.position.y - 8.0f * dt);
            }
        } else if (obj.kind == ObjectKind::Artifact && !obj.collected) {
            obj.timer += dt;
            obj.rotationY += dt * 1.8f;
            obj.position.y = obj.startPosition.y + std::sin(obj.timer * 3.0f) * 0.12f;
        }
    }
}

void GameWorld::resolvePlayerPhysics(float dt, glm::vec3 moveDir, bool jumpPressed) {
    Room& room = rooms[currentRoomIndex];
    float moveSpeed = (player.form == CharacterForm::Werewolf) ? 5.1f : 3.9f;
    float jumpVel = (player.form == CharacterForm::Werewolf) ? 8.6f : 7.3f;

    if (jumpPressed && player.grounded) {
        player.velocity.y = jumpVel;
        player.grounded = false;
    }

    // Horizontal step + pushable crates + solid AABB collisions
    glm::vec3 stepXZ = moveDir * moveSpeed * dt;
    auto resolveAxis = [&](int axis, float delta) {
        if (std::abs(delta) < 1e-6f) return;
        player.position[axis] += delta;
        glm::vec3 pCenter = player.position + glm::vec3(0.0f, player.halfExtents.y, 0.0f);

        for (auto& obj : room.objects) {
            if (!obj.solid || obj.collected) continue;
            // Allow stepping up tiny ledges
            if (player.position.y >= obj.position.y + obj.halfExtents.y - 0.12f) continue;

            if (aabbOverlap(pCenter, player.halfExtents, obj.position, obj.halfExtents)) {
                if (obj.pushable && player.grounded) {
                    // Try pushing crate
                    glm::vec3 oldCratePos = obj.position;
                    obj.position[axis] += delta * 0.75f;
                    float limit = CastleData::ROOM_HALF_SIZE - obj.halfExtents.x - 0.15f;
                    obj.position.x = std::clamp(obj.position.x, -limit, limit);
                    obj.position.z = std::clamp(obj.position.z, -limit, limit);

                    bool crateBlocked = false;
                    for (const auto& other : room.objects) {
                        if (&other == &obj || !other.solid || other.collected) continue;
                        if (aabbOverlap(obj.position, obj.halfExtents * 0.96f, other.position, other.halfExtents)) {
                            crateBlocked = true;
                            break;
                        }
                    }
                    if (crateBlocked) {
                        obj.position = oldCratePos;
                        player.position[axis] -= delta;
                    }
                } else {
                    float sign = (delta > 0.0f) ? -1.0f : 1.0f;
                    player.position[axis] = obj.position[axis] + sign * (obj.halfExtents[axis] + player.halfExtents[axis] + 0.001f);
                }
                pCenter = player.position + glm::vec3(0.0f, player.halfExtents.y, 0.0f);
            }
        }
    };

    resolveAxis(0, stepXZ.x);
    resolveAxis(2, stepXZ.z);

    // Clamp to room walls (unless standing in an active doorway)
    float limit = CastleData::ROOM_HALF_SIZE - player.halfExtents.x;
    bool inZDoorBand = std::abs(player.position.z) < CastleData::DOOR_HALF_WIDTH;
    bool inXDoorBand = std::abs(player.position.x) < CastleData::DOOR_HALF_WIDTH;

    if (player.position.x < -limit && !(room.westRoom >= 0 && inZDoorBand)) player.position.x = -limit;
    if (player.position.x >  limit && !(room.eastRoom >= 0 && inZDoorBand)) player.position.x =  limit;
    if (player.position.z < -limit && !(room.northRoom >= 0 && inXDoorBand)) player.position.z = -limit;
    if (player.position.z >  limit && !(room.southRoom >= 0 && inXDoorBand)) player.position.z =  limit;

    // Vertical gravity & landing
    player.velocity.y -= 18.5f * dt;
    float prevY = player.position.y;
    player.position.y += player.velocity.y * dt;
    player.grounded = false;

    if (player.position.y <= 0.0f) {
        player.position.y = 0.0f;
        player.velocity.y = 0.0f;
        player.grounded = true;
    }

    glm::vec3 pCenter = player.position + glm::vec3(0.0f, player.halfExtents.y, 0.0f);
    for (auto& obj : room.objects) {
        if (!obj.solid || obj.collected) continue;
        if (!aabbOverlapXZ(pCenter, player.halfExtents * 0.92f, obj.position, obj.halfExtents)) continue;

        float objTop = obj.position.y + obj.halfExtents.y;
        float objBot = obj.position.y - obj.halfExtents.y;

        if (player.velocity.y <= 0.0f && prevY >= objTop - 0.25f && player.position.y <= objTop + 0.02f) {
            player.position.y = objTop;
            player.velocity.y = 0.0f;
            player.grounded = true;
            pCenter.y = player.position.y + player.halfExtents.y;

            if (obj.kind == ObjectKind::CrumblingTile && !obj.crumbling) {
                obj.crumbling = true;
                obj.timer = 0.0f;
            }
        } else if (player.velocity.y > 0.0f && (prevY + player.halfExtents.y * 2.0f) <= objBot + 0.2f &&
                   (player.position.y + player.halfExtents.y * 2.0f) > objBot) {
            player.position.y = objBot - player.halfExtents.y * 2.0f - 0.001f;
            player.velocity.y = 0.0f;
            pCenter.y = player.position.y + player.halfExtents.y;
        }
    }

    // Hazards (spikes & enemies)
    if (player.invulnTimer <= 0.0f) {
        for (const auto& obj : room.objects) {
            if (!obj.deadly || obj.collected) continue;
            if (aabbOverlap(pCenter, player.halfExtents * 0.85f, obj.position, obj.halfExtents * 0.9f)) {
                hurtPlayer();
                break;
            }
        }
    }
}

void GameWorld::hurtPlayer() {
    player.lives--;
    player.invulnTimer = 2.0f;
    cameraShake = 0.6f;

    if (player.lives <= 0) {
        state = GameState::GameOver;
        statusMessage = "You perished in the castle! Press N to restart.";
    } else {
        player.position = safeSpawnPos;
        player.velocity = glm::vec3(0.0f);
        player.grounded = true;
        statusMessage = "Ouch! Watch the traps and castle guardians!";
    }
}

void GameWorld::resetCrumblingInCurrentRoom() {
    for (auto& obj : rooms[currentRoomIndex].objects) {
        if (obj.kind == ObjectKind::CrumblingTile) {
            obj.position = obj.startPosition;
            obj.crumbling = false;
            obj.fallen = false;
            obj.solid = true;
            obj.timer = 0.0f;
        }
    }
}

void GameWorld::checkRoomTransitions() {
    Room& room = rooms[currentRoomIndex];
    const float edge = CastleData::ROOM_HALF_SIZE - 0.1f;

    auto enterRoom = [&](int targetIdx, glm::vec3 entryPos) {
        if (targetIdx < 0) return;
        currentRoomIndex = targetIdx;
        rooms[currentRoomIndex].visited = true;
        player.position = entryPos;
        player.velocity = glm::vec3(0.0f);
        safeSpawnPos = entryPos;
        roomBannerTimer = 2.4f;
        resetCrumblingInCurrentRoom();
    };

    if (player.position.x < -edge && room.westRoom >= 0) {
        enterRoom(room.westRoom, glm::vec3(edge - 0.65f, player.position.y, player.position.z));
    } else if (player.position.x > edge && room.eastRoom >= 0) {
        enterRoom(room.eastRoom, glm::vec3(-edge + 0.65f, player.position.y, player.position.z));
    } else if (player.position.z < -edge && room.northRoom >= 0) {
        enterRoom(room.northRoom, glm::vec3(player.position.x, player.position.y, edge - 0.65f));
    } else if (player.position.z > edge && room.southRoom >= 0) {
        enterRoom(room.southRoom, glm::vec3(player.position.x, player.position.y, -edge + 0.65f));
    }
}

void GameWorld::handleAction() {
    Room& room = rooms[currentRoomIndex];

    // If holding an item in Room 0 near the Cauldron, deliver it
    if (player.heldArtifact != ArtifactType::None && currentRoomIndex == 0) {
        for (const auto& obj : room.objects) {
            if (obj.kind == ObjectKind::Cauldron) {
                float d = glm::distance(glm::vec2(player.position.x, player.position.z),
                                        glm::vec2(obj.position.x, obj.position.z));
                if (d < 2.2f) {
                    if (player.heldArtifact == requestedArtifact()) {
                        artifactsDelivered++;
                        player.score += 500;
                        player.heldArtifact = ArtifactType::None;
                        cauldronParticleBurst = true;
                        burstPosition = obj.position + glm::vec3(0.0f, 0.7f, 0.0f);
                        cameraShake = 0.35f;

                        if (artifactsDelivered >= TOTAL_ARTIFACTS) {
                            state = GameState::GameWin;
                            statusMessage = "The Potion is complete! The Werewolf curse is lifted!";
                        } else {
                            state = GameState::CauldronSuccess;
                            stateTimer = 0.9f;
                            statusMessage = std::string("Brewed! Wizard now seeks: ") + artifactName(requestedArtifact());
                        }
                        return;
                    } else {
                        statusMessage = std::string("Wrong ingredient! Wizard wants: ") + artifactName(requestedArtifact());
                        return;
                    }
                }
            }
        }
    }

    // Check nearby artifact to pick up or swap
    for (auto& obj : room.objects) {
        if (obj.kind == ObjectKind::Artifact && !obj.collected) {
            if (glm::distance(player.position, obj.position) < 1.8f) {
                if (player.heldArtifact == ArtifactType::None) {
                    player.heldArtifact = obj.artifact;
                    obj.collected = true;
                    player.score += 100;
                    statusMessage = std::string("Picked up ") + artifactName(player.heldArtifact) + "!";
                    return;
                } else {
                    // Swap held item with ground item
                    ArtifactType prev = player.heldArtifact;
                    player.heldArtifact = obj.artifact;
                    obj.artifact = prev;
                    obj.mesh = artifactMesh(prev);
                    statusMessage = std::string("Swapped for ") + artifactName(player.heldArtifact) + "!";
                    return;
                }
            }
        }
    }

    // Drop held item onto current floor spot if nothing nearby
    if (player.heldArtifact != ArtifactType::None) {
        RoomObject dropped;
        dropped.position = player.position + glm::vec3(0.0f, 0.5f, 0.0f);
        dropped.startPosition = dropped.position;
        dropped.scale = glm::vec3(0.75f);
        dropped.halfExtents = glm::vec3(0.45f, 0.6f, 0.45f);
        dropped.kind = ObjectKind::Artifact;
        dropped.mesh = artifactMesh(player.heldArtifact);
        dropped.artifact = player.heldArtifact;
        dropped.material = MaterialId::GoldArcane;
        dropped.tint = glm::vec3(1.0f, 0.82f, 0.35f);
        dropped.solid = false;
        dropped.emissive = 1.6f;
        room.objects.push_back(dropped);

        statusMessage = std::string("Dropped ") + artifactName(player.heldArtifact) + ".";
        player.heldArtifact = ArtifactType::None;
    }
}
