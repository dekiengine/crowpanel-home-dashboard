#pragma once

// The home's devices as the panel shows them, and what is asked of them. What
// somebody sets shows at once, and for a moment whatever Home Assistant says,
// which can still be from before. A finger on a bar changes it every frame;
// Home Assistant gets it a few times a second, and the last always. What
// Home Assistant says of a level is gone to percent by percent (Glides).

#include "ha/Details.h"
#include "ha/Glides.h"
#include "ha/HomeLink.h"

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace Home
{

class LiveThings
{
public:
    void Start(HomeLink& link) { m_Link = &link; }

    const Entities& All() const { return m_Shown; }
    const Entity* Find(std::string_view id) const;

    // What Home Assistant says. Whether something shown changed.
    bool Take(const HomeLink::News& news);
    // The same, by itself: it goes back to what Home Assistant says.
    bool Update(float seconds);

    // Lamps, plugs, fans, thermostats...
    void Switch(const std::vector<std::string>& ids, bool on);
    void SetLevel(const std::vector<std::string>& ids, Level level, float percent);
    // 0 warm, 1 neutral, 2 cool
    void SetTone(const std::vector<std::string>& ids, int tone);
    // One of kSwatches, on the lights of `ids` that take a colour
    void SetSwatch(const std::vector<std::string>& ids, int swatch);
    void SetTarget(const std::string& id, float degrees);
    void SetMode(const std::string& id, const std::string& mode);
    // All but a lock's, which can want a code (LiveLocks).
    void Do(const std::string& id, Act act);

private:
    struct Held
    {
        // As Home Assistant has it
        Entity real;
        float left = 0.0f;
        // A switch: let go as soon as Home Assistant has the same state
        bool quick = false;
    };
    struct Due
    {
        ServiceCall call;
        bool waits = false;
        float left = 0.0f;
    };

    // `change` is what it will be.
    void Hold(const std::string& id, bool quick, const std::function<void(Entity&)>& change);
    // Only the last of those with the same key, a few times a second.
    void Send(const std::string& key, ServiceCall call);

    HomeLink* m_Link = nullptr;
    Entities m_Shown;
    std::map<std::string, Held, std::less<>> m_Held;
    Glides m_Glides;
    std::map<std::string, Due, std::less<>> m_Dues;
    // What each thermostat was set to before it was turned off
    std::map<std::string, std::string, std::less<>> m_Modes;
};

}
