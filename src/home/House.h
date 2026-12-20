#pragma once

// The house: each room, and how its light, thermostat and devices are. What
// the rooms are, not how they are drawn (RoomBoard draws them). They change as
// Home Assistant says, and as somebody sets them (LiveHome).

#include "common/Style.h"
#include "ha/Entity.h"
#include "ha/HomeSetup.h"

#include <string>
#include <vector>

namespace Home
{

class House
{
public:
    struct Room : RoomState
    {
        std::string name;
        // The level it is on, or empty
        std::string floor;
        // On its tile (RoomPicture.h), or empty
        std::string_view picture;
    };

    void Load(const std::vector<RoomPlan>& rooms);
    void SetState(int i, const RoomState& state) { static_cast<RoomState&>(m_Rooms[static_cast<size_t>(i)]) = state; }

    int Count() const { return static_cast<int>(m_Rooms.size()); }
    const Room& operator[](int i) const { return m_Rooms[static_cast<size_t>(i)]; }

private:
    std::vector<Room> m_Rooms;
};

}
