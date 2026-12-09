/*
* Game world, physics and mechanics for Knight Lore: Vulkan 1.3 Edition
*/

#pragma once

#include "GameTypes.hpp"
#include "CastleData.hpp"
#include <vector>

class GameWorld {
public:
    GameState state = GameState::TitleScreen;
    Player player;
    int currentRoomIndex = 0;
    std::vector<Room> rooms;
    float dayNightTime = 0.0f;
    int artifactsCollectedCount = 0;

    void init();
    void update(float deltaTime, bool moveUp, bool moveDown, bool moveLeft, bool moveRight, bool jump, bool action);
    void switchForm();
};
