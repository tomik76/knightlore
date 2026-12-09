/*
* Castle rooms implementation for Knight Lore: Vulkan 1.3 Edition
*/

#include "CastleData.hpp"

std::vector<Room> CastleData::getRooms() {
    std::vector<Room> rooms(16);
    
    rooms[0] = {
        .name = "Wizard's Sanctum",
        .floorType = 0,
        .wallColor = 1,
        .objects = {
            { .position = {0.0f, 0.0f, 0.0f}, .scale = {2.0f, 1.0f, 2.0f}, .type = 3, .artifact = ArtifactType::None, .interactive = false }, // Cauldron platform
            { .position = {3.0f, 1.0f, 3.0f}, .scale = {0.8f, 0.8f, 0.8f}, .type = 4, .artifact = ArtifactType::GoldenChalice, .interactive = true }
        },
        .exits = {{1, 0, 0}}
    };

    rooms[1] = {
        .name = "Sunlit Cloister",
        .floorType = 1,
        .wallColor = 2,
        .objects = {
            { .position = {-2.0f, 1.0f, 0.0f}, .scale = {1.0f, 2.0f, 1.0f}, .type = 1 }, // Column
            { .position = {2.0f, 0.5f, 2.0f}, .scale = {0.8f, 0.8f, 0.8f}, .type = 4, .artifact = ArtifactType::ArcaneCrystal, .interactive = true }
        },
        .exits = {{-1, 0, 0}, {0, 0, 1}}
    };

    for (int i = 2; i < 16; ++i) {
        rooms[i] = {
            .name = "Chamber of Trials " + std::to_string(i),
            .floorType = i % 3,
            .wallColor = (i % 4) + 1,
            .objects = {
                { .position = {0.0f, 0.5f, 0.0f}, .scale = {1.0f, 1.0f, 1.0f}, .type = 3, .artifact = (i == 5 ? ArtifactType::RoyalCrown : (i == 8 ? ArtifactType::RunedSkull : (i == 11 ? ArtifactType::MoonElixir : (i == 14 ? ArtifactType::SunAmulet : ArtifactType::None)))), .interactive = (i == 5 || i == 8 || i == 11 || i == 14) }
            },
            .exits = {{0, 0, -1}}
        };
    }

    return rooms;
}
