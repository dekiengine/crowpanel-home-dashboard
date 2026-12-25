#include "ha/Thing.h"

#include "ha/Can.h"

#include "ha/Words.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <initializer_list>
#include <utility>

namespace Home
{

namespace
{
bool OneOf(std::string_view what, std::initializer_list<std::string_view> names)
{
    return std::ranges::find(names, what) != names.end();
}
}

std::string Nice(std::string_view state)
{
    std::string out = Drawable(state);
    std::ranges::replace(out, '_', ' ');
    if (!out.empty() && out[0] >= 'a' && out[0] <= 'z')
    {
        out[0] = static_cast<char>(out[0] - 32);
    }
    return out;
}

std::string_view KindWord(std::string_view id, std::string_view cls)
{
    struct Word
    {
        std::string_view domain;
        std::string_view cls;
        std::string_view word;
    };
    // With a class before the domain's own word
    static constexpr std::array kWords{
        Word{ "binary_sensor", "door", "Door sensor" },
        Word{ "binary_sensor", "garage_door", "Door sensor" },
        Word{ "binary_sensor", "window", "Window sensor" },
        Word{ "binary_sensor", "opening", "Door sensor" },
        Word{ "binary_sensor", "motion", "Motion sensor" },
        Word{ "binary_sensor", "occupancy", "Presence sensor" },
        Word{ "binary_sensor", "presence", "Presence sensor" },
        Word{ "binary_sensor", "moisture", "Leak sensor" },
        Word{ "binary_sensor", "smoke", "Smoke alarm" },
        Word{ "binary_sensor", "gas", "Gas alarm" },
        Word{ "binary_sensor", "carbon_monoxide", "Gas alarm" },
        Word{ "binary_sensor", "", "Sensor" },
        Word{ "sensor", "temperature", "Thermometer" },
        Word{ "sensor", "humidity", "Humidity sensor" },
        Word{ "sensor", "power", "Power meter" },
        Word{ "sensor", "energy", "Energy meter" },
        Word{ "sensor", "battery", "Battery" },
        Word{ "sensor", "", "Sensor" },
        Word{ "cover", "garage", "Garage door" },
        Word{ "cover", "door", "Door" },
        Word{ "cover", "gate", "Gate" },
        Word{ "cover", "", "Blind" },
        Word{ "media_player", "tv", "TV" },
        Word{ "media_player", "speaker", "Speaker" },
        Word{ "media_player", "", "Player" },
        Word{ "energy", "", "Energy" },
        Word{ "clock", "", "Clock" },
        Word{ "scenes", "", "Scenes" },
        Word{ "event", "doorbell", "Doorbell" },
        Word{ "event", "", "Button press" },
        Word{ "light", "", "Light" },
        Word{ "switch", "", "Switch" },
        Word{ "fan", "", "Fan" },
        Word{ "climate", "", "Thermostat" },
        Word{ "water_heater", "", "Water heater" },
        Word{ "humidifier", "", "Humidifier" },
        Word{ "lock", "", "Lock" },
        Word{ "camera", "", "Camera" },
        Word{ "vacuum", "", "Vacuum" },
        Word{ "lawn_mower", "", "Mower" },
        Word{ "valve", "", "Valve" },
        Word{ "alarm_control_panel", "", "Alarm" },
        Word{ "siren", "", "Siren" },
        Word{ "scene", "", "Scene" },
        Word{ "script", "", "Routine" },
        Word{ "automation", "", "Automation" },
        Word{ "button", "", "Button" },
        Word{ "input_button", "", "Button" },
        Word{ "input_boolean", "", "On or off" },
        Word{ "number", "", "Number" },
        Word{ "input_number", "", "Number" },
        Word{ "select", "", "Choice" },
        Word{ "input_select", "", "Choice" },
        Word{ "weather", "", "Weather" },
        Word{ "todo", "", "List" },
        Word{ "calendar", "", "Calendar" },
        Word{ "update", "", "Update" },
        Word{ "remote", "", "Remote" },
        Word{ "person", "", "Person" },
        Word{ "device_tracker", "", "Tracker" },
    };
    const std::string_view domain = id.substr(0, id.find('.'));
    for (const Word& word : kWords)
    {
        if (word.domain == domain && (word.cls.empty() || word.cls == cls))
        {
            return word.word;
        }
    }
    return "Device";
}

std::string Measured(float value, const std::string& unit)
{
    const float size = std::fabs(value);
    std::string out = size >= 100.0f  ? std::format("{:.0f}", value)
                      : size >= 10.0f ? std::format("{:.1f}", value)
                                      : std::format("{:.2f}", value);
    if (out.find('.') != std::string::npos)
    {
        out.erase(out.find_last_not_of('0') + 1);
        if (out.back() == '.')
        {
            out.pop_back();
        }
    }
    if (out == "-0")
    {
        out = "0";
    }
    const std::string shown = Drawable(unit);
    return shown.empty() ? out : out + (shown == "%" ? "" : " ") + shown;
}

std::string ShortWhen(std::string_view when, bool allDay)
{
    static constexpr std::array<std::string_view, 12> kMonths{ "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                                                "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    // "2026-12-18", then " 10:00:00" or "T10:00:00+01:00"
    const auto number = [when](size_t at, size_t count) -> std::optional<int>
    {
        if (at + count > when.size())
        {
            return std::nullopt;
        }
        int value = 0;
        for (size_t i = at; i < at + count; ++i)
        {
            if (when[i] < '0' || when[i] > '9')
            {
                return std::nullopt;
            }
            value = value * 10 + (when[i] - '0');
        }
        return value;
    };
    const std::optional<int> month = number(5, 2);
    const std::optional<int> day = number(8, 2);
    if (!month || !day || *month < 1 || *month > 12)
    {
        return Drawable(when);
    }
    std::string out = std::format("{} {}", *day, kMonths[static_cast<size_t>(*month - 1)]);
    const std::optional<int> hour = number(11, 2);
    const std::optional<int> minute = number(14, 2);
    if (!allDay && hour && minute)
    {
        out += std::format(" {:02}:{:02}", *hour, *minute);
    }
    return out;
}

namespace
{
// "In 25 min", "3 h ago"
std::string FromNow(double at, double now)
{
    const int minutes = static_cast<int>(std::min(std::fabs(at - now) / 60.0, 1.0e7));
    if (minutes < 1)
    {
        return "Now";
    }
    const std::string span = minutes < 60        ? std::format("{} min", minutes)
                             : minutes < 48 * 60 ? std::format("{} h", minutes / 60)
                                                 : std::format("{} days", minutes / 1440);
    return at > now ? "In " + span : span + " ago";
}

// What an on-off sensor of a kind says, and its icon.
struct Sense
{
    std::string_view cls;
    std::string_view on;
    std::string_view off;
    std::string_view icon;
    bool warns = false;
};
constexpr std::array<Sense, 24> kSenses{ {
    { "door", "Open", "Closed", "door", true },
    { "garage_door", "Open", "Closed", "door", true },
    { "opening", "Open", "Closed", "door", true },
    { "window", "Open", "Closed", "window", true },
    { "lock", "Unlocked", "Locked", "lock", true },
    { "moisture", "Wet", "Dry", "drop", true },
    { "smoke", "Smoke", "No smoke", "bell", true },
    { "gas", "Gas", "No gas", "bell", true },
    { "carbon_monoxide", "Danger", "All clear", "bell", true },
    { "safety", "Not safe", "Safe", "shield", true },
    { "tamper", "Tampered with", "All fine", "shield", true },
    { "problem", "Problem", "All fine", "bell", true },
    { "battery", "Low", "Fine", "bolt", true },
    { "cold", "Cold", "Fine", "thermo", true },
    { "heat", "Hot", "Fine", "thermo", true },
    { "motion", "Motion", "No motion", "person", false },
    { "moving", "Moving", "Still", "person", false },
    { "occupancy", "Somebody there", "Nobody there", "person", false },
    { "presence", "Home", "Away", "person", false },
    { "connectivity", "Connected", "Not connected", "wifi", false },
    { "running", "Running", "Not running", "washer", false },
    { "plug", "Plugged in", "Unplugged", "plug", false },
    { "power", "Power", "No power", "bolt", false },
    { "sound", "Sound", "Quiet", "bell", false },
} };

std::string_view SensorIcon(std::string_view cls)
{
    if (cls == "temperature")
    {
        return "thermo";
    }
    if (OneOf(cls, { "humidity", "moisture", "water", "precipitation" }))
    {
        return "drop";
    }
    if (OneOf(cls, { "power", "energy", "battery", "voltage", "current" }))
    {
        return "bolt";
    }
    return cls == "illuminance" ? "sun" : "gauge";
}

}

bool IsWayIn(std::string_view cls)
{
    return OneOf(cls, { "garage", "gate", "door" });
}

namespace
{

bool IsClosed(const Entity& cover)
{
    const std::optional<float> open = OpenOf(cover);
    return open ? *open <= 0.0f : cover.state == "closed";
}

bool IsMoving(const Entity& e)
{
    return e.state == "opening" || e.state == "closing";
}

// Icons by the kind of device, for those with one whatever they do
std::string_view IconOf(std::string_view domain, std::string_view cls)
{
    struct Pair
    {
        std::string_view domain;
        std::string_view icon;
    };
    static constexpr std::array<Pair, 32> kIcons{ {
        { "energy", "bolt" },
        { "clock", "clock" },
        { "scenes", "spark" },
        { "update", "down" },
        { "automation", "spark" },
        { "calendar", "calendar" },
        { "todo", "list" },
        { "select", "list" },
        { "input_select", "list" },
        { "camera", "camera" },
        { "light", "bulb" },
        { "switch", "plug" },
        { "input_boolean", "plug" },
        { "fan", "fan" },
        { "climate", "flame" },
        { "water_heater", "flame" },
        { "humidifier", "drop" },
        { "valve", "drop" },
        { "lock", "lock" },
        { "scene", "spark" },
        { "script", "spark" },
        { "button", "spark" },
        { "input_button", "spark" },
        { "vacuum", "vacuum" },
        { "lawn_mower", "leaf" },
        { "media_player", "play" },
        { "alarm_control_panel", "shield" },
        { "person", "person" },
        { "weather", "cloud_sun" },
        { "siren", "bell" },
        { "event", "bell" },
        { "device_tracker", "person" },
    } };
    if (domain == "cover")
    {
        return IsWayIn(cls) ? "door" : "blinds";
    }
    if (domain == "media_player" && cls == "tv")
    {
        return "tv";
    }
    const auto found = std::ranges::find(kIcons, domain, &Pair::domain);
    return found != kIcons.end() ? found->icon : std::string_view("gauge");
}

void TakeOpening(const Entity& e, ThingState& out)
{
    const std::optional<float> open = OpenOf(e);
    const int percent = static_cast<int>(std::lround(open.value_or(100.0f)));
    const bool closed = IsClosed(e);
    out.on = !closed || IsMoving(e);
    out.percent = static_cast<float>(percent);
    out.says = IsMoving(e)             ? Nice(e.state)
               : closed                ? std::string("Closed")
               : open && percent < 100 ? std::format("{}% open", percent)
                                       : std::string("Open");
    out.taps = true;
}

void TakeSense(const Entity& e, ThingState& out)
{
    const auto sense = std::ranges::find(kSenses, e.cls, &Sense::cls);
    out.on = e.state == "on";
    if (sense == kSenses.end())
    {
        out.says = Nice(e.state);
        return;
    }
    out.says = std::string(out.on ? sense->on : sense->off);
    out.icon = sense->icon;
    out.warns = out.on && sense->warns;
}

void TakeSensor(const Entity& e, std::optional<double> now, ThingState& out)
{
    out.icon = SensorIcon(e.cls);
    const std::optional<double> at = e.cls == "timestamp" ? ReadTime(e.state) : std::nullopt;
    const std::optional<float> value = e.Value();
    out.says = at && now ? FromNow(*at, *now) : value ? Measured(*value, e.unit) : Nice(e.state);
}

void TakeState(std::string_view domain, const Entity& e, std::optional<double> now, ThingState& out)
{
    if (OneOf(domain, { "light", "switch", "fan", "input_boolean", "humidifier", "automation" }))
    {
        out.on = e.state == "on";
        out.says = out.on ? "On" : "Off";
        out.taps = true;
        if (domain == "humidifier" && out.on && e.wanted)
        {
            out.says = std::format("On · {}%", static_cast<int>(std::lround(*e.wanted)));
        }
        const std::optional<double> ran = ReadTime(e.lastRun);
        if (domain == "automation" && ran && now)
        {
            const std::string ago = FromNow(*ran, *now);
            out.says += ago == "Now" ? std::string(" · just ran") : " · ran " + ago;
        }
        if (domain == "light")
        {
            out.percent = e.brightness ? *e.brightness / 2.55f : 100.0f;
            out.levels = out.on && e.brightness;
            if (out.on && e.brightness)
            {
                out.says = std::format("{}%", std::max(1, static_cast<int>(out.percent + 0.5f)));
            }
        }
    }
    else if (domain == "climate" || domain == "water_heater")
    {
        out.on = e.state != "off";
        const Air air = AirOf(e);
        const std::string_view does = air == Air::Heating   ? "Heating to "
                                      : air == Air::Cooling ? "Cooling to "
                                      : air == Air::Idle    ? "Set to "
                                                            : "On · ";
        out.says = !out.on           ? std::string("Off")
                   : e.target        ? std::format("{}{:.1f}°", does, *e.target)
                   : e.low && e.high ? std::format("{:.0f} - {:.0f}°", *e.low, *e.high)
                                     : std::string("On");
        out.cools = air == Air::Cooling;
        out.percent = air == Air::Heating || air == Air::Cooling ? 90.0f : 20.0f;
        out.corner = e.current ? std::format("{:.1f}°", *e.current) : std::string();
        out.taps = true;
    }
    else if (domain == "cover" || domain == "valve")
    {
        TakeOpening(e, out);
        const bool wayIn = domain == "cover" && IsWayIn(e.cls);
        out.levels = !wayIn && OpenOf(e).has_value();
        out.warns = wayIn && out.on;
        out.asks = wayIn && IsClosed(e) && !IsMoving(e);
    }
    else if (domain == "lock")
    {
        out.on = e.state != "locked";
        out.warns = out.on;
        out.icon = out.on ? "unlock" : "lock";
        out.says = Nice(e.state);
        out.taps = true;
        out.asks = e.state == "locked";
    }
    else if (OneOf(domain, { "scene", "script", "button", "input_button" }))
    {
        out.on = domain == "script" && e.state == "on";
        out.says = out.on ? "Running" : "Tap to run";
        out.taps = true;
    }
    else if (domain == "vacuum" || domain == "lawn_mower")
    {
        out.on = OneOf(e.state, { "cleaning", "mowing", "returning" });
        out.warns = e.state == "error";
        out.says = out.warns                ? std::string("Needs help")
                   : e.state == "returning" ? std::string("Going home")
                                            : Nice(e.state);
        out.taps = true;
    }
    else if (domain == "media_player")
    {
        out.on = e.state == "playing";
        out.icon = out.on ? "pause" : "play";
        out.says = out.on && !e.title.empty() ? Drawable(e.title) : Nice(e.state);
        out.taps = e.state != "off" && e.state != "standby";
    }
    else if (domain == "binary_sensor")
    {
        TakeSense(e, out);
    }
    else if (domain == "person")
    {
        out.on = e.state == "home";
        out.says = e.state == "not_home" ? std::string("Away") : Nice(e.state);
    }
    else if (domain == "weather")
    {
        const std::string sky = e.state == "partlycloudy"  ? std::string("Some clouds")
                                : e.state == "clear-night" ? std::string("Clear")
                                                           : Nice(e.state);
        out.says = e.target ? std::format("{:.0f}° · {}", *e.target, sky) : sky;
    }
    else if (domain == "camera")
    {
        out.says = {};
    }
    else if (domain == "siren")
    {
        // It is loud: one tap asks, the next sounds it
        out.on = out.warns = e.state == "on";
        out.says = Nice(e.state);
        out.taps = true;
        out.asks = !out.on;
    }
    else if (domain == "alarm_control_panel")
    {
        out.on = e.state != "disarmed";
        out.warns = OneOf(e.state, { "triggered", "pending" });
        out.says = e.state == "disarmed" ? std::string("Off") : Nice(e.state);
    }
    else if (domain == "update")
    {
        out.on = e.state == "on";
        out.says = e.installing ? std::string("Installing")
                   : out.on     ? "New: " + Drawable(e.latest)
                                : std::string("Up to date");
    }
    else if (domain == "calendar")
    {
        out.on = e.state == "on";
        out.says = e.message.empty() ? std::string("Nothing coming")
                   : out.on          ? "Now: " + Drawable(e.message)
                                     : Drawable(e.message) + " · " + ShortWhen(e.startsAt, e.allDay);
    }
    else if (domain == "todo")
    {
        const std::optional<float> left = e.Value();
        out.on = left && *left > 0.0f;
        out.says = !left || *left <= 0.0f ? std::string("All done") : std::format("{:.0f} to do", *left);
    }
    else if (domain == "event")
    {
        // Its state is when it last happened
        const std::optional<double> at = ReadTime(e.state);
        out.says = at && now ? FromNow(*at, *now) : at ? std::string("Rang") : std::string("Quiet so far");
        out.on = at && now && *now - *at < 60.0;
    }
    else
    {
        TakeSensor(e, now, out);
    }
}
}

std::string_view KindIcon(std::string_view id, std::string_view cls)
{
    const std::string_view domain = DomainOf(id);
    if (domain == "sensor")
    {
        return SensorIcon(cls);
    }
    if (domain == "binary_sensor")
    {
        const auto sense = std::ranges::find(kSenses, cls, &Sense::cls);
        return sense != kSenses.end() ? sense->icon : std::string_view("gauge");
    }
    return IconOf(domain, cls);
}

ThingState ThingOf(const std::string& id, const Entities& entities, std::optional<double> now)
{
    const std::string_view domain = DomainOf(id);
    const auto it = entities.find(id);
    const Entity e = it != entities.end() ? it->second : Entity{};
    ThingState out;
    out.name = id == kEnergyToday  ? std::string("Energy today")
               : id == kClockTile  ? std::string("Clock and weather")
               : id == kScenesTile ? std::string("Scenes")
               : e.name.empty()    ? Nice(id.substr(domain.size() + 1))
                                   : Drawable(e.name);
    out.icon = IconOf(domain, e.cls);
    // Those have no state until they ran once
    const bool fresh = e.state == "unknown" && OneOf(domain, { "scene", "button", "input_button", "event" });
    out.known = e.Available() || fresh;
    if (out.known)
    {
        TakeState(domain, e, now, out);
    }
    return out;
}

ThingState ThingOf(const Spot& spot, const Entities& entities, std::optional<double> now)
{
    if (spot.ids.empty())
    {
        return {};
    }
    ThingState out = ThingOf(spot.ids.front(), entities, now);
    const bool light = DomainOf(spot.ids.front()) == "light";
    const RoomState lights =
        light || spot.ids.size() > 1
            ? StateOf({ .name = {}, .floor = {}, .lights = spot.ids, .climate = {}, .temperature = {}, .humidity = {} },
                      entities)
            : RoomState{};
    if (light)
    {
        out.tone = lights.tone;
        out.tint = lights.tint;
    }
    if (spot.ids.size() > 1)
    {
        out.known = lights.lightKnown;
        out.on = lights.on;
        out.percent = lights.brightness;
        out.levels = lights.on && lights.dims;
        out.taps = out.known;
        out.says = !out.known    ? std::string("No answer")
                   : !lights.on  ? std::string("Off")
                   : lights.dims ? std::format("{}%", static_cast<int>(lights.brightness + 0.5f))
                                 : std::string("On");
    }
    const std::string room = Drawable(spot.room);
    if (!spot.tellsRoom)
    {
        out.name = spot.name.empty() ? ShortName(out.name, room) : Drawable(spot.name);
        // Called as the room it is in: there it is the room's fan
        if (!room.empty() && out.name == room && spot.ids.size() == 1)
        {
            const auto found = entities.find(spot.ids.front());
            out.name = KindWord(spot.ids.front(),
                                found != entities.end() ? std::string_view(found->second.cls) : std::string_view());
        }
    }
    // Among other rooms' "Kitchen light" says it all; "Aquarium" does not
    else if (!Mentions(out.name, room))
    {
        out.says += " · " + room;
    }
    return out;
}

std::optional<ServiceCall> TapOn(const std::string& id, const Entities& entities)
{
    const std::string_view domain = DomainOf(id);
    const ThingState thing = ThingOf(id, entities, std::nullopt);
    if (!thing.known || !thing.taps || domain == "climate")
    {
        return std::nullopt;
    }
    const Entity& e = entities.find(id)->second;
    if (domain == "cover")
    {
        return MoveCover(id, e, IsMoving(e) ? Move::Stop : IsClosed(e) ? Move::Open : Move::Close);
    }
    if (domain == "valve")
    {
        return Plain(id, IsClosed(e) ? "open_valve" : "close_valve");
    }
    if (domain == "lock")
    {
        return Plain(id, e.state == "locked" ? "unlock" : "lock");
    }
    if (domain == "button" || domain == "input_button")
    {
        return Plain(id, "press");
    }
    if (domain == "scene" || domain == "script")
    {
        return RunScene(id);
    }
    if (domain == "vacuum")
    {
        return TapVacuum(id, e);
    }
    if (domain == "lawn_mower")
    {
        return Plain(id, e.state == "mowing" ? "dock" : "start_mowing");
    }
    if (domain == "media_player")
    {
        return PlayerCall(id, e, thing.on ? "media_pause" : "media_play");
    }
    return Plain(id, thing.on ? "turn_off" : "turn_on");
}

}
