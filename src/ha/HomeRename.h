#pragma once
// Gives a device another name in Home Assistant itself: the panel shows
// Home Assistant's names, so that is where one is changed.

#include "net/Json.h"

#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Home
{

// What to say to Home Assistant for `entity` to be called `name`, and nothing
// before or after it. Home Assistant puts the device's name before the
// entity's, so what is all there is to a device gets its name by naming the
// device; one of several on a device (two sockets on one plug) is named itself.
class Renaming
{
public:
    Renaming(std::string entity, std::string name);

    // The first message, once it is let in
    std::string Begin();
    // The next after that answer; empty for none
    std::string Take(const JsonView& message);
    // The same once nothing has come for a while
    std::string Waited();
    bool Done() const { return m_At == At::Done; }
    // Why it did not work, in words for the screen; empty while it does
    const std::string& Why() const { return m_Why; }

private:
    enum class At : uint8_t
    {
        Entity,
        Place,
        Family,
        Naming,
        Checking,
        Done,
    };

    std::string Name(bool device);
    std::string Check();
    std::string Settle();
    std::string Last(std::string_view own);

    std::string m_Entity;
    std::string m_Name;
    std::string m_Why;
    At m_At = At::Entity;
    int m_Id = 0;
    std::string m_Device;
    std::string m_DeviceName;
    // As Home Assistant calls it: at first, and now
    std::string m_Before;
    std::string m_Now;
    // Somebody named the entity itself before
    bool m_Named = false;
    bool m_ByDevice = false;
    // Its name is set as well as it can be: the last answer ends it
    bool m_Last = false;
    // Still to say, one after the other
    std::vector<std::string> m_Next;
};

// Asks for that. Empty when it is done; else why not, in words for the screen.
std::string RenameInHome(const std::string& server, const std::string& token, const std::string& entity,
                         const std::string& name, const std::atomic<bool>& stop);

// "Bedside lamp" for "Bedside lamp Light": Home Assistant adds the kind to a
// device's name where the device has nothing else to say. Left alone where
// one word would remain ("Night Light").
std::string_view WithoutKind(std::string_view name, std::string_view entity);

}
