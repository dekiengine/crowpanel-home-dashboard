#include "ha/HomeStore.h"

#include "common/Store.h"

#include <deki/Engine.h>

namespace Home::HomeStore
{

namespace
{
constexpr std::string_view kName = "home-assistant.json";
constexpr std::string_view kBeforeName = "home-assistant.before.json";
constexpr std::string_view kFollowName = "follow-home";
}

HomeSetup Load()
{
    const std::string text = Store::Read(kName);
    return FromJson(JsonView::Parse(text));
}

bool Save(const HomeSetup& setup)
{
    const bool ok = Store::Write(kName, ToJson(setup));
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
