#pragma once

#include <glm/glm.hpp>
#include <cstdint>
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

enum class ArtifactType : int {
    None = 0,
    GoldenChalice,
    ArcaneCrystal,
    RoyalCrown,
    RunedSkull,
    MoonElixir,
    SunAmulet,
    Count
};

enum class MeshId : uint32_t {
    BeveledBlock = 0,
    WallPanel,
    Column,
    GothicArch,
    Spike,
    Crate,
    Cauldron,
    Sabreman,
    Werewolf,
    Wizard,
    Skeleton,
    FloatingSkull,
    Torch,
    StainedGlass,
    ArtifactChalice,
    ArtifactCrystal,
    ArtifactCrown,
    ArtifactSkull,
    ArtifactElixir,
    ArtifactSun,
    FloorTile,
    Count
};

enum class MaterialId : uint32_t {
    Limestone = 0,
    SanctuaryMarble = 1,
    MossyStone = 2,
    OakWood = 3,
    ForgedIron = 4,
    StainedGlass = 5,
    GoldArcane = 6,
    ClothFur = 7
};

enum class ObjectKind : int {
    StaticBlock = 0,
    Column,
    Arch,
    Spike,
    Crate,
    Cauldron,
    Wizard,
    Artifact,
    Torch,
    StainedGlass,
    MovingPlatform,
    CrumblingTile,
    EnemySkeleton,
    EnemySkull
};

struct RoomObject {
    glm::vec3 position{0.0f};
    glm::vec3 startPosition{0.0f};
    glm::vec3 endPosition{0.0f};
    glm::vec3 scale{1.0f};
    glm::vec3 halfExtents{0.5f};
    glm::vec3 tint{1.0f};
    float rotationY = 0.0f;
    float speed = 1.5f;
    float timer = 0.0f;
    float phase = 0.0f;

    ObjectKind kind = ObjectKind::StaticBlock;
    MeshId mesh = MeshId::BeveledBlock;
    MaterialId material = MaterialId::Limestone;
    ArtifactType artifact = ArtifactType::None;

    bool solid = true;
    bool pushable = false;
    bool deadly = false;
    bool collected = false;
    bool crumbling = false;
    bool fallen = false;
    float emissive = 0.0f;
};

struct PointLightDef {
    glm::vec3 position{0.0f};
    glm::vec3 color{1.0f, 0.7f, 0.3f};
    float intensity = 4.0f;
    float radius = 7.0f;
    bool flicker = true;
};

struct Player {
    glm::vec3 position{0.0f, 0.0f, 0.0f};
    glm::vec3 velocity{0.0f};
    glm::vec3 halfExtents{0.34f, 0.72f, 0.34f};
    float yaw = 0.785f;
    bool grounded = true;
    CharacterForm form = CharacterForm::Sabreman;
    int lives = 3;
    int score = 0;
    float invulnTimer = 0.0f;
    float walkPhase = 0.0f;
    ArtifactType heldArtifact = ArtifactType::None;
};

struct Room {
    std::string name = "Sanctuary";
    int gridX = 0;
    int gridZ = 0;
    int northRoom = -1; // -Z edge
    int southRoom = -1; // +Z edge
    int westRoom = -1;  // -X edge
    int eastRoom = -1;  // +X edge
    MaterialId floorMaterial = MaterialId::MossyStone;
    glm::vec3 floorTint{1.0f};
    glm::vec3 wallTint{0.92f, 0.90f, 0.86f};
    bool visited = false;
    std::vector<RoomObject> objects;
    std::vector<PointLightDef> lights;
};

struct RenderSettings {
    bool enableShadows = true;
    bool enableGTAO = true;
    bool enableVolumetricFog = true;
    bool enableBloom = true;
    bool zxRetroMode = false;
    bool classicTankControls = false;
    bool freeCamera = false;
    float dayNightSpeed = 1.0f;
    float bloomIntensity = 0.55f;
    float fogDensity = 0.45f;
};

inline const char* artifactName(ArtifactType type) {
    switch (type) {
        case ArtifactType::GoldenChalice: return "Golden Chalice";
        case ArtifactType::ArcaneCrystal: return "Arcane Crystal";
        case ArtifactType::RoyalCrown:    return "Royal Crown";
        case ArtifactType::RunedSkull:    return "Runed Skull";
        case ArtifactType::MoonElixir:    return "Moon Elixir";
        case ArtifactType::SunAmulet:     return "Sun Amulet";
        default:                          return "None";
    }
}

inline MeshId artifactMesh(ArtifactType type) {
    switch (type) {
        case ArtifactType::GoldenChalice: return MeshId::ArtifactChalice;
        case ArtifactType::ArcaneCrystal: return MeshId::ArtifactCrystal;
        case ArtifactType::RoyalCrown:    return MeshId::ArtifactCrown;
        case ArtifactType::RunedSkull:    return MeshId::ArtifactSkull;
        case ArtifactType::MoonElixir:    return MeshId::ArtifactElixir;
        case ArtifactType::SunAmulet:     return MeshId::ArtifactSun;
        default:                          return MeshId::ArtifactChalice;
    }
}
