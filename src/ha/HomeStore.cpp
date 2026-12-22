#include "ha/HomeStore.h"

#include "common/Store.h"

#include <deki/Engine.h>

namespace Home::HomeStore
{

namespace
{
constexpr std::string_view kName = "home-assistant.json";
// The same once more, written first: a panel that loses its power while it
// writes one of them has the other
constexpr std::string_view kCopyName = "home-assistant.copy.json";
constexpr std::string_view kBeforeName = "home-assistant.before.json";
constexpr std::string_view kFollowName = "follow-home";
}

HomeSetup Load()
{
    for (const std::string_view name : { kName, kCopyName, kBeforeName })
    {
        const std::string text = Store::Read(name);
        if (HomeSetup setup = FromJson(JsonView::Parse(text)); setup.Configured())
        {
            if (name != kName)
            {
                DEKI_LOG_WARNING("SmartHome: the setup is not whole, this one is: %s", std::string(name).c_str());
            }
            return setup;
        }
    }
    return {};
}

bool Save(const HomeSetup& setup)
{
    const std::string text = ToJson(setup);
    const bool ok = Store::Write(kCopyName, text) && Store::Write(kName, text);
    if (!ok)
    {
        DEKI_LOG_ERROR("SmartHome: the Home Assistant setup could not be saved");
    }
    return ok;
}

bool Forget()
{
    // Empty rather than deleted: the board's file system has no delete
    Store::Write(kBeforeName, {});
    Store::Write(kCopyName, {});
    return Store::Write(kName, {});
}

bool KeepBefore(const HomeSetup& setup)
{
    return !Store::Read(kBeforeName).empty() || Store::Write(kBeforeName, ToJson(setup));
}

HomeSetup Before()
{
    const std::string text = Store::Read(kBeforeName);
    return FromJson(JsonView::Parse(text));
}

bool Follows()
{
    return Store::Read(kFollowName) != "off";
}

void SetFollows(bool follows)
{
    Store::Write(kFollowName, follows ? "on" : "off");
}

}
