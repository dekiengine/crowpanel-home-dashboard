#pragma once

#include "ha/HomeLink.h"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace Home
{

// What works somebody's own locks and alarms. One can want a code. It is asked
// for only when Home Assistant does not do without, as it can have the code
// itself; and the panel forgets it once it is sent.
class LiveLocks
{
public:
    // The screen a code is typed on.
    struct Pad
    {
        struct Ask
        {
            // "Unlock Front door"
            std::string title{};
            // Nothing but numbers are in it
            bool digits = true;
            std::function<void(const std::string& code)> typed{};
            // It was put away
            std::function<void()> left{};
        };
        std::function<void(Ask)> ask{};
        // That was not it: it stays, and says this
        std::function<void(std::string_view why)> again{};
        std::function<void()> done{};
    };

    void Start(HomeLink& link, Pad pad);
    // `service`: "lock" or "unlock"; of an alarm "alarm_disarm", "alarm_arm_away"...
    void Work(const std::string& id, const Entity& lock, std::string_view service);
    void Take(const std::vector<CallAnswer>& answers);
    void Update(float seconds, const Entities& entities);

private:
    struct Job
    {
        std::string id{};
        std::string name{};
        std::string service{};
        std::string format{};
        int tag = 0;
        // With the code in it
        bool coded = false;
        // Home Assistant took it. Some locks say no to a wrong code only by
        // staying as they are, so the door itself is watched.
        bool taken = false;
        // How the lock was before
        std::string before{};
        // Seconds its answer is waited for
        float left = 0.0f;
    };

    void Send(const std::string& code);
    void Ask();

    HomeLink* m_Link = nullptr;
    Pad m_Pad;
    // The last one; its tag is 0 when nothing is waited for
    Job m_Job;
    int m_LastTag = 0;
};

}
