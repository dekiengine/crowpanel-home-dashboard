#include "ha/Kept.h"

#include "ha/Can.h"
#include "ha/Places.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <string_view>

namespace Home
{

namespace
{
KeptState Keep(const std::string& id, const Entity& now)
{
    const std::string_view domain = DomainOf(id);
    KeptState kept{ .entity = id };
    if (domain == "cover")
    {
        const std::optional<float> open = OpenOf(now);
        kept.position = open ? static_cast<int>(std::lround(*open)) : now.state == "closed" ? 0 : 100;
        kept.on = *kept.position > 0;
    }
    else if (Heats(domain))
    {
        kept.on = now.state != "off";
        if (kept.on && domain == "climate")
        {
            kept.mode = now.state;
            kept.target = now.target;
        }
    }
    else
    {
        kept.on = now.state == "on";
        if (kept.on && domain == "light")
        {
            if (now.brightness)
            {
                kept.percent = std::clamp(static_cast<int>(std::lround(*now.brightness / 2.55f)), 1, 100);
            }
            if (IsTintMode(now.colourMode) && now.hue && now.saturation)
            {
                kept.hue = static_cast<int>(std::lround(*now.hue));
                kept.saturation = static_cast<int>(std::lround(*now.saturation));
            }
            else if (now.kelvin)
            {
                kept.kelvin = static_cast<int>(std::lround(*now.kelvin));
            }
        }
    }
    return kept;
}

// With another that asks the same of other devices, when there is one.
void Add(std::vector<ServiceCall>& calls, ServiceCall call)
{
    const auto same =
        std::ranges::find_if(calls, [&call](const ServiceCall& c)
                             { return c.domain == call.domain && c.service == call.service && c.data == call.data; });
    if (same != calls.end())
    {
        same->entities.push_back(call.entities.front());
    }
    else
    {
        calls.push_back(std::move(call));
    }
}
}

std::vector<KeptState> KeepNow(const HomeSetup& setup, const Entities& entities, Part part)
{
    std::vector<KeptState> out;
    const auto keep = [&](const std::string& id)
    {
        const auto it = entities.find(id);
        if (it != entities.end() && it->second.Available() && !std::ranges::contains(out, id, &KeptState::entity))
        {
            out.push_back(Keep(id, it->second));
        }
    };
    if (part == Part::Blinds)
    {
        for (const NamedEntity& blind : setup.blinds)
        {
            keep(blind.entity);
        }
        return out;
    }
    for (const RoomPlan& room : setup.rooms)
    {
        if (part == Part::Lights)
        {
            std::ranges::for_each(room.lights, keep);
            continue;
        }
        if (part == Part::Heating)
        {
            keep(room.climate);
        }
        for (const std::string& id : room.devices)
        {
            const std::string_view domain = DomainOf(id);
            if (part == Part::Heating ? Heats(domain) : Switches(domain))
            {
                keep(id);
            }
        }
    }
    return out;
}

Part PartOf(const KeptState& kept)
{
    const std::string_view domain = DomainOf(kept.entity);
    return domain == "light"   ? Part::Lights
           : domain == "cover" ? Part::Blinds
           : Heats(domain)     ? Part::Heating
                               : Part::Others;
}

std::vector<ServiceCall> CallsFor(const std::vector<KeptState>& kept, const Entities& now)
{
    std::vector<ServiceCall> calls;
    for (const KeptState& k : kept)
    {
        const std::string_view domain = DomainOf(k.entity);
        if (domain == "light")
        {
            const std::optional<HueColour> colour =
                k.hue ? std::optional(HueColour{ .hue = *k.hue, .saturation = k.saturation.value_or(100) })
                      : std::nullopt;
            Add(calls, k.on ? LightsOn({ k.entity }, k.percent, k.kelvin, colour) : LightsOff({ k.entity }));
        }
        else if (domain == "cover")
        {
            const auto cover = now.find(k.entity);
            if (std::optional<ServiceCall> call =
                    SetCover(k.entity, cover != now.end() ? cover->second : Entity{}, k.position.value_or(100)))
            {
                Add(calls, *std::move(call));
            }
        }
        else if (domain == "climate")
        {
            Add(calls, SetMode(k.entity, k.on && !k.mode.empty() ? std::string_view(k.mode) : std::string_view("off")));
            if (k.on && k.target)
            {
                Add(calls, SetTemperature(k.entity, *k.target));
            }
        }
        else
        {
            Add(calls, Plain(k.entity, k.on ? "turn_on" : "turn_off"));
        }
    }
    return calls;
}

}
