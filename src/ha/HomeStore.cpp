#include "ha/HomeStore.h"

#include "common/Store.h"

#include <deki/Engine.h>

namespace Home::HomeStore
{

namespace
{
constexpr std::string_view kName = "home-assistant.json";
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
    return Store::Write(kName, {});
}

}
