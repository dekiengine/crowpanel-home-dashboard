#include "ha/Warnings.h"

#include <algorithm>
#include <array>
#include <utility>

namespace Home
{

namespace
{
struct DangerLook
{
    std::string_view cls;
    std::string_view word;
    std::string_view advice;
    std::string_view icon;
};
// In the order of Danger; the class is Home Assistant's
constexpr std::array kLooks{
    DangerLook{ "smoke", "Smoke", "Go and look. If there is a fire, get everyone out and call for help.", "flame" },
    DangerLook{ "carbon_monoxide", "Carbon monoxide",
                "You can't smell it. Get everyone outside now, then call for help.", "cloud" },
    DangerLook{ "gas", "Gas leak", "Open the windows, touch no switches, and go outside.", "cloud" },
    DangerLook{ "moisture", "Water leak", "Turn the water off if you can.", "drop" },
};

const DangerLook& LookOf(Danger danger)
{
    return kLooks[static_cast<size_t>(danger)];
}

bool ComesFirst(const Warning& a, const Warning& b)
{
    return a.danger < b.danger;
}
}  // namespace

std::optional<Danger> DangerOf(std::string_view id, std::string_view cls)
{
    const auto found = std::ranges::find(kLooks, cls, &DangerLook::cls);
    if (DomainOf(id) != "binary_sensor" || found == kLooks.end())
    {
        return std::nullopt;
    }
    return static_cast<Danger>(found - kLooks.begin());
}

std::string_view DangerWord(Danger danger)
{
    return LookOf(danger).word;
}

std::string_view DangerAdvice(Danger danger)
{
    return LookOf(danger).advice;
}

std::string_view DangerIcon(Danger danger)
{
    return LookOf(danger).icon;
}

void Warnings::Look(const HomeSetup& setup, const Entities& entities, const std::string& time)
{
    const auto watched = [&setup](const std::string& id)
    {
        return std::ranges::find(setup.alarms, id, &NamedEntity::entity) != setup.alarms.end() &&
               !std::ranges::contains(setup.muted, id);
    };
    std::erase_if(m_All, [&](const Warning& one) { return !watched(one.entity); });
    for (const NamedEntity& alarm : setup.alarms)
    {
        const auto found = entities.find(alarm.entity);
        // One that Home Assistant can't reach says nothing new: what it said
        // last stays
        if (found == entities.end() || !found->second.Available() || !watched(alarm.entity))
        {
            continue;
        }
        const Entity& sensor = found->second;
        const std::optional<Danger> danger = DangerOf(alarm.entity, sensor.cls);
        const auto had = std::ranges::find(m_All, alarm.entity, &Warning::entity);
        const auto quiet = std::ranges::find(m_Quiet, alarm.entity);
        if (!danger || sensor.state != "on")
        {
            if (quiet == m_Quiet.end())
            {
                m_Quiet.push_back(alarm.entity);
            }
            if (had != m_All.end())
            {
                had->on = false;
                if (had->seen)
                {
                    m_All.erase(had);
                }
            }
            continue;
        }
        const bool began = quiet != m_Quiet.end();
        if (began)
        {
            m_Quiet.erase(quiet);
        }
        if (had != m_All.end())
        {
            had->on = true;
            continue;
        }
        Warning made{ .entity = alarm.entity,
                      .danger = *danger,
                      .room = alarm.name,
                      .name = sensor.name,
                      .since = began ? time : std::string() };
        const auto place = std::ranges::upper_bound(m_All, made, ComesFirst);
        m_All.insert(place, std::move(made));
    }
}

std::vector<Warning> Warnings::ToShow() const
{
    std::vector<Warning> out = m_All;
    if (std::ranges::all_of(out, &Warning::seen))
    {
        out.clear();
    }
    std::ranges::stable_sort(out, {}, [](const Warning& one) { return std::pair(!one.on, one.seen); });
    return out;
}

bool Warnings::GoesOn() const
{
    return std::ranges::any_of(m_All, [](const Warning& one) { return one.seen && one.on; });
}

std::vector<Warning> Warnings::Ongoing() const
{
    std::vector<Warning> out = m_All;
    std::erase_if(out, [](const Warning& one) { return !one.seen || !one.on; });
    return out;
}

void Warnings::See()
{
    std::erase_if(m_All, [](const Warning& one) { return !one.on; });
    std::ranges::for_each(m_All, [](Warning& one) { one.seen = true; });
}

void Warnings::ShowAgain()
{
    std::ranges::for_each(m_All, [](Warning& one) { one.seen = false; });
}

std::string Warnings::Notice() const
{
    const auto found = std::ranges::find_if(m_All, [](const Warning& one) { return one.seen && one.on; });
    if (found == m_All.end())
    {
        return {};
    }
    const std::string& where = found->room.empty() ? found->name : found->room;
    std::string out(DangerWord(found->danger));
    if (!where.empty())
    {
        out += ": " + where;
    }
    const auto more = std::ranges::count_if(m_All, [](const Warning& one) { return one.seen && one.on; }) - 1;
    return more > 0 ? out + " and " + std::to_string(more) + " more" : out;
}

}  // namespace Home
