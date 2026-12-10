#include "CastleData.hpp"
#include <glm/gtc/constants.hpp>

namespace {

RoomObject makeBlock(glm::vec3 pos, glm::vec3 scale, MaterialId mat = MaterialId::Limestone, glm::vec3 tint = glm::vec3(1.0f)) {
    RoomObject o;
    o.position = pos;
    o.startPosition = pos;
    o.scale = scale;
    o.halfExtents = scale * 0.5f;
    o.tint = tint;
    o.kind = ObjectKind::StaticBlock;
    o.mesh = MeshId::BeveledBlock;
    o.material = mat;
    o.solid = true;
    return o;
}

RoomObject makeColumn(glm::vec3 pos, float height = 3.2f) {
    RoomObject o;
    o.position = pos;
    o.scale = glm::vec3(0.85f, height, 0.85f);
    o.halfExtents = o.scale * 0.5f;
    o.tint = glm::vec3(0.95f, 0.92f, 0.88f);
    o.kind = ObjectKind::Column;
    o.mesh = MeshId::Column;
    o.material = MaterialId::Limestone;
    o.solid = true;
    return o;
}

RoomObject makeCrate(glm::vec3 pos) {
    RoomObject o;
    o.position = pos;
    o.scale = glm::vec3(0.92f, 0.92f, 0.92f);
    o.halfExtents = o.scale * 0.5f;
    o.tint = glm::vec3(0.95f, 0.82f, 0.65f);
    o.kind = ObjectKind::Crate;
    o.mesh = MeshId::Crate;
    o.material = MaterialId::OakWood;
    o.solid = true;
    o.pushable = true;
    return o;
}

RoomObject makeSpike(glm::vec3 pos) {
    RoomObject o;
    o.position = pos;
    o.scale = glm::vec3(0.9f, 0.65f, 0.9f);
    o.halfExtents = glm::vec3(0.36f, 0.28f, 0.36f);
    o.tint = glm::vec3(0.8f, 0.82f, 0.88f);
    o.kind = ObjectKind::Spike;
    o.mesh = MeshId::Spike;
    o.material = MaterialId::ForgedIron;
    o.solid = false;
    o.deadly = true;
    return o;
}

RoomObject makeMovingPlatform(glm::vec3 a, glm::vec3 b, float speed = 1.2f) {
    RoomObject o;
    o.position = a;
    o.startPosition = a;
    o.endPosition = b;
    o.scale = glm::vec3(1.5f, 0.35f, 1.5f);
    o.halfExtents = o.scale * 0.5f;
    o.tint = glm::vec3(0.65f, 0.85f, 1.0f);
    o.speed = speed;
    o.kind = ObjectKind::MovingPlatform;
    o.mesh = MeshId::BeveledBlock;
    o.material = MaterialId::GoldArcane;
    o.solid = true;
    o.emissive = 0.65f;
    return o;
}

RoomObject makeCrumblingTile(glm::vec3 pos) {
    RoomObject o;
    o.position = pos;
    o.startPosition = pos;
    o.scale = glm::vec3(1.1f, 0.3f, 1.1f);
    o.halfExtents = o.scale * 0.5f;
    o.tint = glm::vec3(0.85f, 0.68f, 0.58f);
    o.kind = ObjectKind::CrumblingTile;
    o.mesh = MeshId::BeveledBlock;
    o.material = MaterialId::MossyStone;
    o.solid = true;
    return o;
}

RoomObject makeEnemy(glm::vec3 a, glm::vec3 b, bool skull, float speed = 1.8f) {
    RoomObject o;
    o.position = a;
    o.startPosition = a;
    o.endPosition = b;
    o.scale = skull ? glm::vec3(0.7f) : glm::vec3(0.85f, 1.4f, 0.85f);
    o.halfExtents = skull ? glm::vec3(0.32f) : glm::vec3(0.36f, 0.65f, 0.36f);
    o.tint = skull ? glm::vec3(0.95f, 0.88f, 0.72f) : glm::vec3(0.90f, 0.90f, 0.95f);
    o.speed = speed;
    o.kind = skull ? ObjectKind::EnemySkull : ObjectKind::EnemySkeleton;
    o.mesh = skull ? MeshId::FloatingSkull : MeshId::Skeleton;
    o.material = skull ? MaterialId::Limestone : MaterialId::ForgedIron;
    o.solid = false;
    o.deadly = true;
    o.emissive = skull ? 0.9f : 0.25f;
    return o;
}

RoomObject makeArtifact(glm::vec3 pos, ArtifactType art) {
    RoomObject o;
    o.position = pos;
    o.startPosition = pos;
    o.scale = glm::vec3(0.75f);
    o.halfExtents = glm::vec3(0.45f, 0.6f, 0.45f);
    o.kind = ObjectKind::Artifact;
    o.mesh = artifactMesh(art);
    o.artifact = art;
    o.solid = false;
    o.emissive = 1.6f;

    switch (art) {
        case ArtifactType::GoldenChalice:
            o.material = MaterialId::GoldArcane;
            o.tint = glm::vec3(1.0f, 0.85f, 0.28f);
            break;
        case ArtifactType::ArcaneCrystal:
            o.material = MaterialId::StainedGlass;
            o.tint = glm::vec3(0.28f, 0.85f, 1.0f);
            break;
        case ArtifactType::RoyalCrown:
            o.material = MaterialId::GoldArcane;
            o.tint = glm::vec3(1.0f, 0.72f, 0.22f);
            break;
        case ArtifactType::RunedSkull:
            o.material = MaterialId::Limestone;
            o.tint = glm::vec3(0.75f, 1.0f, 0.55f);
            break;
        case ArtifactType::MoonElixir:
            o.material = MaterialId::StainedGlass;
            o.tint = glm::vec3(0.68f, 0.48f, 1.0f);
            break;
        case ArtifactType::SunAmulet:
            o.material = MaterialId::GoldArcane;
            o.tint = glm::vec3(1.0f, 0.55f, 0.18f);
            break;
        default:
            break;
    }
    return o;
}

void addRoomDecor(Room& r) {
    // Torch 1 on front-left cutaway wall (-X), clearly visible below HUD
    RoomObject t1;
    t1.position = glm::vec3(-4.88f, 2.25f, 2.65f);
    t1.scale = glm::vec3(0.35f, 0.7f, 0.35f);
    t1.rotationY = glm::half_pi<float>();
    t1.kind = ObjectKind::Torch;
    t1.mesh = MeshId::Torch;
    t1.material = MaterialId::ForgedIron;
    t1.solid = false;
    t1.emissive = 1.6f;
    t1.tint = glm::vec3(1.0f, 0.58f, 0.18f);
    r.objects.push_back(t1);

    // Torch 2 on back-right cutaway wall (-Z)
    RoomObject t2 = t1;
    t2.position = glm::vec3(-2.65f, 2.25f, -4.88f);
    t2.rotationY = 0.0f;
    r.objects.push_back(t2);

    r.lights.push_back({ glm::vec3(-4.2f, 2.45f, 2.65f), glm::vec3(1.0f, 0.55f, 0.16f), 6.5f, 8.5f, true });
    r.lights.push_back({ glm::vec3(-2.65f, 2.45f, -4.2f), glm::vec3(1.0f, 0.55f, 0.16f), 6.5f, 8.5f, true });

    // Stained glass rose window on back-right wall (-Z)
    RoomObject win;
    win.position = glm::vec3(2.4f, 2.4f, -4.92f);
    win.scale = glm::vec3(1.6f, 2.2f, 0.25f);
    win.kind = ObjectKind::StainedGlass;
    win.mesh = MeshId::StainedGlass;
    win.material = MaterialId::StainedGlass;
    win.solid = false;
    win.emissive = 1.35f;
    win.tint = (r.gridX + r.gridZ) % 2 == 0
        ? glm::vec3(0.4f, 0.72f, 1.0f)
        : glm::vec3(0.95f, 0.38f, 0.68f);
    r.objects.push_back(win);

    r.lights.push_back({ glm::vec3(2.4f, 2.4f, -3.8f), win.tint, 3.6f, 7.5f, false });
}

} // namespace

std::vector<Room> CastleData::createCastleRooms() {
    std::vector<Room> rooms(16);

    const char* names[16] = {
        "Wizard's Sanctum",       // 0 (0,0)
        "Sunlit Cloister",        // 1 (1,0)
        "Gallery of Pillars",     // 2 (2,0)
        "Eastern Watchtower",     // 3 (3,0)
        "Crumbling Causeway",     // 4 (0,1)
        "Courtyard of Shadows",   // 5 (1,1)
        "Spiked Gauntlet",        // 6 (2,1)
        "Stained Glass Nave",     // 7 (3,1)
        "Clockwork Vault",        // 8 (0,2)
        "Moonlit Hall",           // 9 (1,2)
        "Iron Armory",            // 10 (2,2)
        "Arcane Observatory",     // 11 (3,2)
        "Forgotten Crypt",        // 12 (0,3)
        "Alchemist's Cellar",     // 13 (1,3)
        "Belfry Crossing",        // 14 (2,3)
        "High Keep Battlements"   // 15 (3,3)
    };

    for (int z = 0; z < 4; ++z) {
        for (int x = 0; x < 4; ++x) {
            int idx = z * 4 + x;
            Room& r = rooms[idx];
            r.name = names[idx];
            r.gridX = x;
            r.gridZ = z;
            r.northRoom = (z > 0) ? (z - 1) * 4 + x : -1;
            r.southRoom = (z < 3) ? (z + 1) * 4 + x : -1;
            r.westRoom  = (x > 0) ? z * 4 + (x - 1) : -1;
            r.eastRoom  = (x < 3) ? z * 4 + (x + 1) : -1;
            r.floorMaterial = (idx == 0 || idx == 7 || idx == 11)
                ? MaterialId::SanctuaryMarble
                : ((idx % 2 == 0) ? MaterialId::MossyStone : MaterialId::Limestone);
            r.floorTint = (r.floorMaterial == MaterialId::SanctuaryMarble)
                ? glm::vec3(0.96f, 0.96f, 1.0f)
                : glm::vec3(0.88f, 0.86f, 0.82f);
            addRoomDecor(r);
        }
    }

    // Room 0: Wizard's Sanctum (Start Room)
    {
        Room& r = rooms[0];
        r.visited = true;

        RoomObject cauldron;
        cauldron.position = glm::vec3(-1.4f, 0.55f, -1.4f);
        cauldron.scale = glm::vec3(1.3f, 1.1f, 1.3f);
        cauldron.halfExtents = glm::vec3(0.58f, 0.55f, 0.58f);
        cauldron.kind = ObjectKind::Cauldron;
        cauldron.mesh = MeshId::Cauldron;
        cauldron.material = MaterialId::ForgedIron;
        cauldron.solid = true;
        cauldron.emissive = 2.2f;
        cauldron.tint = glm::vec3(0.25f, 1.0f, 0.52f);
        r.objects.push_back(cauldron);
        r.lights.push_back({ cauldron.position + glm::vec3(0.0f, 0.8f, 0.0f), glm::vec3(0.25f, 1.0f, 0.55f), 8.0f, 9.0f, true });

        RoomObject wizard;
        wizard.position = glm::vec3(-2.6f, 0.9f, -2.5f);
        wizard.scale = glm::vec3(1.0f, 1.8f, 1.0f);
        wizard.halfExtents = glm::vec3(0.45f, 0.9f, 0.45f);
        wizard.rotationY = glm::radians(45.0f);
        wizard.kind = ObjectKind::Wizard;
        wizard.mesh = MeshId::Wizard;
        wizard.material = MaterialId::ClothFur;
        wizard.solid = true;
        wizard.emissive = 0.7f;
        wizard.tint = glm::vec3(0.35f, 0.52f, 0.95f);
        r.objects.push_back(wizard);

        r.objects.push_back(makeColumn(glm::vec3(-3.8f, 1.6f, 3.2f)));
        r.objects.push_back(makeColumn(glm::vec3(3.2f, 1.6f, -3.8f)));
        r.objects.push_back(makeBlock(glm::vec3(2.2f, 0.45f, 1.2f), glm::vec3(1.1f, 0.9f, 1.1f)));
        r.objects.push_back(makeCrate(glm::vec3(0.5f, 0.46f, 2.3f)));
    }

    // Room 1: Sunlit Cloister (Golden Chalice on stepped blocks)
    {
        Room& r = rooms[1];
        r.objects.push_back(makeBlock(glm::vec3(0.0f, 0.45f, -1.5f), glm::vec3(1.4f, 0.9f, 1.4f)));
        r.objects.push_back(makeBlock(glm::vec3(0.0f, 1.25f, -2.8f), glm::vec3(1.2f, 0.9f, 1.2f)));
        r.objects.push_back(makeArtifact(glm::vec3(0.0f, 2.35f, -2.8f), ArtifactType::GoldenChalice));
        r.objects.push_back(makeSpike(glm::vec3(1.8f, 0.32f, 0.4f)));
        r.objects.push_back(makeColumn(glm::vec3(-3.4f, 1.6f, -3.4f)));
        r.objects.push_back(makeCrate(glm::vec3(-1.5f, 0.46f, 1.6f)));
        r.lights.push_back({ glm::vec3(0.0f, 2.7f, -2.8f), glm::vec3(1.0f, 0.85f, 0.35f), 5.0f, 6.5f, false });
    }

    // Room 2: Gallery of Pillars
    {
        Room& r = rooms[2];
        r.objects.push_back(makeColumn(glm::vec3(-2.5f, 1.6f, -2.0f)));
        r.objects.push_back(makeColumn(glm::vec3(2.5f, 1.6f, -2.0f)));
        r.objects.push_back(makeColumn(glm::vec3(-2.5f, 1.6f, 2.0f)));
        r.objects.push_back(makeColumn(glm::vec3(2.5f, 1.6f, 2.0f)));
        r.objects.push_back(makeEnemy(glm::vec3(-1.5f, 0.7f, 0.0f), glm::vec3(1.5f, 0.7f, 0.0f), false, 1.7f));
        r.objects.push_back(makeCrate(glm::vec3(0.0f, 0.46f, -2.0f)));
    }

    // Room 3: Eastern Watchtower (Arcane Crystal via moving platform)
    {
        Room& r = rooms[3];
        r.objects.push_back(makeBlock(glm::vec3(2.8f, 0.8f, -2.8f), glm::vec3(1.8f, 1.6f, 1.8f)));
        r.objects.push_back(makeMovingPlatform(glm::vec3(-1.6f, 0.9f, -1.0f), glm::vec3(1.2f, 1.45f, -2.5f), 1.0f));
        r.objects.push_back(makeArtifact(glm::vec3(2.8f, 2.3f, -2.8f), ArtifactType::ArcaneCrystal));
        r.objects.push_back(makeSpike(glm::vec3(0.2f, 0.32f, 1.8f)));
        r.objects.push_back(makeSpike(glm::vec3(-0.9f, 0.32f, 1.8f)));
        r.lights.push_back({ glm::vec3(2.8f, 2.6f, -2.8f), glm::vec3(0.3f, 0.85f, 1.0f), 6.0f, 7.0f, false });
    }

    // Room 4: Crumbling Causeway
    {
        Room& r = rooms[4];
        r.objects.push_back(makeBlock(glm::vec3(-2.8f, 0.5f, -2.4f), glm::vec3(1.4f, 1.0f, 1.4f)));
        r.objects.push_back(makeCrumblingTile(glm::vec3(-1.2f, 0.95f, -1.4f)));
        r.objects.push_back(makeCrumblingTile(glm::vec3(0.2f, 1.1f, -0.4f)));
        r.objects.push_back(makeCrumblingTile(glm::vec3(1.6f, 1.25f, 0.6f)));
        r.objects.push_back(makeBlock(glm::vec3(3.0f, 0.65f, 1.6f), glm::vec3(1.5f, 1.3f, 1.5f)));
        r.objects.push_back(makeEnemy(glm::vec3(-2.5f, 1.5f, 2.0f), glm::vec3(2.5f, 1.5f, 2.0f), true, 2.1f));
    }

    // Room 5: Courtyard of Shadows
    {
        Room& r = rooms[5];
        r.objects.push_back(makeBlock(glm::vec3(0.0f, 0.5f, 0.0f), glm::vec3(1.6f, 1.0f, 1.6f), MaterialId::MossyStone));
        r.objects.push_back(makeCrate(glm::vec3(-2.2f, 0.46f, -1.2f)));
        r.objects.push_back(makeCrate(glm::vec3(2.0f, 0.46f, 1.4f)));
        r.objects.push_back(makeEnemy(glm::vec3(-2.8f, 0.7f, -2.8f), glm::vec3(2.8f, 0.7f, -2.8f), false, 1.6f));
        r.objects.push_back(makeEnemy(glm::vec3(2.8f, 1.3f, 2.6f), glm::vec3(-2.8f, 1.3f, 2.6f), true, 1.9f));
    }

    // Room 6: Spiked Gauntlet (Royal Crown)
    {
        Room& r = rooms[6];
        for (int i = -2; i <= 2; ++i) {
            if (i != 0) {
                r.objects.push_back(makeSpike(glm::vec3(i * 1.1f, 0.32f, -1.2f)));
                r.objects.push_back(makeSpike(glm::vec3(i * 1.1f, 0.32f, 1.2f)));
            }
        }
        r.objects.push_back(makeBlock(glm::vec3(0.0f, 0.55f, 0.0f), glm::vec3(1.2f, 1.1f, 1.2f), MaterialId::SanctuaryMarble));
        r.objects.push_back(makeArtifact(glm::vec3(0.0f, 1.75f, 0.0f), ArtifactType::RoyalCrown));
        r.lights.push_back({ glm::vec3(0.0f, 2.1f, 0.0f), glm::vec3(1.0f, 0.75f, 0.22f), 5.5f, 7.0f, false });
    }

    // Room 7: Stained Glass Nave
    {
        Room& r = rooms[7];
        r.objects.push_back(makeColumn(glm::vec3(-3.0f, 1.6f, -3.0f)));
        r.objects.push_back(makeColumn(glm::vec3(3.0f, 1.6f, -3.0f)));
        r.objects.push_back(makeMovingPlatform(glm::vec3(-2.2f, 0.6f, 1.2f), glm::vec3(2.2f, 0.6f, 1.2f), 1.4f));
        r.objects.push_back(makeBlock(glm::vec3(0.0f, 0.6f, -2.6f), glm::vec3(2.2f, 1.2f, 1.2f)));
        r.objects.push_back(makeEnemy(glm::vec3(-2.5f, 1.6f, -0.5f), glm::vec3(2.5f, 1.6f, -0.5f), true, 2.0f));
    }

    // Room 8: Clockwork Vault (Runed Skull)
    {
        Room& r = rooms[8];
        r.objects.push_back(makeBlock(glm::vec3(-2.4f, 0.5f, -2.4f), glm::vec3(1.5f, 1.0f, 1.5f)));
        r.objects.push_back(makeMovingPlatform(glm::vec3(-0.5f, 1.0f, -2.0f), glm::vec3(-0.5f, 1.6f, 1.8f), 1.3f));
        r.objects.push_back(makeBlock(glm::vec3(2.4f, 0.85f, 2.0f), glm::vec3(1.6f, 1.7f, 1.6f)));
        r.objects.push_back(makeArtifact(glm::vec3(2.4f, 2.4f, 2.0f), ArtifactType::RunedSkull));
        r.objects.push_back(makeSpike(glm::vec3(0.6f, 0.32f, -0.2f)));
        r.lights.push_back({ glm::vec3(2.4f, 2.7f, 2.0f), glm::vec3(0.65f, 1.0f, 0.45f), 5.5f, 7.0f, true });
    }

    // Room 9: Moonlit Hall
    {
        Room& r = rooms[9];
        r.objects.push_back(makeCrumblingTile(glm::vec3(-1.4f, 0.7f, -1.4f)));
        r.objects.push_back(makeCrumblingTile(glm::vec3(1.4f, 0.7f, 1.4f)));
        r.objects.push_back(makeCrate(glm::vec3(0.0f, 0.46f, 0.0f)));
        r.objects.push_back(makeEnemy(glm::vec3(-2.5f, 0.7f, 2.2f), glm::vec3(2.5f, 0.7f, -2.2f), false, 1.9f));
    }

    // Room 10: Iron Armory
    {
        Room& r = rooms[10];
        r.objects.push_back(makeBlock(glm::vec3(-2.5f, 0.6f, 0.0f), glm::vec3(1.2f, 1.2f, 2.4f), MaterialId::ForgedIron));
        r.objects.push_back(makeBlock(glm::vec3(2.5f, 0.6f, 0.0f), glm::vec3(1.2f, 1.2f, 2.4f), MaterialId::ForgedIron));
        r.objects.push_back(makeSpike(glm::vec3(0.0f, 0.32f, -1.6f)));
        r.objects.push_back(makeSpike(glm::vec3(0.0f, 0.32f, 1.6f)));
        r.objects.push_back(makeEnemy(glm::vec3(0.0f, 1.4f, -2.6f), glm::vec3(0.0f, 1.4f, 2.6f), true, 2.2f));
    }

    // Room 11: Arcane Observatory (Moon Elixir)
    {
        Room& r = rooms[11];
        r.objects.push_back(makeColumn(glm::vec3(-3.2f, 1.6f, -3.2f)));
        r.objects.push_back(makeBlock(glm::vec3(0.0f, 0.45f, 0.0f), glm::vec3(2.2f, 0.9f, 2.2f), MaterialId::SanctuaryMarble));
        r.objects.push_back(makeBlock(glm::vec3(0.0f, 1.2f, 0.0f), glm::vec3(1.1f, 0.7f, 1.1f), MaterialId::GoldArcane));
        r.objects.push_back(makeArtifact(glm::vec3(0.0f, 2.25f, 0.0f), ArtifactType::MoonElixir));
        r.objects.push_back(makeCrate(glm::vec3(-2.0f, 0.46f, 1.8f)));
        r.objects.push_back(makeEnemy(glm::vec3(-3.0f, 0.7f, 2.6f), glm::vec3(3.0f, 0.7f, 2.6f), false, 1.7f));
        r.lights.push_back({ glm::vec3(0.0f, 2.5f, 0.0f), glm::vec3(0.7f, 0.45f, 1.0f), 6.0f, 8.0f, false });
    }

    // Room 12: Forgotten Crypt
    {
        Room& r = rooms[12];
        r.objects.push_back(makeSpike(glm::vec3(-1.8f, 0.32f, -1.8f)));
        r.objects.push_back(makeSpike(glm::vec3(1.8f, 0.32f, 1.8f)));
        r.objects.push_back(makeBlock(glm::vec3(-2.6f, 0.55f, 2.2f), glm::vec3(1.4f, 1.1f, 1.4f)));
        r.objects.push_back(makeEnemy(glm::vec3(-2.5f, 1.4f, -2.0f), glm::vec3(2.5f, 1.4f, 2.0f), true, 2.3f));
    }

    // Room 13: Alchemist's Cellar
    {
        Room& r = rooms[13];
        r.objects.push_back(makeCrate(glm::vec3(-2.2f, 0.46f, -1.8f)));
        r.objects.push_back(makeCrate(glm::vec3(-1.0f, 0.46f, -1.8f)));
        r.objects.push_back(makeBlock(glm::vec3(2.0f, 0.5f, -2.0f), glm::vec3(1.6f, 1.0f, 1.6f), MaterialId::OakWood));
        r.objects.push_back(makeEnemy(glm::vec3(-2.8f, 0.7f, 1.8f), glm::vec3(2.8f, 0.7f, 1.8f), false, 1.8f));
    }

    // Room 14: Belfry Crossing
    {
        Room& r = rooms[14];
        r.objects.push_back(makeMovingPlatform(glm::vec3(-2.2f, 0.85f, -1.8f), glm::vec3(2.2f, 0.85f, 1.8f), 1.3f));
        r.objects.push_back(makeCrumblingTile(glm::vec3(-2.0f, 0.8f, 2.0f)));
        r.objects.push_back(makeCrumblingTile(glm::vec3(2.0f, 0.8f, -2.0f)));
        r.objects.push_back(makeSpike(glm::vec3(0.0f, 0.32f, 0.0f)));
    }

    // Room 15: High Keep Battlements (Sun Amulet)
    {
        Room& r = rooms[15];
        r.objects.push_back(makeBlock(glm::vec3(-2.6f, 0.5f, -2.6f), glm::vec3(1.4f, 1.0f, 1.4f)));
        r.objects.push_back(makeCrumblingTile(glm::vec3(-0.8f, 1.0f, -1.6f)));
        r.objects.push_back(makeMovingPlatform(glm::vec3(0.6f, 1.1f, -0.4f), glm::vec3(2.2f, 1.6f, 1.4f), 1.15f));
        r.objects.push_back(makeBlock(glm::vec3(3.0f, 0.9f, 2.6f), glm::vec3(1.6f, 1.8f, 1.6f), MaterialId::GoldArcane));
        r.objects.push_back(makeArtifact(glm::vec3(3.0f, 2.5f, 2.6f), ArtifactType::SunAmulet));
        r.objects.push_back(makeEnemy(glm::vec3(-2.6f, 1.5f, 2.6f), glm::vec3(1.6f, 1.5f, 2.6f), true, 2.1f));
        r.lights.push_back({ glm::vec3(3.0f, 2.8f, 2.6f), glm::vec3(1.0f, 0.58f, 0.2f), 7.0f, 8.5f, false });
    }

    return rooms;
}
