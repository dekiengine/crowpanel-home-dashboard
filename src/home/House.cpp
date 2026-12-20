#include "home/House.h"

#include "ha/RoomPicture.h"
#include "ha/Words.h"

#include <utility>

namespace Home
{

void House::Load(const std::vector<RoomPlan>& rooms)
{
    m_Rooms.clear();
    for (const RoomPlan& plan : rooms)
    {
        Room room;
        room.hasLight = !plan.lights.empty();
        room.hasClimate = !plan.climate.empty();
        room.name = Drawable(plan.name);
        room.floor = Drawable(plan.floor);
        room.picture = PictureOf(plan.picture, plan.name);
        m_Rooms.push_back(std::move(room));
    }
}

}
