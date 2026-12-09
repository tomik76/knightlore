#pragma once

#include "GameTypes.hpp"
#include <vector>

class CastleData {
public:
    static constexpr float ROOM_HALF_SIZE = 5.0f;
    static constexpr float DOOR_HALF_WIDTH = 1.15f;
    static std::vector<Room> createCastleRooms();
};
