/*
* Game types and constants for Knight Lore: Vulkan 1.3 Edition
*/

#pragma once

#include <glm/glm.hpp>
#include <string>
#include <vector>

enum class GameState {
    TitleScreen,
    Playing,
    Transforming,
    CauldronSuccess,
    GameOver,
    GameWin
};

enum class CharacterForm {
    Sabreman,
    Werewolf
};

enum class ArtifactType {
    None = 0,
    GoldenChalice,
    ArcaneCrystal,
    RoyalCrown,
    RunedSkull,
    MoonElixir,
    SunAmulet,
    Count
};

struct RoomCoordinates {
    int x, y, z;
    bool operator==(const RoomCoordinates& o) const {
        return x == o.x && y == o.y && z == o.z;
    }
};

struct Entity {
    glm::vec3 position{0.0f};
    glm::vec3 velocity{0.0f};
    glm::vec3 size{0.8f, 1.2f, 0.8f};
    float yaw = 0.0f;
    bool grounded = false;
    bool active = true;
};

struct Player : public Entity {
    CharacterForm form = CharacterForm::Sabreman;
    int lives = 3;
    float curseTimer = 40.0f * 60.0f; // 40 days/minutes total cycle
    ArtifactType heldArtifact = ArtifactType::None;
};

struct GameObject {
    glm::vec3 position{0.0f};
    glm::vec3 scale{1.0f};
    int type = 0; // 0: block, 1: column, 2: spike, 3: crate, 4: artifact, 5: enemy
    ArtifactType artifact = ArtifactType::None;
    bool interactive = false;
    bool collected = false;
};

struct Room {
    std::string name = "Sanctuary";
    int floorType = 0;
    int wallColor = 1;
    std::vector<GameObject> objects;
    std::vector<RoomCoordinates> exits;
};
