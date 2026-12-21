#pragma once

// Levels on their way. Home Assistant says where a blind is a few times while
// it moves, or only once it is there; a lamp's brightness, a player's volume
// and a fan's speed come as one jump. What the panel shows goes there percent
// by percent instead, about as fast as the reports come, and ends on exactly
// what Home Assistant said.

#include "ha/Entity.h"

#include <array>
#include <map>
#include <string>
#include <string_view>

namespace Home
{

class Glides
{
public:
    // What to show of one shown as `shown`, now that Home Assistant says
    // `real`: all of `real`, with its levels still where they were shown.
    Entity Take(const std::string& id, const Entity& shown, const Entity& real);
    // Moves those on their way. Whether a whole percent of any changed.
    bool Update(float seconds, Entities& shown);
    // Somebody sets it by hand: it is where the finger is
    void Drop(const std::string& id) { m_Ways.erase(id); }
    // What Home Assistant said of one that is still on its way
    const Entity* Real(std::string_view id) const;
    bool Moving() const;

private:
    static constexpr size_t kLevels = 5;

    struct Way
    {
        Entity real;
        // Percent a second, of each level; 0 for one that is there
        std::array<float, kLevels> speed{};
        // Seconds since Home Assistant last said something of it
        float since = 0.0f;
        bool there = false;
    };

    std::map<std::string, Way, std::less<>> m_Ways;
};

}
