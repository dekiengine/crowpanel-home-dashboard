#pragma once

// Keeps the panel as the home is, without anybody opening Edit: when the link
// to Home Assistant is new, and when Home Assistant says a device or an area
// came, went or changed, the home is read and the setup made to follow it
// (HomeSync). What is new and in no area is told once (NewDevices). The home
// is read on the link's thread, as for Edit, and only then: a large home's
// list is half a megabyte.

#include "ha/HomeLink.h"
#include "ha/HomeSetup.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace Home
{

class HomeWatch
{
public:
    // The answer to what it asks comes back with this
    static constexpr int kJob = -1;

    struct Events
    {
        // Keep this setup: the home changed. The panel starts anew.
        std::function<bool(const HomeSetup&)> save;
    };

    // `setup`: what the panel runs on.
    // `follows`: else it does not look.
    void Start(HomeLink& link, const HomeSetup& setup, Events events, bool follows);
    void SetFollows(bool follows) { m_Follows = follows; }
    // `busy`: somebody is setting the panel up, which reads the home itself,
    // or has a finger on it: nothing is taken from under them.
    void Update(float seconds, const HomeLink::News* news, bool busy);
    // The home, as it was asked for
    void Take(SetupAnswer answer);

    // New devices that are in no area: their ids
    const std::vector<std::string>& Waiting() const { return m_Waiting; }
    // Somebody saw them
    void Forget();
    // Somebody changed the setup: the home is read again, though it is the same
    void LookAgain();

private:
    HomeLink* m_Link = nullptr;
    const HomeSetup* m_Setup = nullptr;
    Events m_Events;
    static constexpr float kAgainSeconds = 5.0f;
    // Seconds until it looks, 0 for not
    float m_LookIn = 0.0f;
    // Until it asks again where nothing useful came: longer each time
    float m_Again = kAgainSeconds;
    std::vector<std::string> m_Waiting;
    // The setup to keep, once nobody is busy
    std::optional<HomeSetup> m_Next;
    // What that was worked out from, and the list it is of
    HomeSetup m_From;
    size_t m_FromSeen = 0;
    bool m_Follows = true;
};

}
