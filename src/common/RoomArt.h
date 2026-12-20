#pragma once

// The pictures of the rooms, which the scene holds and tiles borrow.

#include "SpriteComponent.h"
#include "common/Parts.h"
#include "ha/RoomPicture.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace Home
{

class RoomArt
{
public:
    // As large as gen_scene.py and make_rooms.py make them, in pixels
    static constexpr float kWidth = 156.0f;
    static constexpr float kHeight = 138.0f;

    void Wire(const Parts& parts)
    {
        for (size_t i = 0; i < kRoomPictures.size(); ++i)
        {
            m_Art[i] = parts.Get<Deki2D::SpriteComponent>("Art room_" + std::string(kRoomPictures[i]));
        }
    }

    // False for one there is not.
    bool Put(Deki2D::SpriteComponent* sprite, std::string_view picture) const
    {
        const auto found = std::ranges::find(kRoomPictures, picture);
        const Deki2D::SpriteComponent* art =
            found != kRoomPictures.end() ? m_Art[static_cast<size_t>(found - kRoomPictures.begin())] : nullptr;
        if (!sprite || !art)
        {
            return false;
        }
        if (sprite->sprite.guid != art->sprite.guid)
        {
            sprite->sprite = art->sprite;
        }
        return true;
    }

private:
    std::array<Deki2D::SpriteComponent*, kRoomPictures.size()> m_Art{};
};

}
